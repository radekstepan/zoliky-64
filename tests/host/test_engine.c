/*
 * Host-side unit tests for the Zoliky/64 mechanics engine.
 * The engine sources are shared verbatim with the C64 build.
 *
 * Build & run:  make test
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stddef.h>

#include "../../src/game/cards.h"
#include "../../src/game/rules.h"
#include "../../src/game/engine.h"
#include "../../src/game/ai.h"
#include "meld_invariants.h"

/* ---------- deterministic RNG for host tests (with optional forced bytes) ---------- */
static uint32_t rng_state = 0x12345678u;
static uint8_t rng_forced[128];
static uint8_t rng_forced_head = 0, rng_forced_tail = 0;

static void rng_force_clear(void)
{
    rng_forced_head = 0;
    rng_forced_tail = 0;
}

static void rng_force(uint8_t v)
{
    if (rng_forced_tail < (uint8_t)sizeof(rng_forced)) rng_forced[rng_forced_tail++] = v;
}

uint8_t rng_next(void)
{
    if (rng_forced_head < rng_forced_tail) return rng_forced[rng_forced_head++];
    rng_state = rng_state * 1664525u + 1013904223u;
    return (uint8_t)(rng_state >> 24);
}
void rng_seed(uint16_t seed)
{
    rng_force_clear();
    rng_state = (uint32_t)seed * 2654435761u + 1u;
}

/* ---------- tiny test framework ---------- */
static int tests_run = 0, tests_failed = 0;
static const char *cur_test = "";

#define CHECK(cond) do { \
    if (!(cond)) { \
        tests_failed++; \
        printf("  FAIL %s:%d [%s]: %s\n", __FILE__, __LINE__, cur_test, #cond); \
    } \
} while (0)

#define TEST(name) static void name(void)

static int run_test(void (*fn)(void), const char *name)
{
    int before = tests_failed;
    cur_test = name;
    tests_run++;
    fn();
    if (tests_failed == before) printf("ok   %s\n", name);
    else printf("FAIL %s\n", name);
    return tests_failed == before;
}

/* ---------- card construction helpers ---------- */
static Card C(uint8_t suit, uint8_t rank, uint8_t deck)
{
    Card c;
    c.id = (uint8_t)(suit * 13 + rank + (deck ? 54 : 0));
    c.rep = NO_REP;
    return c;
}

static Card JKR(uint8_t deck, uint8_t which)
{
    Card c;
    c.id = (uint8_t)(52 + which + (deck ? 54 : 0));
    c.rep = NO_REP;
    return c;
}

static Card CI(uint8_t id)
{
    Card c;
    c.id = id;
    c.rep = NO_REP;
    return c;
}

static void blank_state(GameState *g)
{
    memset(g, 0, sizeof(*g));
    g->drawnFromDiscardId = NO_CARD;
    g->drawnCardId = NO_CARD;
    g->lastDiscardId = NO_CARD;
    g->cpuDrawnId = NO_CARD;
    g->cpuDiscardId = NO_CARD;
    g->turn = TURN_HUMAN;
    g->phase = PHASE_ACTION;
    g->round = 3;
}

static void add_hand(GameState *g, Card c)
{
    g->pHand[g->pCount++] = c;
}

static void add_hand_id(GameState *g, uint8_t id)
{
    add_hand(g, CI(id));
}

static void add_table_meld(GameState *g, const Card *cards, uint8_t n, bool organized)
{
    uint8_t i;
    Card tmp[MAX_MELD_CARDS];
    for (i = 0; i < n; i++) { tmp[i] = cards[i]; tmp[i].rep = NO_REP; }
    if (organized) rules_organize(tmp, n);
    for (i = 0; i < n; i++) g->melds[g->meldCount][i] = tmp[i];
    g->meldLen[g->meldCount] = n;
    g->meldCount++;
}

static uint8_t *ids_from(Card *cards, uint8_t n, uint8_t *ids)
{
    uint8_t i;
    for (i = 0; i < n; i++) ids[i] = cards[i].id;
    return ids;
}

static int total_cards(const GameState *g)
{
    int t = g->deckLen + g->discardLen + g->pCount + g->cCount + (g->hasBottom ? 1 : 0);
    int i;
    for (i = 0; i < g->meldCount; i++) t += g->meldLen[i];
    return t;
}

static bool cards_eq(const Card *a, const Card *b, uint8_t n)
{
    uint8_t i;
    for (i = 0; i < n; i++) {
        if (a[i].id != b[i].id || a[i].rep != b[i].rep) return false;
    }
    return true;
}

static bool same_game_state(const GameState *a, const GameState *b)
{
    uint8_t i;
#define EQ(field) do { if (a->field != b->field) return false; } while (0)
    EQ(deckLen); EQ(discardLen); EQ(pCount); EQ(cCount); EQ(meldCount); EQ(hasBottom);
    EQ(turn); EQ(phase); EQ(round); EQ(difficulty);
    EQ(hasOpenedHuman); EQ(hasOpenedCpu); EQ(hasPureHuman); EQ(hasPureCpu);
    EQ(turnMeldCount); EQ(turnPoints); EQ(turnAddCount); EQ(addCardCount);
    EQ(drawnFromDiscardId); EQ(discardCardUsed); EQ(swappedJokerCount);
    EQ(isJollyTurn); EQ(lastWinner); EQ(lastScore);
    EQ(drawnCardId); EQ(lastDiscardId); EQ(cpuDrawnId); EQ(cpuDiscardId);
    EQ(cpuTookDiscard); EQ(cpuMeldedBase); EQ(cpuSwapped);
#undef EQ
    if (!cards_eq(a->deck, b->deck, a->deckLen)) return false;
    if (!cards_eq(a->discard, b->discard, a->discardLen)) return false;
    if (!cards_eq(a->pHand, b->pHand, a->pCount)) return false;
    if (!cards_eq(a->cHand, b->cHand, a->cCount)) return false;
    if (a->hasBottom && !cards_eq(&a->bottom, &b->bottom, 1)) return false;
    for (i = 0; i < a->meldCount; i++) {
        if (a->meldLen[i] != b->meldLen[i]) return false;
        if (!cards_eq(a->melds[i], b->melds[i], a->meldLen[i])) return false;
    }
    for (i = 0; i < a->turnMeldCount; i++) {
        if (a->turnMelds[i] != b->turnMelds[i]) return false;
    }
    for (i = 0; i < a->turnAddCount; i++) {
        uint8_t k;
        if (a->turnAdds[i].meldIndex != b->turnAdds[i].meldIndex ||
            a->turnAdds[i].count != b->turnAdds[i].count) return false;
        for (k = 0; k < a->turnAdds[i].count; k++) {
            uint8_t ai = (uint8_t)(a->turnAdds[i].start + k);
            uint8_t bi = (uint8_t)(b->turnAdds[i].start + k);
            if (a->addCards[ai].id != b->addCards[bi].id ||
                a->addCards[ai].rep != b->addCards[bi].rep) return false;
        }
    }
    for (i = 0; i < a->swappedJokerCount; i++) {
        if (a->swappedJokerIds[i] != b->swappedJokerIds[i]) return false;
    }
    for (i = 0; i < 14; i++) {
        if (a->observed[i] != b->observed[i]) return false;
    }
    return true;
}

/* Full-game invariant check used by the random simulation: all 108 physical
 * cards appear exactly once, limits hold and every table meld is valid. */
static bool full_state_invariants(const GameState *g)
{
    uint8_t seen[NUM_CARDS];
    uint8_t i, j;
    memset(seen, 0, sizeof(seen));
    if (g->deckLen > NUM_CARDS || g->discardLen > NUM_CARDS) return false;
    if (g->pCount > MAX_HAND || g->cCount > MAX_HAND) return false;
    if (g->meldCount > MAX_MELDS || g->turnMeldCount > MAX_MELDS) return false;
    if (g->turnAddCount > MAX_ADDS || g->addCardCount > MAX_HAND) return false;
    if (g->swappedJokerCount > MAX_SWAPS) return false;
    if (g->turn > TURN_CPU || g->phase > PHASE_ACTION || g->difficulty > DIFF_HARD) return false;
    for (i = 0; i < g->deckLen; i++) seen[g->deck[i].id]++;
    for (i = 0; i < g->discardLen; i++) seen[g->discard[i].id]++;
    for (i = 0; i < g->pCount; i++) seen[g->pHand[i].id]++;
    for (i = 0; i < g->cCount; i++) seen[g->cHand[i].id]++;
    if (g->hasBottom) seen[g->bottom.id]++;
    for (i = 0; i < g->meldCount; i++) {
        MeldInfo mi;
        if (g->meldLen[i] < 3 || g->meldLen[i] > MAX_MELD_CARDS) return false;
        for (j = 0; j < g->meldLen[i]; j++) {
            const Card *c = &g->melds[i][j];
            if (card_is_joker(c)) {
                if (c->rep != NO_REP && c->rep >= NUM_CARD_CODES) return false;
            } else if (c->rep != NO_REP) {
                return false;
            }
            seen[c->id]++;
        }
        mi = rules_validate(g->melds[i], g->meldLen[i]);
        if (!mi.valid) return false;
        if (!meld_canonical(g->melds[i], g->meldLen[i])) return false;
    }
    for (i = 0; i < NUM_CARDS; i++) {
        if (seen[i] != 1) return false;
    }
    if (g->drawnFromDiscardId != NO_CARD && g->drawnFromDiscardId >= NUM_CARDS) return false;
    for (i = 0; i < g->turnAddCount; i++) {
        if (g->turnAdds[i].meldIndex >= g->meldCount) return false;
        if ((uint16_t)g->turnAdds[i].start + g->turnAdds[i].count > g->addCardCount) return false;
    }
    return true;
}

/* A rich but valid mid-game state used by the save-validation tests: pending
 * meld/addition/discard-take/swapped-joker bookkeeping, both players opened,
 * face-up bottom card, and all 108 physical cards present exactly once. */
static void make_rich_valid_state(GameState *g)
{
    static const uint8_t handIds[13] = {
        53, 50, 0, 1, 2, 7, 8, 9, 10, 11, 12, 13, 14
    };
    static const uint8_t discardIds[3] = { 15, 16, 17 };
    uint8_t used[NUM_CARDS];
    uint8_t i;

    memset(g, 0, sizeof(*g));
    memset(used, 0, sizeof(used));
    g->turn = TURN_HUMAN;
    g->phase = PHASE_ACTION;
    g->round = 3;
    g->difficulty = DIFF_MEDIUM;
    g->hasBottom = 1;
    g->hasOpenedHuman = 1;
    g->hasOpenedCpu = 1;
    g->hasPureHuman = 1;
    g->hasPureCpu = 1;
    g->cpuMeldedBase = 1;
    g->cpuTookDiscard = 1;
    g->cpuSwapped = 1;
    g->drawnFromDiscardId = NO_CARD;
    g->drawnCardId = NO_CARD;
    g->lastDiscardId = NO_CARD;
    g->cpuDrawnId = NO_CARD;
    g->cpuDiscardId = NO_CARD;

    /* table meld 0: 5H [joker = 6H] 7H 8H, with 8H added this turn */
    g->melds[0][0] = CI(3);
    g->melds[0][1] = CI(52);
    g->melds[0][1].rep = 4;
    g->melds[0][2] = CI(5);
    g->melds[0][3] = CI(6);
    g->meldLen[0] = 4;
    /* table meld 1: 9C 10C JC, created this turn */
    g->melds[1][0] = CI(46);
    g->melds[1][1] = CI(47);
    g->melds[1][2] = CI(48);
    g->meldLen[1] = 3;
    g->meldCount = 2;
    for (i = 0; i < 4; i++) used[g->melds[0][i].id] = 1;
    for (i = 0; i < 3; i++) used[g->melds[1][i].id] = 1;
    g->turnMeldCount = 1;
    g->turnMelds[0] = 1;
    g->turnAddCount = 1;
    g->turnAdds[0].meldIndex = 0;
    g->turnAdds[0].start = 0;
    g->turnAdds[0].count = 1;
    g->addCardCount = 1;
    g->addCards[0] = CI(6);
    g->turnPoints = 37;

    for (i = 0; i < 13; i++) {
        g->pHand[i] = CI(handIds[i]);
        used[handIds[i]] = 1;
    }
    g->pCount = 13;
    g->drawnFromDiscardId = 50;
    g->observed[50 >> 3] |= (uint8_t)(1 << (50 & 7));
    g->swappedJokerCount = 1;
    g->swappedJokerIds[0] = 53;

    for (i = 0; i < 3; i++) {
        g->discard[i] = CI(discardIds[i]);
        used[discardIds[i]] = 1;
    }
    g->discardLen = 3;
    g->lastDiscardId = 17;

    for (i = 0; i < 12; i++) {
        g->cHand[i] = CI((uint8_t)(18 + i));
        used[18 + i] = 1;
    }
    g->cCount = 12;
    g->cpuDrawnId = 29;

    g->bottom = CI(30);
    used[30] = 1;

    for (i = 0; i < NUM_CARDS; i++) {
        if (used[i]) continue;
        g->deck[g->deckLen++] = CI(i);
    }
    g->drawnCardId = 50;
}

TEST(save_validation_accepts_valid_states)
{
    GameState g, live;
    int gi;

    /* fresh dealt states must validate and restore cleanly */
    rng_seed(0x5678);
    for (gi = 0; gi < 20; gi++) {
        game_init(&g);
        CHECK(game_state_valid(&g));
        game_init(&live);
        CHECK(game_state_restore(&live, &g));
        CHECK(memcmp(&live, &g, sizeof(live)) == 0);
    }

    make_rich_valid_state(&g);
    CHECK(game_state_valid(&g));
    game_init(&live);
    CHECK(game_state_restore(&live, &g));
    CHECK(memcmp(&live, &g, sizeof(live)) == 0);
}

TEST(save_validation_corrupt_corpus_rejected)
{
    GameState base, live0, live, bad;
    uint8_t tmp;

    make_rich_valid_state(&base);
    CHECK(game_state_valid(&base));
    game_init(&live0);
    CHECK(game_state_valid(&live0));

#define EXPECT_BAD() do { \
    CHECK(!game_state_valid(&bad)); \
    live = live0; \
    CHECK(!game_state_restore(&live, &bad)); \
    CHECK(memcmp(&live, &live0, sizeof(live)) == 0); \
} while (0)
#define REJECT(stmt) do { bad = base; stmt; EXPECT_BAD(); } while (0)
#define REJECT_RAW(field, val) do { \
    bad = base; \
    ((uint8_t *)&bad)[offsetof(GameState, field)] = (uint8_t)(val); \
    EXPECT_BAD(); \
} while (0)

    /* scalar bounds / limits */
    REJECT(bad.deckLen = NUM_CARDS + 1);
    REJECT(bad.discardLen = NUM_CARDS + 1);
    REJECT(bad.pCount = MAX_HAND + 1);
    REJECT(bad.cCount = MAX_HAND + 1);
    REJECT(bad.meldCount = MAX_MELDS + 1);
    REJECT(bad.turnMeldCount = MAX_MELDS + 1);
    REJECT(bad.turnAddCount = MAX_ADDS + 1);
    REJECT(bad.addCardCount = MAX_HAND + 1);
    REJECT(bad.swappedJokerCount = MAX_SWAPS + 1);
    REJECT(bad.cpuMeldedBase = MAX_MELDS + 1);
    REJECT(bad.turn = 2);
    REJECT(bad.phase = 2);
    REJECT(bad.difficulty = DIFF_HARD + 1);
    REJECT(bad.lastWinner = WIN_CPU + 1);
    REJECT(bad.round = 0);
    REJECT(bad.round = 4001);
    REJECT(bad.lastScore = 100);
    REJECT(bad.lastScore = 1);
    REJECT(bad.lastWinner = WIN_HUMAN);
    REJECT(bad.lastWinner = WIN_CPU);
    REJECT(bad.turnPoints = 161);
    REJECT_RAW(hasBottom, 2);
    REJECT(bad.hasBottom = 0);          /* bottom card missing from conservation */
    REJECT_RAW(hasOpenedHuman, 2);
    REJECT_RAW(hasOpenedCpu, 2);
    REJECT_RAW(hasPureHuman, 2);
    REJECT_RAW(hasPureCpu, 2);
    REJECT_RAW(discardCardUsed, 2);
    REJECT_RAW(isJollyTurn, 2);
    REJECT_RAW(cpuTookDiscard, 2);
    REJECT_RAW(cpuSwapped, 2);
    REJECT(bad.observed[13] |= 0x80);

    /* optional scalar card ids */
    REJECT(bad.drawnFromDiscardId = NUM_CARDS);
    REJECT(bad.drawnCardId = 200);
    REJECT(bad.lastDiscardId = 200);
    REJECT(bad.cpuDrawnId = 200);
    REJECT(bad.cpuDiscardId = 200);

    /* card ids, reps and uniqueness/conservation */
    REJECT(bad.deck[0].id = 200);
    REJECT(bad.deck[0].rep = 0);
    REJECT(bad.discard[0].id = 200);
    REJECT(bad.pHand[0].id = 200);
    REJECT(bad.pHand[0].rep = 12);       /* joker rep outside melds */
    REJECT(bad.cHand[0].id = 200);
    REJECT(bad.bottom.id = 200);
    REJECT(bad.bottom.rep = 1);
    REJECT(bad.melds[0][0].id = 200);
    REJECT(bad.melds[0][0].rep = 1);     /* natural card rep in a meld */
    REJECT(bad.melds[0][1].rep = 52);    /* joker rep out of range */
    REJECT(bad.melds[1][0].id = bad.melds[0][0].id);  /* duplicate card */
    tmp = bad.melds[1][0].id;
    bad.melds[1][0].id = bad.deck[0].id;
    bad.deck[0].id = tmp;
    CHECK(!game_state_valid(&bad));      /* unique conservation, invalid meld */
    REJECT(bad.meldLen[0] = 2);
    REJECT(bad.meldLen[1] = MAX_MELD_CARDS + 1);

    /* turn-field bounds */
    REJECT(bad.turnMelds[0] = bad.meldCount);
    REJECT(bad.turnAdds[0].meldIndex = bad.meldCount);
    REJECT(bad.turnAdds[0].start = 16);
    REJECT(bad.turnAdds[0].count = 17);
    REJECT(bad.addCards[0].id = NUM_CARDS);
    REJECT(bad.addCards[0].rep = 1);
    REJECT(bad.swappedJokerIds[0] = 0);
    REJECT(bad.swappedJokerIds[0] = 200);

    /* turn/phase/round consistency */
    REJECT(bad.phase = PHASE_DRAW);
    REJECT(bad.turn = TURN_CPU);
    REJECT(bad.round = 2);

#undef REJECT
#undef REJECT_RAW
#undef EXPECT_BAD
}

/* ============================================================
 *  Card / rules tests (mirrors zoliky-95 tests/Rules.test.ts)
 * ============================================================ */

TEST(rules_runs)
{
    Card r1[] = {C(0, 2, 0), C(0, 3, 0), C(0, 4, 0)};           /* 4H 5H 6H */
    MeldInfo r = rules_validate(r1, 3);
    CHECK(r.valid && r.type == MELD_RUN && r.pure && r.points == 15);

    Card r2[] = {C(3, 12, 0), C(3, 0, 0), C(3, 1, 0)};          /* AC 2C 3C */
    r = rules_validate(r2, 3);
    CHECK(r.valid && r.type == MELD_RUN && r.pure && r.points == 6);

    Card r3[] = {C(3, 10, 0), C(3, 11, 0), C(3, 12, 0)};        /* QC KC AC */
    r = rules_validate(r3, 3);
    CHECK(r.valid && r.type == MELD_RUN && r.pure && r.points == 30);

    Card r4[] = {C(0, 2, 0), C(0, 4, 0), C(0, 6, 0)};           /* 4 6 8 gap */
    CHECK(!rules_validate(r4, 3).valid);

    Card r5[] = {C(0, 2, 0), C(0, 2, 1), C(0, 3, 0)};           /* duplicate rank */
    CHECK(!rules_validate(r5, 3).valid);

    /* K A 2 does not wrap */
    Card r6[] = {C(0, 11, 0), C(0, 12, 0), C(0, 0, 0)};
    CHECK(!rules_validate(r6, 3).valid);

    /* two cards only */
    Card r7[] = {C(0, 2, 0), C(0, 3, 0)};
    CHECK(!rules_validate(r7, 2).valid);

    /* mixed suits */
    Card r8[] = {C(0, 2, 0), C(0, 3, 0), C(1, 4, 0)};
    CHECK(!rules_validate(r8, 3).valid);

    /* 4-5-6-7-8 */
    Card r9[] = {C(1, 4, 0), C(1, 3, 0), C(1, 2, 0), C(1, 5, 0), C(1, 6, 0)};
    r = rules_validate(r9, 5);
    CHECK(r.valid && r.type == MELD_RUN && r.points == 30);

    /* Q-K-A of spades ordered */
    Card r10[] = {C(1, 10, 0), C(1, 11, 0), C(1, 12, 0)};
    rules_organize(r10, 3);
    CHECK(card_rank(&r10[0]) == RANK_QUEEN && card_rank(&r10[2]) == RANK_ACE);
}

TEST(rules_sets)
{
    Card s3[] = {C(0, 3, 0), C(2, 3, 0), C(1, 3, 0)};           /* 5H 5D 5S */
    MeldInfo r = rules_validate(s3, 3);
    CHECK(r.valid && r.type == MELD_SET && r.pure && r.points == 15);

    Card s4[] = {C(0, 3, 0), C(2, 3, 0), C(1, 3, 0), C(3, 3, 0)};
    r = rules_validate(s4, 4);
    CHECK(r.valid && r.type == MELD_SET && r.pure && r.points == 20);

    Card s5[] = {C(0, 3, 0), C(2, 3, 0), C(1, 3, 0), C(3, 3, 0), JKR(0, 0)};
    CHECK(!rules_validate(s5, 5).valid);

    Card sdup[] = {C(0, 3, 0), C(0, 3, 1), C(2, 3, 0)};
    CHECK(!rules_validate(sdup, 3).valid);

    Card aces[] = {C(0, 12, 0), C(1, 12, 0), C(2, 12, 0)};
    r = rules_validate(aces, 3);
    CHECK(r.valid && r.points == 30);                            /* ace = 10 in sets */

    Card setj[] = {C(0, 3, 0), C(2, 3, 0), JKR(0, 0)};
    r = rules_validate(setj, 3);
    CHECK(r.valid && r.type == MELD_SET && !r.pure && r.points == 15);
}

TEST(rules_jokers)
{
    /* fill internal gap */
    Card m[] = {C(0, 2, 0), JKR(0, 0), C(0, 4, 0)};              /* 4H JK 6H */
    MeldInfo r = rules_validate(m, 3);
    CHECK(r.valid && r.points == 15 && !r.pure);
    rules_organize(m, 3);
    CHECK(card_is_joker(&m[1]) && m[1].rep == suit_rank_code(SUIT_HEARTS, 3)); /* represents 5 (idx 3) */

    /* fill end of run (high) */
    Card e[] = {C(0, 2, 0), C(0, 3, 0), JKR(0, 0)};              /* 4H 5H JK */
    rules_organize(e, 3);
    CHECK(e[2].rep == suit_rank_code(SUIT_HEARTS, 4));           /* 6H */

    /* Q K A + Joker -> Joker becomes J at the start */
    Card q[] = {C(0, 10, 0), C(0, 11, 0), C(0, 12, 0), JKR(0, 0)};
    CHECK(rules_validate(q, 4).valid);
    rules_organize(q, 4);
    CHECK(card_is_joker(&q[0]) && q[0].rep == suit_rank_code(SUIT_HEARTS, 9)); /* JH */

    /* conflict cleanup: joker claimed 5H but real 5H present */
    Card c[] = {C(0, 2, 0), C(0, 3, 0), JKR(0, 0)};
    c[2].rep = suit_rank_code(SUIT_HEARTS, 3);
    rules_organize(c, 3);
    CHECK(c[2].rep != suit_rank_code(SUIT_HEARTS, 3));
    CHECK(c[2].rep == suit_rank_code(SUIT_HEARTS, 4) || c[2].rep == suit_rank_code(SUIT_HEARTS, 1));

    /* multiple jokers: 4 JK 6 JK 8 */
    Card mj[] = {C(0, 2, 0), JKR(0, 0), C(0, 4, 0), JKR(0, 1), C(0, 6, 0)};
    r = rules_validate(mj, 5);
    CHECK(r.valid && !r.pure && r.points == 30);
    rules_organize(mj, 5);
    CHECK(mj[1].rep == suit_rank_code(SUIT_HEARTS, 3));          /* 5H */
    CHECK(mj[3].rep == suit_rank_code(SUIT_HEARTS, 5));          /* 7H */

    /* adjacent jokers cannot fill two consecutive gaps */
    Card adj[] = {C(0, 2, 0), JKR(0, 0), JKR(0, 1), C(0, 5, 0)}; /* 4 JK JK 7 */
    CHECK(!rules_validate(adj, 4).valid);

    /* joker at both ends: 4 5 JK JK valid by rules (fills 3 and 6) */
    Card both[] = {C(0, 2, 0), C(0, 3, 0), JKR(0, 0), JKR(0, 1)};
    r = rules_validate(both, 4);
    CHECK(r.valid && r.points == 18);

    /* A 2 + joker -> joker is 3 */
    Card al[] = {C(3, 12, 0), C(3, 0, 0), JKR(0, 0)};
    r = rules_validate(al, 3);
    CHECK(r.valid && r.points == 6);
    rules_organize(al, 3);
    CHECK(al[2].rep == suit_rank_code(SUIT_CLUBS, 1));           /* 3C */

    /* K A + joker: valid as J-Q-K-A? no: K,A + joker -> ace high Q,K,A (joker=Q) */
    Card ka[] = {C(0, 11, 0), C(0, 12, 0), JKR(0, 0)};
    r = rules_validate(ka, 3);
    CHECK(r.valid && r.points == 30);
    rules_organize(ka, 3);
    CHECK(ka[0].rep == suit_rank_code(SUIT_HEARTS, 10));         /* QH */

    /* 3 jokers in a run impossible without adjacency */
    Card three[] = {C(0, 2, 0), JKR(0, 0), JKR(0, 1), JKR(0, 2), C(0, 7, 0)}; /* 4 .. 9 ?? gaps 4,5,7,8 -> diff 6 */
    CHECK(!rules_validate(three, 5).valid);

    /* single rank + 2 jokers is accepted as a 3-card set by zoliky-95 rules */
    Card ke[] = {C(0, 11, 0), JKR(0, 0), JKR(0, 1)};
    r = rules_validate(ke, 3);
    CHECK(r.valid && r.type == MELD_SET && !r.pure && r.points == 30);
}

TEST(deck_and_init)
{
    GameState g;
    int deck_i;
    uint8_t seen[108];
    memset(seen, 0, sizeof(seen));
    game_init(&g);
    CHECK(g.pCount == 13);
    CHECK(g.cCount == 12);
    CHECK(g.round == 1);
    CHECK(g.phase == PHASE_ACTION);
    CHECK(g.turn == TURN_HUMAN);
    CHECK(g.hasBottom);
    CHECK(total_cards(&g) == 108);

    for (deck_i = 0; deck_i < g.pCount; deck_i++) seen[g.pHand[deck_i].id]++;
    for (deck_i = 0; deck_i < g.cCount; deck_i++) seen[g.cHand[deck_i].id]++;
    for (deck_i = 0; deck_i < g.deckLen; deck_i++) seen[g.deck[deck_i].id]++;
    seen[g.bottom.id]++;
    for (deck_i = 0; deck_i < 108; deck_i++) CHECK(seen[deck_i] == 1);

    /* hand sorted by suit then rank */
    for (deck_i = 1; deck_i < g.pCount; deck_i++) {
        int k1 = card_is_joker(&g.pHand[deck_i - 1]) ? -1 : card_suit(&g.pHand[deck_i - 1]);
        int k2 = card_is_joker(&g.pHand[deck_i]) ? -1 : card_suit(&g.pHand[deck_i]);
        CHECK(k1 < k2 || (k1 == k2 && card_order(&g.pHand[deck_i - 1]) <= card_order(&g.pHand[deck_i])));
    }
}

/* ============================================================
 *  Opening / meld actions (mirrors Scenarios.test.ts)
 * ============================================================ */

TEST(opening_under_36)
{
    GameState g;
    blank_state(&g);
    Card run[] = {C(0, 12, 0), C(0, 0, 0), C(0, 1, 0)};          /* AH 2H 3H = 6 pts pure */
    Card dis = C(1, 11, 0);                                       /* KS */
    uint8_t ids[4];
    uint8_t i;
    for (i = 0; i < 3; i++) add_hand(&g, run[i]);
    add_hand(&g, dis);
    CHECK(game_attempt_meld(&g, ids_from(run, 3, ids), 3) == RES_OK);
    CHECK(g.turnPoints == 6);
    CHECK(game_attempt_discard(&g, dis.id) == RES_ERR_NEED_36);
    CHECK(!g.hasOpenedHuman);
    CHECK(g.meldCount == 1);
    /* cancelling gives the cards back */
    game_cancel_turn_melds(&g);
    CHECK(g.meldCount == 0 && g.turnPoints == 0 && g.pCount == 4);
}

TEST(opening_without_pure_run)
{
    GameState g;
    blank_state(&g);
    Card impure[] = {C(0, 10, 0), C(0, 11, 0), JKR(0, 0)};       /* QH KH JK */
    Card set[] = {C(1, 11, 0), C(3, 11, 0), C(2, 11, 0)};        /* KS KC KD */
    Card dis = C(1, 0, 0);                                        /* 2S */
    uint8_t ids[4];
    uint8_t i;
    for (i = 0; i < 3; i++) add_hand(&g, impure[i]);
    for (i = 0; i < 3; i++) add_hand(&g, set[i]);
    add_hand(&g, dis);
    CHECK(game_attempt_meld(&g, ids_from(impure, 3, ids), 3) == RES_OK);
    CHECK(game_attempt_meld(&g, ids_from(set, 3, ids), 3) == RES_OK);
    CHECK(g.turnPoints == 60);
    CHECK(game_attempt_discard(&g, dis.id) == RES_ERR_NEED_PURE_RUN);
    CHECK(!g.hasOpenedHuman);
}

TEST(opening_success_and_win)
{
    GameState g;
    blank_state(&g);
    Card run[] = {C(0, 10, 0), C(0, 11, 0), C(0, 12, 0)};        /* QH KH AH = 30 pure */
    Card set[] = {C(1, 0, 0), C(3, 0, 0), C(2, 0, 0)};           /* 2S 2C 2D = 6 */
    Card dis = C(1, 7, 0);                                        /* 9S */
    uint8_t ids[4];
    uint8_t i;
    for (i = 0; i < 3; i++) add_hand(&g, run[i]);
    for (i = 0; i < 3; i++) add_hand(&g, set[i]);
    add_hand(&g, dis);
    g.cCount = 5; /* arbitrary CPU hand for the score */
    CHECK(game_attempt_meld(&g, ids_from(run, 3, ids), 3) == RES_OK);
    CHECK(game_attempt_meld(&g, ids_from(set, 3, ids), 3) == RES_OK);
    CHECK(g.turnPoints == 36);
    CHECK(game_attempt_discard(&g, dis.id) == RES_OK);
    CHECK(g.hasOpenedHuman);
    CHECK(g.lastWinner == WIN_HUMAN);
    CHECK(g.lastScore == -5);
    CHECK(g.pCount == 0);
}

TEST(opening_then_add_same_turn)
{
    GameState g;
    Card cpuMeld[] = {C(1, 5, 0), C(1, 6, 0), C(1, 7, 0)};      /* 7S 8S 9S */
    Card run[] = {C(0, 10, 0), C(0, 11, 0), C(0, 12, 0)};
    Card set[] = {C(1, 0, 0), C(3, 0, 0), C(2, 0, 0)};
    Card j1 = JKR(0, 0), j2 = JKR(0, 1), dis = C(3, 3, 0);
    uint8_t ids[4];
    uint8_t i;
    blank_state(&g);
    add_table_meld(&g, cpuMeld, 3, true);
    for (i = 0; i < 3; i++) add_hand(&g, run[i]);
    for (i = 0; i < 3; i++) add_hand(&g, set[i]);
    add_hand(&g, j1); add_hand(&g, j2); add_hand(&g, dis);
    CHECK(game_attempt_meld(&g, ids_from(run, 3, ids), 3) == RES_OK);
    CHECK(game_attempt_meld(&g, ids_from(set, 3, ids), 3) == RES_OK);
    CHECK(g.turnPoints == 36);
    ids[0] = j1.id; ids[1] = j2.id;
    CHECK(game_add_to_meld(&g, 0, ids, 2) == RES_OK);
    CHECK(g.meldLen[0] == 5);
    CHECK(g.turnPoints == 36);     /* jokers add 0 static points */
    CHECK(game_attempt_discard(&g, dis.id) == RES_OK);
    CHECK(g.hasOpenedHuman);
    CHECK(g.lastWinner == WIN_HUMAN);
}

TEST(meld_add_and_validation)
{
    GameState g;
    Card table[] = {C(0, 3, 0), C(0, 4, 0), C(0, 5, 0)};       /* 5H 6H 7H */
    Card c8 = C(0, 6, 0);                                        /* 8H */
    Card c8s = C(1, 6, 0);                                       /* 8S */
    uint8_t ids[2];
    blank_state(&g);
    add_table_meld(&g, table, 3, true);
    g.hasOpenedHuman = true;
    add_hand(&g, c8);
    ids[0] = c8.id;
    CHECK(game_add_to_meld(&g, 0, ids, 1) == RES_OK);
    CHECK(g.meldLen[0] == 4);

    /* cancelling reverts the addition */
    game_cancel_turn_melds(&g);
    CHECK(g.melds[0][0].id == table[0].id || card_rank(&g.melds[0][0]) == 3);
    CHECK(g.meldLen[0] == 3);
    CHECK(g.pCount == 1 && g.pHand[0].id == c8.id);

    /* invalid add */
    g.pHand[0] = c8s;
    ids[0] = c8s.id;
    CHECK(game_add_to_meld(&g, 0, ids, 1) == RES_ERR_CANNOT_ADD);
    CHECK(g.meldLen[0] == 3);

    /* not opened, old meld -> needs opening */
    g.hasOpenedHuman = false;
    g.pHand[0] = c8;
    ids[0] = c8.id;
    CHECK(game_add_to_meld(&g, 0, ids, 1) == RES_ERR_NEED_36);
    CHECK(g.pCount == 1);
}

TEST(find_add_meld_focus_target)
{
    GameState g, before;
    Card set2s[] = { C(1, 0, 0), C(2, 0, 0), C(3, 0, 0) };    /* 2S 2D 2C */
    Card set8s[] = { C(0, 6, 0), C(1, 6, 0), C(2, 6, 0) };    /* 8H 8S 8D */
    Card run456[] = { C(0, 2, 0), C(0, 3, 0), C(0, 4, 0) };   /* 4H 5H 6H */
    Card run8910[] = { C(0, 6, 0), C(0, 7, 0), C(0, 8, 0) };  /* 8H 9H 10H */
    Card runJ[] = { C(0, 2, 0), C(0, 3, 0), JKR(0, 0) };      /* 4H 5H joker */
    Card c2h = C(0, 0, 0);
    Card c7h = C(0, 5, 0);
    Card c8c = C(3, 6, 0);
    Card c7s = C(1, 5, 0);
    uint8_t ids[3];

    blank_state(&g);
    add_table_meld(&g, set2s, 3, true);
    add_table_meld(&g, run456, 3, true);
    add_table_meld(&g, run8910, 3, true);
    g.hasOpenedHuman = true;
    add_hand(&g, c2h);
    add_hand(&g, c7h);
    add_hand(&g, c7s);
    before = g;

    /* 7H fits both meld 1 (4-5-6H) and meld 2 (8-9-10H): the first wins */
    CHECK(game_find_add_meld(&g, c7h.id) == 1);
    /* 2H completes the meld-0 set of 2s */
    CHECK(game_find_add_meld(&g, c2h.id) == 0);
    /* 7S fits none of the melds */
    CHECK(game_find_add_meld(&g, c7s.id) == NO_CARD);
    CHECK(same_game_state(&g, &before));

    /* a run whose joker fills the gap accepts the completing natural card */
    blank_state(&g);
    add_table_meld(&g, runJ, 3, true);
    g.hasOpenedHuman = true;
    CHECK(game_find_add_meld(&g, C(0, 4, 0).id) == 0);

    /* unopened: old melds are skipped while melds created this turn still
     * accept cards; once opened the old meld becomes a target again */
    blank_state(&g);
    add_table_meld(&g, set8s, 3, true);
    add_hand(&g, c8c);
    add_hand_id(&g, 0); add_hand_id(&g, 1); add_hand_id(&g, 2); /* 2H 3H 4H */
    ids[0] = 0; ids[1] = 1; ids[2] = 2;
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    CHECK(g.meldCount == 2 && g.meldLen[1] == 3 && g.turnPoints == 9);
    CHECK(!game_is_opening_met(&g));
    CHECK(game_find_add_meld(&g, c8c.id) == NO_CARD);
    CHECK(game_find_add_meld(&g, 3) == 1);              /* 5H fits 2-3-4H */
    g.hasOpenedHuman = true;
    CHECK(game_find_add_meld(&g, c8c.id) == 0);

    /* a full meld is skipped without writing past its cards */
    blank_state(&g);
    add_table_meld(&g, run456, 3, true);
    g.meldLen[0] = MAX_MELD_CARDS;
    add_table_meld(&g, run8910, 3, true);
    g.hasOpenedHuman = true;
    CHECK(game_find_add_meld(&g, c7h.id) == 1);
}

TEST(joker_swaps)
{
    GameState g;
    Card meld3[] = {C(0, 2, 0), C(2, 2, 0), JKR(0, 0)};        /* 4H 4D JK */
    Card meld4[] = {C(0, 2, 0), C(2, 2, 0), C(3, 2, 0), JKR(0, 0)}; /* 4H 4D 4C JK */
    Card run[] = {C(0, 2, 0), C(0, 3, 0), JKR(0, 0)};           /* 4H 5H JK -> 6H */
    uint8_t rep;
    Card want;

    /* not opened -> refuse */
    blank_state(&g);
    add_table_meld(&g, run, 3, true);
    rep = g.melds[0][2].rep;
    CHECK(rep == suit_rank_code(SUIT_HEARTS, 4));
    want.id = (uint8_t)(rep + 54); want.rep = NO_REP;            /* second copy of 6H */
    add_hand(&g, want);
    CHECK(game_attempt_joker_swap(&g, 0, want.id) == RES_ERR_MUST_OPEN_SWAP);

    /* set of 3 with joker -> refuse */
    blank_state(&g);
    add_table_meld(&g, meld3, 3, true);
    rep = g.melds[0][2].rep;
    g.hasOpenedHuman = true;
    want.id = (uint8_t)(rep + 54); want.rep = NO_REP;
    add_hand(&g, want);
    CHECK(game_attempt_joker_swap(&g, 0, want.id) == RES_ERR_SET_NOT_FOUR);

    /* set of 4 with joker -> ok */
    blank_state(&g);
    add_table_meld(&g, meld4, 4, true);
    {
        uint8_t ji;
        for (ji = 0; ji < g.meldLen[0]; ji++) if (card_is_joker(&g.melds[0][ji])) break;
        rep = g.melds[0][ji].rep;
    }
    CHECK(rep == suit_rank_code(SUIT_SPADES, 2));
    g.hasOpenedHuman = true;
    want.id = (uint8_t)(rep + 54); want.rep = NO_REP;
    add_hand(&g, want);
    CHECK(game_attempt_joker_swap(&g, 0, want.id) == RES_OK);
    CHECK(g.pCount == 1 && card_is_joker(&g.pHand[0]));
    CHECK(g.swappedJokerCount == 1);
    CHECK(g.meldLen[0] == 4);
    /* cannot discard swapped joker */
    CHECK(game_attempt_discard(&g, g.pHand[0].id) == RES_ERR_CANNOT_DISCARD_JOKER);

    /* run with joker -> ok, joker must be melded before discarding */
    blank_state(&g);
    add_table_meld(&g, run, 3, true);
    rep = g.melds[0][2].rep;
    want.id = (uint8_t)(rep + 54); want.rep = NO_REP;
    g.hasOpenedHuman = true;
    add_hand(&g, want);
    add_hand(&g, C(3, 8, 0));                                    /* junk 10C */
    CHECK(game_attempt_joker_swap(&g, 0, want.id) == RES_OK);
    CHECK(g.pCount == 2);
    CHECK(game_attempt_discard(&g, C(3, 8, 0).id) == RES_ERR_MUST_MELD_JOKER);
}

TEST(add_returns_replaced_joker)
{
    GameState g, before;
    Card table[] = { C(0, 6, 0), C(0, 7, 0), JKR(0, 0) };       /* 8H 9H JK(10H) */
    Card openRun[] = { C(0, 10, 0), C(0, 11, 0), C(0, 12, 0) }; /* QH KH AH = 30 */
    Card openSet[] = { C(1, 0, 0), C(2, 0, 0), C(3, 0, 0) };    /* 2S 2D 2C = 6 */
    Card tenH = C(0, 8, 0);
    Card eightC = C(3, 6, 0);
    Card nineC = C(3, 7, 0);
    Card junk = C(3, 3, 0);
    Card set3[] = { C(0, 2, 0), C(2, 2, 0), JKR(0, 0) };         /* 4H 4D JK(4C) */
    Card fourC = C(3, 2, 0);
    uint8_t ids[4], one, i, jidx;

    /* Adding the natural card that a table joker represents returns the joker
     * to hand with the same-turn must-meld obligation, even before the opening
     * discard commits hasOpenedHuman (opening conditions already met). */
    blank_state(&g);
    add_table_meld(&g, table, 3, true);
    CHECK(g.meldLen[0] == 3 && g.melds[0][2].id == 52 &&
          g.melds[0][2].rep == suit_rank_code(SUIT_HEARTS, RANK_TEN));
    add_hand(&g, tenH); add_hand(&g, eightC); add_hand(&g, nineC); add_hand(&g, junk);
    for (i = 0; i < 3; i++) add_hand(&g, openRun[i]);
    for (i = 0; i < 3; i++) add_hand(&g, openSet[i]);
    CHECK(game_attempt_meld(&g, ids_from(openRun, 3, ids), 3) == RES_OK);
    CHECK(game_attempt_meld(&g, ids_from(openSet, 3, ids), 3) == RES_OK);
    CHECK(g.turnPoints == 36 && !g.hasOpenedHuman && game_is_opening_met(&g));
    one = tenH.id;
    CHECK(game_add_to_meld(&g, 0, &one, 1) == RES_OK);
    CHECK(g.meldLen[0] == 3 && g.melds[0][0].id == table[0].id &&
          g.melds[0][1].id == table[1].id && g.melds[0][2].id == tenH.id);
    for (i = 0; i < 3; i++) CHECK(!card_is_joker(&g.melds[0][i]));
    jidx = game_find_in_hand(g.pHand, g.pCount, 52);
    CHECK(jidx != NO_CARD && g.pHand[jidx].rep == NO_REP);
    CHECK(g.swappedJokerCount == 1 && g.swappedJokerIds[0] == 52);
    before = g;
    CHECK(game_attempt_discard(&g, junk.id) == RES_ERR_MUST_MELD_JOKER);
    CHECK(same_game_state(&g, &before));
    CHECK(game_attempt_discard(&g, 52) == RES_ERR_CANNOT_DISCARD_JOKER);
    CHECK(same_game_state(&g, &before));

    /* Meld the returned joker this turn: the obligation clears and the last
     * discard opens and wins. */
    ids[0] = eightC.id; ids[1] = nineC.id; ids[2] = 52;
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    CHECK(g.swappedJokerCount == 0);
    CHECK(game_attempt_discard(&g, junk.id) == RES_OK);
    CHECK(g.lastWinner == WIN_HUMAN);

    /* Opened single-card add goes through the same replacement path. */
    blank_state(&g);
    add_table_meld(&g, table, 3, true);
    g.hasOpenedHuman = true;
    add_hand(&g, tenH); add_hand(&g, junk);
    one = tenH.id;
    CHECK(game_add_to_meld(&g, 0, &one, 1) == RES_OK);
    CHECK(g.meldLen[0] == 3 && g.melds[0][2].id == tenH.id &&
          game_find_in_hand(g.pHand, g.pCount, 52) != NO_CARD &&
          g.swappedJokerCount == 1);
    CHECK(game_attempt_discard(&g, junk.id) == RES_ERR_MUST_MELD_JOKER);

    /* A 3-card set still needs four cards to swap: adding the matching card
     * keeps the joker on the table as the missing fourth suit. */
    blank_state(&g);
    add_table_meld(&g, set3, 3, true);
    g.hasOpenedHuman = true;
    add_hand(&g, fourC); add_hand(&g, junk);
    one = fourC.id;
    CHECK(game_add_to_meld(&g, 0, &one, 1) == RES_OK);
    CHECK(g.meldLen[0] == 4 && g.swappedJokerCount == 0 &&
          game_find_in_hand(g.pHand, g.pCount, 52) == NO_CARD);
    for (i = 0; i < g.meldLen[0]; i++) {
        if (card_is_joker(&g.melds[0][i])) {
            CHECK(g.melds[0][i].rep == suit_rank_code(SUIT_SPADES, 2));
            break;
        }
    }
    CHECK(i < g.meldLen[0]);
}

TEST(win_conditions)
{
    GameState g;
    Card k = C(0, 11, 0);
    blank_state(&g);
    g.hasOpenedHuman = true;
    add_hand(&g, k);
    g.cCount = 7;
    CHECK(game_attempt_discard(&g, k.id) == RES_OK);
    CHECK(g.lastWinner == WIN_HUMAN && g.lastScore == -7);
    CHECK(g.pCount == 0);

    /* without opening, cannot go out */
    blank_state(&g);
    g.round = 1;
    add_hand(&g, k);
    CHECK(game_attempt_discard(&g, k.id) == RES_ERR_CANNOT_WIN_UNOPENED);
    CHECK(g.pCount == 1);
}

TEST(jolly_hand)
{
    GameState g;
    Card bottom = C(0, 12, 0);
    uint8_t i, ids[4];
    Card cards[3];

    /* fail conditions */
    blank_state(&g);
    g.phase = PHASE_DRAW;
    g.round = 2;
    for (i = 0; i < 12; i++) add_hand(&g, C(i % 4, i % 13, i / 13));
    g.bottom = bottom; g.hasBottom = true;
    CHECK(game_attempt_jolly(&g) == RES_ERR_JOLLY_ROUND);

    g.round = 3; g.hasOpenedHuman = true;
    CHECK(game_attempt_jolly(&g) == RES_ERR_JOLLY_OPENED);

    g.hasOpenedHuman = false; g.pCount = 11;
    CHECK(game_attempt_jolly(&g) == RES_ERR_JOLLY_12CARDS);

    g.pCount = 12;
    CHECK(game_attempt_jolly(&g) == RES_OK);
    CHECK(g.pCount == 13 && g.isJollyTurn && g.phase == PHASE_ACTION && !g.hasBottom);
    CHECK(g.pHand[12].id == bottom.id);

    /* cannot discard while holding more than one card */
    CHECK(game_attempt_discard(&g, g.pHand[0].id) == RES_ERR_JOLLY_MUST_MELD);

    /* undo before melding works */
    CHECK(game_undo_jolly(&g) == RES_OK);
    CHECK(g.pCount == 12 && !g.isJollyTurn && g.phase == PHASE_DRAW && g.hasBottom);
    CHECK(g.bottom.id == bottom.id);

    /* take again, meld something, undo no longer possible */
    CHECK(game_attempt_jolly(&g) == RES_OK);
    g.pHand[0] = C(0, 10, 0); g.pHand[1] = C(0, 11, 0); g.pHand[2] = C(0, 12, 0);
    cards[0] = g.pHand[0]; cards[1] = g.pHand[1]; cards[2] = g.pHand[2];
    CHECK(game_attempt_meld(&g, ids_from(cards, 3, ids), 3) == RES_OK);
    CHECK(game_undo_jolly(&g) == RES_ERR_JOLLY_UNDO);
}

TEST(jolly_sort_and_turn_edge_guards)
{
    GameState g, ok, before;
    Card set4[] = { C(1, 0, 0), C(2, 0, 0), C(3, 0, 0), C(0, 0, 0) }; /* 2S 2D 2C 2H */
    Card added = C(0, 0, 0);                                  /* 2H added to old set */
    Card run[] = { C(0, 2, 0), C(0, 3, 0), JKR(0, 0) };       /* 4H 5H JK(6H) */
    uint8_t i;

    /* Jolly take -> sort moves the appended card away from the end -> undo
     * must find and remove the Jolly Card by identity, not pop the tail. */
    blank_state(&g);
    g.round = 3;
    g.phase = PHASE_DRAW;
    g.hasBottom = true;
    g.bottom = CI(0);                                         /* 2H */
    for (i = 0; i < 12; i++) add_hand_id(&g, (uint8_t)(i + 1)); /* 3H..AH */
    CHECK(game_attempt_jolly(&g) == RES_OK);
    CHECK(g.pCount == 13 && g.pHand[12].id == 0 && !g.hasBottom && g.isJollyTurn);
    sort_hand(g.pHand, g.pCount);
    CHECK(g.pHand[0].id == 0 && g.pHand[12].id == 12);
    CHECK(game_undo_jolly(&g) == RES_OK);
    CHECK(g.pCount == 12 && !g.isJollyTurn && g.phase == PHASE_DRAW && g.hasBottom);
    CHECK(g.bottom.id == 0 && game_find_in_hand(g.pHand, g.pCount, 0) == NO_CARD);
    CHECK(game_find_in_hand(g.pHand, g.pCount, 12) != NO_CARD);

    /* Drawing at MAX_HAND fails before popping/reshuffling any card. */
    blank_state(&g);
    g.phase = PHASE_DRAW;
    for (i = 0; i < MAX_HAND; i++) add_hand_id(&g, (uint8_t)(60 + i));
    g.deck[0] = CI(10); g.deckLen = 1;
    g.discard[0] = CI(11); g.discardLen = 1;
    g.drawnCardId = 44;
    before = g;
    CHECK(game_draw_card(&g, false) == RES_ERR_DECK_EMPTY);
    CHECK(same_game_state(&g, &before));

    before = g;
    CHECK(game_draw_card(&g, true) == RES_ERR_DECK_EMPTY);
    CHECK(same_game_state(&g, &before));

    g.deckLen = 0;                                            /* would reshuffle */
    g.discard[0] = CI(11); g.discardLen = 1;
    before = g;
    CHECK(game_draw_card(&g, false) == RES_ERR_DECK_EMPTY);
    CHECK(same_game_state(&g, &before));

    blank_state(&g);
    g.turn = TURN_CPU;
    g.phase = PHASE_DRAW;
    for (i = 0; i < MAX_HAND; i++) g.cHand[i] = CI((uint8_t)(60 + i));
    g.cCount = MAX_HAND;
    g.deck[0] = CI(10); g.deckLen = 1;
    before = g;
    CHECK(game_draw_card(&g, false) == RES_ERR_DECK_EMPTY);
    CHECK(same_game_state(&g, &before));

    /* A fifth joker swap in one turn is rejected without changing state; the
     * fourth (count 3 -> 4) still succeeds. */
    blank_state(&g);
    add_table_meld(&g, run, 3, true);
    g.hasOpenedHuman = true;
    add_hand_id(&g, 4);                                       /* 6H matches */
    g.swappedJokerCount = MAX_SWAPS;
    for (i = 0; i < MAX_SWAPS; i++) g.swappedJokerIds[i] = (uint8_t)(52 + i);
    before = g;
    CHECK(game_attempt_joker_swap(&g, 0, 4) == RES_ERR_TABLE_FULL);
    CHECK(same_game_state(&g, &before));

    g.swappedJokerCount = MAX_SWAPS - 1;
    CHECK(game_attempt_joker_swap(&g, 0, 4) == RES_OK);
    CHECK(g.swappedJokerCount == MAX_SWAPS && g.pCount == 1 &&
          game_find_in_hand(g.pHand, g.pCount, 52) != NO_CARD);

    /* Cancelling at MAX_HAND refuses instead of dropping restored cards. */
    blank_state(&g);
    g.hasOpenedHuman = true;
    for (i = 0; i < MAX_HAND; i++) add_hand_id(&g, (uint8_t)(60 + i));
    add_table_meld(&g, set4, 4, true);                        /* meld 0: old + add */
    add_table_meld(&g, run, 3, true);                         /* meld 1: new this turn */
    g.turnAddCount = 1;
    g.turnAdds[0].meldIndex = 0;
    g.turnAdds[0].start = 0;
    g.turnAdds[0].count = 1;
    g.addCardCount = 1;
    g.addCards[0] = added;
    g.turnMeldCount = 1;
    g.turnMelds[0] = 1;
    before = g;
    CHECK(game_cancel_turn_melds(&g) == RES_ERR_TABLE_FULL);
    CHECK(same_game_state(&g, &before));

    /* Exactly filling the hand (15 + 1 restored) succeeds. */
    blank_state(&ok);
    ok.hasOpenedHuman = true;
    for (i = 0; i < MAX_HAND - 1; i++) add_hand_id(&ok, (uint8_t)(60 + i));
    add_table_meld(&ok, set4, 4, true);
    ok.turnAddCount = 1;
    ok.turnAdds[0].meldIndex = 0;
    ok.turnAdds[0].start = 0;
    ok.turnAdds[0].count = 1;
    ok.addCardCount = 1;
    ok.addCards[0] = added;
    CHECK(game_cancel_turn_melds(&ok) == RES_OK);
    CHECK(ok.pCount == MAX_HAND && ok.meldLen[0] == 3 &&
          ok.turnAddCount == 0 && ok.addCardCount == 0 &&
          game_find_in_hand(ok.pHand, ok.pCount, added.id) != NO_CARD &&
          rules_validate(ok.melds[0], ok.meldLen[0]).valid);

    /* Cancelling melds does not undo a swap, so a discard-take card swapped
     * onto the table must keep fulfilling the take requirement. */
    blank_state(&g);
    g.phase = PHASE_DRAW;
    g.hasOpenedHuman = true;
    add_table_meld(&g, run, 3, true);
    add_hand_id(&g, 45);                                      /* 8C */
    add_hand_id(&g, 37);                                      /* KD */
    g.discard[0] = CI(4); g.discardLen = 1;                   /* 6H */
    CHECK(game_draw_card(&g, true) == RES_OK);
    CHECK(game_attempt_joker_swap(&g, 0, 4) == RES_OK);
    CHECK(g.discardCardUsed);
    CHECK(game_cancel_turn_melds(&g) == RES_OK);
    CHECK(g.discardCardUsed && g.swappedJokerCount == 1);
    CHECK(game_attempt_discard(&g, 37) == RES_ERR_MUST_MELD_JOKER);
}

TEST(undo_dispatch_engine_rules)
{
    GameState g, before;
    Card run[] = { C(0, 2, 0), C(0, 3, 0), JKR(0, 0) };       /* 4H 5H JK(6H) */
    uint8_t ids[3], i;

    /* no undo outside the human action phase or with nothing to undo */
    blank_state(&g);
    before = g;
    CHECK(game_undo_kind(&g) == GAME_UNDO_NONE);
    CHECK(game_undo(&g) == 0);
    CHECK(same_game_state(&g, &before));

    /* discard-take undo is classified and dispatched by the engine */
    blank_state(&g);
    g.round = 3; g.phase = PHASE_DRAW;
    add_hand_id(&g, 2); add_hand_id(&g, 3); add_hand_id(&g, 4);
    g.discard[0] = CI(5); g.discardLen = 1;
    CHECK(game_draw_card(&g, true) == RES_OK);
    CHECK(game_undo_kind(&g) == GAME_UNDO_DRAW);
    CHECK(game_undo(&g) == GAME_UNDO_DRAW);
    CHECK(g.phase == PHASE_DRAW && g.drawnFromDiscardId == NO_CARD &&
          g.discardLen == 1 && g.discard[0].id == 5 && g.pCount == 3);

    /* Jolly take undo */
    blank_state(&g);
    g.round = 3; g.phase = PHASE_DRAW;
    g.hasBottom = true; g.bottom = CI(0);
    for (i = 0; i < 12; i++) add_hand_id(&g, (uint8_t)(i + 1));
    CHECK(game_attempt_jolly(&g) == RES_OK);
    CHECK(game_undo_kind(&g) == GAME_UNDO_JOLLY);
    CHECK(game_undo(&g) == GAME_UNDO_JOLLY);
    CHECK(g.phase == PHASE_DRAW && !g.isJollyTurn && g.hasBottom &&
          g.bottom.id == 0 && g.pCount == 12);

    /* action failures return the negated RES_ERR_* code unchanged */
    blank_state(&g);
    g.isJollyTurn = true;
    before = g;
    CHECK(game_undo_kind(&g) == GAME_UNDO_JOLLY);
    CHECK(game_undo(&g) == -(int8_t)RES_ERR_JOLLY_UNDO);
    CHECK(same_game_state(&g, &before));

    /* new melds placed while unopened are cancelled through the same dispatch */
    blank_state(&g);
    add_hand_id(&g, 2); add_hand_id(&g, 3); add_hand_id(&g, 4);
    add_hand_id(&g, 45);                                      /* 8C keeps hand non-empty */
    ids[0] = 2; ids[1] = 3; ids[2] = 4;
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    CHECK(game_undo_kind(&g) == GAME_UNDO_MELDS);
    CHECK(game_undo(&g) == GAME_UNDO_MELDS);
    CHECK(g.meldCount == 0 && g.turnMeldCount == 0 && g.pCount == 4 &&
          g.turnPoints == 0 && !g.hasOpenedHuman);

    /* swaps block draw undo and are not undone by the unified operation */
    blank_state(&g);
    g.round = 3; g.phase = PHASE_DRAW; g.hasOpenedHuman = true;
    add_table_meld(&g, run, 3, true);
    add_hand_id(&g, 45);                                      /* 8C */
    g.discard[0] = CI(4); g.discardLen = 1;                   /* 6H */
    CHECK(game_draw_card(&g, true) == RES_OK);
    CHECK(game_attempt_joker_swap(&g, 0, 4) == RES_OK);
    CHECK(g.swappedJokerCount == 1 && g.discardCardUsed);
    before = g;
    CHECK(game_undo_kind(&g) == GAME_UNDO_NONE);
    CHECK(game_undo(&g) == 0);
    CHECK(same_game_state(&g, &before));
}

TEST(draw_and_discard_pile)
{
    GameState g;
    uint8_t i;
    Card top = C(0, 5, 0);                                       /* 7H */
    Card dis = C(1, 11, 0);                                      /* KS */
    Card h1[3] = {C(0, 2, 0), C(0, 3, 0), C(0, 4, 0)};          /* 4H 5H 6H */
    uint8_t ids[4];

    blank_state(&g);
    g.round = 2;
    g.phase = PHASE_DRAW;
    g.deckLen = 5;
    for (i = 0; i < 5; i++) { g.deck[i].id = (uint8_t)(10 + i); g.deck[i].rep = NO_REP; }
    g.discard[0] = top; g.discardLen = 1;
    CHECK(game_draw_card(&g, true) == RES_ERR_ROUND);
    CHECK(game_draw_card(&g, false) == RES_OK);
    CHECK(g.pCount == 1 && g.phase == PHASE_ACTION && g.deckLen == 4);
    CHECK(game_draw_card(&g, false) == RES_ERR_PHASE);
    CHECK(game_undo_draw(&g) == RES_ERR_CANNOT_UNDO);

    /* round 3: take discard, must use it, undo works before melding */
    blank_state(&g);
    g.round = 3;
    g.phase = PHASE_DRAW;
    g.hasOpenedHuman = true;      /* opened player taking from the discard pile */
    g.deckLen = 5;
    for (i = 0; i < 5; i++) { g.deck[i].id = (uint8_t)(10 + i); g.deck[i].rep = NO_REP; }
    g.discard[0] = top; g.discardLen = 1;
    for (i = 0; i < 3; i++) add_hand(&g, h1[i]);
    add_hand(&g, dis);
    CHECK(game_draw_card(&g, true) == RES_OK);
    CHECK(g.pCount == 5 && g.drawnFromDiscardId == top.id && g.discardLen == 0);
    CHECK(g.observed[top.id >> 3] & (1 << (top.id & 7)));
    CHECK(game_undo_draw(&g) == RES_OK);
    CHECK(g.pCount == 4 && g.phase == PHASE_DRAW && g.discardLen == 1 && g.discard[0].id == top.id);
    CHECK(!(g.observed[top.id >> 3] & (1 << (top.id & 7))));

    /* take again and use it in a meld */
    CHECK(game_draw_card(&g, true) == RES_OK);
    CHECK(game_attempt_meld(&g, ids_from(h1, 3, ids), 3) == RES_OK);
    CHECK(game_attempt_discard(&g, dis.id) == RES_ERR_MUST_MELD_DISCARD);
    ids[0] = top.id;
    CHECK(game_add_to_meld(&g, 0, ids, 1) == RES_OK);            /* 7H onto 4-5-6 */
    CHECK(g.drawnFromDiscardId == top.id && g.meldLen[0] == 4);
}

TEST(deck_reshuffle_when_empty)
{
    GameState g;
    uint8_t i;
    blank_state(&g);
    g.phase = PHASE_DRAW;
    g.deckLen = 0;
    g.discardLen = 3;
    for (i = 0; i < 3; i++) { g.discard[i].id = (uint8_t)(i * 15); g.discard[i].rep = NO_REP; }
    CHECK(game_draw_card(&g, false) == RES_OK);
    CHECK(g.pCount == 1 && g.deckLen == 2 && g.discardLen == 0);
    CHECK(total_cards(&g) == 3);
}

/* ============================================================
 *  CPU turn tests (mirrors GameState.test.ts / CpuDiscardPickup)
 * ============================================================ */

TEST(cpu_basic_turn)
{
    GameState g;
    blank_state(&g);
    g.round = 1;
    g.phase = PHASE_DRAW;
    g.turn = TURN_CPU;
    g.deckLen = 10;
    {
        uint8_t i;
        for (i = 0; i < 10; i++) { g.deck[i].id = (uint8_t)(20 + i); g.deck[i].rep = NO_REP; }
    }
    g.cHand[0] = C(0, 0, 0);
    g.cHand[1] = C(1, 7, 0);
    g.cCount = 2;
    game_cpu_turn(&g);
    CHECK(g.discardLen == 1);
    CHECK(g.turn == TURN_HUMAN && g.phase == PHASE_DRAW);
    CHECK(g.round == 2);
    CHECK(g.cCount == 2);       /* drew one, discarded one */
    CHECK(g.deckLen == 9);
    CHECK(g.lastWinner == WIN_NONE);
    CHECK(total_cards(&g) == 12);
}

TEST(cpu_win_last_card)
{
    GameState g;
    blank_state(&g);
    g.round = 3;
    g.phase = PHASE_ACTION;      /* draw fails, CPU goes straight to AI */
    g.turn = TURN_CPU;
    g.cHand[0] = C(0, 11, 0);
    g.cCount = 1;
    g.pCount = 4;
    g.difficulty = DIFF_HARD;
    game_cpu_turn(&g);
    CHECK(g.lastWinner == WIN_CPU);
    CHECK(g.lastScore == -4);
    CHECK(g.cCount == 0);
}

TEST(cpu_plays_melds_hard)
{
    GameState g;
    Card q = C(0, 10, 0), k = C(0, 11, 0), a = C(0, 12, 0);
    Card s1 = C(1, 11, 0), s2 = C(2, 11, 0), s3 = C(3, 11, 0);
    Card junk = C(3, 0, 0);
    blank_state(&g);
    g.round = 3;
    g.phase = PHASE_ACTION;
    g.turn = TURN_CPU;
    g.difficulty = DIFF_HARD;
    g.cHand[0] = q; g.cHand[1] = k; g.cHand[2] = a;
    g.cHand[3] = s1; g.cHand[4] = s2; g.cHand[5] = s3; g.cHand[6] = junk;
    g.cCount = 7;
    game_cpu_turn(&g);
    CHECK(g.meldCount >= 1);
    CHECK(g.hasOpenedCpu);
    CHECK(g.lastWinner == WIN_CPU);
    CHECK(total_cards(&g) == 7);
}

TEST(cpu_picks_up_discard_joker)
{
    GameState g;
    Card c2 = C(0, 0, 0), c3 = C(0, 1, 0), jk = JKR(0, 0);
    blank_state(&g);
    g.round = 3;
    g.phase = PHASE_DRAW;
    g.turn = TURN_CPU;
    g.difficulty = DIFF_HARD;
    g.hasOpenedCpu = true;
    g.cHand[0] = c2; g.cHand[1] = c3; g.cCount = 2;
    g.discard[0] = jk; g.discardLen = 1;
    g.deckLen = 5;
    {
        uint8_t i;
        for (i = 0; i < 5; i++) { g.deck[i].id = (uint8_t)(20 + i); g.deck[i].rep = NO_REP; }
    }
    game_cpu_turn(&g);
    CHECK(g.cpuTookDiscard == 1);
    /* the joker was either played in a meld or is still in hand */
    CHECK(g.meldCount >= 1 || game_find_in_hand(g.cHand, g.cCount, jk.id) != NO_CARD);
    CHECK(g.deckLen == 5);
}

TEST(cpu_draw_phase_low_rounds)
{
    /* rounds 1 and 2: CPU draws stock (never discard joker) and does not meld */
    GameState g;
    uint8_t i;
    blank_state(&g);
    g.round = 2;
    g.phase = PHASE_DRAW;
    g.turn = TURN_CPU;
    g.difficulty = DIFF_HARD;
    g.cHand[0] = C(0, 10, 0); g.cHand[1] = C(0, 11, 0); g.cHand[2] = C(0, 12, 0);
    g.cCount = 3;
    g.discard[0] = JKR(0, 0); g.discardLen = 1;
    g.deckLen = 6;
    for (i = 0; i < 6; i++) { g.deck[i].id = (uint8_t)(20 + i); g.deck[i].rep = NO_REP; }
    game_cpu_turn(&g);
    CHECK(g.cpuTookDiscard == 0);
    CHECK(g.meldCount == 0);
    CHECK(g.round == 3);
    CHECK(g.deckLen == 5);
    CHECK(g.discardLen == 2 && g.discard[0].id == JKR(0, 0).id);
}

/* ============================================================
 *  AI tests (mirrors tests/AI.test.ts)
 * ============================================================ */

static void setup_ai_state(GameState *g, const Card *hand, uint8_t n, bool opened, uint8_t diff)
{
    uint8_t i;
    blank_state(g);
    for (i = 0; i < n; i++) g->cHand[i] = hand[i];
    g->cCount = n;
    g->hasOpenedCpu = opened;
    g->difficulty = diff;
    g->pCount = 10;
}

TEST(ai_finds_basic_melds)
{
    AiMove mv;
    GameState g;
    Card set3[] = {C(0, 3, 0), C(2, 3, 0), C(3, 3, 0)};
    Card set4[] = {C(0, 3, 0), C(2, 3, 0), C(3, 3, 0), C(1, 3, 0)};
    Card run3[] = {C(0, 3, 0), C(0, 4, 0), C(0, 5, 0)};

    setup_ai_state(&g, set3, 3, true, DIFF_HARD);
    ai_cpu_move(&g, &mv);
    CHECK(mv.meldCount == 1 && mv.meldLen[0] == 3);

    setup_ai_state(&g, set4, 4, true, DIFF_HARD);
    ai_cpu_move(&g, &mv);
    CHECK(mv.meldCount == 1 && mv.meldLen[0] == 4);

    setup_ai_state(&g, run3, 3, true, DIFF_HARD);
    ai_cpu_move(&g, &mv);
    CHECK(mv.meldCount == 1 && mv.meldLen[0] == 3);
}

TEST(ai_discard_hard_rules)
{
    AiMove mv;
    GameState g;
    Card table[] = {C(0, 2, 0), C(0, 3, 0), C(0, 4, 0)};        /* 4H 5H 6H */
    Card h1[] = {C(0, 5, 0), C(1, 11, 0)};                       /* 7H, KS */
    Card h2[] = {C(0, 0, 0), C(1, 11, 0)};                       /* 2H, KS */

    setup_ai_state(&g, h1, 2, true, DIFF_HARD);
    add_table_meld(&g, table, 3, true);
    g.pCount = 1;                                                 /* opponent about to win */
    ai_cpu_move(&g, &mv);
    CHECK(mv.hasDiscard && mv.discard.id == h1[1].id);           /* must keep 7H */

    setup_ai_state(&g, h2, 2, true, DIFF_HARD);
    g.pCount = 10;
    ai_cpu_move(&g, &mv);
    CHECK(mv.hasDiscard && card_rank(&mv.discard) == RANK_KING && card_suit(&mv.discard) == SUIT_SPADES);
}

TEST(ai_opening_constraints)
{
    AiMove mv;
    GameState g;
    Card low[] = {C(0, 0, 0), C(0, 1, 0), C(0, 2, 0)};          /* 2H 3H 4H = 9 */
    Card open[] = {C(0, 10, 0), C(0, 11, 0), C(0, 12, 0),         /* QH KH AH = 30 pure */
                   C(1, 11, 0), C(2, 11, 0), C(3, 11, 0)};        /* KS KD KC = 30 */

    setup_ai_state(&g, low, 3, false, DIFF_HARD);
    ai_cpu_move(&g, &mv);
    CHECK(mv.meldCount == 0);

    setup_ai_state(&g, open, 6, false, DIFF_HARD);
    ai_cpu_move(&g, &mv);
    CHECK(mv.meldCount >= 1);
}

TEST(ai_easy_limits)
{
    AiMove mv;
    GameState g;
    Card set3[] = {C(0, 3, 0), C(2, 3, 0), C(3, 3, 0)};
    Card run3[] = {C(0, 3, 0), C(0, 4, 0), C(0, 5, 0)};
    Card hand[6];
    uint8_t i;
    for (i = 0; i < 3; i++) { hand[i] = set3[i]; hand[i + 3] = run3[i]; }
    setup_ai_state(&g, hand, 6, true, DIFF_EASY);
    ai_cpu_move(&g, &mv);
    CHECK(mv.meldCount == 1);        /* easy plays only one meld at a time */
}

/* ============================================================
 *  Additional game-logic regression tests
 * ============================================================ */

TEST(cards_model_and_sorting)
{
    int i;
    for (i = 0; i < NUM_CARDS; i++) {
        uint8_t id = (uint8_t)i;
        uint8_t code = card_code_of_id(id);
        CHECK(code == (uint8_t)(i < 54 ? i : i - 54));
        CHECK(card_id_is_joker(id) == (code >= 52));
        if (code < 52) {
            CHECK(code == suit_rank_code(code_suit(code), code_rank(code)));
            CHECK(card_code_of_id((uint8_t)(id + 54)) == code || i + 54 >= NUM_CARDS);
        }
    }
    CHECK(card_id_is_joker(52) && card_id_is_joker(53));
    CHECK(card_id_is_joker(106) && card_id_is_joker(107));
    CHECK(!card_id_is_joker(51) && !card_id_is_joker(105));
    CHECK(!card_id_is_joker(54));                              /* 2H of the second deck */
    CHECK(code_suit(0) == SUIT_HEARTS && code_suit(12) == SUIT_HEARTS);
    CHECK(code_suit(13) == SUIT_SPADES && code_suit(25) == SUIT_SPADES);
    CHECK(code_suit(26) == SUIT_DIAMONDS && code_suit(38) == SUIT_DIAMONDS);
    CHECK(code_suit(39) == SUIT_CLUBS && code_suit(51) == SUIT_CLUBS);
    CHECK(code_rank(0) == 0 && code_rank(12) == 12 && code_rank(13) == 0 && code_rank(51) == 12);

    /* values: 2..10 face value, J/Q/K/A = 10 static (A = 1 only as ace-low) */
    for (i = 0; i <= 8; i++) {
        CHECK(card_value(suit_rank_code(SUIT_HEARTS, (uint8_t)i)) == (uint8_t)(i + 2));
    }
    for (i = 9; i <= 12; i++) {
        CHECK(card_value(suit_rank_code(SUIT_SPADES, (uint8_t)i)) == 10);
    }
    CHECK(card_value(52) == 0 && card_value(107) == 0);
    CHECK(rank_value(RANK_ACE, false) == 10 && rank_value(RANK_ACE, true) == 1);
    CHECK(rank_value(RANK_KING, false) == 10 && rank_value(RANK_QUEEN, true) == 10);
    CHECK(rank_value(RANK_TWO, true) == 2 && rank_value(RANK_TEN, false) == 10);

    {
        Card hand[] = {
            CI(suit_rank_code(SUIT_CLUBS, RANK_TWO)),
            CI(suit_rank_code(SUIT_HEARTS, RANK_ACE)),
            CI(52),
            CI(suit_rank_code(SUIT_SPADES, 3)),                 /* 5S */
            CI(suit_rank_code(SUIT_DIAMONDS, 1)),               /* 3D */
            CI(106),
            CI(suit_rank_code(SUIT_HEARTS, RANK_TWO)),
            CI(suit_rank_code(SUIT_CLUBS, RANK_ACE))
        };
        static const uint8_t expected[8] = { 52, 106, 0, 12, 16, 27, 39, 51 };
        uint8_t k;
        CHECK(card_order(&hand[2]) == 99);
        CHECK(card_suit(&hand[3]) == SUIT_SPADES && card_rank(&hand[3]) == 3);
        sort_hand(hand, 8);
        for (k = 0; k < 8; k++) CHECK(hand[k].id == expected[k]);
    }
}

TEST(hand_sort_alternates_suit_colors)
{
    /* All four suits keep red/black alternation H,S,D,C; when one suit is
     * missing, swap the adjacent same-colour pair so the present suits still
     * alternate: H,D,C -> H,C,D and H,S,C -> S,H,C. Jokers stay first. */
    {
        Card h[] = { C(SUIT_DIAMONDS, 11, 0), C(SUIT_HEARTS, RANK_TWO, 0),
                     C(SUIT_CLUBS, 7, 0), C(SUIT_HEARTS, RANK_ACE, 0),
                     C(SUIT_DIAMONDS, 3, 0), C(SUIT_CLUBS, RANK_TWO, 0),
                     C(SUIT_CLUBS, RANK_ACE, 0) };
        static const uint8_t want[7] = { 0, 12, 39, 46, 51, 29, 37 };
        uint8_t k;
        CHECK(sort_hand(h, 7) == 1);
        for (k = 0; k < 7; k++) CHECK(h[k].id == want[k]);
        CHECK(sort_hand(h, 7) == 0);
    }
    {
        Card h[] = { C(SUIT_CLUBS, 4, 0), C(SUIT_SPADES, 8, 0),
                     C(SUIT_HEARTS, 2, 0), C(SUIT_SPADES, 0, 0),
                     C(SUIT_CLUBS, 0, 0), C(SUIT_HEARTS, 11, 0) };
        static const uint8_t want[6] = { 13, 21, 2, 11, 39, 43 };
        uint8_t k;
        sort_hand(h, 6);
        for (k = 0; k < 6; k++) CHECK(h[k].id == want[k]);
    }
    {
        Card h[] = { C(SUIT_DIAMONDS, 5, 0), JKR(0, 0), C(SUIT_DIAMONDS, 1, 0),
                     JKR(1, 0), C(SUIT_HEARTS, 4, 0), C(SUIT_HEARTS, 0, 0) };
        static const uint8_t want[6] = { 52, 106, 0, 4, 27, 31 };
        uint8_t k;
        sort_hand(h, 6);
        for (k = 0; k < 6; k++) CHECK(h[k].id == want[k]);
    }
}

TEST(init_defaults_and_joker_hunt)
{
    GameState g;
    uint8_t seen[NUM_CARDS];
    int i;

    /* plain init matches the sibling defaults */
    game_init(&g);
    CHECK(g.difficulty == DIFF_MEDIUM);
    CHECK(g.pCount == 13 && g.cCount == 12 && g.deckLen == 82);
    CHECK(g.hasBottom && g.round == 1 && g.turn == TURN_HUMAN && g.phase == PHASE_ACTION);

    /* Deterministic Fisher-Yates stream that leaves jokers 107 and 106 at
     * deck[0..1] and moves joker 53 to deck[2]; all other steps pick j = i. */
    rng_force_clear();
    for (i = 107; i >= 1; i--) {
        uint8_t v = (uint8_t)i;
        if (i == 107) v = 0;
        else if (i == 106) v = 1;
        else if (i == 53) v = 2;
        rng_force(v);
    }
    game_init(&g);
    CHECK(rng_forced_head == rng_forced_tail);
    CHECK(rng_forced_tail == 107);
    CHECK(g.pCount == 13 && g.cCount == 12 && g.hasBottom && g.deckLen == 82);
    CHECK(g.bottom.id == 3);                                   /* first non-joker card after the hunt */
    CHECK(card_is_joker(&g.pHand[0]) && g.pHand[0].id == 53);
    CHECK(card_is_joker(&g.pHand[1]) && g.pHand[1].id == 106);
    CHECK(card_is_joker(&g.pHand[2]) && g.pHand[2].id == 107);
    CHECK(g.pHand[0].rep == NO_REP && g.bottom.rep == NO_REP);
    memset(seen, 0, sizeof(seen));
    for (i = 0; i < g.deckLen; i++) seen[g.deck[i].id]++;
    for (i = 0; i < g.pCount; i++) seen[g.pHand[i].id]++;
    for (i = 0; i < g.cCount; i++) seen[g.cHand[i].id]++;
    seen[g.bottom.id]++;
    for (i = 0; i < NUM_CARDS; i++) CHECK(seen[i] == 1);
    for (i = 1; i < g.pCount; i++) {
        int k1 = card_is_joker(&g.pHand[i - 1]) ? -1 : card_suit(&g.pHand[i - 1]);
        int k2 = card_is_joker(&g.pHand[i]) ? -1 : card_suit(&g.pHand[i]);
        CHECK(k1 < k2 || (k1 == k2 && card_order(&g.pHand[i - 1]) <= card_order(&g.pHand[i])));
    }
    rng_force_clear();
}

TEST(rules_edge_cases)
{
    Card allj[] = { JKR(0, 0), JKR(0, 1), JKR(1, 0) };
    Card five[] = { C(0, 3, 0), C(1, 3, 0), C(2, 3, 0), C(3, 3, 0), C(0, 3, 1) };
    Card dups[] = { C(0, 3, 0), C(0, 3, 1), C(2, 3, 0) };
    Card wrap[] = { C(0, 11, 0), C(0, 12, 0), C(0, 0, 0) };
    Card adj[] = { C(0, 2, 0), JKR(0, 0), JKR(0, 1), C(0, 5, 0) };
    MeldInfo v;

    CHECK(!rules_validate(allj, 0).valid);
    CHECK(!rules_validate(allj, 2).valid);
    CHECK(!rules_validate(allj, 3).valid);                     /* all jokers */
    CHECK(!rules_validate(five, 5).valid);                     /* set > 4 */
    CHECK(!rules_validate(dups, 3).valid);                     /* duplicate suit in set */
    CHECK(!rules_validate(wrap, 3).valid);                     /* K-A-2 doesn't wrap */
    CHECK(!rules_validate(adj, 4).valid);                      /* adjacent jokers */

    /* 4-card set with two jokers: missing suits D and C assigned in order */
    {
        Card sj[] = { C(0, 7, 0), C(1, 7, 0), JKR(0, 0), JKR(0, 1) };  /* 9H 9S JK JK */
        v = rules_validate(sj, 4);
        CHECK(v.valid && v.type == MELD_SET && !v.pure && v.points == 36);
        rules_organize(sj, 4);
        CHECK(sj[0].id == suit_rank_code(SUIT_HEARTS, 7));
        CHECK(sj[1].id == suit_rank_code(SUIT_SPADES, 7));
        CHECK(card_is_joker(&sj[2]) && sj[2].rep == suit_rank_code(SUIT_DIAMONDS, 7));
        CHECK(card_is_joker(&sj[3]) && sj[3].rep == suit_rank_code(SUIT_CLUBS, 7));
        CHECK(rules_validate(sj, 4).valid);
    }
    /* conflicting joker rep is cleared, then reassigned to the missing suit */
    {
        Card cs[] = { C(0, 3, 0), C(1, 3, 0), JKR(0, 0) };     /* 5H 5S JK */
        cs[2].rep = suit_rank_code(SUIT_HEARTS, 3);            /* stale: claims 5H */
        rules_organize(cs, 3);
        CHECK(card_is_joker(&cs[2]) && cs[2].rep == suit_rank_code(SUIT_DIAMONDS, 3));
        CHECK(rules_validate(cs, 3).valid);
    }
    /* a gap resets stale reps and fills the middle */
    {
        Card gr[] = { C(0, 2, 0), C(0, 4, 0), JKR(0, 0) };     /* 4H 6H JK */
        gr[2].rep = suit_rank_code(SUIT_HEARTS, 12);           /* stale ace claim */
        rules_organize(gr, 3);
        CHECK(gr[0].id == C(0, 2, 0).id);
        CHECK(card_is_joker(&gr[1]) && gr[1].rep == suit_rank_code(SUIT_HEARTS, 3));
        CHECK(gr[2].id == C(0, 4, 0).id);
    }
    /* long pure runs (and that Ace scores 10 when high) */
    {
        Card run12[12], run13[13];
        uint8_t k;
        for (k = 0; k < 12; k++) run12[k] = C(SUIT_HEARTS, k, 0);       /* 2..K */
        v = rules_validate(run12, 12);
        CHECK(v.valid && v.type == MELD_RUN && v.pure && v.points == 84);
        for (k = 0; k < 13; k++) run13[k] = C(SUIT_HEARTS, k, 0);       /* 2..A */
        v = rules_validate(run13, 13);
        CHECK(v.valid && v.type == MELD_RUN && v.pure && v.points == 94);
    }
}

TEST(rules_organize_stale_jokers_and_high_ace)
{
    /* 4C 5C + two jokers that still claim the old set cards 5H/5D:
     * adding 4C to a set of 5s+2jokers makes this a clubs run; organizer
     * must recompute both joker reps to the same suit instead of keeping
     * duplicate stale ranks (which displayed 4,5,5,5). */
    Card r[] = { C(3, 2, 0), C(3, 3, 0), JKR(0, 0), JKR(0, 1) };
    r[2].rep = suit_rank_code(SUIT_HEARTS, 3);
    r[3].rep = suit_rank_code(SUIT_DIAMONDS, 3);
    CHECK(rules_validate(r, 4).valid);
    rules_organize(r, 4);
    CHECK(rules_validate(r, 4).valid);
    CHECK(rules_validate(r, 4).type == MELD_RUN);
    CHECK(card_is_joker(&r[0]) && r[0].rep == suit_rank_code(SUIT_CLUBS, 1));
    CHECK(!card_is_joker(&r[1]) && card_rank(&r[1]) == 2);
    CHECK(!card_is_joker(&r[2]) && card_rank(&r[2]) == 3);
    CHECK(card_is_joker(&r[3]) && r[3].rep == suit_rank_code(SUIT_CLUBS, 4));

    /* stale ace claim on 3H 4H + joker is recomputed to 5H */
    Card a[] = { C(0, 1, 0), C(0, 2, 0), JKR(0, 0) };
    a[2].rep = suit_rank_code(SUIT_HEARTS, RANK_ACE);
    CHECK(rules_validate(a, 3).valid);
    rules_organize(a, 3);
    CHECK(card_is_joker(&a[2]) && a[2].rep == suit_rank_code(SUIT_HEARTS, 3));

    /* adding 4C to a table set of 5C + two jokers can no longer reinterpret
     * the set as a run and move both table jokers; the addition is rejected
     * and the canonical set stays untouched. */
    {
        GameState g, before;
        Card set[] = { C(3, 3, 0), JKR(0, 0), JKR(0, 1) };
        Card add = C(3, 2, 0);
        uint8_t ids[1];
        blank_state(&g);
        g.hasOpenedHuman = true;
        add_table_meld(&g, set, 3, true);
        CHECK(meld_canonical(g.melds[0], 3));
        CHECK(rules_validate(g.melds[0], 3).type == MELD_SET);
        add_hand(&g, add);
        before = g;
        ids[0] = add.id;
        CHECK(game_add_to_meld(&g, 0, ids, 1) == RES_ERR_CANNOT_ADD);
        CHECK(same_game_state(&g, &before));
        CHECK(g.meldLen[0] == 3);
        CHECK(meld_canonical(g.melds[0], 3));
    }

    /* a high run 3..A must stay in high order, not be misread as ace-low
     * (which previously placed A first and dropped the missing 2 gap). */
    {
        Card h[12];
        uint8_t i;
        for (i = 0; i < 12; i++) h[i] = C(0, (uint8_t)(i + 1), 0); /* 3H..AH */
        CHECK(rules_validate(h, 12).valid && rules_validate(h, 12).pure);
        rules_organize(h, 12);
        for (i = 0; i < 12; i++) {
            CHECK(!card_is_joker(&h[i]) && card_rank(&h[i]) == (uint8_t)(i + 1));
        }
    }
}

TEST(rules_fourteen_card_run)
{
    Card run[15];
    GameState g;
    uint8_t ids[1];
    uint8_t i;
    MeldInfo v;

    /* a 13-card natural run A..K plus one joker is legal (zoliky-95 parity);
     * rules_organize appends the joker as a duplicate ace (rep = ace of hearts) */
    for (i = 0; i < 13; i++) run[i] = C(SUIT_HEARTS, i, 0);       /* 2..A hearts */
    run[13] = JKR(0, 0);
    v = rules_validate(run, 14);
    CHECK(v.valid && v.type == MELD_RUN && !v.pure && v.points == 86);
    rules_organize(run, 14);
    CHECK(!card_is_joker(&run[0]) && card_rank(&run[0]) == RANK_ACE);
    for (i = 1; i < 13; i++) {
        CHECK(!card_is_joker(&run[i]) && card_rank(&run[i]) == (uint8_t)(i - 1));
    }
    CHECK(card_is_joker(&run[13]) &&
          run[13].rep == suit_rank_code(SUIT_HEARTS, RANK_ACE));
    CHECK(rules_validate(run, 14).valid);

    /* 15 cards (13 natural + 2 jokers) stay illegal, so 14 is the max run */
    run[13] = JKR(0, 0);
    run[14] = JKR(0, 1);
    CHECK(!rules_validate(run, 15).valid);

    /* reachable in play: adding the joker extends an existing 13-card run */
    blank_state(&g);
    g.hasOpenedHuman = true;
    add_table_meld(&g, run, 13, true);
    add_hand(&g, run[13]);
    ids[0] = run[13].id;
    CHECK(game_add_to_meld(&g, 0, ids, 1) == RES_OK);
    CHECK(g.meldLen[0] == 14);
    CHECK(card_is_joker(&g.melds[0][13]) &&
          g.melds[0][13].rep == suit_rank_code(SUIT_HEARTS, RANK_ACE));
}

TEST(opening_add_gate)
{
    GameState g;
    Card table2s[] = { C(1, 0, 0), C(1, 1, 0), C(1, 2, 0) };  /* 2S 3S 4S */
    Card table8s[] = { C(1, 6, 0), C(1, 7, 0), C(1, 8, 0) };  /* 8S 9S 10S */
    uint8_t ids[4];
    uint8_t one;

    /* < 36 points with a pure run: cannot add to a pre-existing meld */
    blank_state(&g);
    add_table_meld(&g, table2s, 3, true);
    add_hand_id(&g, 10); add_hand_id(&g, 11); add_hand_id(&g, 12);   /* QH KH AH */
    add_hand_id(&g, 16);                                             /* 5S fits meld 0 */
    ids[0] = 10; ids[1] = 11; ids[2] = 12;
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    CHECK(g.turnPoints == 30 && g.hasOpenedHuman == false);
    one = 16;
    CHECK(game_add_to_meld(&g, 0, &one, 1) == RES_ERR_NEED_36);
    CHECK(g.meldLen[0] == 3 && game_find_in_hand(g.pHand, g.pCount, 16) != NO_CARD);

    /* 36+ points but no pure run: still cannot add to an old meld */
    blank_state(&g);
    add_table_meld(&g, table8s, 3, true);
    add_hand_id(&g, 10); add_hand_id(&g, 11); add_hand_id(&g, 52);   /* QH KH Joker */
    add_hand_id(&g, 26); add_hand_id(&g, 39); add_hand_id(&g, 13);   /* 2D 2C 2S */
    add_hand_id(&g, 22);                                             /* JS fits meld 0 */
    ids[0] = 10; ids[1] = 11; ids[2] = 52;
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    ids[0] = 26; ids[1] = 39; ids[2] = 13;
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    CHECK(g.turnPoints == 36 && !game_has_pure_run_this_turn(&g) && !g.hasOpenedHuman);
    one = 22;
    CHECK(game_add_to_meld(&g, 0, &one, 1) == RES_ERR_NEED_PURE_RUN);
    CHECK(g.meldLen[0] == 3);

    /* 36+ points and a pure run in the same turn: adding to an old meld works
     * and its static card value is added to turnPoints (J = 10). */
    blank_state(&g);
    add_table_meld(&g, table8s, 3, true);
    add_hand_id(&g, 10); add_hand_id(&g, 11); add_hand_id(&g, 12);   /* QH KH AH = 30 */
    add_hand_id(&g, 26); add_hand_id(&g, 39); add_hand_id(&g, 13);   /* 2D 2C 2S = 6 */
    add_hand_id(&g, 22);                                             /* JS = 10 */
    add_hand_id(&g, 29); add_hand_id(&g, 30);                        /* 5D, 6D junk */
    ids[0] = 10; ids[1] = 11; ids[2] = 12;
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    ids[0] = 26; ids[1] = 39; ids[2] = 13;
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    CHECK(g.turnPoints == 36);
    one = 22;
    CHECK(game_add_to_meld(&g, 0, &one, 1) == RES_OK);
    CHECK(g.meldLen[0] == 4 && g.turnPoints == 46 && g.pCount == 2);
    CHECK(g.hasOpenedHuman == false);
    CHECK(game_attempt_discard(&g, 29) == RES_OK);
    CHECK(g.hasOpenedHuman && g.lastWinner == WIN_NONE);
    CHECK(g.turn == TURN_CPU && g.phase == PHASE_DRAW && g.pCount == 1 && g.pHand[0].id == 30);
    CHECK(g.turnMeldCount == 0 && g.turnAddCount == 0);
}

TEST(opening_add_to_created_meld_points)
{
    GameState g;
    uint8_t ids[8];
    uint8_t k;

    blank_state(&g);
    for (k = 0; k < 8; k++) add_hand_id(&g, k);                /* 2H..9H */
    add_hand_id(&g, 24);                                       /* KS */
    add_hand_id(&g, 39);                                       /* 2C */
    ids[0] = 0; ids[1] = 1; ids[2] = 2;                        /* 2H 3H 4H = 9 pts */
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    CHECK(g.turnPoints == 9 && g.meldCount == 1 && g.meldLen[0] == 3 && g.pCount == 7);
    CHECK(g.turnMeldCount == 1 && g.turnAddCount == 0);

    /* adding 5H..9H to the meld created this turn is allowed while unopened
     * and recalculates the full meld points: 2..9H = 44 */
    ids[0] = 3; ids[1] = 4; ids[2] = 5; ids[3] = 6; ids[4] = 7;
    CHECK(game_add_to_meld(&g, 0, ids, 5) == RES_OK);
    CHECK(g.meldLen[0] == 8 && g.turnPoints == 44 && g.pCount == 2);
    CHECK(g.turnAddCount == 0 && !g.hasOpenedHuman);
    CHECK(game_attempt_discard(&g, 24) == RES_OK);
    CHECK(g.hasOpenedHuman && g.lastWinner == WIN_NONE);
    CHECK(g.turn == TURN_CPU && g.phase == PHASE_DRAW);
    CHECK(g.pCount == 1 && g.pHand[0].id == 39);
    CHECK(g.turnMeldCount == 0 && g.turnPoints == 0);
}

TEST(turn_adds_points_and_cancel_mixed)
{
    GameState g;
    Card aces[] = { C(0, 12, 0), C(1, 12, 0), C(2, 12, 0) };  /* AH AS AD */
    uint8_t ids[8];

    blank_state(&g);
    g.hasOpenedHuman = true;
    add_table_meld(&g, aces, 3, true);                         /* meld 0: old set of Aces */
    add_hand_id(&g, 51);                                       /* AC: +10 as an addition */
    add_hand_id(&g, 2); add_hand_id(&g, 3); add_hand_id(&g, 4);    /* 4H 5H 6H */
    add_hand_id(&g, 5); add_hand_id(&g, 6);                    /* 7H 8H */
    add_hand_id(&g, 37);                                       /* KD junk */

    ids[0] = 2; ids[1] = 3; ids[2] = 4;
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);            /* meld 1 new: 15 pts */
    CHECK(g.turnPoints == 15 && g.turnMeldCount == 1 && g.pCount == 4);

    /* add AC to the old meld: turnPoints counts the added card's static value
     * (10), not the whole old meld's 40 points */
    ids[0] = 51;
    CHECK(game_add_to_meld(&g, 0, ids, 1) == RES_OK);
    CHECK(g.meldLen[0] == 4 && g.meldCount == 2);
    CHECK(g.turnAddCount == 1 && g.addCardCount == 1 && g.turnAdds[0].meldIndex == 0);
    CHECK(g.turnAdds[0].count == 1 && g.addCards[0].id == 51);
    CHECK(g.turnPoints == 25 && g.pCount == 3);

    /* extend the new meld (not an addition): full meld is recalculated: 30 */
    ids[0] = 5; ids[1] = 6;
    CHECK(game_add_to_meld(&g, 1, ids, 2) == RES_OK);
    CHECK(g.meldLen[1] == 5 && g.turnAddCount == 1);
    CHECK(g.turnPoints == 40 && g.pCount == 1);
    CHECK(rules_validate(g.melds[0], 4).valid && rules_validate(g.melds[1], 5).valid);

    /* cancelling reverts old-meld additions and new melds, newest first */
    game_cancel_turn_melds(&g);
    CHECK(g.meldCount == 1 && g.meldLen[0] == 3);
    CHECK(g.turnMeldCount == 0 && g.turnAddCount == 0 && g.addCardCount == 0 && g.turnPoints == 0);
    CHECK(g.pCount == 7 && g.hasOpenedHuman);
    CHECK(game_find_in_hand(g.pHand, g.pCount, 51) != NO_CARD);
    CHECK(game_find_in_hand(g.pHand, g.pCount, 2) != NO_CARD);
    CHECK(game_find_in_hand(g.pHand, g.pCount, 6) != NO_CARD);
    CHECK(game_find_in_hand(g.pHand, g.pCount, 37) != NO_CARD);
    CHECK(rules_validate(g.melds[0], g.meldLen[0]).valid);
    {
        uint8_t k;
        int cnt = 0;
        for (k = 0; k < g.pCount; k++) {
            CHECK(g.pHand[k].rep == NO_REP);
            if (g.pHand[k].id == 51) cnt++;
        }
        CHECK(cnt == 1);
        for (k = 0; k < g.meldLen[0]; k++) CHECK(g.melds[0][k].id != 51);
    }
}

TEST(cancel_addition_restores_joker_rep)
{
    GameState g;
    Card table[] = { C(0, 2, 0), C(2, 2, 0), JKR(0, 0) };     /* 4H 4D joker(4C) */
    uint8_t ids[5];
    uint8_t i, jidx = NO_CARD;

    blank_state(&g);
    add_table_meld(&g, table, 3, true);
    CHECK(g.meldLen[0] == 3 && meld_canonical(g.melds[0], 3));
    for (i = 0; i < g.meldLen[0]; i++) {
        if (card_is_joker(&g.melds[0][i])) jidx = i;
    }
    CHECK(jidx != NO_CARD &&
          g.melds[0][jidx].rep == suit_rank_code(SUIT_CLUBS, 2));  /* 4C */

    /* Unopened human opening turn: pure 9C-10C-JC-QC-KC opens the gate;
     * adding the matching 4C completes the 3-card set and moves the joker
     * to the missing fourth suit (4S). */
    for (i = 46; i <= 50; i++) add_hand_id(&g, i);
    add_hand_id(&g, 41);                                      /* 4C */
    add_hand_id(&g, 37);                                      /* KD junk */
    ids[0] = 46; ids[1] = 47; ids[2] = 48; ids[3] = 49; ids[4] = 50;
    CHECK(game_attempt_meld(&g, ids, 5) == RES_OK);
    CHECK(g.turnPoints == 49 && !g.hasOpenedHuman);
    ids[0] = 41;
    CHECK(game_add_to_meld(&g, 0, ids, 1) == RES_OK);
    CHECK(g.meldLen[0] == 4 && meld_canonical(g.melds[0], 4));
    jidx = NO_CARD;
    for (i = 0; i < g.meldLen[0]; i++) {
        if (card_is_joker(&g.melds[0][i])) jidx = i;
    }
    CHECK(jidx != NO_CARD &&
          g.melds[0][jidx].rep == suit_rank_code(SUIT_SPADES, 2)); /* 4S */

    /* Undo must rebuild the remaining 4H 4D + joker from natural cards and
     * restore the original 4C representation (not keep the stale 4S). */
    CHECK(game_undo_kind(&g) == GAME_UNDO_MELDS);
    CHECK(game_undo(&g) == GAME_UNDO_MELDS);
    CHECK(g.meldCount == 1 && g.meldLen[0] == 3);
    CHECK(g.melds[0][0].id == table[0].id &&
          g.melds[0][1].id == table[1].id);
    jidx = NO_CARD;
    for (i = 0; i < g.meldLen[0]; i++) {
        if (card_is_joker(&g.melds[0][i])) jidx = i;
    }
    CHECK(jidx != NO_CARD &&
          g.melds[0][jidx].rep == suit_rank_code(SUIT_CLUBS, 2));  /* 4C */
    CHECK(meld_canonical(g.melds[0], 3));
    CHECK(game_find_in_hand(g.pHand, g.pCount, 41) != NO_CARD);
    CHECK(game_find_in_hand(g.pHand, g.pCount, 46) != NO_CARD);
}

TEST(run_joker_pin_blocks_shifted_add)
{
    GameState g, before;
    Card run[] = { C(SUIT_HEARTS, 6, 0), C(SUIT_HEARTS, 7, 0),
                   C(SUIT_HEARTS, 8, 0), C(SUIT_HEARTS, 9, 0), JKR(0, 0) };
    Card six = C(SUIT_HEARTS, 4, 0);      /* 6H */
    Card seven = C(SUIT_HEARTS, 5, 0);    /* 7H */
    uint8_t ids[2];

    blank_state(&g);
    g.hasOpenedHuman = true;
    add_table_meld(&g, run, 5, true);
    CHECK(g.meldLen[0] == 5 && meld_canonical(g.melds[0], 5));
    CHECK(card_is_joker(&g.melds[0][4]) &&
          g.melds[0][4].rep == suit_rank_code(SUIT_HEARTS, 10)); /* QH ghost */
    add_hand(&g, six);
    add_hand(&g, seven);
    before = g;

    /* 6H would only fit by moving the table joker from QH to 7H; reject. */
    ids[0] = six.id;
    CHECK(game_find_add_meld(&g, six.id) == NO_CARD);
    CHECK(game_add_to_meld(&g, 0, ids, 1) == RES_ERR_CANNOT_ADD);
    CHECK(same_game_state(&g, &before));

    /* 7H extends the run without changing the ghost QH. */
    ids[0] = seven.id;
    CHECK(game_find_add_meld(&g, seven.id) == 0);
    CHECK(game_add_to_meld(&g, 0, ids, 1) == RES_OK);
    CHECK(g.meldLen[0] == 6 && meld_canonical(g.melds[0], 6));
    CHECK(card_is_joker(&g.melds[0][5]) &&
          g.melds[0][5].rep == suit_rank_code(SUIT_HEARTS, 10)); /* QH ghost */

    /* Adding 6H + 7H together is legal and still keeps the pinned QH. */
    blank_state(&g);
    g.hasOpenedHuman = true;
    add_table_meld(&g, run, 5, true);
    add_hand(&g, six);
    add_hand(&g, seven);
    ids[0] = six.id; ids[1] = seven.id;
    CHECK(game_add_to_meld(&g, 0, ids, 2) == RES_OK);
    CHECK(g.meldLen[0] == 7 && meld_canonical(g.melds[0], 7));
    CHECK(card_is_joker(&g.melds[0][6]) &&
          g.melds[0][6].rep == suit_rank_code(SUIT_HEARTS, 10)); /* QH ghost */
}

TEST(joker_swap_errors)
{
    GameState g, before, g2, gs;
    Card run[] = { C(0, 2, 0), C(0, 3, 0), JKR(0, 0) };       /* 4H 5H JK(6H) */
    Card runs[] = { C(1, 0, 0), C(1, 1, 0), C(1, 2, 0) };     /* 2S 3S 4S */
    Card set3[] = { C(0, 2, 0), C(2, 2, 0), JKR(0, 0) };      /* 4H 4D JK(4C) */
    Card nojc[] = { C(3, 2, 0), C(3, 3, 0), JKR(0, 0) };      /* 4C 5C JK, rep left unset */
    uint8_t one, four;

    blank_state(&g);
    add_table_meld(&g, run, 3, true);                          /* meld 0 */
    add_table_meld(&g, runs, 3, true);                         /* meld 1 */
    CHECK(g.melds[0][2].rep == suit_rank_code(SUIT_HEARTS, 4));
    add_hand_id(&g, 4);                                        /* 6H matches */
    add_hand_id(&g, 5);                                        /* 7H wrong card */
    add_hand_id(&g, 45); add_hand_id(&g, 46);                  /* 8C 9C for the joker */
    add_hand_id(&g, 37);                                       /* KD junk */

    before = g;
    CHECK(game_attempt_joker_swap(&g, 0, 4) == RES_ERR_MUST_OPEN_SWAP);
    CHECK(same_game_state(&g, &before));
    g.hasOpenedHuman = true;
    before = g;
    CHECK(game_attempt_joker_swap(&g, 9, 4) == RES_ERR_MELD_INDEX);
    CHECK(same_game_state(&g, &before));
    CHECK(game_attempt_joker_swap(&g, 1, 4) == RES_ERR_NO_JOKER);
    CHECK(same_game_state(&g, &before));
    CHECK(game_attempt_joker_swap(&g, 0, 99) == RES_ERR_CARD_NOT_IN_HAND);
    CHECK(same_game_state(&g, &before));
    CHECK(game_attempt_joker_swap(&g, 0, 5) == RES_ERR_SWAP_MISMATCH);
    CHECK(same_game_state(&g, &before));

    /* joker without a representation */
    blank_state(&g2);
    g2.hasOpenedHuman = true;
    add_table_meld(&g2, nojc, 3, false);                       /* rep stays NO_REP */
    add_hand_id(&g2, 4);
    before = g2;
    CHECK(game_attempt_joker_swap(&g2, 0, 4) == RES_ERR_JOKER_NO_POS);
    CHECK(same_game_state(&g2, &before));

    /* set of 3 with joker cannot be swapped */
    blank_state(&gs);
    gs.hasOpenedHuman = true;
    add_table_meld(&gs, set3, 3, true);
    CHECK(gs.melds[0][2].rep == suit_rank_code(SUIT_CLUBS, 2));
    add_hand_id(&gs, 41);                                      /* 4C */
    before = gs;
    CHECK(game_attempt_joker_swap(&gs, 0, 41) == RES_ERR_SET_NOT_FOUR);
    CHECK(same_game_state(&gs, &before));

    /* valid run swap */
    CHECK(game_attempt_joker_swap(&g, 0, 4) == RES_OK);
    CHECK(g.meldLen[0] == 3 && g.melds[0][0].id == 2 && g.melds[0][1].id == 3 && g.melds[0][2].id == 4);
    CHECK(g.swappedJokerCount == 1 && g.swappedJokerIds[0] == 52);
    CHECK(game_find_in_hand(g.pHand, g.pCount, 52) != NO_CARD);
    CHECK(g.pHand[game_find_in_hand(g.pHand, g.pCount, 52)].rep == NO_REP);

    before = g;
    CHECK(game_attempt_discard(&g, 52) == RES_ERR_CANNOT_DISCARD_JOKER);
    CHECK(same_game_state(&g, &before));
    CHECK(game_attempt_discard(&g, 45) == RES_ERR_MUST_MELD_JOKER);
    CHECK(same_game_state(&g, &before));

    /* cancelling melds does not clear the swapped-joker obligation */
    game_cancel_turn_melds(&g);
    CHECK(g.swappedJokerCount == 1 && g.turnAddCount == 0 && g.turnMeldCount == 0);
    CHECK(game_attempt_discard(&g, 45) == RES_ERR_MUST_MELD_JOKER);

    /* melding the swapped joker clears the obligation */
    four = 45; one = 46;
    {
        uint8_t ids[3];
        ids[0] = four; ids[1] = one; ids[2] = 52;
        /* cancel kept the two old melds, so the new meld gets index 2 */
        CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    }
    CHECK(g.swappedJokerCount == 0);
    CHECK(g.meldCount == 3 && g.meldLen[2] == 3);
    CHECK(g.turnPoints == 27);                                 /* 8C 9C Joker(10C) */
    CHECK(game_attempt_discard(&g, 5) == RES_OK);              /* discard 7H, keep KD */
    CHECK(g.lastWinner == WIN_NONE && g.turn == TURN_CPU && g.phase == PHASE_DRAW);
    CHECK(g.pCount == 1 && g.pHand[0].id == 37);
}

TEST(discard_take_joker_swap)
{
    GameState g;
    Card run[] = { C(0, 2, 0), C(0, 3, 0), JKR(0, 0) };      /* 4H 5H JK(6H) */
    uint8_t ids[3];

    /* take the represented card from the discard pile, swap it in, meld the
     * joker and discard: the swap fulfils the discard-take requirement */
    blank_state(&g);
    g.round = 3;
    g.phase = PHASE_DRAW;
    g.hasOpenedHuman = true;
    add_table_meld(&g, run, 3, true);
    CHECK(g.melds[0][2].id == 52 && g.melds[0][2].rep == suit_rank_code(SUIT_HEARTS, 4));
    add_hand_id(&g, 45);                                       /* 8C */
    add_hand_id(&g, 46);                                       /* 9C */
    add_hand_id(&g, 37);                                       /* KD */
    add_hand_id(&g, 38);                                       /* AD */
    g.discard[0] = CI(4); g.discardLen = 1;                    /* 6H top */
    CHECK(game_draw_card(&g, true) == RES_OK);
    CHECK(g.pCount == 5 && g.drawnFromDiscardId == 4 && !g.discardCardUsed);

    CHECK(game_attempt_joker_swap(&g, 0, 4) == RES_OK);
    CHECK(g.discardCardUsed);
    CHECK(g.pCount == 5 && game_find_in_hand(g.pHand, g.pCount, 52) != NO_CARD);
    CHECK(g.swappedJokerCount == 1 && g.swappedJokerIds[0] == 52);
    CHECK(game_find_in_hand(g.melds[0], g.meldLen[0], 4) != NO_CARD);

    /* the swapped joker still has to be melded before discarding */
    CHECK(game_attempt_discard(&g, 37) == RES_ERR_MUST_MELD_JOKER);

    ids[0] = 45; ids[1] = 46; ids[2] = 52;                     /* 8C 9C JK(10C) */
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    CHECK(g.swappedJokerCount == 0 && g.pCount == 2);
    CHECK(game_attempt_discard(&g, 37) == RES_OK);
    CHECK(g.turn == TURN_CPU && g.phase == PHASE_DRAW);
    CHECK(g.lastWinner == WIN_NONE && g.pCount == 1 && g.pHand[0].id == 38);

    /* stock-drawn swaps behave as before and leave the take flag untouched */
    blank_state(&g);
    g.round = 3;
    g.phase = PHASE_DRAW;
    g.hasOpenedHuman = true;
    add_table_meld(&g, run, 3, true);
    add_hand_id(&g, 45);
    add_hand_id(&g, 46);
    add_hand_id(&g, 37);
    add_hand_id(&g, 38);
    g.deck[0] = CI(4); g.deckLen = 1;                          /* 6H from stock */
    CHECK(game_draw_card(&g, false) == RES_OK);
    CHECK(g.drawnCardId == 4 && g.drawnFromDiscardId == NO_CARD && !g.discardCardUsed);
    CHECK(game_attempt_joker_swap(&g, 0, 4) == RES_OK);
    CHECK(!g.discardCardUsed && g.drawnFromDiscardId == NO_CARD);
    CHECK(g.swappedJokerCount == 1 && g.pCount == 5);
    CHECK(game_attempt_discard(&g, 37) == RES_ERR_MUST_MELD_JOKER);
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    CHECK(g.swappedJokerCount == 0);
    CHECK(game_attempt_discard(&g, 37) == RES_OK);
    CHECK(g.turn == TURN_CPU && g.phase == PHASE_DRAW);
    CHECK(g.pCount == 1 && g.pHand[0].id == 38);
}

TEST(draw_and_undo_edge_cases)
{
    GameState g, before;
    uint8_t ids[3];

    blank_state(&g);
    g.round = 2; g.phase = PHASE_DRAW;
    g.discard[0] = CI(10); g.discardLen = 1;
    CHECK(game_draw_card(&g, true) == RES_ERR_ROUND);
    CHECK(g.discardLen == 1 && g.phase == PHASE_DRAW);
    g.round = 3; g.discardLen = 0;
    CHECK(game_draw_card(&g, true) == RES_ERR_NO_DISCARD);
    CHECK(g.phase == PHASE_DRAW);
    g.deckLen = 0; g.discardLen = 0;
    CHECK(game_draw_card(&g, false) == RES_ERR_DECK_EMPTY);
    g.discard[0] = CI(10); g.discardLen = 1; g.phase = PHASE_ACTION;
    before = g;
    CHECK(game_draw_card(&g, true) == RES_ERR_PHASE);
    CHECK(same_game_state(&g, &before));
    g.phase = PHASE_DRAW;
    before = g;
    CHECK(game_undo_draw(&g) == RES_ERR_PHASE);
    CHECK(same_game_state(&g, &before));
    g.phase = PHASE_ACTION;
    before = g;
    CHECK(game_undo_draw(&g) == RES_ERR_CANNOT_UNDO);
    CHECK(same_game_state(&g, &before));

    /* taking from the discard, then melding: undo is refused */
    blank_state(&g);
    g.round = 3; g.phase = PHASE_DRAW; g.hasOpenedHuman = true;
    add_hand_id(&g, 2); add_hand_id(&g, 3); add_hand_id(&g, 4);    /* 4H 5H 6H */
    add_hand_id(&g, 24);                                       /* KS */
    add_hand_id(&g, 30);                                       /* 6D junk */
    g.discard[0] = CI(5); g.discardLen = 1;                    /* 7H top */
    CHECK(game_draw_card(&g, true) == RES_OK);
    CHECK(g.drawnFromDiscardId == 5 && g.pCount == 6 && g.discardLen == 0);
    CHECK((g.observed[5 >> 3] & (1 << (5 & 7))) != 0);
    CHECK(game_undo_draw(&g) == RES_OK);
    CHECK(g.phase == PHASE_DRAW && g.pCount == 5 && g.discardLen == 1 && g.discard[0].id == 5);
    CHECK(g.drawnFromDiscardId == NO_CARD);
    CHECK((g.observed[5 >> 3] & (1 << (5 & 7))) == 0);

    CHECK(game_draw_card(&g, true) == RES_OK);
    ids[0] = 2; ids[1] = 3; ids[2] = 4;
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    before = g;
    CHECK(game_undo_draw(&g) == RES_ERR_CANNOT_UNDO);
    CHECK(same_game_state(&g, &before));
    CHECK(game_attempt_discard(&g, 24) == RES_ERR_MUST_MELD_DISCARD);
    CHECK(same_game_state(&g, &before));
    ids[0] = 5;
    CHECK(game_add_to_meld(&g, 0, ids, 1) == RES_OK);
    CHECK(g.meldLen[0] == 4 && g.turnPoints == 22);
    CHECK(game_attempt_discard(&g, 24) == RES_OK);
    CHECK(g.turn == TURN_CPU && g.phase == PHASE_DRAW);
    CHECK(g.pCount == 1 && g.pHand[0].id == 30);
}

TEST(discard_draw_card_zero_requirement)
{
    /* Card id 0 (2H of deck 0) is a valid discard-pile pickup. zoliky-95
     * checks `if (state.drawnFromDiscardId)` and accidentally treats id 0 as
     * "none"; the C port uses NO_CARD (0xFF), so the requirement is enforced. */
    GameState g, before;
    uint8_t ids[3];

    blank_state(&g);
    g.round = 3; g.phase = PHASE_DRAW; g.hasOpenedHuman = true;
    add_hand_id(&g, 1); add_hand_id(&g, 2); add_hand_id(&g, 24);   /* 3H 4H KS */
    add_hand_id(&g, 30);                                       /* 6D junk */
    g.discard[0] = CI(0); g.discardLen = 1;                    /* 2H top */
    CHECK(game_draw_card(&g, true) == RES_OK);
    CHECK(g.drawnFromDiscardId == 0 && g.pCount == 5 && g.discardLen == 0);
    CHECK((g.observed[0] & 1) != 0);

    before = g;
    CHECK(game_attempt_discard(&g, 24) == RES_ERR_MUST_MELD_DISCARD);
    CHECK(same_game_state(&g, &before));

    CHECK(game_undo_draw(&g) == RES_OK);
    CHECK(g.phase == PHASE_DRAW && g.pCount == 4 && g.discardLen == 1 && g.discard[0].id == 0);
    CHECK(g.drawnFromDiscardId == NO_CARD && (g.observed[0] & 1) == 0);

    CHECK(game_draw_card(&g, true) == RES_OK);
    ids[0] = 0; ids[1] = 1; ids[2] = 2;                        /* 2H 3H 4H */
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    CHECK(g.discardCardUsed);
    CHECK(game_attempt_discard(&g, 24) == RES_OK);
    CHECK(g.turn == TURN_CPU && g.phase == PHASE_DRAW);
    CHECK(g.pCount == 1 && g.pHand[0].id == 30);
}

TEST(failed_discard_is_transactional)
{
    GameState g, before;
    Card runJQK[] = { C(0, 9, 0), C(0, 10, 0), C(0, 11, 0) };      /* JH QH KH = 30 */
    Card lowRun[] = { C(0, 0, 0), C(0, 1, 0), C(0, 2, 0) };         /* 2H 3H 4H = 9 */
    Card aces[] = { C(0, 12, 0), C(1, 12, 0), C(2, 12, 0), C(3, 12, 0) }; /* 40, no pure run */
    Card set2[] = { C(1, 0, 0), C(3, 0, 0), C(2, 0, 0) };           /* 2S 2C 2D = 6 */
    Card jokerRun[] = { C(0, 2, 0), C(0, 3, 0), JKR(0, 0) };        /* 4H 5H JK(6H) */
    Card junk = C(1, 7, 0);                                         /* 9S */
    Card taken = C(3, 2, 0);                                        /* 5C */
    Card sixH = C(0, 4, 0);                                         /* 6H */
    Card junkC = C(3, 6, 0);                                        /* 8C */
    Card lastDisc = C(1, 6, 0);                                     /* 8S */
    uint8_t ids[4];
    uint8_t i;

    /* RES_ERR_PHASE */
    blank_state(&g);
    g.phase = PHASE_DRAW;
    add_hand_id(&g, 24);
    before = g;
    CHECK(game_attempt_discard(&g, 24) == RES_ERR_PHASE);
    CHECK(same_game_state(&g, &before));

    /* RES_ERR_JOLLY_MUST_MELD */
    blank_state(&g);
    g.isJollyTurn = true;
    add_hand_id(&g, 24);
    add_hand_id(&g, 25);
    before = g;
    CHECK(game_attempt_discard(&g, 24) == RES_ERR_JOLLY_MUST_MELD);
    CHECK(same_game_state(&g, &before));

    /* RES_ERR_NEED_36 */
    blank_state(&g);
    for (i = 0; i < 3; i++) add_hand(&g, lowRun[i]);
    add_hand_id(&g, 24);
    CHECK(game_attempt_meld(&g, ids_from(lowRun, 3, ids), 3) == RES_OK);
    CHECK(g.turnPoints == 9 && !g.hasOpenedHuman);
    before = g;
    CHECK(game_attempt_discard(&g, 24) == RES_ERR_NEED_36);
    CHECK(same_game_state(&g, &before));

    /* RES_ERR_NEED_PURE_RUN */
    blank_state(&g);
    for (i = 0; i < 4; i++) add_hand(&g, aces[i]);
    add_hand_id(&g, 24);
    CHECK(game_attempt_meld(&g, ids_from(aces, 4, ids), 4) == RES_OK);
    CHECK(g.turnPoints == 40 && !g.hasOpenedHuman);
    before = g;
    CHECK(game_attempt_discard(&g, 24) == RES_ERR_NEED_PURE_RUN);
    CHECK(same_game_state(&g, &before));

    /* unopened opening melds on the table: a missing card or an unused
     * discard take must neither open the player nor clear the turn counters */
    blank_state(&g);
    g.round = 3;
    g.phase = PHASE_DRAW;
    for (i = 0; i < 3; i++) add_hand(&g, runJQK[i]);
    for (i = 0; i < 3; i++) add_hand(&g, set2[i]);
    add_hand(&g, junk);
    g.discard[0] = taken; g.discardLen = 1;
    CHECK(game_draw_card(&g, true) == RES_OK);
    CHECK(g.pCount == 8 && g.drawnFromDiscardId == taken.id && !g.discardCardUsed);
    CHECK(game_attempt_meld(&g, ids_from(runJQK, 3, ids), 3) == RES_OK);
    CHECK(game_attempt_meld(&g, ids_from(set2, 3, ids), 3) == RES_OK);
    CHECK(g.turnPoints == 36 && g.turnMeldCount == 2 && g.meldCount == 2);
    CHECK(!g.hasOpenedHuman && g.pCount == 2);
    before = g;
    CHECK(game_attempt_discard(&g, junk.id) == RES_ERR_MUST_MELD_DISCARD);
    CHECK(same_game_state(&g, &before));
    CHECK(!g.hasOpenedHuman && g.turnMeldCount == 2 && g.turnAddCount == 0 &&
          g.addCardCount == 0 && g.meldCount == 2 && g.pCount == 2);
    CHECK(game_undo_draw(&g) == RES_ERR_CANNOT_UNDO);
    CHECK(same_game_state(&g, &before));

    /* RES_ERR_CARD_NOT_IN_HAND also fails before opening is committed */
    blank_state(&g);
    for (i = 0; i < 3; i++) add_hand(&g, runJQK[i]);
    for (i = 0; i < 3; i++) add_hand(&g, set2[i]);
    add_hand(&g, junk);
    CHECK(game_attempt_meld(&g, ids_from(runJQK, 3, ids), 3) == RES_OK);
    CHECK(game_attempt_meld(&g, ids_from(set2, 3, ids), 3) == RES_OK);
    CHECK(g.turnPoints == 36 && g.turnMeldCount == 2 && !g.hasOpenedHuman);
    before = g;
    CHECK(game_attempt_discard(&g, 99) == RES_ERR_CARD_NOT_IN_HAND);
    CHECK(same_game_state(&g, &before));
    CHECK(!g.hasOpenedHuman && g.turnMeldCount == 2 && g.pCount == 1);

    /* RES_ERR_MUST_MELD_JOKER and RES_ERR_CANNOT_DISCARD_JOKER */
    blank_state(&g);
    g.hasOpenedHuman = true;
    add_table_meld(&g, jokerRun, 3, true);
    add_hand(&g, junkC);
    add_hand(&g, sixH);
    CHECK(game_attempt_joker_swap(&g, 0, sixH.id) == RES_OK);
    CHECK(g.swappedJokerCount == 1 && g.pCount == 2);
    before = g;
    CHECK(game_attempt_discard(&g, junkC.id) == RES_ERR_MUST_MELD_JOKER);
    CHECK(same_game_state(&g, &before));
    CHECK(game_attempt_discard(&g, JKR(0, 0).id) == RES_ERR_CANNOT_DISCARD_JOKER);
    CHECK(same_game_state(&g, &before));

    /* RES_ERR_CANNOT_WIN_UNOPENED leaves the hand and previous discard intact */
    blank_state(&g);
    add_hand_id(&g, 24);
    g.discard[0] = lastDisc; g.discardLen = 1; g.lastDiscardId = lastDisc.id;
    before = g;
    CHECK(game_attempt_discard(&g, 24) == RES_ERR_CANNOT_WIN_UNOPENED);
    CHECK(same_game_state(&g, &before));
    CHECK(g.pCount == 1 && g.pHand[0].id == 24 && g.discardLen == 1 &&
          g.lastDiscardId == lastDisc.id);
}

TEST(jolly_rules_and_win)
{
    GameState base, t, w;
    uint8_t i, ids[12];
    int k;

    blank_state(&base);
    base.round = 3; base.phase = PHASE_DRAW; base.turn = TURN_HUMAN;
    base.hasOpenedHuman = false; base.hasBottom = true; base.bottom = CI(25);
    for (k = 0; k < 12; k++) add_hand_id(&base, (uint8_t)k);   /* 2H..KH */
    CHECK(game_can_take_jolly(&base));

    t = base; t.round = 2; CHECK(!game_can_take_jolly(&t));
    t = base; t.hasOpenedHuman = true; CHECK(!game_can_take_jolly(&t));
    t = base; t.pCount = 11; CHECK(!game_can_take_jolly(&t));
    t = base; t.pCount = 13; CHECK(!game_can_take_jolly(&t));
    t = base; t.hasBottom = false; CHECK(!game_can_take_jolly(&t));
    t = base; t.phase = PHASE_ACTION; CHECK(!game_can_take_jolly(&t));
    t = base; t.turn = TURN_CPU; CHECK(!game_can_take_jolly(&t));

    t = base; t.round = 2; CHECK(game_attempt_jolly(&t) == RES_ERR_JOLLY_ROUND);
    t = base; t.hasOpenedHuman = true; CHECK(game_attempt_jolly(&t) == RES_ERR_JOLLY_OPENED);
    t = base; t.pCount = 11; CHECK(game_attempt_jolly(&t) == RES_ERR_JOLLY_12CARDS);
    t = base; t.hasBottom = false; CHECK(game_attempt_jolly(&t) == RES_ERR_JOLLY_NO_BOTTOM);
    t = base; t.phase = PHASE_ACTION; CHECK(game_attempt_jolly(&t) == RES_ERR_JOLLY_DRAW_ONLY);
    t = base; t.phase = PHASE_ACTION; t.isJollyTurn = false;
    CHECK(game_undo_jolly(&t) == RES_ERR_JOLLY_UNDO);
    t = base;
    CHECK(game_undo_jolly(&t) == RES_ERR_JOLLY_UNDO);

    t = base;
    CHECK(game_attempt_jolly(&t) == RES_OK);
    CHECK(t.pCount == 13 && t.pHand[12].id == 25 && !t.hasBottom);
    CHECK(t.phase == PHASE_ACTION && t.isJollyTurn);
    CHECK(game_undo_jolly(&t) == RES_OK);
    CHECK(t.pCount == 12 && t.phase == PHASE_DRAW && !t.isJollyTurn && t.hasBottom && t.bottom.id == 25);

    /* Full Jolly Hand win: unopened player takes the Jolly card as 6th card,
     * melds 12 cards (2H..KH) and discards the leftover AS for the win. */
    w = base;
    w.bottom = CI(25);                                         /* AS */
    w.cCount = 4;
    CHECK(game_can_take_jolly(&w));
    CHECK(game_attempt_jolly(&w) == RES_OK);
    CHECK(w.pCount == 13 && w.pHand[12].id == 25);
    CHECK(game_attempt_discard(&w, 25) == RES_ERR_JOLLY_MUST_MELD);
    CHECK(w.pCount == 13 && w.lastWinner == WIN_NONE);
    for (i = 0; i < 12; i++) ids[i] = w.pHand[i].id;
    CHECK(game_attempt_meld(&w, ids, 12) == RES_OK);
    CHECK(w.meldCount == 1 && w.meldLen[0] == 12 && w.turnPoints == 84);
    CHECK(w.pCount == 1 && w.pHand[0].id == 25);
    CHECK(!w.hasOpenedHuman && w.isJollyTurn && w.lastWinner == WIN_NONE);
    /* discarding checks the normal opening condition first: this 84-point
     * pure run opens the player on the winning discard (same as zoliky-95) */
    CHECK(game_attempt_discard(&w, 25) == RES_OK);
    CHECK(w.lastWinner == WIN_HUMAN && w.lastScore == -4 && w.pCount == 0);
    CHECK(w.hasOpenedHuman);
}

TEST(win_via_add_and_scores)
{
    GameState g;
    Card run[] = { C(1, 3, 0), C(1, 4, 0), C(1, 5, 0) };      /* 5S 6S 7S */
    uint8_t one = 19;                                          /* 8S */

    blank_state(&g);
    g.hasOpenedHuman = true;
    g.cCount = 6;
    add_table_meld(&g, run, 3, true);
    add_hand_id(&g, one);
    CHECK(game_attempt_discard(&g, 99) == RES_ERR_CARD_NOT_IN_HAND);   /* still 1 card */
    CHECK(g.lastWinner == WIN_NONE && g.pCount == 1);
    CHECK(game_add_to_meld(&g, 0, &one, 1) == RES_OK);
    CHECK(g.pCount == 0 && g.meldLen[0] == 4);
    CHECK(g.lastWinner == WIN_HUMAN && g.lastScore == -6);

    /* discarding the last card after opening also scores -opponent hand size */
    blank_state(&g);
    g.hasOpenedHuman = true;
    g.cCount = 0;
    add_hand_id(&g, 11);
    CHECK(game_attempt_discard(&g, 11) == RES_OK);
    CHECK(g.lastWinner == WIN_HUMAN && g.lastScore == 0 && g.pCount == 0);
}

TEST(meld_all_and_empty_hand_wins)
{
    GameState g, before;
    Card runJQK[] = { C(0, 9, 0), C(0, 10, 0), C(0, 11, 0) };       /* JH QH KH */
    Card runJQKA[] = { C(1, 9, 0), C(1, 10, 0), C(1, 11, 0), C(1, 12, 0) }; /* JS QS KS AS */
    Card lowRun[] = { C(1, 0, 0), C(1, 1, 0), C(1, 2, 0) };          /* 2S 3S 4S = 9 */
    Card aces[] = { C(0, 12, 0), C(1, 12, 0), C(2, 12, 0), C(3, 12, 0) };
    Card heartRun[] = { C(0, 9, 0), C(0, 10, 0), C(0, 11, 0), C(0, 12, 0) };
    uint8_t ids[4];
    uint8_t one, i;

    /* opened player melds the whole hand and wins */
    blank_state(&g);
    g.hasOpenedHuman = true;
    g.cCount = 5;
    for (i = 0; i < 3; i++) add_hand(&g, runJQK[i]);
    CHECK(game_attempt_meld(&g, ids_from(runJQK, 3, ids), 3) == RES_OK);
    CHECK(g.pCount == 0 && g.meldCount == 1 && g.meldLen[0] == 3);
    CHECK(g.lastWinner == WIN_HUMAN && g.lastScore == -5);

    /* unopened under 36: reject the meld with untouched state */
    blank_state(&g);
    g.cCount = 4;
    for (i = 0; i < 3; i++) add_hand(&g, lowRun[i]);
    before = g;
    CHECK(game_attempt_meld(&g, ids_from(lowRun, 3, ids), 3) == RES_ERR_CANNOT_WIN_UNOPENED);
    CHECK(same_game_state(&g, &before));
    CHECK(g.pCount == 3 && g.meldCount == 0 && g.lastWinner == WIN_NONE);

    /* unopened 40 points but no pure run: still rejected untouched */
    blank_state(&g);
    for (i = 0; i < 4; i++) add_hand(&g, aces[i]);
    before = g;
    CHECK(game_attempt_meld(&g, ids_from(aces, 4, ids), 4) == RES_ERR_CANNOT_WIN_UNOPENED);
    CHECK(same_game_state(&g, &before));

    /* unopened meld-all that completes 36+ with a pure run wins and opens */
    blank_state(&g);
    g.cCount = 6;
    for (i = 0; i < 4; i++) add_hand(&g, runJQKA[i]);
    CHECK(game_attempt_meld(&g, ids_from(runJQKA, 4, ids), 4) == RES_OK);
    CHECK(g.pCount == 0 && g.turnPoints == 40 && g.hasOpenedHuman);
    CHECK(g.lastWinner == WIN_HUMAN && g.lastScore == -6);

    /* extending a meld created this turn to an empty hand: completing the
     * opening with JH gives 40 points and wins */
    blank_state(&g);
    g.cCount = 2;
    for (i = 0; i < 4; i++) add_hand(&g, heartRun[i]);
    ids[0] = heartRun[1].id; ids[1] = heartRun[2].id; ids[2] = heartRun[3].id; /* QH KH AH = 30 */
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    CHECK(g.pCount == 1 && g.turnPoints == 30 && !g.hasOpenedHuman);
    before = g;
    one = heartRun[0].id;                                      /* JH completes J-Q-K-A = 40 */
    CHECK(game_add_to_meld(&g, 0, &one, 1) == RES_OK);
    CHECK(g.pCount == 0 && g.turnPoints == 40 && g.meldLen[0] == 4 && g.hasOpenedHuman);
    CHECK(g.lastWinner == WIN_HUMAN && g.lastScore == -2);

    /* unopened add-all under 36 is rejected with untouched state */
    blank_state(&g);
    g.cCount = 3;
    for (i = 0; i < 4; i++) add_hand(&g, C(0, (uint8_t)i, 0));  /* 2H 3H 4H 5H = 14 */
    ids[0] = 0; ids[1] = 1; ids[2] = 2;
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    CHECK(g.pCount == 1 && g.turnPoints == 9);
    before = g;
    one = 3;
    CHECK(game_add_to_meld(&g, 0, &one, 1) == RES_ERR_CANNOT_WIN_UNOPENED);
    CHECK(same_game_state(&g, &before));
    CHECK(g.pCount == 1 && g.meldLen[0] == 3 && g.turnPoints == 9);

    /* unopened add-all reaching 40 points without a pure run is rejected too */
    blank_state(&g);
    for (i = 0; i < 4; i++) add_hand(&g, aces[i]);
    ids[0] = aces[0].id; ids[1] = aces[1].id; ids[2] = aces[2].id;
    CHECK(game_attempt_meld(&g, ids, 3) == RES_OK);
    CHECK(g.pCount == 1 && g.turnPoints == 30 && !g.hasOpenedHuman);
    before = g;
    one = aces[3].id;
    CHECK(game_add_to_meld(&g, 0, &one, 1) == RES_ERR_CANNOT_WIN_UNOPENED);
    CHECK(same_game_state(&g, &before));
}

TEST(cpu_draw_source_rules)
{
    GameState g, before;
    uint8_t i, r;

    /* round 3: top discard is a natural card -> CPU draws stock */
    blank_state(&g);
    g.round = 3; g.phase = PHASE_DRAW; g.turn = TURN_CPU;
    g.difficulty = DIFF_HARD; g.hasOpenedCpu = true;
    for (i = 0; i < 5; i++) g.deck[i] = CI((uint8_t)(80 + i));
    g.deckLen = 5;
    g.discard[0] = CI(10); g.discardLen = 1;
    r = game_cpu_draw(&g);
    CHECK(r == 0 && g.cpuTookDiscard == 0);
    CHECK(g.deckLen == 4 && g.discardLen == 1 && g.discard[0].id == 10);
    CHECK(g.cpuDrawnId == 84 && g.phase == PHASE_ACTION);
    CHECK(game_find_in_hand(g.cHand, g.cCount, 84) != NO_CARD);

    /* round 3: top discard is a joker -> CPU takes it from the pile */
    blank_state(&g);
    g.round = 3; g.phase = PHASE_DRAW; g.turn = TURN_CPU;
    g.difficulty = DIFF_HARD; g.hasOpenedCpu = true;
    for (i = 0; i < 5; i++) g.deck[i] = CI((uint8_t)(80 + i));
    g.deckLen = 5;
    g.discard[0] = CI(52); g.discardLen = 1;
    g.cHand[0] = CI(0); g.cHand[1] = CI(1); g.cCount = 2;      /* 2H 3H */
    r = game_cpu_draw(&g);
    CHECK(r == 1 && g.cpuTookDiscard == 1);
    CHECK(g.deckLen == 5 && g.discardLen == 0 && g.cpuDrawnId == 52);
    CHECK(g.cCount == 3 && g.cHand[0].id == 52);               /* jokers sort first */
    CHECK(g.phase == PHASE_ACTION);

    /* round 1-2: joker on discard is still not taken (draw locked) */
    blank_state(&g);
    g.round = 2; g.phase = PHASE_DRAW; g.turn = TURN_CPU;
    g.difficulty = DIFF_HARD;
    for (i = 0; i < 5; i++) g.deck[i] = CI((uint8_t)(80 + i));
    g.deckLen = 5;
    g.discard[0] = CI(52); g.discardLen = 1;
    r = game_cpu_draw(&g);
    CHECK(r == 0 && g.cpuTookDiscard == 0);
    CHECK(g.deckLen == 4 && g.discardLen == 1 && g.discard[0].id == 52 && g.cpuDrawnId == 84);

    /* empty deck and empty discard: CPU draw fails cleanly */
    blank_state(&g);
    g.round = 3; g.phase = PHASE_DRAW; g.turn = TURN_CPU;
    g.deckLen = 0; g.discardLen = 0;
    before = g;
    r = game_cpu_draw(&g);
    CHECK(r == 0xFF && g.cpuDrawnId == NO_CARD && g.cpuTookDiscard == 0);
    CHECK(g.phase == PHASE_DRAW && same_game_state(&g, &before));
}

TEST(cpu_split_equals_full_turn)
{
    GameState base, full, split;
    uint8_t r, w;

    /* round 3, hard CPU opening with a pure run + set; split steps must be
     * identical to a single game_cpu_turn() call */
    blank_state(&base);
    base.round = 3; base.phase = PHASE_DRAW; base.turn = TURN_CPU;
    base.difficulty = DIFF_HARD; base.hasOpenedCpu = false; base.hasOpenedHuman = true;
    base.cHand[0] = CI(10); base.cHand[1] = CI(11); base.cHand[2] = CI(12);  /* QH KH AH */
    base.cHand[3] = CI(24); base.cHand[4] = CI(37); base.cHand[5] = CI(50);  /* KS KD KC */
    base.cHand[6] = CI(39);                                    /* 2C */
    base.cCount = 7;
    base.deck[0] = CI(80); base.deck[1] = CI(81); base.deck[2] = CI(82);
    base.deckLen = 3;
    base.pHand[0] = CI(70); base.pHand[1] = CI(71); base.pCount = 2;

    full = base;
    game_cpu_turn(&full);
    split = base;
    r = game_cpu_draw(&split);
    CHECK(r == 0);
    game_cpu_think(&split);
    CHECK(split.hasOpenedCpu && split.hasPureCpu && split.meldCount == 2);
    w = game_cpu_discard(&split);
    CHECK(w == WIN_NONE);
    CHECK(same_game_state(&full, &split));
    CHECK(full.lastWinner == WIN_NONE && full.round == 4);
    CHECK(full.turn == TURN_HUMAN && full.phase == PHASE_DRAW);
    CHECK(full.hasOpenedCpu && full.hasPureCpu && full.meldCount == 2);
    CHECK(full.cCount == 1 && full.deckLen == 2);

    /* round 1 fallback discard uses rng_next(); with the same seed the split
     * sequence and the full turn produce identical states */
    blank_state(&base);
    base.round = 1; base.phase = PHASE_DRAW; base.turn = TURN_CPU;
    base.difficulty = DIFF_EASY;
    base.cHand[0] = CI(54); base.cHand[1] = CI(55); base.cHand[2] = CI(56);
    base.cCount = 3;
    base.deck[0] = CI(60); base.deck[1] = CI(61); base.deck[2] = CI(62);
    base.deck[3] = CI(63); base.deck[4] = CI(64); base.deckLen = 5;
    base.pHand[0] = CI(70); base.pHand[1] = CI(71); base.pCount = 2;

    full = base;
    rng_seed(0x2222);
    game_cpu_turn(&full);
    split = base;
    rng_seed(0x2222);
    r = game_cpu_draw(&split);
    CHECK(r == 0);
    game_cpu_think(&split);
    w = game_cpu_discard(&split);
    CHECK(w == WIN_NONE);
    CHECK(same_game_state(&full, &split));
    CHECK(full.round == 2 && full.turn == TURN_HUMAN && full.phase == PHASE_DRAW);
    CHECK(full.deckLen == 4 && full.cCount == 3 && full.discardLen == 1);
    CHECK(!full.hasOpenedCpu && full.meldCount == 0);
}

TEST(ai_medium_easy_and_rng)
{
    GameState g;
    AiMove mv;
    Card jset[] = { C(0, 6, 0), C(1, 6, 0), C(3, 6, 0), JKR(0, 0) };  /* 8H 8S 8C JK(8D) */
    Card swapHand[] = { C(2, 6, 0), C(0, 7, 0), C(0, 8, 0) }; /* 8D, 9H, 10H: joker makes run */
    Card easyHand[] = { C(0, 10, 0), C(1, 11, 0), JKR(0, 0) }; /* QH KS JK, no meld */

    /* hard swaps the joker, easy never does, medium does 50% of the time
     * (rng_next() & 0x80 != 0 -> skip) */
    setup_ai_state(&g, swapHand, 3, true, DIFF_HARD);
    add_table_meld(&g, jset, 4, true);
    CHECK(g.melds[0][2].rep == suit_rank_code(SUIT_DIAMONDS, 6));
    ai_cpu_move(&g, &mv);
    CHECK(mv.swapCount == 1 && mv.swapMeld[0] == 0 && mv.swapCard[0] == 32);

    g.difficulty = DIFF_MEDIUM;
    rng_force_clear(); rng_force(0x00);
    ai_cpu_move(&g, &mv);
    CHECK(mv.swapCount == 1 && mv.swapMeld[0] == 0 && mv.swapCard[0] == 32);
    CHECK(rng_forced_head == 1 && rng_forced_head == rng_forced_tail);
    rng_force_clear(); rng_force(0x80);
    ai_cpu_move(&g, &mv);
    CHECK(mv.swapCount == 0 && rng_forced_head == 1);
    rng_force_clear();

    g.difficulty = DIFF_EASY;
    ai_cpu_move(&g, &mv);
    CHECK(mv.swapCount == 0);
    rng_force_clear();

    /* easy random discard picks among the non-jokers in hand order */
    setup_ai_state(&g, easyHand, 3, true, DIFF_EASY);
    rng_force_clear(); rng_force(1);
    ai_cpu_move(&g, &mv);
    CHECK(mv.meldCount == 0 && mv.hasDiscard && mv.discard.id == 24);   /* KS */
    rng_force_clear(); rng_force(0);
    ai_cpu_move(&g, &mv);
    CHECK(mv.meldCount == 0 && mv.hasDiscard && mv.discard.id == 10);   /* QH */
    rng_force_clear();
}

TEST(ai_pure_and_card_objective)
{
    GameState g;
    AiMove mv;
    int m, total;

    /* opened: prefer melding 6 cards via two melds over a 4-card run */
    {
        Card hand[] = { C(0, 0, 0), C(0, 1, 0), C(0, 2, 0), C(0, 3, 0), C(2, 3, 0), C(3, 3, 0) };
        setup_ai_state(&g, hand, 6, true, DIFF_HARD);
        ai_cpu_move(&g, &mv);
        total = 0;
        for (m = 0; m < mv.meldCount; m++) total += mv.meldLen[m];
        CHECK(mv.meldCount == 2 && total == 6 && !mv.hasDiscard);
    }
    /* unopened: impure 60-point combination without a pure run is not played */
    {
        Card hand[] = { C(0, 10, 0), C(0, 11, 0), JKR(0, 0),
                        C(1, 11, 0), C(2, 11, 0), C(3, 11, 0) };
        setup_ai_state(&g, hand, 6, false, DIFF_HARD);
        ai_cpu_move(&g, &mv);
        CHECK(mv.meldCount == 0 && mv.hasDiscard);
    }
    /* unopened: pure run + set meeting 36+ opens with all 6 cards */
    {
        Card hand[] = { C(0, 10, 0), C(0, 11, 0), C(0, 12, 0),
                        C(1, 11, 0), C(2, 11, 0), C(3, 11, 0) };
        setup_ai_state(&g, hand, 6, false, DIFF_HARD);
        ai_cpu_move(&g, &mv);
        total = 0;
        for (m = 0; m < mv.meldCount; m++) total += mv.meldLen[m];
        CHECK(mv.meldCount == 2 && total == 6);
    }
}

TEST(ai_opponent_tracking_and_dead_cards)
{
    GameState g;
    AiMove mv;

    /* hard opponent modeling: an observed JH makes JS (same rank) dangerous,
     * so the AI discards QC instead of the otherwise tied JS. */
    {
        Card hand[] = { C(1, 9, 0), C(3, 10, 0) };             /* JS (22), QC (49) */
        setup_ai_state(&g, hand, 2, true, DIFF_HARD);
        ai_cpu_move(&g, &mv);
        CHECK(mv.hasDiscard && mv.discard.id == 22);

        setup_ai_state(&g, hand, 2, true, DIFF_HARD);
        g.pHand[0] = C(0, 9, 0);                               /* JH (9) observed */
        g.observed[9 >> 3] |= (uint8_t)(1 << (9 & 7));
        ai_cpu_move(&g, &mv);
        CHECK(mv.hasDiscard && mv.discard.id == 49);
    }

    /* dead cards: both missing suits of the 8S-8D pair (8H, 8C) are already
     * on the table twice, so the pair is weak and one 8 is discarded. */
    {
        Card heartRunA[] = { C(0, 6, 0), C(0, 7, 0), C(0, 8, 0) };        /* 8H 9H 10H */
        Card heartRunB[] = { CI(60), C(0, 7, 1), C(0, 8, 1) };            /* 8H 9H 10H (deck 2) */
        Card clubRunA[]  = { C(3, 6, 0), C(3, 7, 0), C(3, 8, 0) };        /* 8C 9C 10C */
        Card clubRunB[]  = { C(3, 6, 1), C(3, 7, 1), C(3, 8, 1) };        /* 8C 9C 10C (deck 2) */
        Card hand[] = { C(1, 6, 1), C(2, 6, 1), C(0, 4, 0), C(0, 5, 0) }; /* 8S 8D 6H 7H */
        setup_ai_state(&g, hand, 4, true, DIFF_HARD);
        add_table_meld(&g, heartRunA, 3, true);
        add_table_meld(&g, heartRunB, 3, true);
        add_table_meld(&g, clubRunA, 3, true);
        add_table_meld(&g, clubRunB, 3, true);
        ai_cpu_move(&g, &mv);
        CHECK(mv.meldCount == 0 && mv.hasDiscard);
        CHECK(mv.discard.id == 73 || mv.discard.id == 86);
        CHECK(card_rank(&mv.discard) == 6 && (card_suit(&mv.discard) == SUIT_SPADES || card_suit(&mv.discard) == SUIT_DIAMONDS));
    }
}

TEST(ai_complete_meld_generation)
{
    GameState g;
    AiMove mv;

    /* duplicate rank in a suit must not hide a natural run 5H-6H-7H */
    {
        Card hand[] = { C(0, 3, 0), C(0, 4, 0), C(0, 4, 1), C(0, 5, 0), C(3, 11, 0) };
        int m, total = 0;
        setup_ai_state(&g, hand, 5, true, DIFF_HARD);
        ai_cpu_move(&g, &mv);
        for (m = 0; m < mv.meldCount; m++) total += mv.meldLen[m];
        CHECK(mv.meldCount == 1 && total == 3);
        CHECK(rules_validate(mv.melds[0], mv.meldLen[0]).type == MELD_RUN);
    }

    /* ace-low run must be found even when another card of the suit is held */
    {
        Card hand[] = { C(3, 0, 0), C(3, 1, 0), C(3, 8, 0), C(3, 12, 0), C(0, 11, 0) };
        setup_ai_state(&g, hand, 5, true, DIFF_HARD);
        ai_cpu_move(&g, &mv);
        CHECK(mv.meldCount == 1 && mv.meldLen[0] == 3);
        CHECK(mv.melds[0][0].id == C(3, 0, 0).id || mv.melds[0][1].id == C(3, 0, 0).id ||
              mv.melds[0][2].id == C(3, 0, 0).id);
        CHECK(mv.melds[0][0].id == C(3, 12, 0).id || mv.melds[0][1].id == C(3, 12, 0).id ||
              mv.melds[0][2].id == C(3, 12, 0).id);
    }

    /* two jokers can complete a four-card set */
    {
        Card hand[] = { C(0, 0, 0), C(1, 0, 0), JKR(0, 0), JKR(0, 1), C(3, 11, 0) };
        int m, cards = 0;
        setup_ai_state(&g, hand, 5, true, DIFF_HARD);
        ai_cpu_move(&g, &mv);
        for (m = 0; m < mv.meldCount; m++) cards += mv.meldLen[m];
        CHECK(mv.meldCount == 1 && cards == 4);
        CHECK(rules_validate(mv.melds[0], mv.meldLen[0]).points == 8);
    }

    /* a joker can extend a natural run to five cards */
    {
        Card hand[] = { C(0, 3, 0), C(0, 4, 0), C(0, 5, 0), C(0, 6, 0),
                        JKR(0, 0), C(3, 11, 0) };
        int m, cards = 0;
        setup_ai_state(&g, hand, 6, true, DIFF_HARD);
        ai_cpu_move(&g, &mv);
        for (m = 0; m < mv.meldCount; m++) cards += mv.meldLen[m];
        CHECK(mv.meldCount == 1 && cards == 5);
        CHECK(rules_validate(mv.melds[0], mv.meldLen[0]).valid);
    }
}

TEST(ai_hard_layoffs_win)
{
    GameState g;
    AiMove mv;
    Card m1[] = { C(3, 2, 0), C(3, 3, 0), C(3, 4, 0) };   /* 4C 5C 6C */
    Card m2[] = { C(0, 7, 0), C(0, 8, 0), C(0, 9, 0) };   /* 9H 10H JH */
    uint8_t w;

    blank_state(&g);
    g.turn = TURN_CPU; g.phase = PHASE_ACTION;
    g.hasOpenedCpu = true; g.hasOpenedHuman = true;
    g.difficulty = DIFF_HARD;
    add_table_meld(&g, m1, 3, true);
    add_table_meld(&g, m2, 3, true);
    g.cHand[0] = C(0, 6, 0);   /* 8H -> 9H 10H JH */
    g.cHand[1] = C(3, 0, 0);   /* 2C -> 4C 5C 6C */
    g.cHand[2] = C(3, 1, 0);   /* 3C -> 4C 5C 6C */
    g.cCount = 3;

    ai_cpu_move(&g, &mv);
    CHECK(mv.addCount == 3 && mv.meldCount == 0 && !mv.hasDiscard);
    game_cpu_think(&g);
    CHECK(g.cCount == 0 && g.meldLen[0] == 5 && g.meldLen[1] == 4);
    w = game_cpu_discard(&g);
    CHECK(w == WIN_CPU && g.lastWinner == WIN_CPU);
}

TEST(ai_hard_takes_useful_discard)
{
    GameState g;
    uint8_t r;
    uint8_t i;

    /* top discard 7H completes 5H 6H -> CPU takes it, melds and goes out */
    blank_state(&g);
    g.turn = TURN_CPU; g.phase = PHASE_DRAW;
    g.hasOpenedCpu = true; g.hasOpenedHuman = true;
    g.difficulty = DIFF_HARD;
    g.cHand[0] = C(0, 3, 0);   /* 5H */
    g.cHand[1] = C(0, 4, 0);   /* 6H */
    g.cHand[2] = C(3, 0, 0);   /* 2C */
    g.cCount = 3;
    g.discard[0] = C(0, 5, 0); /* 7H */
    g.discardLen = 1;
    for (i = 0; i < 4; i++) g.deck[i] = CI((uint8_t)(80 + i));
    g.deckLen = 4;

    r = game_cpu_draw(&g);
    CHECK(r == AI_DRAW_DISCARD && g.cpuTookDiscard == 1);
    CHECK(g.cCount == 4 && g.discardLen == 0 && g.deckLen == 4);
    game_cpu_think(&g);
    CHECK(g.meldCount == 1 && g.meldLen[0] == 3 && g.hasOpenedCpu);
    game_cpu_discard(&g);
    CHECK(g.lastWinner == WIN_CPU);

    /* an unusable top discard still leaves the stock draw unchanged */
    blank_state(&g);
    g.turn = TURN_CPU; g.phase = PHASE_DRAW;
    g.hasOpenedCpu = true; g.hasOpenedHuman = true;
    g.difficulty = DIFF_HARD;
    g.cHand[0] = C(0, 3, 0); g.cHand[1] = C(0, 4, 0); g.cCount = 2;
    g.discard[0] = C(3, 5, 0); g.discardLen = 1; /* 7C, no fit */
    g.deck[0] = CI(84); g.deckLen = 1;
    r = game_cpu_draw(&g);
    CHECK(r == AI_DRAW_STOCK && g.cpuTookDiscard == 0);
    CHECK(g.deckLen == 0 && g.discardLen == 1 && g.cCount == 3);
}

TEST(ai_hard_takes_jolly_win)
{
    GameState g;
    uint8_t r, i;
    int m, cards;

    /* 12 hearts 2H..KH + bottom AS: Jolly Hand wins by melding all 12 */
    blank_state(&g);
    g.turn = TURN_CPU; g.phase = PHASE_DRAW; g.round = 3;
    g.hasOpenedCpu = false; g.hasOpenedHuman = true;
    g.difficulty = DIFF_HARD;
    for (i = 0; i < 12; i++) g.cHand[i] = CI(i);
    g.cCount = 12;
    g.bottom = CI(25); g.hasBottom = true; /* AS */

    r = game_cpu_draw(&g);
    CHECK(r == AI_DRAW_JOLLY);
    CHECK(g.cCount == 13 && !g.hasBottom && g.isJollyTurn && g.phase == PHASE_ACTION);
    game_cpu_think(&g);
    cards = 0;
    for (m = 0; m < g.meldCount; m++) cards += g.meldLen[m];
    CHECK(g.hasOpenedCpu && cards == 12 && g.cCount == 1);
    game_cpu_discard(&g);
    CHECK(g.lastWinner == WIN_CPU);

    /* no pure run in hand -> do not gamble on the Jolly Card */
    blank_state(&g);
    g.turn = TURN_CPU; g.phase = PHASE_DRAW; g.round = 3;
    g.hasOpenedCpu = false; g.hasOpenedHuman = true;
    g.difficulty = DIFF_HARD;
    {
        static const uint8_t fives[12] = {
            3, 16, 29, 42, 57, 70, 83, 96, 52, 53, 106, 107
        };
        for (i = 0; i < 12; i++) g.cHand[i] = CI(fives[i]);
    }
    g.cCount = 12;
    g.bottom = CI(25); g.hasBottom = true;
    g.deck[0] = CI(0); g.deckLen = 1;
    r = game_cpu_draw(&g);
    CHECK(r == AI_DRAW_STOCK && g.hasBottom && g.cCount == 13);
}

TEST(ai_swap_planning_and_obligations)
{
    GameState g;
    AiMove mv;
    Card jset[] = { C(0, 6, 0), C(1, 6, 0), C(3, 6, 0), JKR(0, 0) }; /* 8H 8S 8C JK(8D) */

    /* useless swap: 8D swapped for joker leaves no way to meld the joker */
    {
        Card hand[] = { C(2, 6, 0), C(0, 0, 0) }; /* 8D, 2H */
        setup_ai_state(&g, hand, 2, true, DIFF_HARD);
        add_table_meld(&g, jset, 4, true);
        ai_cpu_move(&g, &mv);
        CHECK(mv.swapCount == 0);
    }

    /* useful swap: joker completes 2C-4C-5C -> 2-3-4-5 and goes out */
    {
        Card hand[] = { C(2, 6, 0), C(3, 0, 0), C(3, 2, 0), C(3, 3, 0) };
        uint8_t i, j;
        setup_ai_state(&g, hand, 4, true, DIFF_HARD);
        g.turn = TURN_CPU; g.hasOpenedHuman = true;
        add_table_meld(&g, jset, 4, true);
        ai_cpu_move(&g, &mv);
        CHECK(mv.swapCount == 1 && mv.swapMeld[0] == 0 && mv.swapCard[0] == 32);
        CHECK(mv.meldCount == 1 && mv.meldLen[0] == 4);
        CHECK(rules_validate(mv.melds[0], mv.meldLen[0]).valid);
        game_cpu_think(&g);
        CHECK(g.cpuSwapped && g.cCount == 0);
        for (i = 0; i < g.meldCount; i++) {
            for (j = 0; j < g.meldLen[i]; j++) {
                uint8_t k, l;
                for (k = i; k < g.meldCount; k++) {
                    uint8_t start = (k == i) ? (uint8_t)(j + 1) : 0;
                    for (l = start; l < g.meldLen[k]; l++) {
                        CHECK(g.melds[i][j].id != g.melds[k][l].id);
                    }
                }
            }
        }
        CHECK(game_cpu_discard(&g) == WIN_CPU);
    }

    /* baseline run using the natural 8D must not duplicate it via a swap */
    {
        Card hand[] = { C(2, 6, 0), C(2, 7, 0), C(2, 8, 0), C(3, 0, 0) };
        uint8_t i, j;
        setup_ai_state(&g, hand, 4, true, DIFF_HARD);
        g.turn = TURN_CPU; g.hasOpenedHuman = true;
        add_table_meld(&g, jset, 4, true);
        ai_cpu_move(&g, &mv);
        game_cpu_think(&g);
        CHECK(g.cCount == 1 && g.meldCount == 2);
        for (i = 0; i < g.meldCount; i++) {
            for (j = 0; j < g.meldLen[i]; j++) {
                uint8_t k, l;
                for (k = i; k < g.meldCount; k++) {
                    uint8_t start = (k == i) ? (uint8_t)(j + 1) : 0;
                    for (l = start; l < g.meldLen[k]; l++) {
                        CHECK(g.melds[i][j].id != g.melds[k][l].id);
                    }
                }
            }
        }
    }
}

TEST(error_paths_leave_state_unchanged)
{
    GameState g, before, tf, tfb;
    Card tableCards[] = { C(1, 0, 0), C(1, 1, 0), C(1, 2, 0) };  /* 2S 3S 4S */
    uint8_t two[2] = { 2, 3 };
    uint8_t missing[3] = { 2, 3, 99 };
    uint8_t oneMissing[1] = { 99 };
    uint8_t one = 2;
    uint8_t n0[1] = { 0 };
    uint8_t tri[3] = { 2, 3, 4 };

    blank_state(&g);
    add_hand_id(&g, 2); add_hand_id(&g, 3); add_hand_id(&g, 4); add_hand_id(&g, 24);

    g.phase = PHASE_DRAW;
    before = g;
    CHECK(game_attempt_meld(&g, tri, 3) == RES_ERR_PHASE);
    CHECK(same_game_state(&g, &before));
    CHECK(game_add_to_meld(&g, 0, &one, 1) == RES_ERR_PHASE);
    CHECK(same_game_state(&g, &before));
    CHECK(game_attempt_joker_swap(&g, 0, 2) == RES_ERR_PHASE);
    CHECK(same_game_state(&g, &before));
    CHECK(game_attempt_discard(&g, 24) == RES_ERR_PHASE);
    CHECK(same_game_state(&g, &before));

    g.phase = PHASE_ACTION; g.round = 1;
    before = g;
    CHECK(game_attempt_meld(&g, tri, 3) == RES_ERR_ROUND);
    CHECK(same_game_state(&g, &before));

    g.round = 3;
    before = g;
    CHECK(game_attempt_meld(&g, two, 2) == RES_ERR_INVALID_MELD);
    CHECK(same_game_state(&g, &before));
    CHECK(game_attempt_meld(&g, missing, 3) == RES_ERR_CARD_NOT_IN_HAND);
    CHECK(same_game_state(&g, &before));
    CHECK(game_attempt_discard(&g, 99) == RES_ERR_CARD_NOT_IN_HAND);
    CHECK(same_game_state(&g, &before));
    CHECK(game_add_to_meld(&g, 0, &one, 1) == RES_ERR_MELD_INDEX);
    CHECK(same_game_state(&g, &before));
    CHECK(game_attempt_joker_swap(&g, 0, 2) == RES_ERR_MUST_OPEN_SWAP);   /* opening gate comes first */
    CHECK(same_game_state(&g, &before));

    /* add-to-meld errors with a real table meld, bypassing the opening gate */
    g.hasOpenedHuman = true;
    add_table_meld(&g, tableCards, 3, true);
    before = g;
    CHECK(game_add_to_meld(&g, 0, &one, 1) == RES_ERR_CANNOT_ADD);   /* 4H does not fit 2S-3S-4S */
    CHECK(same_game_state(&g, &before));
    CHECK(game_add_to_meld(&g, 0, oneMissing, 1) == RES_ERR_CARD_NOT_IN_HAND);
    CHECK(same_game_state(&g, &before));
    CHECK(game_add_to_meld(&g, 0, n0, 0) == RES_ERR_CANNOT_ADD);      /* empty add */
    CHECK(same_game_state(&g, &before));

    /* table full for new melds: 16 existing melds leaves no slot */
    tf = g;
    tf.meldCount = MAX_MELDS;
    tfb = tf;
    CHECK(game_attempt_meld(&tf, tri, 3) == RES_ERR_TABLE_FULL);
    CHECK(same_game_state(&tf, &tfb));
}

TEST(cpu_layoff_keeps_set_jokers)
{
    GameState g;
    Card set[] = { C(SUIT_CLUBS, 3, 0), JKR(0, 0), JKR(0, 1) }; /* 5C + 2 jokers */
    Card add = C(SUIT_CLUBS, 2, 0);                              /* 4C */
    Card before[3];
    blank_state(&g);
    g.round = 3;
    g.turn = TURN_CPU;
    g.phase = PHASE_ACTION;
    g.difficulty = DIFF_HARD;
    g.hasOpenedCpu = true;
    add_table_meld(&g, set, 3, true);
    CHECK(meld_canonical(g.melds[0], 3));
    memcpy(before, g.melds[0], sizeof(before));
    add_hand(&g, add); /* CPU hand via helper (same Card layout) */
    g.cHand[0] = g.pHand[0];
    g.cCount = 1;
    g.pCount = 0;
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

/* ============================================================
 *  Full random game simulation (engine + AI both seats)
 * ============================================================ */

static int finish_random_game(GameState *g)
{
    if (!full_state_invariants(g)) return -5;
    if (g->lastWinner == WIN_HUMAN) {
        if (g->pCount != 0 || g->lastScore != -(int)g->cCount) return -6;
    } else if (g->lastWinner == WIN_CPU) {
        if (g->cCount != 0 || g->lastScore != -(int)g->pCount) return -6;
    } else {
        return -7;
    }
    return g->lastWinner;
}

static int play_round_random(GameState *g, int max_steps)
{
    int steps = 0;
    while (steps < max_steps) {
        steps++;
        if (!full_state_invariants(g)) return -1;        /* card/zone/limit/meld invariants */
        if (!game_state_valid(g)) return -8;             /* save validator agrees */
        if (total_cards(g) != 108) return -1;            /* card conservation broken */
        if (g->lastWinner != WIN_NONE) return finish_random_game(g);
        if (g->turn == TURN_HUMAN) {
            if (g->round == 1 && g->phase == PHASE_ACTION) {
                /* opening discard of round 1 */
                uint8_t id = g->pHand[0].id;
                uint8_t r = game_attempt_discard(g, id);
                if (r != RES_OK) return -2;
                continue;
            }
            if (g->phase == PHASE_DRAW) {
                if (game_draw_card(g, false) != RES_OK) return -3;
            }
            if (g->phase == PHASE_ACTION) {
                /* human bot: reuse CPU AI on a swapped view */
                GameState proxy = *g;
                uint8_t m, k;
                AiMove mv;
                memcpy(proxy.cHand, g->pHand, (size_t)g->pCount * sizeof(Card));
                proxy.cCount = g->pCount;
                proxy.hasOpenedCpu = g->hasOpenedHuman;
                ai_cpu_move(&proxy, &mv);
                if (mv.swapCount > 0) (void)game_attempt_joker_swap(g, mv.swapMeld[0], mv.swapCard[0]);
                for (m = 0; m < mv.meldCount; m++) {
                    uint8_t ids[5];
                    for (k = 0; k < mv.meldLen[m]; k++) ids[k] = mv.melds[m][k].id;
                    (void)game_attempt_meld(g, ids, mv.meldLen[m]);
                }
                if (g->lastWinner != WIN_NONE) return finish_random_game(g);
                {
                    uint8_t dr = RES_ERR_NEED_36;
                    if (mv.hasDiscard) dr = game_attempt_discard(g, mv.discard.id);
                    if (dr != RES_OK) {
                        /* try laying off cards onto table melds, then discard again */
                        uint8_t mi, ci, added = 0;
                        for (mi = 0; mi < g->meldCount && !added; mi++) {
                            for (ci = 0; ci < g->pCount; ci++) {
                                uint8_t id = g->pHand[ci].id;
                                if (game_add_to_meld(g, mi, &id, 1) == RES_OK) { added = 1; break; }
                            }
                        }
                        if (g->lastWinner != WIN_NONE) return finish_random_game(g);
                        if (g->pCount == 0) return -4;   /* meld-all must have set WIN_HUMAN */
                        dr = game_attempt_discard(g, g->pHand[g->pCount - 1].id);
                        if (dr != RES_OK) {
                            game_cancel_turn_melds(g);
                            dr = game_attempt_discard(g, g->pHand[g->pCount - 1].id);
                            if (dr != RES_OK) continue;   /* retry: e.g. swapped joker still to meld */
                        }
                    }
                }
            }
        } else {
            game_cpu_turn(g);
            if (g->lastWinner != WIN_NONE) return finish_random_game(g);
            if (g->round > 3000) return 99;              /* stalemate */
        }
    }
    return 98;
}

TEST(ai_work_budget_and_difficulty_pruning)
{
    static const uint8_t rich[13] = {
        52, 53, 106, 107, 8, 21, 34, 47, 60, 73, 86, 99, 62
    };
    static const uint8_t wide[13] = {
        52, 107, 57, 13, 16, 80, 82, 28, 29, 30, 93, 41, 95
    };
    GameState g;
    AiMove mv;
    Card set3[] = { C(0, 3, 0), C(2, 3, 0), C(3, 3, 0) };
    uint8_t i, d;

    /* four-joker rank-heavy Hard hand trips the work budget and falls back to
     * a legal discard without melds while exposing the diagnostic counters */
    blank_state(&g);
    g.round = 3;
    g.hasOpenedCpu = true;
    g.difficulty = DIFF_HARD;
    for (i = 0; i < 13; i++) g.cHand[i] = CI(rich[i]);
    g.cCount = 13;
    g.pCount = 10;
    ai_cpu_move(&g, &mv);
    CHECK(ai_budget_hits > 0);
    CHECK(ai_work_used >= AI_WORK_LIMIT);
    CHECK(ai_cand_limit == AI_CAND_HARD);
    CHECK(mv.hasDiscard);
    CHECK(mv.meldCount == 0);
    CHECK(game_find_in_hand(g.cHand, g.cCount, mv.discard.id) != NO_CARD);

    /* the highest-work exact position from the external 2,822-case
     * development fixture (case 2698) stays under budget and keeps its 4
     * melds and TS discard */
    blank_state(&g);
    g.round = 3;
    g.hasOpenedCpu = false;
    g.difficulty = DIFF_HARD;
    for (i = 0; i < 13; i++) g.cHand[i] = CI(wide[i]);
    g.cCount = 13;
    g.pCount = 12;
    ai_cpu_move(&g, &mv);
    CHECK(ai_budget_hits == 0);
    CHECK(ai_work_used < AI_WORK_LIMIT);
    CHECK(ai_cand_limit == AI_CAND_HARD);
    CHECK(mv.meldCount == 4);
    CHECK(mv.hasDiscard);
    CHECK(game_find_in_hand(g.cHand, g.cCount, mv.discard.id) != NO_CARD);

    /* a normal Hard hand stays under budget and resets the per-turn counters */
    setup_ai_state(&g, set3, 3, true, DIFF_HARD);
    ai_cpu_move(&g, &mv);
    CHECK(ai_budget_hits == 0);
    CHECK(ai_work_used > 0 && ai_work_used < AI_WORK_LIMIT);
    CHECK(ai_cand_limit == AI_CAND_HARD);
    CHECK(mv.meldCount == 1 && mv.meldLen[0] == 3);

    /* Easy/Medium use lower candidate caps (difficulty-aware pruning) */
    for (d = DIFF_EASY; d <= DIFF_MEDIUM; d++) {
        blank_state(&g);
        g.round = 3;
        g.hasOpenedCpu = true;
        g.difficulty = d;
        for (i = 0; i < 13; i++) g.cHand[i] = CI(rich[i]);
        g.cCount = 13;
        g.pCount = 10;
        rng_seed(0x55 + d);
        ai_cpu_move(&g, &mv);
        CHECK(ai_cand_limit == ((d == DIFF_EASY) ? AI_CAND_EASY : AI_CAND_MEDIUM));
        CHECK(mv.hasDiscard);
        CHECK(game_find_in_hand(g.cHand, g.cCount, mv.discard.id) != NO_CARD);
    }
}

TEST(full_random_games)
{
    int gi, wins_h = 0, wins_c = 0, stalls = 0, errors = 0;
    int max_melds = 0, max_meld_len = 0, max_round = 0;
    rng_seed(0x1234);                                         /* independent of earlier tests */
    for (gi = 0; gi < 120; gi++) {
        GameState g;
        int res;
        game_init(&g);
        g.difficulty = (uint8_t)(gi % 3);
        res = play_round_random(&g, 20000);
        if (res == WIN_HUMAN) wins_h++;
        else if (res == WIN_CPU) wins_c++;
        else if (res == 99) stalls++;
        else errors++;
        if (g.meldCount > max_melds) max_melds = g.meldCount;
        {
            int mi;
            for (mi = 0; mi < g.meldCount; mi++) {
                if (g.meldLen[mi] > max_meld_len) max_meld_len = g.meldLen[mi];
            }
        }
        if (g.round > max_round) max_round = g.round;
    }
    printf("     sim: H=%d C=%d stalls=%d errors=%d max_melds=%d max_meld_len=%d max_round=%d\n",
           wins_h, wins_c, stalls, errors, max_melds, max_meld_len, max_round);
    CHECK(errors == 0);
    CHECK(wins_h > 20);
    CHECK(wins_c > 20);
    CHECK(stalls < 10);
    CHECK(max_melds <= MAX_MELDS);
    CHECK(max_meld_len <= MAX_MELD_CARDS);
}

int main(void)
{
    int ok = 1;
    ok &= run_test(rules_runs, "rules_runs");
    ok &= run_test(rules_sets, "rules_sets");
    ok &= run_test(rules_jokers, "rules_jokers");
    ok &= run_test(deck_and_init, "deck_and_init");
    ok &= run_test(opening_under_36, "opening_under_36");
    ok &= run_test(opening_without_pure_run, "opening_without_pure_run");
    ok &= run_test(opening_success_and_win, "opening_success_and_win");
    ok &= run_test(opening_then_add_same_turn, "opening_then_add_same_turn");
    ok &= run_test(meld_add_and_validation, "meld_add_and_validation");
    ok &= run_test(find_add_meld_focus_target, "find_add_meld_focus_target");
    ok &= run_test(joker_swaps, "joker_swaps");
    ok &= run_test(add_returns_replaced_joker, "add_returns_replaced_joker");
    ok &= run_test(win_conditions, "win_conditions");
    ok &= run_test(jolly_hand, "jolly_hand");
    ok &= run_test(draw_and_discard_pile, "draw_and_discard_pile");
    ok &= run_test(deck_reshuffle_when_empty, "deck_reshuffle_when_empty");
    ok &= run_test(cpu_basic_turn, "cpu_basic_turn");
    ok &= run_test(cpu_win_last_card, "cpu_win_last_card");
    ok &= run_test(cpu_plays_melds_hard, "cpu_plays_melds_hard");
    ok &= run_test(cpu_picks_up_discard_joker, "cpu_picks_up_discard_joker");
    ok &= run_test(cpu_draw_phase_low_rounds, "cpu_draw_phase_low_rounds");
    ok &= run_test(ai_finds_basic_melds, "ai_finds_basic_melds");
    ok &= run_test(ai_discard_hard_rules, "ai_discard_hard_rules");
    ok &= run_test(ai_opening_constraints, "ai_opening_constraints");
    ok &= run_test(ai_easy_limits, "ai_easy_limits");
    ok &= run_test(cards_model_and_sorting, "cards_model_and_sorting");
    ok &= run_test(hand_sort_alternates_suit_colors, "hand_sort_alternates_suit_colors");
    ok &= run_test(init_defaults_and_joker_hunt, "init_defaults_and_joker_hunt");
    ok &= run_test(rules_edge_cases, "rules_edge_cases");
    ok &= run_test(rules_organize_stale_jokers_and_high_ace, "rules_organize_stale_jokers_and_high_ace");
    ok &= run_test(run_joker_pin_blocks_shifted_add, "run_joker_pin_blocks_shifted_add");
    ok &= run_test(rules_fourteen_card_run, "rules_fourteen_card_run");
    ok &= run_test(opening_add_gate, "opening_add_gate");
    ok &= run_test(opening_add_to_created_meld_points, "opening_add_to_created_meld_points");
    ok &= run_test(turn_adds_points_and_cancel_mixed, "turn_adds_points_and_cancel_mixed");
    ok &= run_test(cancel_addition_restores_joker_rep, "cancel_addition_restores_joker_rep");
    ok &= run_test(joker_swap_errors, "joker_swap_errors");
    ok &= run_test(discard_take_joker_swap, "discard_take_joker_swap");
    ok &= run_test(draw_and_undo_edge_cases, "draw_and_undo_edge_cases");
    ok &= run_test(discard_draw_card_zero_requirement, "discard_draw_card_zero_requirement");
    ok &= run_test(failed_discard_is_transactional, "failed_discard_is_transactional");
    ok &= run_test(jolly_rules_and_win, "jolly_rules_and_win");
    ok &= run_test(jolly_sort_and_turn_edge_guards, "jolly_sort_and_turn_edge_guards");
    ok &= run_test(undo_dispatch_engine_rules, "undo_dispatch_engine_rules");
    ok &= run_test(win_via_add_and_scores, "win_via_add_and_scores");
    ok &= run_test(meld_all_and_empty_hand_wins, "meld_all_and_empty_hand_wins");
    ok &= run_test(cpu_draw_source_rules, "cpu_draw_source_rules");
    ok &= run_test(cpu_split_equals_full_turn, "cpu_split_equals_full_turn");
    ok &= run_test(ai_medium_easy_and_rng, "ai_medium_easy_and_rng");
    ok &= run_test(ai_pure_and_card_objective, "ai_pure_and_card_objective");
    ok &= run_test(ai_opponent_tracking_and_dead_cards, "ai_opponent_tracking_and_dead_cards");
    ok &= run_test(ai_complete_meld_generation, "ai_complete_meld_generation");
    ok &= run_test(ai_hard_layoffs_win, "ai_hard_layoffs_win");
    ok &= run_test(ai_hard_takes_useful_discard, "ai_hard_takes_useful_discard");
    ok &= run_test(ai_hard_takes_jolly_win, "ai_hard_takes_jolly_win");
    ok &= run_test(ai_swap_planning_and_obligations, "ai_swap_planning_and_obligations");
    ok &= run_test(error_paths_leave_state_unchanged, "error_paths_leave_state_unchanged");
    ok &= run_test(save_validation_accepts_valid_states, "save_validation_accepts_valid_states");
    ok &= run_test(save_validation_corrupt_corpus_rejected, "save_validation_corrupt_corpus_rejected");
    ok &= run_test(ai_work_budget_and_difficulty_pruning, "ai_work_budget_and_difficulty_pruning");
    ok &= run_test(cpu_layoff_keeps_set_jokers, "cpu_layoff_keeps_set_jokers");
    ok &= run_test(full_random_games, "full_random_games");
    printf("\n%d tests, %d failures\n", tests_run, tests_failed);
    return ok && tests_failed == 0 ? 0 : 1;
}
