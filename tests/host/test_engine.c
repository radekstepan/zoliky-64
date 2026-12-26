/*
 * Host-side unit tests for the Zoliky/64 mechanics engine.
 * The engine sources are shared verbatim with the C64 build.
 *
 * Build & run:  make test
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "../../src/game/cards.h"
#include "../../src/game/rules.h"
#include "../../src/game/engine.h"
#include "../../src/game/ai.h"

/* ---------- deterministic RNG for host tests ---------- */
static uint32_t rng_state = 0x12345678u;
uint8_t rng_next(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return (uint8_t)(rng_state >> 24);
}
void rng_seed(uint16_t seed) { rng_state = (uint32_t)seed * 2654435761u + 1u; }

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
 *  Full random game simulation (engine + AI both seats)
 * ============================================================ */

static int play_round_random(GameState *g, int max_steps)
{
    int steps = 0;
    while (steps < max_steps) {
        steps++;
        if (total_cards(g) != 108) return -1;           /* card conservation broken */
        if (g->lastWinner != WIN_NONE) return g->lastWinner;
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
                if (g->lastWinner != WIN_NONE) return g->lastWinner;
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
                        if (g->lastWinner != WIN_NONE) return g->lastWinner;
                        if (g->pCount == 0) return WIN_HUMAN;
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
            if (g->lastWinner != WIN_NONE) return g->lastWinner;
            if (g->round > 3000) return 99;              /* stalemate */
        }
    }
    return 98;
}

TEST(full_random_games)
{
    int gi, wins_h = 0, wins_c = 0, stalls = 0, errors = 0;
    int max_melds = 0, max_meld_len = 0, max_round = 0;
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
    ok &= run_test(joker_swaps, "joker_swaps");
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
    ok &= run_test(full_random_games, "full_random_games");
    printf("\n%d tests, %d failures\n", tests_run, tests_failed);
    return ok && tests_failed == 0 ? 0 : 1;
}
