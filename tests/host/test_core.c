/*
 * Fast C-only core logic property tests for Zoliky/64.
 *
 * Covers rules_organize/rules_validate independently of the UI:
 *   - exhaustive valid runs (all natural-rank subsets, 0-4 jokers, high/low)
 *   - exhaustive valid sets (all ranks/suit subsets/jokers)
 *   - every single-card addition/transition in both directions (set<->run)
 *   - stale joker representation injection and arbitrary input ordering
 *   - random multi-step meld fuzzing with display/point invariants
 *   - crafted CPU lay-off keeping pinned jokers (one natural + two jokers
 *     set stays a set)
 *   - exhaustive pinned-joker addition checks and the reported shifted-add
 *     regression (8-9-10-J + ghost Q / add 6 rejected)
 *
 * Build & run: make core-test (also part of make test)
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "../../src/game/cards.h"
#include "../../src/game/rules.h"
#include "../../src/game/engine.h"
#include "../../src/game/ai.h"
#include "meld_invariants.h"

static uint32_t rng_state = 0x51A7EULL;
uint8_t rng_next(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return (uint8_t)(rng_state >> 24);
}
void rng_seed(uint16_t seed)
{
    rng_state = (uint32_t)seed * 2654435761u + 1u;
}

static int tests_run, tests_failed;
static const char *cur_test;
static long checks_run;
static unsigned long org_calls;

#define CHECK(cond) do { \
    checks_run++; \
    if (!(cond)) { \
        tests_failed++; \
        printf("FAIL %s:%d [%s]: %s\n", __FILE__, __LINE__, cur_test, #cond); \
    } \
} while (0)

static void organize_checked(Card *cards, uint8_t n)
{
    rules_organize(cards, n);
    org_calls++;
    CHECK(meld_canonical(cards, n));
}

static Card C(uint8_t suit, uint8_t rank, uint8_t deck)
{
    Card c;
    c.id = (uint8_t)(suit * 13 + rank + (deck ? 54 : 0));
    c.rep = NO_REP;
    return c;
}

static Card JKR(uint8_t which)
{
    static const uint8_t ids[4] = { 52, 53, 106, 107 };
    Card c;
    c.id = ids[which & 3];
    c.rep = NO_REP;
    return c;
}

static void reverse_cards(Card *cards, uint8_t n)
{
    uint8_t i, j;
    for (i = 0, j = (uint8_t)(n - 1); i < j; i++, j--) {
        Card t = cards[i];
        cards[i] = cards[j];
        cards[j] = t;
    }
}

/* Build the natural cards selected by a 13-bit rank mask for one suit. */
static uint8_t build_naturals(uint8_t suit, uint16_t mask, Card *out)
{
    uint8_t n = 0, r;
    for (r = 0; r < NUM_RANKS; r++) {
        if (mask & (uint16_t)(1u << r)) out[n++] = C(suit, r, 0);
    }
    return n;
}

static uint8_t popcount16(uint16_t m)
{
    uint8_t c = 0;
    while (m) { c = (uint8_t)(c + (m & 1)); m >>= 1; }
    return c;
}

/* Test every valid single-suit run: organize, arbitrary order, stale reps,
 * re-organize stability, and every valid one-card extension/transition. */
static void test_exhaustive_runs(void)
{
    uint16_t mask;
    uint8_t nj;
    long valid_states = 0;
    for (mask = 1; mask < (1u << NUM_RANKS); mask++) {
        for (nj = 0; nj <= 4; nj++) {
            Card base[16], out[16], tmp[16];
            uint8_t n = 0, i, j;
            n = build_naturals(SUIT_HEARTS, mask, base);
            if (n + nj < 3 || n + nj > 16) continue;
            for (j = 0; j < nj; j++) base[n++] = JKR(j);
            {
                MeldInfo v = rules_validate(base, n);
                if (!v.valid || v.type != MELD_RUN) continue;
            }
            valid_states++;
            memcpy(out, base, (size_t)n * sizeof(Card));
            organize_checked(out, n);

            /* reversed card order must produce the same visible meld */
            memcpy(tmp, base, (size_t)n * sizeof(Card));
            reverse_cards(tmp, n);
            organize_checked(tmp, n);
            CHECK(meld_same_display(out, tmp, n));

            /* re-organizing canonical output must keep displayed content */
            memcpy(tmp, out, (size_t)n * sizeof(Card));
            organize_checked(tmp, n);
            CHECK(meld_same_display(out, tmp, n));

            /* inject stale reps (wrong suit/rank/Ace/NO_REP and duplicates) */
            if (nj > 0) {
                static const uint8_t stale[] = { 0, 7, 12, 25, 38, 51 };
                for (i = 0; i < n; i++) {
                    if (!card_is_joker(&out[i])) continue;
                    for (j = 0; j < sizeof(stale); j++) {
                        memcpy(tmp, out, (size_t)n * sizeof(Card));
                        tmp[i].rep = stale[j];
                        organize_checked(tmp, n);
                        CHECK(meld_same_display(out, tmp, n));
                    }
                    memcpy(tmp, out, (size_t)n * sizeof(Card));
                    tmp[i].rep = NO_REP;
                    organize_checked(tmp, n);
                    CHECK(meld_same_display(out, tmp, n));
                }
                /* invalid duplicate ghost claims across all jokers */
                memcpy(tmp, out, (size_t)n * sizeof(Card));
                for (i = 0; i < n; i++) if (card_is_joker(&tmp[i])) tmp[i].rep = 12;
                organize_checked(tmp, n);
                CHECK(meld_same_display(out, tmp, n));
            }

            /* every natural card and joker that keeps the meld valid */
            if (n < 16) {
                for (i = 0; i < 52; i++) {
                    uint8_t suit = (uint8_t)(i / 13);
                    uint8_t rank = (uint8_t)(i % 13);
                    memcpy(tmp, out, (size_t)n * sizeof(Card));
                    tmp[n] = C(suit, rank, 1);
                    if (rules_validate(tmp, (uint8_t)(n + 1)).valid) {
                        organize_checked(tmp, (uint8_t)(n + 1));
                    }
                }
                if (nj < 4) {
                    memcpy(tmp, out, (size_t)n * sizeof(Card));
                    tmp[n] = JKR(nj);
                    if (rules_validate(tmp, (uint8_t)(n + 1)).valid) {
                        organize_checked(tmp, (uint8_t)(n + 1));
                    }
                }
            }
        }
    }
    CHECK(valid_states > 500);
    printf("     runs: %ld valid states checked\n", valid_states);
}

/* Test every valid set and every valid one-card transition (including the
 * set->run reinterpretation that previously left stale ghost reps). */
static void test_exhaustive_sets(void)
{
    uint8_t rank;
    long valid_states = 0;
    for (rank = 0; rank < NUM_RANKS; rank++) {
        uint8_t smask;
        for (smask = 1; smask < 16; smask++) {
            uint8_t nat = popcount16(smask);
            uint8_t nj;
            if (nat > 4) continue;
            for (nj = 0; nj <= 4; nj++) {
                Card base[16], out[16], tmp[16];
                uint8_t n = 0, i, j;
                if (nat + nj < 3 || nat + nj > 4) continue;
                for (i = 0; i < 4; i++) if (smask & (1u << i)) base[n++] = C(i, rank, 0);
                for (j = 0; j < nj; j++) base[n++] = JKR(j);
                {
                    MeldInfo v = rules_validate(base, n);
                    if (!v.valid || v.type != MELD_SET) continue;
                }
                valid_states++;
                memcpy(out, base, (size_t)n * sizeof(Card));
                organize_checked(out, n);

                memcpy(tmp, base, (size_t)n * sizeof(Card));
                reverse_cards(tmp, n);
                organize_checked(tmp, n);
                CHECK(meld_same_display(out, tmp, n));

                /* every joker rep byte: stale ranks, duplicate/used suits,
                 * invalid rank/suit combinations and NO_REP must normalize. */
                if (nj > 0) {
                    for (i = 0; i < n; i++) {
                        if (!card_is_joker(&out[i])) continue;
                        for (j = 0; j < NUM_CARD_CODES; j++) {
                            memcpy(tmp, out, (size_t)n * sizeof(Card));
                            tmp[i].rep = j;
                            organize_checked(tmp, n);
                        }
                        memcpy(tmp, out, (size_t)n * sizeof(Card));
                        tmp[i].rep = NO_REP;
                        organize_checked(tmp, n);
                    }
                }

                if (n < 16) {
                    for (i = 0; i < 52; i++) {
                        uint8_t suit = (uint8_t)(i / 13);
                        uint8_t rk = (uint8_t)(i % 13);
                        memcpy(tmp, out, (size_t)n * sizeof(Card));
                        tmp[n] = C(suit, rk, 1);
                        if (rules_validate(tmp, (uint8_t)(n + 1)).valid) {
                            organize_checked(tmp, (uint8_t)(n + 1));
                        }
                    }
                    if (nj < 4) {
                        memcpy(tmp, out, (size_t)n * sizeof(Card));
                        tmp[n] = JKR(nj);
                        if (rules_validate(tmp, (uint8_t)(n + 1)).valid) {
                            organize_checked(tmp, (uint8_t)(n + 1));
                        }
                    }
                }
            }
        }
    }
    CHECK(valid_states > 300);
    printf("     sets: %ld valid states checked\n", valid_states);
}

/* Deterministic fuzz: construct random valid melds (dense rank patterns plus
 * jokers), inject arbitrary stale reps/order, organize, then apply random
 * valid additions/transitions and check canonical representation each time. */
static void test_random_meld_fuzz(void)
{
    uint32_t s = 0xC0FFEEu;
    uint16_t iter;
    long valid = 0, transitions = 0;
    for (iter = 0; iter < 8000; iter++) {
        Card cur[16], tmp[16];
        uint8_t n = 0, i, tries;
        uint8_t suit, nj, nat;
        uint16_t mask;
        s = s * 1664525u + 1013904223u;
        suit = (uint8_t)(s >> 30);
        s = s * 1664525u + 1013904223u;
        mask = (uint16_t)((s >> 8) & 0x1FFFu);
        /* boost density so many random masks form runs */
        if (iter & 1) {
            uint8_t lo = (uint8_t)((s >> 20) % 9);
            uint8_t len = (uint8_t)(3 + ((s >> 24) % 6));
            uint16_t interval = 0;
            for (i = 0; i < len && (uint8_t)(lo + i) < NUM_RANKS; i++)
                interval |= (uint16_t)(1u << (lo + i));
            mask = (uint16_t)((mask & ~interval) | interval);
        }
        if (!mask) mask = 1u;
        nat = popcount16(mask);
        s = s * 1664525u + 1013904223u;
        nj = (uint8_t)((s >> 24) % 5);
        if (nat + nj < 3 || nat + nj > 16) continue;
        n = build_naturals(suit, mask, cur);
        for (i = 0; i < nj; i++) cur[n++] = JKR(i);
        if (!rules_validate(cur, n).valid) continue;
        valid++;
        /* randomize input order and joker reps before organizing */
        for (i = n; i > 1; i--) {
            uint8_t j;
            s = s * 1664525u + 1013904223u;
            j = (uint8_t)((s >> 24) % i);
            { Card t = cur[i - 1]; cur[i - 1] = cur[j]; cur[j] = t; }
        }
        for (i = 0; i < n; i++) {
            if (card_is_joker(&cur[i])) {
                s = s * 1664525u + 1013904223u;
                cur[i].rep = (uint8_t)((s >> 24) % 53);
            }
        }
        organize_checked(cur, n);
        /* random single-card additions / conversions */
        for (tries = 0; tries < 3 && n < 16; tries++) {
            uint8_t pick;
            s = s * 1664525u + 1013904223u;
            pick = (uint8_t)((s >> 16) % 53);
            memcpy(tmp, cur, (size_t)n * sizeof(Card));
            if (pick < 52) tmp[n] = C((uint8_t)(pick / 13), (uint8_t)(pick % 13), 1);
            else {
                uint8_t jc = 0, z;
                for (z = 0; z < n; z++) if (card_is_joker(&cur[z])) jc++;
                if (jc >= 4) continue;
                tmp[n] = JKR(jc);
            }
            if (rules_validate(tmp, (uint8_t)(n + 1)).valid) {
                rules_organize(tmp, (uint8_t)(n + 1));
                cur[n] = tmp[n];
                n++;
                memcpy(cur, tmp, (size_t)n * sizeof(Card));
                org_calls++;
                transitions++;
                CHECK(meld_canonical(cur, n));
            }
        }
    }
    CHECK(valid > 500);
    printf("     fuzz: %ld valid melds, %ld valid additions\n", valid, transitions);
}

/* Crafted CPU path: a table set of one natural + two jokers used to be
 * reinterpreted as a run by laying off 4C, moving both table jokers. Pinned
 * jokers reject the lay-off; the CPU keeps the set and plans to discard 4C. */
static void test_cpu_layoff_keeps_jokers(void)
{
    GameState g;
    Card set[] = { C(SUIT_CLUBS, 3, 0), JKR(0), JKR(1) }; /* 5C + two jokers */
    Card add = C(SUIT_CLUBS, 2, 0);                        /* 4C */
    Card before[3];
    memset(&g, 0, sizeof(g));
    g.drawnFromDiscardId = NO_CARD;
    g.drawnCardId = NO_CARD;
    g.lastDiscardId = NO_CARD;
    g.cpuDrawnId = NO_CARD;
    g.cpuDiscardId = NO_CARD;
    g.round = 3;
    g.turn = TURN_CPU;
    g.phase = PHASE_ACTION;
    g.difficulty = DIFF_HARD;
    g.hasOpenedCpu = true;
    memcpy(g.melds[0], set, sizeof(set));
    g.meldLen[0] = 3;
    g.meldCount = 1;
    rules_organize(g.melds[0], 3);
    CHECK(meld_canonical(g.melds[0], 3));
    memcpy(before, g.melds[0], sizeof(before));
    g.cHand[0] = add;
    g.cCount = 1;
    ai_work_used = 0;
    game_cpu_think(&g);
    CHECK(g.meldCount == 1);
    CHECK(g.meldLen[0] == 3);
    CHECK(g.cCount == 1);
    CHECK(g.cpuDiscardId == add.id);
    CHECK(memcmp(g.melds[0], before, sizeof(before)) == 0);
    CHECK(rules_validate(g.melds[0], 3).type == MELD_SET);
    CHECK(meld_canonical(g.melds[0], 3));
}

/* Every addition accepted by rules_validate_fixed must stay canonical and
 * keep all existing table joker representations (single pinned joker or none;
 * multi-joker and ambiguous long ace runs are rejected). Also pins the
 * reported 8-9-10-J + ghost Q / add 6 rejection. */
static void test_joker_pinned_additions(void)
{
    long allowed = 0, rejected = 0;
    uint16_t mask;
    uint8_t nj, rank, smask, ci;

    for (mask = 1; mask < (1u << NUM_RANKS); mask++) {
        for (nj = 0; nj <= 4; nj++) {
            Card base[16], cand[16];
            uint8_t n = 0, j;
            n = build_naturals(SUIT_HEARTS, mask, base);
            if (n + nj < 3 || n + nj > 16) continue;
            for (j = 0; j < nj; j++) base[n++] = JKR(j);
            if (!rules_validate(base, n).valid ||
                rules_validate(base, n).type != MELD_RUN) continue;
            rules_organize(base, n);
            CHECK(meld_canonical(base, n));
            for (ci = 0; ci < 53; ci++) {
                memcpy(cand, base, (size_t)n * sizeof(Card));
                if (ci < 52) cand[n] = C((uint8_t)(ci / 13), (uint8_t)(ci % 13), 1);
                else if (nj < 4) cand[n] = JKR(nj);
                else continue;
                if (!rules_validate_fixed(cand, (uint8_t)(n + 1)).valid) {
                    rejected++;
                    continue;
                }
                allowed++;
                rules_organize(cand, (uint8_t)(n + 1));
                CHECK(meld_canonical(cand, (uint8_t)(n + 1)));
                CHECK(meld_preserves_jokers(base, n, cand, (uint8_t)(n + 1)));
                CHECK(rules_validate(cand, (uint8_t)(n + 1)).valid);
            }
        }
    }
    for (rank = 0; rank < NUM_RANKS; rank++) {
        for (smask = 1; smask < 16; smask++) {
            uint8_t nat = popcount16(smask);
            if (nat > 4) continue;
            for (nj = 0; nj <= 4; nj++) {
                Card base[8], cand[8];
                uint8_t n = 0, s, j;
                if (nat + nj < 3 || nat + nj > 4) continue;
                for (s = 0; s < 4; s++) if (smask & (1u << s)) base[n++] = C(s, rank, 0);
                for (j = 0; j < nj; j++) base[n++] = JKR(j);
                if (!rules_validate(base, n).valid ||
                    rules_validate(base, n).type != MELD_SET) continue;
                rules_organize(base, n);
                CHECK(meld_canonical(base, n));
                for (ci = 0; ci < 53; ci++) {
                    memcpy(cand, base, (size_t)n * sizeof(Card));
                    if (ci < 52) cand[n] = C((uint8_t)(ci / 13), (uint8_t)(ci % 13), 1);
                    else if (nj < 4) cand[n] = JKR(nj);
                    else continue;
                    if (!rules_validate_fixed(cand, (uint8_t)(n + 1)).valid) {
                        rejected++;
                        continue;
                    }
                    allowed++;
                    rules_organize(cand, (uint8_t)(n + 1));
                    CHECK(meld_canonical(cand, (uint8_t)(n + 1)));
                    CHECK(meld_preserves_jokers(base, n, cand, (uint8_t)(n + 1)));
                }
            }
        }
    }
    CHECK(allowed > 300 && rejected > 1000);
    printf("     pinned additions: %ld allowed, %ld rejected\n", allowed, rejected);

    /* Reported case: 8H 9H 10H JH + joker(QH), add 6H. Wildcard validation
     * would accept it by moving the ghost QH to 7H; fixed validation rejects. */
    {
        Card run[6];
        run[0] = C(SUIT_HEARTS, 6, 0);
        run[1] = C(SUIT_HEARTS, 7, 0);
        run[2] = C(SUIT_HEARTS, 8, 0);
        run[3] = C(SUIT_HEARTS, 9, 0);
        run[4] = JKR(0);
        rules_organize(run, 5);
        CHECK(run[4].rep == suit_rank_code(SUIT_HEARTS, RANK_QUEEN));
        run[5] = C(SUIT_HEARTS, 4, 0);                 /* 6H */
        CHECK(rules_validate(run, 6).valid);           /* unpinned wildcard */
        CHECK(!rules_validate_fixed(run, 6).valid);    /* pinned ghost QH */
    }
}

static void test_overfull_jokers_rejected(void)
{
    Card five[5];
    uint8_t i;
    for (i = 0; i < 5; i++) five[i] = JKR(i); /* duplicate id on fifth, rules-only */
    CHECK(!rules_validate(five, 5).valid);
    rules_organize(five, 5);
    CHECK(!meld_canonical(five, 5));
}

static void run_test(void (*fn)(void), const char *name)
{
    int before = tests_failed;
    cur_test = name;
    tests_run++;
    fn();
    if (tests_failed == before) printf("ok   %s\n", name);
    else printf("FAIL %s\n", name);
}

int main(void)
{
    run_test(test_exhaustive_runs, "exhaustive_runs");
    run_test(test_exhaustive_sets, "exhaustive_sets");
    run_test(test_random_meld_fuzz, "random_meld_fuzz");
    run_test(test_cpu_layoff_keeps_jokers, "cpu_layoff_keeps_jokers");
    run_test(test_joker_pinned_additions, "joker_pinned_additions");
    run_test(test_overfull_jokers_rejected, "overfull_jokers_rejected");
    printf("%d core tests, %d failures (%ld checks, %lu organizer calls)\n",
           tests_run, tests_failed, checks_run, org_calls);
    return tests_failed ? 1 : 0;
}
