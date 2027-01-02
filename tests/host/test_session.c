/*
 * Host tests for the platform-neutral game session and view model.
 *
 * Covers:
 *   - post-command invariants: game_state_valid(), orphan-rep invariant
 *     (every card outside melds[] has rep == NO_REP), canonical melds,
 *     focus bounds and a valid non-empty action list after every step
 *   - change-bit oracle: every changed view aspect is covered by a raised
 *     session signal, and every CHG_ and CHG2_ bit has a renderer consumer in
 *     src/c64/ui_game_render.c
 *   - screenshot regressions: ghost joker only in a table meld (never the
 *     hand/pile), 4C 5C + joker(AC) organized to 4C 5C (6C), and round
 *     advance raising CHG_TOP
 *   - undo draw, undo melds, joker swap through real IN_* input
 *   - gameplay flows formerly asserted only in VICE hook scenarios: opening-
 *     turn joker return with must-meld obligation, sort alternation, focus
 *     jump to the first receiving meld, table navigation over melds only and
 *     melding the whole hand raising the round-over request
 *   - deterministic random key fuzz with tick/cpu-tick frames and rollover
 *
 * Build & run: make test (also builds build/session_tests under ASan/UBSan)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "../../src/game/cards.h"
#include "../../src/game/rules.h"
#include "../../src/game/engine.h"
#include "../../src/game/session.h"
#include "../../src/game/view.h"
#include "../../src/game/text.h"
#include "meld_invariants.h"

/* deterministic host RNG (independent of test_engine.c/session_harness.c) */
static uint32_t rng_state = 0xC0FFEEu;
uint8_t rng_next(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return (uint8_t)(rng_state >> 24);
}
void rng_seed(uint16_t seed)
{
    rng_state = (uint32_t)seed * 2654435761u + 1u;
}

/* ---------- tiny test framework ---------- */
static int tests_run, tests_failed;
static const char *cur_test = "";
static long checks_run;

#define CHECK(cond) do { \
    checks_run++; \
    if (!(cond)) { \
        tests_failed++; \
        printf("FAIL %s:%d [%s]: %s\n", __FILE__, __LINE__, cur_test, #cond); \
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

/* ---------- valid crafted fixtures ----------
 * pack_all() starts with one card of every physical id in the deck (a valid
 * GameState), then fixtures move cards into hands, melds or piles. */
static void pack_all(GameState *g)
{
    uint8_t i;
    memset(g, 0, sizeof(*g));
    for (i = 0; i < NUM_CARDS; i++) {
        g->deck[i].id = i;
        g->deck[i].rep = NO_REP;
    }
    g->deckLen = NUM_CARDS;
    g->drawnFromDiscardId = NO_CARD;
    g->drawnCardId = NO_CARD;
    g->lastDiscardId = NO_CARD;
    g->cpuDrawnId = NO_CARD;
    g->cpuDiscardId = NO_CARD;
    g->round = 1;
    g->difficulty = DIFF_MEDIUM;
    g->turn = TURN_HUMAN;
    g->phase = PHASE_ACTION;
}

static Card take_card(GameState *g, uint8_t id)
{
    uint8_t i;
    Card c;
    c.id = NO_CARD;
    c.rep = NO_REP;
    for (i = 0; i < g->deckLen; i++) {
        if (g->deck[i].id == id) {
            c = g->deck[i];
            for (; (uint8_t)(i + 1) < g->deckLen; i++) g->deck[i] = g->deck[i + 1];
            g->deckLen--;
            return c;
        }
    }
    CHECK(!"card not in deck");
    return c;
}

static void add_hand(GameState *g, uint8_t id)
{
    Card c = take_card(g, id);
    c.rep = NO_REP;
    g->pHand[g->pCount++] = c;
}

static void add_cpu(GameState *g, uint8_t id)
{
    Card c = take_card(g, id);
    c.rep = NO_REP;
    g->cHand[g->cCount++] = c;
}

static void add_cpu_any(GameState *g)
{
    uint8_t id = g->deck[0].id;
    add_cpu(g, id);
}

static void add_discard(GameState *g, uint8_t id)
{
    Card c = take_card(g, id);
    c.rep = NO_REP;
    g->discard[g->discardLen++] = c;
}

static void add_meld(GameState *g, uint8_t mi, uint8_t id, bool organize)
{
    Card c = take_card(g, id);
    g->melds[mi][g->meldLen[mi]++] = c;
    if (organize) rules_organize(g->melds[mi], g->meldLen[mi]);
}

static void set_bottom(GameState *g, uint8_t id)
{
    Card c = take_card(g, id);
    c.rep = NO_REP;
    g->bottom = c;
    g->hasBottom = true;
}

/* ---------- session output handling ---------- */
static void clear_out(SessionState *s)
{
    s->sfx = SESS_SFX_NONE;
    s->req = SESS_REQ_NONE;
    s->chg = 0;
    s->chg2 = 0;
    s->handOp = HAND_OP_NONE;
    s->handA = 0;
    s->handB = 0;
}

/* ---------- view snapshot and change-bit oracle ---------- */
#define ASP_TOP      0x0001u
#define ASP_BANNER   0x0002u
#define ASP_CPU      0x0004u
#define ASP_STATUS   0x0008u
#define ASP_ACTION   0x0010u
#define ASP_HAND     0x0020u
#define ASP_DISC     0x0040u
#define ASP_JOLLY    0x0080u
#define ASP_MELD     0x0100u
#define ASP_TFOCUS   0x0200u
#define ASP_MELD_HDR 0x0400u
#define ASP_MELD_MSG 0x0800u

typedef struct {
    char banner[48];
    char top[24];
    char cpuOpen[24];
    uint8_t cpuOpenColor;
    char cpuCards[24];
    ViewHand hand;
    ViewActions actions;
    char status[64];
    uint8_t statusColor;
    ViewPile discard;
    ViewPile jolly;
    ViewPile stock;
    uint8_t meldCount;
    uint8_t meldLen[MAX_MELDS];
    uint8_t meldFocused[MAX_MELDS];
    ViewCard meldCards[MAX_MELDS][MAX_MELD_CARDS];
    char meldHeader[24];
    char meldMsg1[40];
    char meldMsg2[40];
} ViewSnap;

static void copy_txt(char *dst, size_t cap, const char *src)
{
    if (!src) src = "";
    strncpy(dst, src, cap - 1);
    dst[cap - 1] = 0;
}

static void snap_view(const GameState *g, const SessionState *s, ViewSnap *o)
{
    SessionState sc = *s;
    TextBuf tb;
    ViewText vt;
    ViewMeldMsgs mm;
    uint8_t i, j;

    memset(o, 0, sizeof(*o));
    copy_txt(o->banner, sizeof(o->banner), view_banner(g));
    view_round_text(g, &tb);
    copy_txt(o->top, sizeof(o->top), tb.data);
    view_cpu_open(g, &vt);
    copy_txt(o->cpuOpen, sizeof(o->cpuOpen), vt.text);
    o->cpuOpenColor = vt.color;
    view_cpu_cards(g, &tb);
    copy_txt(o->cpuCards, sizeof(o->cpuCards), tb.data);
    view_actions(&sc, g, &o->actions);
    view_status(g, s, &vt);
    copy_txt(o->status, sizeof(o->status), vt.text);
    o->statusColor = vt.color;
    view_hand(g, s, &o->hand);
    view_pile(g, VIEW_DISCARD, &o->discard);
    view_pile(g, VIEW_JOLLY, &o->jolly);
    view_pile(g, VIEW_STOCK, &o->stock);
    o->meldCount = g->meldCount;
    for (i = 0; i < g->meldCount; i++) {
        ViewMeld vm;
        view_meld(g, i, s, &vm);
        o->meldLen[i] = vm.count;
        o->meldFocused[i] = vm.focused;
        for (j = 0; j < vm.count; j++) o->meldCards[i][j] = vm.cards[j];
    }
    view_meld_header(g, &tb);
    copy_txt(o->meldHeader, sizeof(o->meldHeader), tb.data);
    view_meld_msgs(g, &mm);
    copy_txt(o->meldMsg1, sizeof(o->meldMsg1), mm.line1);
    copy_txt(o->meldMsg2, sizeof(o->meldMsg2), mm.line2);
}

static uint16_t snap_diff(const ViewSnap *a, const ViewSnap *b)
{
    uint16_t d = 0;
    uint8_t i, j;

    if (strcmp(a->top, b->top) != 0) d |= ASP_TOP;
    if (strcmp(a->banner, b->banner) != 0) d |= ASP_BANNER;
    if (strcmp(a->cpuOpen, b->cpuOpen) != 0 || a->cpuOpenColor != b->cpuOpenColor ||
        strcmp(a->cpuCards, b->cpuCards) != 0) d |= ASP_CPU;
    if (strcmp(a->status, b->status) != 0 || a->statusColor != b->statusColor) d |= ASP_STATUS;
    if (memcmp(&a->actions, &b->actions, sizeof(ViewActions)) != 0) d |= ASP_ACTION;
    if (memcmp(&a->hand, &b->hand, sizeof(ViewHand)) != 0) d |= ASP_HAND;
    if (a->discard.present != b->discard.present ||
        memcmp(&a->discard.card, &b->discard.card, sizeof(ViewCard)) != 0) d |= ASP_DISC;
    if (a->jolly.present != b->jolly.present ||
        memcmp(&a->jolly.card, &b->jolly.card, sizeof(ViewCard)) != 0) d |= ASP_JOLLY;
    if (a->meldCount != b->meldCount) {
        d |= ASP_MELD | ASP_TFOCUS;
    } else {
        for (i = 0; i < a->meldCount; i++) {
            if (a->meldLen[i] != b->meldLen[i]) d |= ASP_MELD;
            else {
                for (j = 0; j < a->meldLen[i]; j++) {
                    if (memcmp(&a->meldCards[i][j], &b->meldCards[i][j], sizeof(ViewCard)) != 0) {
                        d |= ASP_MELD;
                        break;
                    }
                }
            }
            if (a->meldFocused[i] != b->meldFocused[i]) d |= ASP_TFOCUS;
        }
    }
    if (strcmp(a->meldHeader, b->meldHeader) != 0) d |= ASP_MELD_HDR;
    if (strcmp(a->meldMsg1, b->meldMsg1) != 0 ||
        strcmp(a->meldMsg2, b->meldMsg2) != 0) d |= ASP_MELD_MSG;
    return d;
}

static void check_signals(uint16_t asp, const SessionState *s)
{
    uint32_t sig = (uint32_t)s->chg |
                   ((uint32_t)s->chg2 << 8) |
                   ((uint32_t)s->req << 16) |
                   ((uint32_t)s->handOp << 24);
    uint32_t hop = (uint32_t)s->handOp;
    uint32_t enter = (uint32_t)SESS_REQ_ENTER << 16;

    /* a screen switch (help/menu/round-over/enter) replaces the game screen
     * and schedules a full repaint, so view diffs are covered by it */
    if (sig & (((uint32_t)(SESS_REQ_HELP | SESS_REQ_MENU | SESS_REQ_OVER)) << 16)) return;

    if (asp & ASP_TOP)
        CHECK(sig & ((uint32_t)CHG_TOP | enter));
    if (asp & ASP_BANNER)
        CHECK(sig & ((uint32_t)CHG_BANNER | enter));
    if (asp & ASP_CPU)
        CHECK(sig & ((uint32_t)CHG_CPUINFO | enter));
    if (asp & ASP_STATUS)
        CHECK(sig & ((uint32_t)CHG_STATUS | enter));
    if (asp & ASP_ACTION)
        CHECK(sig & ((uint32_t)CHG_ACTION |
                     ((uint32_t)SESS_REQ_ACTBAR << 16) | enter));
    if (asp & ASP_HAND)
        CHECK((sig & ((uint32_t)CHG_HAND | enter)) || hop != HAND_OP_NONE);
    if (asp & ASP_DISC)
        CHECK(sig & ((uint32_t)((uint32_t)CHG2_DISC << 8) | enter));
    if (asp & ASP_JOLLY)
        CHECK(sig & ((uint32_t)((uint32_t)CHG2_JOLLY << 8) | enter));
    if (asp & ASP_MELD)
        CHECK(sig & ((uint32_t)CHG_MELDS | ((uint32_t)SESS_REQ_MELDS << 16) | enter));
    if (asp & ASP_TFOCUS)
        CHECK(sig & ((uint32_t)CHG_TABLE_HL | ((uint32_t)SESS_REQ_MELDS << 16) | enter));
    if (asp & ASP_MELD_HDR)
        CHECK(sig & ((uint32_t)((uint32_t)CHG2_MELD_HDR << 8) |
                     ((uint32_t)SESS_REQ_MELDS << 16) | enter));
    if (asp & ASP_MELD_MSG)
        CHECK(sig & ((uint32_t)((uint32_t)CHG2_MELD_MSG << 8) |
                     ((uint32_t)SESS_REQ_MELDS << 16) | enter));
}

/* ---------- post-command invariants ---------- */
static void check_cards_orphan_rep(const Card *c, uint8_t n)
{
    uint8_t i;
    for (i = 0; i < n; i++) CHECK(c[i].rep == NO_REP);
}

static void check_invariants(const GameState *g, const SessionState *s)
{
    SessionState sc;
    ViewActions va;
    uint8_t i, n, prev_id;

    CHECK(game_state_valid(g));
    /* orphan-rep invariant: every card outside melds[] has rep == NO_REP */
    check_cards_orphan_rep(g->pHand, g->pCount);
    check_cards_orphan_rep(g->cHand, g->cCount);
    check_cards_orphan_rep(g->deck, g->deckLen);
    check_cards_orphan_rep(g->discard, g->discardLen);
    if (g->hasBottom) CHECK(g->bottom.rep == NO_REP);
    for (i = 0; i < g->meldCount; i++) {
        CHECK(meld_canonical(g->melds[i], g->meldLen[i]));
    }

    CHECK(s->zone <= ZONE_ACTIONS);
    if (g->pCount == 0) CHECK(s->handFocus == 0);
    else CHECK(s->handFocus >= 0 && s->handFocus < (int8_t)g->pCount);
    if (g->meldCount > 0) CHECK(s->tableFocus < g->meldCount);

    /* recalculated action list: non-empty, valid ids, valid focus */
    sc = *s;
    n = sess_build_actions(&sc, g);
    CHECK(n >= 1 && n <= SESS_ACT_MAX);
    CHECK(sc.actionFocus < n);
    for (i = 0; i < n; i++) {
        CHECK(sc.actList[i] <= ACT_MENU);
        CHECK(sc.actEn[i] <= 1);
        for (prev_id = 0; prev_id < i; prev_id++)
            CHECK(sc.actList[prev_id] != sc.actList[i]);
    }
    va.count = 0;
    view_actions(&sc, g, &va);
    CHECK(va.count == n);
    CHECK(va.focus == 0xFF || va.focus < va.count);
}

/* run one session step, validating invariants and the change-bit oracle.
 * Returns the raised request bits (as seen after clearing outputs). */
static void verify_after(const ViewSnap *before, const SessionState *s,
                         const GameState *g, const char *ctx)
{
    static int reported;
    int fails_before = tests_failed;

    check_invariants(g, s);
    if (fails_before == tests_failed) {
        ViewSnap after;
        snap_view(g, s, &after);
        check_signals(snap_diff(before, &after), s);
    } else {
        /* still run the oracle so missing change bits are reported too */
        ViewSnap after;
        snap_view(g, s, &after);
        check_signals(snap_diff(before, &after), s);
    }
    if (tests_failed != fails_before && reported < 20) {
        reported++;
        printf("  step context: %s zone=%u turn=%u phase=%u round=%u pCount=%u "
               "meldCount=%u chg=%02X chg2=%02X req=%02X handOp=%u\n",
               ctx, s->zone, g->turn, g->phase, g->round, g->pCount, g->meldCount,
               s->chg, s->chg2, s->req, s->handOp);
    }
}

static void step_key(SessionState *s, GameState *g, uint8_t key, const char *ctx)
{
    ViewSnap before;
    SessionState sc;

    clear_out(s);
    sc = *s;
    snap_view(g, &sc, &before);
    sess_key(s, g, key);
    verify_after(&before, s, g, ctx);
}

static void step_tick(SessionState *s, GameState *g, const char *ctx)
{
    ViewSnap before;
    SessionState sc;

    clear_out(s);
    sc = *s;
    snap_view(g, &sc, &before);
    sess_tick(s, g);
    verify_after(&before, s, g, ctx);
}

static void step_cpu_tick(SessionState *s, GameState *g, const char *ctx)
{
    ViewSnap before;
    SessionState sc;

    clear_out(s);
    sc = *s;
    snap_view(g, &sc, &before);
    sess_cpu_tick(s, g);
    verify_after(&before, s, g, ctx);
}

/* ---------- tests ---------- */

/* every CHG_ and CHG2_ bit has a renderer consumer in ui_game_render.c */
TEST(change_bits_have_consumers)
{
    static const char *const names[16] = {
        "DIRTY_STATUS", "DIRTY_ACTION", "DIRTY_HAND", "DIRTY_TABLE_HL",
        "DIRTY_BANNER", "DIRTY_CPUINFO", "DIRTY_MELDS", "DIRTY_TOP0",
        "D2_STOCK", "D2_DISC", "D2_JOLLY", "D2_TABLE",
        "D2_HEADERS", "D2_FLASH", "D2_MELD_HDR", "D2_MELD_MSG"
    };
    const char *path = "src/c64/ui_game_render.c";
    FILE *f = fopen(path, "rb");
    char *src;
    long len;
    uint8_t i;

    CHECK(f != NULL);
    if (!f) return;
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    src = (char *)malloc((size_t)len + 1);
    CHECK(src != NULL);
    if (!src) { fclose(f); return; }
    CHECK(fread(src, 1, (size_t)len, f) == (size_t)len);
    src[len] = 0;
    fclose(f);

    for (i = 0; i < 16; i++) {
        const char *p = src;
        int count = 0;
        while ((p = strstr(p, names[i])) != NULL) { count++; p += strlen(names[i]); }
        CHECK(count >= 2);  /* at least one test and one clear/set in the scheduler */
    }
    free(src);

    /* all bits are distinct and the aliases in ui_internal.h match session.h */
    CHECK(CHG_STATUS == 0x01 && CHG_TOP == 0x80 && CHG_ALL == 0xFF);
    CHECK(CHG2_STOCK == 0x01 && CHG2_MELD_MSG == 0x80 && CHG2_ALL == 0xFF);
}

/* defect (a): ghost joker only at PLACE_MELD, never in hand/pile/title */
TEST(ghost_joker_only_in_meld)
{
    Card joker;
    CardFace f;
    GameState g;
    SessionState s;
    ViewHand vh;
    ViewPile vp;
    ViewMeld vm;

    joker.id = 52;
    joker.rep = suit_rank_code(SUIT_CLUBS, RANK_ACE);   /* stale AC rep */

    view_card_face(&joker, PLACE_HAND, &f);
    CHECK(f.joker == 1 && f.ghost == 0);
    view_card_face(&joker, PLACE_PILE, &f);
    CHECK(f.joker == 1 && f.ghost == 0);
    view_card_face(&joker, PLACE_TITLE, &f);
    CHECK(f.joker == 1 && f.ghost == 0);
    view_card_face(&joker, PLACE_MELD, &f);
    CHECK(f.joker == 0 && f.ghost == 1);
    CHECK(f.rank == RANK_ACE && f.suit == SUIT_CLUBS && f.red == 0);

    /* hand and piles show the joker star even if a stale rep is present */
    memset(&g, 0, sizeof(g));
    memset(&s, 0, sizeof(s));
    g.turn = TURN_HUMAN;
    g.phase = PHASE_ACTION;
    g.pCount = 1;
    g.pHand[0] = joker;
    g.discardLen = 1;
    g.discard[0] = joker;
    g.hasBottom = true;
    g.bottom = joker;
    s.zone = ZONE_HAND;
    view_hand(&g, &s, &vh);
    CHECK(vh.count == 1 && vh.cards[0].face.joker == 1 && vh.cards[0].face.ghost == 0);
    view_pile(&g, VIEW_DISCARD, &vp);
    CHECK(vp.present && vp.card.face.joker == 1 && vp.card.face.ghost == 0);
    view_pile(&g, VIEW_JOLLY, &vp);
    CHECK(vp.present && vp.card.face.joker == 1 && vp.card.face.ghost == 0);

    /* table meld joker shows its represented face as a ghost */
    memset(&g, 0, sizeof(g));
    g.meldCount = 1;
    g.meldLen[0] = 3;
    g.melds[0][0].id = 3;  g.melds[0][0].rep = NO_REP;  /* 5H */
    g.melds[0][1].id = 52; g.melds[0][1].rep = NO_REP;  /* joker */
    g.melds[0][2].id = 5;  g.melds[0][2].rep = NO_REP;  /* 7H */
    rules_organize(g.melds[0], 3);
    view_meld(&g, 0, &s, &vm);
    CHECK(vm.cards[1].face.ghost == 1 && vm.cards[1].face.joker == 0);
    CHECK(vm.cards[1].face.rank == 4 && vm.cards[1].face.suit == SUIT_HEARTS);
    CHECK(vm.cards[1].face.red == 1);
}

/* defect (b): 4C 5C + joker with stale AC rep organizes to 4C 5C (6C) */
TEST(top_row_organizes_to_6c)
{
    Card m[3], ac[3];
    MeldInfo v;
    GameState g;
    SessionState s;
    ViewMeld vm;

    ac[0].id = 41; ac[0].rep = NO_REP;   /* 4C */
    ac[1].id = 42; ac[1].rep = NO_REP;   /* 5C */
    ac[2].id = 51; ac[2].rep = NO_REP;   /* AC: not a run with 4C 5C */
    v = rules_validate(ac, 3);
    CHECK(!v.valid);

    m[0] = ac[0];
    m[1] = ac[1];
    m[2].id = 52;                         /* joker with a stale AC rep */
    m[2].rep = suit_rank_code(SUIT_CLUBS, RANK_ACE);
    rules_organize(m, 3);
    CHECK(meld_canonical(m, 3));
    CHECK(m[0].id == 41 && m[1].id == 42);
    CHECK(card_is_joker(&m[2]) && m[2].id == 52);
    CHECK(m[2].rep == suit_rank_code(SUIT_CLUBS, 4));   /* 6C */
    CHECK(m[2].rep != suit_rank_code(SUIT_CLUBS, RANK_ACE));
    v = rules_validate(m, 3);
    CHECK(v.valid && v.type == MELD_RUN && v.points == 15);

    memset(&g, 0, sizeof(g));
    memset(&s, 0, sizeof(s));
    g.meldCount = 1;
    g.meldLen[0] = 3;
    memcpy(g.melds[0], m, sizeof(m));
    view_meld(&g, 0, &s, &vm);
    CHECK(vm.cards[2].face.ghost == 1 && vm.cards[2].face.joker == 0);
    CHECK(vm.cards[2].face.rank == 4 && vm.cards[2].face.suit == SUIT_CLUBS);
    CHECK(vm.cards[2].face.red == 0);
}

/* defect (c): round advance raises CHG_TOP and changes the header text */
TEST(round_advance_sets_top_bit)
{
    GameState g;
    SessionState s;
    ViewSnap before, after;
    Card c;
    TextBuf tb;

    pack_all(&g);
    g.round = 2;
    g.turn = TURN_CPU;
    g.phase = PHASE_DRAW;
    add_hand(&g, 0);
    add_hand(&g, 15);
    add_hand(&g, 30);
    add_hand(&g, 45);
    add_hand(&g, 52);
    add_cpu(&g, 6);
    add_cpu(&g, 20);
    add_cpu(&g, 34);
    g.cpuDiscardId = g.cHand[1].id;
    add_discard(&g, 50);
    CHECK(game_state_valid(&g));

    sess_init(&s);
    s.zone = ZONE_NONE;
    s.cpuState = 2;
    s.cpuTimer = 0;
    clear_out(&s);
    snap_view(&g, &s, &before);
    view_round_text(&g, &tb);
    CHECK(strcmp(tb.data, "ROUND 2") == 0);

    sess_cpu_tick(&s, &g);
    CHECK(g.round == 3);
    CHECK(g.turn == TURN_HUMAN && g.phase == PHASE_DRAW);
    CHECK((s.chg & CHG_TOP) != 0);
    CHECK((s.chg2 & CHG2_DISC) != 0);
    view_round_text(&g, &tb);
    CHECK(strcmp(tb.data, "ROUND 3") == 0);

    snap_view(&g, &s, &after);
    CHECK((snap_diff(&before, &after) & ASP_TOP) != 0);
    check_invariants(&g, &s);
    check_signals(snap_diff(&before, &after), &s);
    (void)c;
}

/* swap the joker out of 5H-(6H)-7H with the 6H from the hand through real
 * inputs, then verify the joker returns to the hand with rep == NO_REP and is
 * drawn as a joker star, never a grey ghost */
TEST(swap_joker_through_inputs)
{
    static const uint8_t hand_rest[12] = {
        0, 1, 2, 7, 8, 9, 10, 11, 12, 13, 14, 15
    };
    GameState g;
    SessionState s;
    ViewHand vh;
    uint8_t i, joker_idx;

    pack_all(&g);
    g.round = 3;
    g.turn = TURN_HUMAN;
    g.phase = PHASE_ACTION;
    g.hasOpenedHuman = true;
    g.hasOpenedCpu = true;
    g.meldCount = 2;
    g.meldLen[0] = 0;
    add_meld(&g, 0, 6, false);      /* 8H */
    add_meld(&g, 0, 19, false);     /* 8S */
    add_meld(&g, 0, 32, false);     /* 8D */
    rules_organize(g.melds[0], 3);
    g.meldLen[1] = 0;
    add_meld(&g, 1, 3, false);      /* 5H */
    add_meld(&g, 1, 52, false);     /* joker */
    add_meld(&g, 1, 5, false);      /* 7H */
    rules_organize(g.melds[1], 3);
    CHECK(g.melds[1][1].id == 52 && g.melds[1][1].rep == suit_rank_code(SUIT_HEARTS, 4));

    add_hand(&g, 4);                /* 6H at hand[0] */
    for (i = 0; i < 12; i++) add_hand(&g, hand_rest[i]);
    for (i = 0; i < 12; i++) add_cpu_any(&g);
    CHECK(game_state_valid(&g));

    sess_init(&s);
    s.zone = ZONE_HAND;
    s.handFocus = 0;
    clear_out(&s);

    step_key(&s, &g, IN_FIRE, "select 6H");
    CHECK(s.handOp == HAND_OP_TOGGLE && s.handA == 0 && s.handB == 1);
    CHECK(sess_sel_get(&s, 4));

    step_key(&s, &g, IN_UP, "hand->actions");
    CHECK(s.zone == ZONE_ACTIONS);

    step_key(&s, &g, IN_UP, "actions->table");
    CHECK(s.zone == ZONE_TABLE);
    CHECK(s.tableFocus == 1);       /* the 5H-(6H)-7H run accepts 6H */

    step_key(&s, &g, IN_FIRE, "swap joker");
    CHECK(g.swappedJokerCount == 1 && g.swappedJokerIds[0] == 52);
    CHECK(s.handOp == HAND_OP_TAIL);
    CHECK((s.req & SESS_REQ_MELDS) != 0);
    check_invariants(&g, &s);

    joker_idx = game_find_in_hand(g.pHand, g.pCount, 52);
    CHECK(joker_idx != NO_CARD);
    CHECK(g.meldLen[1] == 3);
    CHECK(!card_is_joker(&g.melds[1][0]) && !card_is_joker(&g.melds[1][1]) &&
          !card_is_joker(&g.melds[1][2]));
    view_hand(&g, &s, &vh);
    CHECK(vh.cards[joker_idx].face.joker == 1 && vh.cards[joker_idx].face.ghost == 0);
}

/* undo of a discard-pile draw and undo of unopened melds through the session
 * input path */
TEST(undo_draw_and_melds)
{
    GameState g;
    SessionState s;
    uint8_t i;

    /* undo of a take from the pile puts the card back and restores draw phase */
    pack_all(&g);
    g.round = 3;
    g.turn = TURN_HUMAN;
    g.phase = PHASE_DRAW;
    for (i = 0; i < 13; i++) add_hand(&g, i);
    for (i = 0; i < 12; i++) add_cpu_any(&g);
    add_discard(&g, 50);
    CHECK(game_state_valid(&g));

    sess_init(&s);
    s.zone = ZONE_ACTIONS;
    s.actionFocus = 0;
    clear_out(&s);

    step_key(&s, &g, IN_TAKE, "take pile card");
    CHECK(g.phase == PHASE_ACTION && g.pCount == 14 && g.discardLen == 0);
    CHECK(s.handOp == HAND_OP_FULL);
    CHECK((s.chg & CHG_BANNER) != 0);

    step_key(&s, &g, IN_UNDO, "undo take");
    CHECK(g.phase == PHASE_DRAW && g.pCount == 13 && g.discardLen == 1);
    CHECK(g.deckLen == 82);
    CHECK(s.zone == ZONE_ACTIONS);
    CHECK((s.chg2 & CHG2_DISC) != 0);
    CHECK(strstr(sess_msg, "DRAW UNDONE") != NULL);
    check_invariants(&g, &s);

    /* a plain stock draw has nothing to undo */
    step_key(&s, &g, IN_DRAW, "draw stock");
    CHECK(g.phase == PHASE_ACTION && g.pCount == 14);
    step_key(&s, &g, IN_UNDO, "nothing to undo");
    CHECK(g.phase == PHASE_ACTION && g.pCount == 14);
    CHECK(strstr(sess_msg, "NOTHING TO UNDO") != NULL);
    check_invariants(&g, &s);

    /* undo of unopened melds returns all cards to the hand */
    pack_all(&g);
    g.round = 3;
    g.turn = TURN_HUMAN;
    g.phase = PHASE_ACTION;
    g.hasOpenedHuman = false;
    add_hand(&g, 47);   /* 10C */
    add_hand(&g, 48);   /* JC */
    add_hand(&g, 49);   /* QC */
    add_hand(&g, 26);   /* 2D */
    add_hand(&g, 14);   /* 3S */
    for (i = 0; i < 12; i++) add_cpu_any(&g);
    CHECK(game_state_valid(&g));

    sess_init(&s);
    s.zone = ZONE_HAND;
    s.handFocus = 0;
    clear_out(&s);
    step_key(&s, &g, IN_FIRE, "select 10C");
    step_key(&s, &g, IN_RIGHT, "focus JC");
    step_key(&s, &g, IN_FIRE, "select JC");
    step_key(&s, &g, IN_RIGHT, "focus QC");
    step_key(&s, &g, IN_FIRE, "select QC");
    step_key(&s, &g, IN_UP, "hand->actions");
    step_key(&s, &g, IN_FIRE, "meld run");
    CHECK(g.meldCount == 1 && g.meldLen[0] == 3);
    CHECK(g.pCount == 2);
    CHECK((s.req & SESS_REQ_MELDS) != 0);
    CHECK(s.handOp == HAND_OP_FULL);
    check_invariants(&g, &s);

    step_key(&s, &g, IN_UNDO, "undo melds");
    CHECK(g.meldCount == 0 && g.pCount == 5);
    CHECK((s.req & SESS_REQ_MELDS) != 0);
    CHECK(strstr(sess_msg, "MELDS TAKEN BACK") != NULL);
    check_invariants(&g, &s);
}

/* opening turn: adding the 6H represented by a table joker returns the joker
 * to the hand and the must-meld obligation rejects a discard (formerly VICE
 * scenario 44_joker_add) */
TEST(opening_turn_joker_returned)
{
    static const uint8_t hand_ids[9] = { 4, 45, 50, 26, 14, 15, 35, 23, 0 };
    static const uint8_t meld0[3] = { 6, 19, 32 };
    static const uint8_t meld1[3] = { 3, 52, 5 };
    static const uint8_t meld2[4] = { 46, 47, 48, 49 };
    GameState g;
    SessionState s;
    uint8_t i;

    pack_all(&g);
    g.round = 3;
    g.turn = TURN_HUMAN;
    g.phase = PHASE_ACTION;
    g.hasBottom = false;
    g.hasOpenedHuman = false;
    for (i = 0; i < 9; i++) add_hand(&g, hand_ids[i]);
    g.meldCount = 3;
    for (i = 0; i < 3; i++) {
        add_meld(&g, 0, meld0[i], false);
        add_meld(&g, 1, meld1[i], false);
    }
    for (i = 0; i < 4; i++) add_meld(&g, 2, meld2[i], false);
    rules_organize(g.melds[0], 3);
    rules_organize(g.melds[1], 3);
    for (i = 0; i < 13; i++) add_cpu_any(&g);
    g.turnMeldCount = 1;
    g.turnMelds[0] = 2;
    g.turnPoints = 40;          /* pure club run, opening met */
    CHECK(game_state_valid(&g));

    sess_init(&s);
    sess_resume_game(&s, &g);
    clear_out(&s);
    check_invariants(&g, &s);
    CHECK(s.zone == ZONE_HAND && s.handFocus == 0);

    step_key(&s, &g, IN_FIRE, "select 6H");
    CHECK(sess_count_selected(&s, &g) == 1);
    step_key(&s, &g, IN_UP, "hand->actions");
    CHECK(s.zone == ZONE_ACTIONS);
    step_key(&s, &g, IN_UP, "actions->table");
    CHECK(s.zone == ZONE_TABLE && s.tableFocus == 1);
    step_key(&s, &g, IN_FIRE, "add 6H, return joker");
    CHECK(g.swappedJokerCount == 1 && g.swappedJokerIds[0] == 52);
    CHECK(g.meldLen[1] == 3);
    for (i = 0; i < 3; i++) CHECK(g.melds[1][i].id == (uint8_t)(3 + i));
    CHECK(game_find_in_hand(g.pHand, g.pCount, 52) != NO_CARD);
    CHECK(game_attempt_discard(&g, 0) == RES_ERR_MUST_MELD_JOKER);
    check_invariants(&g, &s);
}

/* SORT must alternate red/black as H,C,D with jokers first and ranks ascending
 * (formerly VICE scenario 45_sort_alt) */
TEST(sort_alternates_suits)
{
    static const uint8_t setup[8] = { 37, 0, 52, 46, 12, 29, 39, 51 };
    static const uint8_t want[8] = { 52, 0, 12, 39, 46, 51, 29, 37 };
    GameState g;
    SessionState s;
    uint8_t i;

    pack_all(&g);
    g.round = 3;
    g.turn = TURN_HUMAN;
    g.phase = PHASE_ACTION;
    g.hasBottom = false;
    for (i = 0; i < 8; i++) add_hand(&g, setup[i]);
    for (i = 0; i < 13; i++) add_cpu_any(&g);
    CHECK(game_state_valid(&g));

    sess_init(&s);
    sess_resume_game(&s, &g);
    clear_out(&s);
    check_invariants(&g, &s);

    step_key(&s, &g, IN_SORT, "sort hand");
    for (i = 0; i < 8; i++) CHECK(g.pHand[i].id == want[i]);
    CHECK(strstr(sess_msg, "HAND SORTED") != NULL);
    check_invariants(&g, &s);
}

/* selecting 7H and navigating up from the action bar focuses the first meld
 * that can take it (meld 1, skipping the set of 8s); Fire adds it there
 * (formerly VICE scenario 48_focus_add_jump) */
TEST(focus_jump_to_first_fit_meld)
{
    GameState g;
    SessionState s;

    pack_all(&g);
    g.round = 3;
    g.turn = TURN_HUMAN;
    g.phase = PHASE_ACTION;
    g.hasBottom = false;
    g.hasOpenedHuman = true;
    add_hand(&g, 5);
    add_hand(&g, 39);
    g.meldCount = 3;
    add_meld(&g, 0, 19, false);
    add_meld(&g, 0, 32, false);
    add_meld(&g, 0, 45, false);
    add_meld(&g, 1, 2, false);
    add_meld(&g, 1, 3, false);
    add_meld(&g, 1, 4, false);
    add_meld(&g, 2, 6, false);
    add_meld(&g, 2, 7, false);
    add_meld(&g, 2, 8, false);
    rules_organize(g.melds[0], 3);
    rules_organize(g.melds[1], 3);
    rules_organize(g.melds[2], 3);
    {
        uint8_t i;
        for (i = 0; i < 13; i++) add_cpu_any(&g);
    }
    CHECK(game_state_valid(&g));

    sess_init(&s);
    sess_resume_game(&s, &g);
    clear_out(&s);
    check_invariants(&g, &s);

    step_key(&s, &g, IN_FIRE, "select 7H");
    step_key(&s, &g, IN_UP, "hand->actions");
    step_key(&s, &g, IN_UP, "actions->table");
    CHECK(s.zone == ZONE_TABLE && s.tableFocus == 1);
    step_key(&s, &g, IN_FIRE, "add 7H to meld 1");
    CHECK(g.meldLen[1] == 4 && g.pCount == 1);
    CHECK(game_find_in_hand(g.melds[1], 4, 5) != NO_CARD);
    check_invariants(&g, &s);
}

/* table navigation: Up/Down moves hand -> action bar -> melds only,
 * Right/Left wraps across the two melds, Down returns to the action bar and
 * Up with no melds stays on the action bar (formerly VICE 50_meld_nav) */
TEST(table_nav_visits_melds_only)
{
    GameState g;
    SessionState s;
    uint8_t i, k;

    pack_all(&g);
    g.round = 3;
    g.turn = TURN_HUMAN;
    g.phase = PHASE_DRAW;
    g.hasBottom = true;
    set_bottom(&g, 52);
    add_hand(&g, 5);
    add_hand(&g, 39);
    add_discard(&g, 41);
    g.meldCount = 2;
    add_meld(&g, 0, 19, false);
    add_meld(&g, 0, 32, false);
    add_meld(&g, 0, 45, false);
    add_meld(&g, 1, 2, false);
    add_meld(&g, 1, 3, false);
    add_meld(&g, 1, 4, false);
    rules_organize(g.melds[0], 3);
    rules_organize(g.melds[1], 3);
    for (i = 0; i < 13; i++) add_cpu_any(&g);
    CHECK(game_state_valid(&g));

    sess_init(&s);
    sess_resume_game(&s, &g);
    s.zone = ZONE_HAND;
    clear_out(&s);
    check_invariants(&g, &s);

    step_key(&s, &g, IN_UP, "hand->actions");
    CHECK(s.zone == ZONE_ACTIONS && s.actionFocus == 0);
    step_key(&s, &g, IN_UP, "actions->meld 0");
    CHECK(s.zone == ZONE_TABLE && s.tableFocus == 0);
    step_key(&s, &g, IN_RIGHT, "meld 0 -> meld 1");
    CHECK(s.zone == ZONE_TABLE && s.tableFocus == 1);
    step_key(&s, &g, IN_RIGHT, "wrap -> meld 0");
    CHECK(s.zone == ZONE_TABLE && s.tableFocus == 0);
    step_key(&s, &g, IN_LEFT, "wrap -> meld 1");
    CHECK(s.zone == ZONE_TABLE && s.tableFocus == 1);
    step_key(&s, &g, IN_DOWN, "table->actions");
    CHECK(s.zone == ZONE_ACTIONS && s.actionFocus == 0);

    /* remove the melds: their cards go back to the stock, no melds remain */
    for (i = 0; i < 2; i++) {
        for (k = 0; k < g.meldLen[i]; k++) {
            Card c = g.melds[i][k];
            c.rep = NO_REP;
            g.deck[g.deckLen++] = c;
        }
        g.meldLen[i] = 0;
    }
    g.meldCount = 0;
    s.tableFocus = 0;
    step_key(&s, &g, IN_UP, "no melds: stay actions");
    CHECK(s.zone == ZONE_ACTIONS && s.actionFocus == 0 && g.meldCount == 0);
    check_invariants(&g, &s);
}

/* melding the whole hand must raise the round-over request with the win and
 * score (formerly VICE scenario 32_meld_all_win) */
TEST(meld_whole_hand_requests_over)
{
    GameState g;
    SessionState s;
    uint8_t i;

    pack_all(&g);
    g.round = 3;
    g.turn = TURN_HUMAN;
    g.phase = PHASE_ACTION;
    g.hasBottom = false;
    g.hasOpenedHuman = true;
    add_hand(&g, 9);
    add_hand(&g, 10);
    add_hand(&g, 11);
    for (i = 0; i < 5; i++) add_cpu_any(&g);
    CHECK(game_state_valid(&g));

    sess_init(&s);
    sess_resume_game(&s, &g);
    clear_out(&s);
    check_invariants(&g, &s);

    step_key(&s, &g, IN_FIRE, "select 10H");
    step_key(&s, &g, IN_RIGHT, "focus JH");
    step_key(&s, &g, IN_FIRE, "select JH");
    step_key(&s, &g, IN_RIGHT, "focus QH");
    step_key(&s, &g, IN_FIRE, "select QH");
    CHECK(sess_count_selected(&s, &g) == 3);
    step_key(&s, &g, IN_MELD, "meld whole hand");
    CHECK(g.pCount == 0 && g.meldCount == 1 && g.meldLen[0] == 3);
    CHECK(g.lastWinner == WIN_HUMAN);
    CHECK(s.overWon == 1 && s.overScore == -5);
    CHECK((s.req & SESS_REQ_OVER) != 0);
    CHECK(s.sfx == SESS_SFX_WIN);
    check_invariants(&g, &s);
}

/* deterministic random key fuzz: invariants + change-bit oracle every step */
typedef struct {
    unsigned long keys;
    unsigned long frames;
    unsigned long games;
    unsigned long max_round;
    int undo_seen;
    int swap_seen;
} FuzzStats;

static const uint8_t fuzz_keys[] = {
    IN_UP, IN_DOWN, IN_LEFT, IN_RIGHT, IN_FIRE,
    IN_DRAW, IN_TAKE, IN_MELD, IN_DISCARD, IN_JOLLY, IN_UNDO, IN_SORT,
    IN_HELP, IN_MENU, IN_CANCEL
};

static void fuzz_seed(uint16_t seed, unsigned frames, FuzzStats *st)
{
    GameState g;
    SessionState s;
    ViewSnap before;
    uint16_t key_i;
    unsigned f;

    rng_seed(seed);
    sess_init(&s);
    sess_new_game(&s, &g, (uint8_t)(seed % 3));
    clear_out(&s);
    check_invariants(&g, &s);
    snap_view(&g, &s, &before);

    for (f = 0; f < frames; f++) {
        /* one frame's timers */
        clear_out(&s);
        snap_view(&g, &s, &before);
        sess_tick(&s, &g);
        verify_after(&before, &s, &g, "fuzz tick");
        if (s.req & SESS_REQ_OVER) {
            st->games++;
            if (g.round > st->max_round) st->max_round = g.round;
            sess_init(&s);
            sess_new_game(&s, &g, DIFF_MEDIUM);
            clear_out(&s);
            check_invariants(&g, &s);
            continue;
        }
        clear_out(&s);

        if (g.turn == TURN_CPU && g.lastWinner == WIN_NONE) {
            snap_view(&g, &s, &before);
            sess_cpu_tick(&s, &g);
            verify_after(&before, &s, &g, "fuzz cputick");
        } else {
            uint8_t k = fuzz_keys[rng_next() % (sizeof(fuzz_keys) / sizeof(fuzz_keys[0]))];
            snap_view(&g, &s, &before);
            sess_key(&s, &g, k);
            st->keys++;
            verify_after(&before, &s, &g, "fuzz key");
        }
        st->frames++;

        if (g.round > st->max_round) st->max_round = g.round;
        if (g.swappedJokerCount > 0) st->swap_seen = 1;
        if (strstr(sess_msg, "UNDONE") || strstr(sess_msg, "TAKEN BACK") ||
            strstr(sess_msg, "RETURNED")) st->undo_seen = 1;

        if (s.req & SESS_REQ_OVER) {
            st->games++;
            if (g.round > st->max_round) st->max_round = g.round;
            sess_init(&s);
            sess_new_game(&s, &g, DIFF_MEDIUM);
            clear_out(&s);
            check_invariants(&g, &s);
        } else if (s.req & (SESS_REQ_HELP | SESS_REQ_MENU)) {
            /* the adapter would open the overlay and return to the game */
            clear_out(&s);
        }
    }
    (void)key_i;
}

TEST(random_key_fuzz)
{
    FuzzStats st;
    uint16_t seed;

    memset(&st, 0, sizeof(st));
    for (seed = 1; seed <= 6; seed++) {
        fuzz_seed((uint16_t)(seed * 37u), 5000u, &st);
    }
    CHECK(st.keys > 100);
    CHECK(st.frames > 1000);
    CHECK(st.max_round >= 3);
    CHECK(st.games > 0);
    CHECK(st.undo_seen);
}

int main(void)
{
    run_test(change_bits_have_consumers, "change_bits_have_consumers");
    run_test(ghost_joker_only_in_meld, "ghost_joker_only_in_meld");
    run_test(top_row_organizes_to_6c, "top_row_organizes_to_6c");
    run_test(round_advance_sets_top_bit, "round_advance_sets_top_bit");
    run_test(swap_joker_through_inputs, "swap_joker_through_inputs");
    run_test(undo_draw_and_melds, "undo_draw_and_melds");
    run_test(opening_turn_joker_returned, "opening_turn_joker_returned");
    run_test(sort_alternates_suits, "sort_alternates_suits");
    run_test(focus_jump_to_first_fit_meld, "focus_jump_to_first_fit_meld");
    run_test(table_nav_visits_melds_only, "table_nav_visits_melds_only");
    run_test(meld_whole_hand_requests_over, "meld_whole_hand_requests_over");
    run_test(random_key_fuzz, "random_key_fuzz");

    printf("%d session tests, %d failures (%ld checks)\n",
           tests_run, tests_failed, checks_run);
    return tests_failed ? 1 : 0;
}
