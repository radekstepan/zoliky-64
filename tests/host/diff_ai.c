/*
 * Differential test: compare the C port of the AI with the original
 * zoliky-95 TypeScript output (cases exported by tools/export_ai_cases.ts).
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

int main(int argc, char **argv)
{
    FILE *f = fopen(argc > 1 ? argv[1] : "ai_cases.txt", "r");
    char line[1024];
    int cases = 0, obj_fail = 0, disc_fail = 0, disc_tie_skip = 0, swap_fail = 0, disc_ok = 0, swap_cases = 0;
    int fails_printed = 0;

    if (!f) { perror("open"); return 2; }

    while (fgets(line, sizeof(line), f)) {
        int handCount, opened, meldCount, oppSize, knownCount, round;
        uint8_t handIds[16];
        uint8_t knownIds[16];
        Card melds[MAX_MELDS][MAX_MELD_CARDS];
        uint8_t meldLen[MAX_MELDS];
        ExpMeld expMeld[MAX_AI_MELDS];
        int expMeldCount = 0, expDiscard = -1, expSwapCount = 0, expSwapMeld = -1, expSwapCard = -1;
        int i, j, k;
        char *tok;
        GameState g;
        AiMove mv;
        int cardsC = 0, ptsC = 0, pureC = 0, cardsT = 0, ptsT = 0, pureT = 0;
        bool sameLeft = true;

        if (strncmp(line, "CASE ", 5) != 0) continue;
        if (sscanf(line + 5, "%d %d %d %d %d %d", &handCount, &opened, &meldCount, &oppSize, &knownCount, &round) != 6) continue;
        cases++;

        /* HAND */
        if (!fgets(line, sizeof(line), f)) break;
        tok = strtok(line, " \n"); tok = strtok(NULL, " \n");
        for (i = 0; i < handCount; i++) { handIds[i] = (uint8_t)atoi(tok); tok = strtok(NULL, " \n"); }
        /* KNOWN */
        if (!fgets(line, sizeof(line), f)) break;
        tok = strtok(line, " \n"); tok = strtok(NULL, " \n");
        for (i = 0; i < knownCount; i++) { knownIds[i] = (uint8_t)atoi(tok); tok = strtok(NULL, " \n"); }
        /* MELD lines */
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
        /* EXPECT_MELDS */
        if (!fgets(line, sizeof(line), f)) break;
        sscanf(line, "EXPECT_MELDS %d", &expMeldCount);
        for (i = 0; i < expMeldCount; i++) {
            if (!fgets(line, sizeof(line), f)) break;
            tok = strtok(line, " \n"); tok = strtok(NULL, " \n");
            expMeld[i].len = (uint8_t)atoi(tok);
            for (j = 0; j < expMeld[i].len; j++) { tok = strtok(NULL, " \n"); expMeld[i].cards[j] = (uint8_t)atoi(tok); }
        }
        if (!fgets(line, sizeof(line), f)) break;
        sscanf(line, "EXPECT_DISCARD %d", &expDiscard);
        if (!fgets(line, sizeof(line), f)) break;
        sscanf(line, "EXPECT_SWAPS %d", &expSwapCount);
        for (i = 0; i < expSwapCount; i++) {
            int sm, sc;
            if (!fgets(line, sizeof(line), f)) break;
            sscanf(line, "SWAP %d %d", &sm, &sc);
            if (i == 0) { expSwapMeld = sm; expSwapCard = sc; }
        }

        /* build state for the C AI */
        memset(&g, 0, sizeof(g));
        for (i = 0; i < handCount; i++) { g.cHand[i].id = handIds[i]; g.cHand[i].rep = NO_REP; }
        g.cCount = (uint8_t)handCount;
        g.hasOpenedCpu = opened != 0;
        g.difficulty = DIFF_HARD;
        g.round = (uint16_t)round;
        for (i = 0; i < meldCount; i++) {
            g.meldLen[i] = meldLen[i];
            for (j = 0; j < meldLen[i]; j++) g.melds[i][j] = melds[i][j];
        }
        g.meldCount = (uint8_t)meldCount;
        /* opponent hand: known cards (observed) + filler non-observed cards */
        {
            uint8_t used[108];
            uint8_t p = 0;
            int id;
            memset(used, 0, sizeof(used));
            for (i = 0; i < handCount; i++) used[handIds[i]] = 1;
            for (i = 0; i < meldCount; i++) for (j = 0; j < meldLen[i]; j++) used[melds[i][j].id] = 1;
            for (i = 0; i < knownCount; i++) {
                g.pHand[p].id = knownIds[i]; g.pHand[p].rep = NO_REP;
                g.observed[knownIds[i] >> 3] |= (uint8_t)(1 << (knownIds[i] & 7));
                used[knownIds[i]] = 1;      /* filler must not duplicate a known card */
                p++;
            }
            {
                int need = oppSize > knownCount ? oppSize : knownCount;
                for (id = 0; id < 108 && p < need; id++) {
                    if (!used[id]) { g.pHand[p].id = (uint8_t)id; g.pHand[p].rep = NO_REP; p++; }
                }
                while (p < need) { g.pHand[p].id = 0; g.pHand[p].rep = NO_REP; p++; }
                g.pCount = (uint8_t)p;
            }
        }

        ai_cpu_move(&g, &mv);

        /* C objective */
        for (i = 0; i < mv.meldCount; i++) {
            MeldInfo r = rules_validate(mv.melds[i], mv.meldLen[i]);
            cardsC += mv.meldLen[i];
            ptsC += r.points;
            if (r.type == MELD_RUN && r.pure) pureC = 1;
        }
        /* TS objective from expected melds */
        for (i = 0; i < expMeldCount; i++) {
            Card tmp[5];
            for (j = 0; j < expMeld[i].len; j++) {
                /* ids in TS hands are 0..107 matching our encoding */
                tmp[j].id = expMeld[i].cards[j];
                tmp[j].rep = NO_REP;
            }
            MeldInfo r = rules_validate(tmp, expMeld[i].len);
            cardsT += expMeld[i].len;
            ptsT += r.points;
            if (r.type == MELD_RUN && r.pure) pureT = 1;
        }
        if (!opened) { /* pure matters only when not opened */ } else { pureC = 0; pureT = 0; }

        if (cardsC != cardsT || ptsC != ptsT || pureC != pureT) {
            obj_fail++;
            if (fails_printed < 12) {
                fails_printed++;
                printf("OBJ MISMATCH case %d: C(cards=%d pure=%d pts=%d) TS(cards=%d pure=%d pts=%d) opened=%d handN=%d meldN=%d\n",
                       cases, cardsC, pureC, ptsC, cardsT, pureT, ptsT, opened, handCount, meldCount);
                printf("   HAND:"); for (i = 0; i < handCount; i++) printf(" %d", handIds[i]); printf("\n");
                printf("   C melds:"); for (i = 0; i < mv.meldCount; i++) { printf(" ["); for (j = 0; j < mv.meldLen[i]; j++) printf(" %d", mv.melds[i][j].id); printf(" ]"); } printf("\n");
                printf("   TS melds:"); for (i = 0; i < expMeldCount; i++) { printf(" ["); for (j = 0; j < expMeld[i].len; j++) printf(" %d", expMeld[i].cards[j]); printf(" ]"); } printf("\n");
            }
        } else {
            /* compare leftover sets to decide whether discard must match */
            sameLeft = true;
            {
                uint8_t playedC[108], playedT[108];
                memset(playedC, 0, sizeof(playedC)); memset(playedT, 0, sizeof(playedT));
                for (i = 0; i < mv.meldCount; i++) for (j = 0; j < mv.meldLen[i]; j++) playedC[mv.melds[i][j].id]++;
                for (i = 0; i < expMeldCount; i++) for (j = 0; j < expMeld[i].len; j++) playedT[expMeld[i].cards[j]]++;
                for (k = 0; k < 108; k++) if (playedC[k] != playedT[k]) sameLeft = false;
            }
            if (sameLeft) {
                int cDisc = mv.hasDiscard ? (int)mv.discard.id : -1;
                if (cDisc != expDiscard) {
                    disc_fail++;
                    if (fails_printed < 12) {
                        fails_printed++;
                        printf("DISCARD MISMATCH case %d: C=%d TS=%d opened=%d diff=%d\n", cases, cDisc, expDiscard, opened, g.difficulty);
                    }
                } else disc_ok++;
            } else {
                disc_tie_skip++;
            }
        }

        /* swap comparison (first swap only) */
        if ((expSwapCount > 0) != (mv.swapCount > 0)) {
            swap_fail++;
            if (fails_printed < 12) { fails_printed++; printf("SWAP PRESENCE MISMATCH case %d: C=%d TS=%d\n", cases, mv.swapCount, expSwapCount); }
        } else if (expSwapCount > 0) {
            swap_cases++;
            if ((int)mv.swapMeld[0] != expSwapMeld || (int)mv.swapCard[0] != expSwapCard) {
                swap_fail++;
                if (fails_printed < 12) { fails_printed++; printf("SWAP MISMATCH case %d: C=(%d,%d) TS=(%d,%d)\n", cases, mv.swapMeld[0], mv.swapCard[0], expSwapMeld, expSwapCard); }
            }
        }
    }
    fclose(f);
    printf("cases=%d  objective_mismatch=%d  discard_ok=%d discard_mismatch=%d  tie_diff_melds=%d  swap_cases=%d swap_mismatch=%d\n",
           cases, obj_fail, disc_ok, disc_fail, disc_tie_skip, swap_cases, swap_fail);
    return (obj_fail || disc_fail || swap_fail) ? 1 : 0;
}
