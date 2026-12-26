/*
 * Export differential rules/organisation cases from the sibling zoliky-95
 * TypeScript rules engine for tests/host/diff_rules.c.
 *
 * Run from the zoliky-c64 repository root (needs npx / tsx):
 *   ZOLIKY95_DIR=../zoliky-95 npx tsx tools/export_rules_cases.ts tests/host/data/rules_cases.txt
 */
import * as fs from "fs";
import * as path from "path";
import { pathToFileURL } from "url";

async function main(): Promise<void> {
    const root = path.resolve(process.env.ZOLIKY95_DIR || "../zoliky-95");
    const cardMod = await import(pathToFileURL(path.join(root, "src/core/Card.ts")).href);
    const rulesMod = await import(pathToFileURL(path.join(root, "src/core/rules.ts")).href);
    const { Card, SUITS, RANKS } = cardMod;
    const { validateMeld, organizeMeld } = rulesMod;

    // Deterministic 32-bit LCG; identical output on every run / Node version.
    let seed = 0x1234abcd;
    const rnd = (): number => {
        seed = (Math.imul(seed, 1664525) + 1013904223) >>> 0;
        return seed / 4294967296;
    };
    const ri = (n: number): number => Math.floor(rnd() * n);

    const natural = (id: number): any => {
        const code = id % 54;
        return new Card(SUITS[Math.floor(code / 13)], RANKS[code % 13], id);
    };
    const joker = (id: number): any => new Card("JK", "Joker", id);

    const makeCard = (): any => {
        const id = ri(108);
        const isJ = (id % 54) >= 52;
        const card = isJ ? joker(id) : natural(id);
        if (isJ && rnd() < 0.4) {
            const c = ri(52);
            // stale / arbitrary representation; validateMeld ignores it,
            // organizeMeld must clear conflicts or recompute when needed
            card.representation = { suit: SUITS[Math.floor(c / 13)], rank: RANKS[c % 13] };
        }
        return card;
    };

    const randomCase = (): any[] => {
        const n = 2 + ri(7);                       // 2..8 cards
        const kind = ri(5);
        const cards: any[] = [];
        if (kind === 0) {                          // fully random
            for (let i = 0; i < n; i++) cards.push(makeCard());
        } else if (kind === 1) {                   // set-like
            const rank = ri(13);
            const suits = [0, 1, 2, 3].sort(() => rnd() - 0.5);
            for (let i = 0; i < n; i++) {
                const t = makeCard();
                if (t.isJoker) cards.push(t);
                else cards.push(natural(((i % 2) * 54) + suits[i % 4] * 13 + rank));
            }
        } else if (kind === 2) {                   // run-like
            const suit = ri(4);
            const start = ri(12);
            for (let i = 0; i < n; i++) {
                const t = makeCard();
                if (t.isJoker) cards.push(t);
                else {
                    const rank = Math.min(12, start + ri(4));
                    cards.push(natural((ri(2) * 54) + suit * 13 + rank));
                }
            }
        } else if (kind === 3) {                   // valid-ish runs with jokers
            const suit = ri(4);
            const start = ri(11);
            const len = 3 + ri(3);
            for (let i = 0; i < len && cards.length < n; i++) {
                if (rnd() < 0.2) cards.push(joker(52 + ri(2) + (rnd() < 0.5 ? 0 : 54)));
                else cards.push(natural((ri(2) * 54) + suit * 13 + Math.min(12, start + i)));
            }
            while (cards.length < n) cards.push(makeCard());
        } else {                                   // valid-ish sets with jokers
            const rank = ri(13);
            const len = 3 + ri(2);
            const suits = [0, 1, 2, 3].sort(() => rnd() - 0.5);
            for (let i = 0; i < len && cards.length < n; i++) {
                if (rnd() < 0.2) cards.push(joker(52 + ri(2) + (rnd() < 0.5 ? 0 : 54)));
                else cards.push(natural((ri(2) * 54) + suits[i % 4] * 13 + rank));
            }
            while (cards.length < n) cards.push(makeCard());
        }
        return cards;
    };

    const clone = (c: any): any => {
        const n = new Card(c.suit, c.rank, c.id);
        if (c.representation) n.representation = { ...c.representation };
        return n;
    };
    const encodeRep = (c: any): string => {
        if (!c.isJoker || !c.representation) return "-";
        return String(SUITS.indexOf(c.representation.suit) * 13 + RANKS.indexOf(c.representation.rank));
    };

    const out: string[] = [];
    const N = 1500;
    for (let t = 0; t < N; t++) {
        let cs: any[];
        do {
            cs = randomCase();
        } while (new Set(cs.map((c: any) => c.id)).size !== cs.length);  // unique physical cards
        const v = validateMeld(cs.map(clone));
        const org = organizeMeld(cs.map(clone));
        out.push(`CASE ${cs.length}`);
        out.push(`IN ${cs.map((c: any) => `${c.id}:${encodeRep(c)}`).join(" ")}`);
        out.push(`VAL ${v.valid ? 1 : 0} ${v.points} ${v.type ?? "-"} ${v.isPure ? 1 : 0}`);
        out.push(`OUT ${org.length} ${org.map((c: any) => `${c.id}:${encodeRep(c)}`).join(" ")}`);
    }

    const dest = process.argv[2] || "rules_cases.txt";
    fs.writeFileSync(dest, out.join("\n") + "\n");
    console.log("generated", N, "rules cases ->", dest);
}

main().catch((e) => { console.error(e); process.exit(1); });
