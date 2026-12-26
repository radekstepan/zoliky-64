import { GameState } from "./GameState";
import { calculateCpuMove } from "./core/ai";
import { validateMeld, sortHandLogic } from "./core/rules";
import { drawCard, resetTurnState } from "./game/TurnActions";
import { attemptJokerSwap } from "./game/MeldActions";
import { Card } from "./core/Card";
import type { ICard } from "./types";

// deterministic RNG for reproducible cases
let seed = 987654321;
Math.random = () => { seed = (seed * 1664525 + 1013904223) >>> 0; return seed / 4294967296; };

const out: string[] = [];
let caseCount = 0;

function cardId(c: ICard): number { return c.id; }

function dumpState(hand: ICard[], hasOpened: boolean, melds: ICard[][], oppSize: number, known: ICard[], round: number, move: any) {
  out.push(`CASE ${hand.length} ${hasOpened ? 1 : 0} ${melds.length} ${oppSize} ${known.length} ${round}`);
  out.push(`HAND ${hand.map(cardId).join(" ")}`);
  out.push(`KNOWN ${known.map(cardId).join(" ")}`);
  for (const m of melds) {
    out.push(`MELD ${m.length} ${m.map(c => `${c.id}:${c.isJoker && c.representation ? c.representation.suit + c.representation.rank : "-"}`).join(" ")}`);
  }
  out.push(`EXPECT_MELDS ${move.meldsToPlay.length}`);
  for (const m of move.meldsToPlay) out.push(`MELD_OUT ${m.length} ${m.map(cardId).join(" ")}`);
  out.push(`EXPECT_DISCARD ${move.discardCard ? move.discardCard.id : -1}`);
  out.push(`EXPECT_SWAPS ${move.jokerSwaps.length}`);
  for (const s of move.jokerSwaps) out.push(`SWAP ${s.meldIndex} ${s.handCardId}`);
  caseCount++;
}

// ---------- synthetic random cases ----------
function randomInt(n: number) { return Math.floor(Math.random() * n); }

const SUITS = ['♥','♠','♦','♣'] as const;
const RANKS = ['2','3','4','5','6','7','8','9','10','J','Q','K','A'] as const;

function makeDeckCards(): ICard[] {
  const cards: ICard[] = [];
  let id = 0;
  for (let d = 0; d < 2; d++) {
    for (const s of SUITS) for (const r of RANKS) cards.push(new Card(s, r, id++));
    cards.push(new Card('JK', 'Joker', id++)); cards.push(new Card('JK', 'Joker', id++));
  }
  return cards;
}

for (let t = 0; t < 400; t++) {
  const deck = makeDeckCards();
  for (let i = deck.length - 1; i > 0; i--) { const j = randomInt(i + 1); [deck[i], deck[j]] = [deck[j], deck[i]]; }
  const hand = deck.splice(0, 8 + randomInt(6)); // 8..13 cards, joker-rich sometimes
  if (t % 4 === 0) { // force joker rich hands
    const jokers = deck.filter(c => c.isJoker).slice(0, 1 + randomInt(3));
    hand.splice(0, jokers.length, ...jokers);
  }
  sortHandLogic(hand);
  const melds: ICard[][] = [];
  const nMelds = randomInt(4);
  for (let m = 0; m < nMelds; m++) {
    // build a random valid table meld from remaining deck
    for (let attempt = 0; attempt < 40; attempt++) {
      const len = 3 + randomInt(2);
      const cand: ICard[] = [];
      if (randomInt(2) === 0) {
        const rank = RANKS[randomInt(13)];
        const suits = ['♥','♠','♦','♣'].sort(() => Math.random() - 0.5);
        for (let k = 0; k < len; k++) { const c = deck.find(x => !x.isJoker && x.rank === rank && x.suit === suits[k % 4] && !cand.includes(x)); if (c) cand.push(c); }
        if (cand.length < 3 && len === 3) { const jk = deck.find(x => x.isJoker && !cand.includes(x)); if (jk) cand.push(jk); }
      } else {
        const suit = SUITS[randomInt(4)];
        const start = randomInt(11);
        for (let k = 0; k < len; k++) { const r = RANKS[Math.min(12, start + k)]; const c = deck.find(x => !x.isJoker && x.suit === suit && x.rank === r && !cand.includes(x)); if (c) cand.push(c); }
        if (cand.length === 2) { const jk = deck.find(x => x.isJoker && !cand.includes(x)); if (jk) cand.push(jk); }
      }
      if (cand.length >= 3 && validateMeld(cand).valid) {
        for (const c of cand) { const ix = deck.indexOf(c); if (ix >= 0) deck.splice(ix, 1); }
        melds.push(cand);
        break;
      }
    }
  }
  const hasOpened = Math.random() < 0.5;
  const oppSize = 1 + randomInt(12);
  const known = deck.slice(0, Math.min(oppSize, randomInt(4)));
  const round = 3 + randomInt(5);
  const move = calculateCpuMove(hand, hasOpened, melds, "hard", oppSize, known);
  dumpState(hand, hasOpened, melds, oppSize, known, round, move);
}

// ---------- cases from real games ----------
{
  const g = new GameState();
  let games = 0;
  while (games < 80) {
    g.initGame(); g.setDifficulty("hard");
    let steps = 0; let done = false;
    while (!done && steps < 4000) {
      steps++;
      if (g.turn === "human") {
        if (g.phase === "draw") { g.drawCard("stock"); }
        else {
          const move = calculateCpuMove(g.pHand, g.hasOpened.human, g.melds, "hard", g.cHand.length, []);
          if (move.jokerSwaps.length) { const sw = move.jokerSwaps[0]; g.attemptJokerSwap(sw.meldIndex, sw.handCardId); }
          for (const m of move.meldsToPlay) {
            const ids = m.map(c => c.id);
            const sel = g.pHand.filter(c => ids.includes(c.id));
            if (sel.length === m.length) g.attemptMeld(sel);
          }
          let res = move.discardCard ? g.attemptDiscard(move.discardCard.id) : ({ success: false } as any);
          if (!res.success) {
            let any = false;
            for (let mi = 0; mi < g.melds.length && !any; mi++) for (const c of [...g.pHand]) if (g.addToExistingMeld(mi, [c]).success) any = true;
            if (g.pHand.length === 0) { done = true; break; }
            res = g.attemptDiscard(g.pHand[g.pHand.length - 1].id);
            if (!res.success) { g.cancelTurnMelds(); res = g.attemptDiscard(g.pHand[g.pHand.length - 1].id); }
          }
          if ((res as any).winner === "Human") done = true;
        }
      } else {
        // capture state as processCpuTurn will see it (with draw emulated on a copy)
        const top = g.discardPile[g.discardPile.length - 1];
        const cloneHand = g.cHand.map(c => { const n = new Card(c.suit, c.rank, c.id); if (c.representation) n.representation = { ...c.representation }; return n; });
        let drawSource: 'stock' | 'discard' = 'stock';
        if (top && top.isJoker && g.round >= 3 && g.discardPile.length > 0) { drawSource = 'discard'; }
        let drawn: ICard | undefined;
        if (drawSource === 'discard') drawn = g.discardPile[g.discardPile.length - 1];
        else {
          const deckCards: ICard[] = (g.deck as any).cards;
          if (deckCards.length > 0) drawn = deckCards[deckCards.length - 1];
          else if (g.discardPile.length > 0) drawn = g.discardPile[0];
        }
        if (drawn) { const dc = new Card(drawn.suit, drawn.rank, drawn.id); cloneHand.push(dc); sortHandLogic(cloneHand); }
        if (g.round >= 3) {
          const known = g.pHand.filter(c => g.observedOpponentCards.includes(c.id));
          const move = calculateCpuMove(cloneHand, g.hasOpened.cpu, g.melds, "hard", g.pHand.length, known);
          dumpState(cloneHand, g.hasOpened.cpu, g.melds, g.pHand.length, known, g.round, move);
        }
        const r = g.processCpuTurn();
        if (r.winner === "CPU") done = true;
        if (!done && g.round > 400) done = true;
      }
    }
    games++;
  }
}

import * as fs from "fs";
fs.writeFileSync(process.argv[2] || "ai_cases.txt", out.join("\n") + "\n");
console.log("cases:", caseCount);
