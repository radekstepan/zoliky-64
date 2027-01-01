/*
 * Baseline regression test for the Hard AI engine using the zoliky-95
 * exported positions (tools/export_ai_cases.ts).
 *
 * The new Hard engine intentionally makes stronger decisions than the old
 * TypeScript baseline (lay-offs, discard pickups, complete meld generation,
 * useful joker swaps). This test therefore checks that on every baseline
 * position the new AI is legal and never worse than the baseline:
 *   - every meld is valid and uses distinct cards from the hand;
 *   - every lay-off is legal and cards are unique;
 *   - a chosen joker swap is legal and the acquired joker is used;
 *   - the discard is a legal remaining hand card;
 *   - the plan removes at least as many cards as the baseline melds;
 *   - if the baseline opened, the new AI opens too (36+ points + pure run).
 *
 * Usage: diff_ai cases.txt
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/game/engine.h"
#include "../../src/game/ai.h"

static uint32_t rng_state = 0xC0FFEE11u;
uint8_t rng_next(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return (uint8_t)(rng_state >> 24);
}
void rng_seed(uint16_t seed) { rng_state = (uint32_t)seed * 2654435761u + 1u; }

static int parse_rep(const char *s)
{
    /* "-" or "<suit utf8><rank>" ; return 0..51 or NO_REP */
    static const char *suits[4] = { "\xE2\x99\xA5", "\xE2\x99\xA0", "\xE2\x99\xA6", "\xE2\x99\xA3" };
    static const char *ranks[13] = { "2","3","4","5","6","7","8","9","10","J","Q","K","A" };
    int su, ra;
    if (s[0] == '-') return NO_REP;
    for (su = 0; su < 4; su++) {
        if (strncmp(s, suits[su], 3) == 0) break;
    }
    if (su >= 4) return NO_REP;
    for (ra = 0; ra < 13; ra++) {
        if (strcmp(s + 3, ranks[ra]) == 0) return su * 13 + ra;
    }
    return NO_REP;
}

typedef struct {
    uint8_t cards[5]; uint8_t len;
} ExpMeld;

static uint8_t find_in_hand(const Card *hand, uint8_t n, uint8_t id)
{
    uint8_t i;
    for (i = 0; i < n; i++) if (hand[i].id == id) return i;
    return NO_CARD;
}

static void remove_hand(Card *hand, uint8_t *n, uint8_t idx)
{
    uint8_t i;
    for (i = idx; i + 1 < *n; i++) hand[i] = hand[i + 1];
    (*n)--;
}

int main(int argc, char **argv)
{
    FILE *f = fopen(argc > 1 ? argv[1] : "ai_cases.txt", "r");
    char line[1024];
    int cases = 0, legal_fail = 0, card_regress = 0, open_regress = 0;
    int more_cards = 0, same_cards = 0, fewer_points = 0;
    int fails_printed = 0;

    if (!f) { perror("open"); return 2; }

    while (fgets(line, sizeof(line), f)) {
        int handCount, opened, meldCount, oppSize, knownCount, round;
        uint8_t handIds[16];
        uint8_t knownIds[16];
        Card melds[MAX_MELDS][MAX_MELD_CARDS];
        uint8_t meldLen[MAX_MELDS];
        ExpMeld expMeld[MAX_AI_MELDS];
        int expMeldCount = 0;
        int i, j;
        char *tok;
        GameState g;
        AiMove mv;
        int cardsT = 0, ptsT = 0;
        int new_melds = 0, new_adds = 0;
        int ok = 1;

        if (strncmp(line, "CASE ", 5) != 0) continue;
        if (sscanf(line + 5, "%d %d %d %d %d %d",
                   &handCount, &opened, &meldCount, &oppSize, &knownCount, &round) != 6)
            continue;
        cases++;

        if (!fgets(line, sizeof(line), f)) break;
        tok = strtok(line, " \n"); tok = strtok(NULL, " \n");
        for (i = 0; i < handCount; i++) {
            handIds[i] = (uint8_t)atoi(tok);
            tok = strtok(NULL, " \n");
        }
        if (!fgets(line, sizeof(line), f)) break;
        tok = strtok(line, " \n"); tok = strtok(NULL, " \n");
        for (i = 0; i < knownCount; i++) {
            knownIds[i] = (uint8_t)atoi(tok);
            tok = strtok(NULL, " \n");
        }
        for (i = 0; i < meldCount; i++) {
            if (!fgets(line, sizeof(line), f)) break;
            tok = strtok(line, " \n"); tok = strtok(NULL, " \n");
            meldLen[i] = (uint8_t)atoi(tok);
            for (j = 0; j < meldLen[i]; j++) {
                char *ct = strtok(NULL, " \n");
                char *colon = strchr(ct, ':');
                *colon = 0;
                melds[i][j].id = (uint8_t)atoi(ct);
                melds[i][j].rep = (uint8_t)parse_rep(colon + 1);
            }
        }
        if (!fgets(line, sizeof(line), f)) break;
        sscanf(line, "EXPECT_MELDS %d", &expMeldCount);
        for (i = 0; i < expMeldCount; i++) {
            if (!fgets(line, sizeof(line), f)) break;
            tok = strtok(line, " \n"); tok = strtok(NULL, " \n");
            expMeld[i].len = (uint8_t)atoi(tok);
            for (j = 0; j < expMeld[i].len; j++) {
                tok = strtok(NULL, " \n");
                expMeld[i].cards[j] = (uint8_t)atoi(tok);
            }
        }
        if (!fgets(line, sizeof(line), f)) break; /* EXPECT_DISCARD */
        if (!fgets(line, sizeof(line), f)) break; /* EXPECT_SWAPS */
        {
            int nswaps = 0;
            sscanf(line, "EXPECT_SWAPS %d", &nswaps);
            for (i = 0; i < nswaps; i++) {
                if (!fgets(line, sizeof(line), f)) break; /* SWAP m c */
            }
        }

        /* Build the GameState for the C AI. */
        memset(&g, 0, sizeof(g));
        g.drawnFromDiscardId = NO_CARD;
        g.drawnCardId = NO_CARD;
        g.lastDiscardId = NO_CARD;
        g.cpuDrawnId = NO_CARD;
        g.cpuDiscardId = NO_CARD;
        g.phase = PHASE_ACTION;
        g.round = (uint16_t)round;
        g.difficulty = DIFF_HARD;
        g.hasOpenedCpu = opened != 0;
        g.hasOpenedHuman = opened != 0;
        for (i = 0; i < handCount; i++) {
            g.cHand[i].id = handIds[i];
            g.cHand[i].rep = NO_REP;
        }
        g.cCount = (uint8_t)handCount;
        for (i = 0; i < meldCount; i++) {
            g.meldLen[i] = meldLen[i];
            for (j = 0; j < meldLen[i]; j++) g.melds[i][j] = melds[i][j];
            rules_organize(g.melds[i], g.meldLen[i]);
        }
        g.meldCount = (uint8_t)meldCount;
        {
            uint8_t used[108];
            uint8_t p = 0;
            int id;
            memset(used, 0, sizeof(used));
            for (i = 0; i < handCount; i++) used[handIds[i]] = 1;
            for (i = 0; i < meldCount; i++)
                for (j = 0; j < meldLen[i]; j++) used[melds[i][j].id] = 1;
            for (i = 0; i < knownCount; i++) {
                g.pHand[p].id = knownIds[i];
                g.pHand[p].rep = NO_REP;
                g.observed[knownIds[i] >> 3] |= (uint8_t)(1 << (knownIds[i] & 7));
                used[knownIds[i]] = 1;
                p++;
            }
            {
                int need = oppSize > knownCount ? oppSize : knownCount;
                for (id = 0; id < 108 && p < need; id++) {
                    if (!used[id]) {
                        g.pHand[p].id = (uint8_t)id;
                        g.pHand[p].rep = NO_REP;
                        p++;
                    }
                }
                while (p < need) {
                    g.pHand[p].id = 0;
                    g.pHand[p].rep = NO_REP;
                    p++;
                }
                g.pCount = (uint8_t)p;
            }
        }

        for (i = 0; i < expMeldCount; i++) {
            Card tmp[5];
            for (j = 0; j < expMeld[i].len; j++) {
                tmp[j].id = expMeld[i].cards[j];
                tmp[j].rep = NO_REP;
            }
            {
                MeldInfo r = rules_validate(tmp, expMeld[i].len);
                cardsT += expMeld[i].len;
                ptsT += r.points;
            }
        }

        ai_cpu_move(&g, &mv);

        /* Validate swap on a simulated state and apply the plan. */
        {
            GameState sim = g;
            uint8_t swapped_joker = NO_CARD;
            sim.turn = TURN_CPU;
            sim.phase = PHASE_ACTION;
            if (mv.swapCount > 0) {
                if (mv.swapCount != 1 || mv.swapMeld[0] >= g.meldCount) {
                    ok = 0;
                } else {
                    uint8_t qi;
                    for (qi = 0; qi < g.meldLen[mv.swapMeld[0]]; qi++) {
                        if (card_is_joker(&g.melds[mv.swapMeld[0]][qi])) {
                            swapped_joker = g.melds[mv.swapMeld[0]][qi].id;
                            break;
                        }
                    }
                    if (game_attempt_joker_swap(&sim, mv.swapMeld[0], mv.swapCard[0]) != RES_OK)
                        ok = 0;
                }
            }
            for (i = 0; i < mv.meldCount && ok; i++) {
                Card sel[MAX_AI_MELD_LEN];
                uint8_t ids[MAX_AI_MELD_LEN];
                if (mv.meldLen[i] < 3 || mv.meldLen[i] > MAX_AI_MELD_LEN ||
                    sim.meldCount >= MAX_MELDS) { ok = 0; break; }
                for (j = 0; j < mv.meldLen[i]; j++) {
                    uint8_t hi = find_in_hand(sim.cHand, sim.cCount, mv.melds[i][j].id);
                    if (hi == NO_CARD) { ok = 0; break; }
                    sel[j] = sim.cHand[hi];
                    sel[j].rep = NO_REP;
                    ids[j] = sel[j].id;
                }
                if (!ok) break;
                if (!rules_validate(sel, mv.meldLen[i]).valid) { ok = 0; break; }
                rules_organize(sel, mv.meldLen[i]);
                memcpy(sim.melds[sim.meldCount], sel, (unsigned int)mv.meldLen[i] * sizeof(Card));
                sim.meldLen[sim.meldCount] = mv.meldLen[i];
                sim.meldCount++;
                for (j = 0; j < mv.meldLen[i]; j++) {
                    uint8_t hi = find_in_hand(sim.cHand, sim.cCount, ids[j]);
                    if (hi != NO_CARD) remove_hand(sim.cHand, &sim.cCount, hi);
                }
                new_melds += mv.meldLen[i];
            }
            for (i = 0; i < mv.addCount && ok; i++) {
                uint8_t mi = mv.addMeld[i];
                uint8_t hi = find_in_hand(sim.cHand, sim.cCount, mv.addCard[i]);
                Card cand[MAX_MELD_CARDS];
                uint8_t m;
                if (mi >= sim.meldCount || hi == NO_CARD) { ok = 0; break; }
                m = sim.meldLen[mi];
                if (m + 1 > MAX_MELD_CARDS) { ok = 0; break; }
                memcpy(cand, sim.melds[mi], (unsigned int)m * sizeof(Card));
                cand[m] = sim.cHand[hi];
                cand[m].rep = NO_REP;
                if (!rules_validate_fixed(cand, (uint8_t)(m + 1)).valid) { ok = 0; break; }
                rules_organize(cand, (uint8_t)(m + 1));
                if (!rules_validate(cand, (uint8_t)(m + 1)).valid) { ok = 0; break; }
                m++;
                memcpy(sim.melds[mi], cand, (unsigned int)m * sizeof(Card));
                sim.meldLen[mi] = m;
                remove_hand(sim.cHand, &sim.cCount, hi);
                new_adds++;
            }
            if (ok) {
                if (mv.hasDiscard) {
                    if (find_in_hand(sim.cHand, sim.cCount, mv.discard.id) == NO_CARD)
                        ok = 0;
                } else if (sim.cCount != 0) {
                    ok = 0;
                }
            }
            /* The acquired joker (if any) must have been used in the plan. */
            if (ok && mv.swapCount > 0 && swapped_joker != NO_CARD) {
                if (find_in_hand(sim.cHand, sim.cCount, swapped_joker) != NO_CARD)
                    ok = 0;
            }
            /* Unopened plans that play melds must satisfy the opening rule
             * on the newly placed melds (or be a Jolly/last-card edge). */
            if (ok && !opened && mv.meldCount > 0) {
                int pure = 0, points = 0;
                for (i = 0; i < mv.meldCount; i++) {
                    uint8_t mi = (uint8_t)(meldCount + i);
                    MeldInfo r = rules_validate(sim.melds[mi], sim.meldLen[mi]);
                    if (r.type == MELD_RUN && r.pure) pure = 1;
                    points += r.points;
                }
                if (points < 36 || !pure) ok = 0;
            }
        }

        if (!ok) {
            legal_fail++;
            if (fails_printed < 12) {
                fails_printed++;
                printf("LEGAL FAIL case %d\n", cases);
            }
        } else {
            int total_new = new_melds + new_adds;
            if (total_new < cardsT) {
                card_regress++;
                if (fails_printed < 12) {
                    fails_printed++;
                    printf("CARD REGRESS case %d: new=%d TS=%d opened=%d\n",
                           cases, total_new, cardsT, opened);
                }
            } else if (total_new > cardsT) more_cards++;
            else same_cards++;
            if (!opened && expMeldCount > 0 && mv.meldCount == 0) {
                open_regress++;
                if (fails_printed < 12) {
                    fails_printed++;
                    printf("OPEN REGRESS case %d: TS opened, new did not\n", cases);
                }
            }
            if (total_new == cardsT && ptsT > 0) {
                int newPts = 0;
                for (i = 0; i < mv.meldCount; i++) {
                    MeldInfo r = rules_validate(mv.melds[i], mv.meldLen[i]);
                    newPts += r.points;
                }
                if (newPts < ptsT) fewer_points++;
            }
        }
    }
    fclose(f);

    printf("cases=%d  legal_failures=%d  card_regressions=%d  open_regressions=%d  "
           "more_cards=%d same_cards=%d lower_points=%d\n",
           cases, legal_fail, card_regress, open_regress,
           more_cards, same_cards, fewer_points);
    return (legal_fail || card_regress || open_regress) ? 1 : 0;
}
