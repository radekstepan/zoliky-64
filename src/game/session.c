/*
 * session.c - platform-neutral game session for Zoliky/64
 *
 * Ported from src/c64/ui_game.c: focus zones, card selection, status message,
 * action bar model, CPU turn pacing and the command handlers behind each IN_*
 * input. Anything that touches the screen, the sound chip, the disk or the
 * redraw scheduler is reported through the output fields of SessionState
 * (sfx / req / chg / chg2 / handOp) and applied by the thin C64 adapter in
 * src/c64/ui_game.c.
 */
#include "session.h"
#include "ai.h"
#include <string.h>

/* shared UI text; the C64 build keeps the same data regions as before */
#pragma data( data )
static const char *const take_round_msg = "TAKE PILE FROM ROUND 3 ON";
#pragma data( ro_gap_hi )
const char cpu_thinking_msg[] = "CPU IS THINKING...";
#pragma data( ro_gap_hi )
static const char *const res_msgs[27] = {
    "NOT NOW",
    "NO MELDING IN ROUNDS 1-2",
    "INVALID MELD - CHECK CARDS",
    "TABLE IS FULL",
    "NEEDS 36+ POINTS TO OPEN",
    "NEEDS A PURE RUN (NO JOKER)",
    "DOES NOT FIT THAT MELD",
    "OPEN FIRST, THEN SWAP JOKERS",
    "NO JOKER IN THAT MELD",
    "JOKER POSITION UNKNOWN",
    "CARD NOT IN HAND",
    "NEED THE CARD THE JOKER SHOWS",
    "SET NEEDS 4 CARDS TO SWAP A JOKER",
    "DECK AND PILE ARE EMPTY",
    "PILE IS EMPTY",
    "JOLLY HAND: MELD ALL BUT ONE",
    "MELD THE CARD YOU TOOK FROM THE PILE",
    "MELD THE SWAPPED JOKER FIRST",
    "CANNOT DISCARD A SWAPPED JOKER",
    "OPEN BEFORE GOING OUT",
    "JOLLY HAND FROM ROUND 3 ON",
    "ALREADY OPENED - NO JOLLY HAND",
    "NEED 12 CARDS FOR JOLLY HAND",
    "JOLLY CARD ALREADY TAKEN",
    "TAKE JOLLY CARD AT TURN START",
    "NO SUCH MELD",
    "NOTHING TO UNDO"
};
#pragma data( data )
SESS_STATIC_ASSERT(res_msgs_count, sizeof(res_msgs) / sizeof(res_msgs[0]) == 27);
SESS_STATIC_ASSERT(res_msgs_order, RES_ERR_MELD_INDEX == 26 && RES_ERR_CANNOT_UNDO == 27 &&
                   RES_ERR_JOLLY_UNDO == 28);

/* the shared bounded string builder lives where it did before (bss_high,
 * next to GameState) so every screen and the host harness read one buffer */
#pragma section( bss_high, 0, , , bss )
#pragma bss( bss_high )
TextBuf sbuf;
#pragma bss( bss )
SESS_STATIC_ASSERT(sbuf_cap, sizeof(sbuf.data) == TEXT_CAP && sizeof(sbuf.len) == 1);

/* the live session instance: on the C64 Oscar64 puts it in the extended
 * zero page (like the UI globals it replaces), which keeps every field access
 * two bytes; the startup does not clear zero-page globals, so ui_init() calls
 * sess_init(&sess) before the first screen. Host tests use their own
 * SessionState instances. */
#ifdef __C64__
#define SESS_ZEROPAGE __zeropage
#else
#define SESS_ZEROPAGE
#endif
SESS_ZEROPAGE SessionState sess;

/* large buffers live outside zero page like the UI globals they replace */
#pragma section( bss_ai, 0, , , bss )
#pragma bss( bss_ai )
uint8_t sess_sel[14];
char sess_msg[SESS_MSG_CAP];
#pragma bss( bss )
SESS_STATIC_ASSERT(sess_sel_size, sizeof(sess_sel) == 14);
SESS_STATIC_ASSERT(sess_msg_cap, sizeof(sess_msg) == SESS_MSG_CAP);

#define SESS_EV(k) ((uint16_t)(1u << (k)))

/* ---------------- selection ---------------- */

void sess_sel_clear(SessionState *s)
{
    (void)s;
    memset(sess_sel, 0, sizeof(sess_sel));
}

bool sess_sel_get(const SessionState *s, uint8_t id)
{
    (void)s;
    return ((sess_sel[id >> 3] >> (id & 7)) & 1) != 0;
}

static void sel_put(SessionState *s, uint8_t id, bool on)
{
    (void)s;
    if (on) sess_sel[id >> 3] |= (uint8_t)(1u << (id & 7));
    else sess_sel[id >> 3] &= (uint8_t)~(1u << (id & 7));
}

uint8_t sess_count_selected(const SessionState *s, const GameState *g)
{
    uint8_t i, n = 0;
    for (i = 0; i < g->pCount; i++) {
        if (sess_sel_get(s, g->pHand[i].id)) n++;
    }
    return n;
}

static uint8_t collect_selected(const SessionState *s, const GameState *g, uint8_t *ids)
{
    uint8_t i, n = 0;
    for (i = 0; i < g->pCount; i++) {
        if (sess_sel_get(s, g->pHand[i].id)) ids[n++] = g->pHand[i].id;
    }
    return n;
}

/* ---------------- status message ---------------- */

void sess_set_msg(SessionState *s, const char *text, uint8_t color, uint16_t frames)
{
    text_copy(sess_msg, SESS_MSG_CAP, text);
    s->msgColor = color;
    s->msgTimer = frames;
    s->chg |= CHG_STATUS;
}

const char *sess_res_text(uint8_t r)
{
    if (r == 0 || r > 27) return "NOT POSSIBLE";
    return res_msgs[r - 1];
}

/* ---------------- screen entry ---------------- */

void sess_init(SessionState *s)
{
    memset(s, 0, sizeof(*s));
    s->sfx = SESS_SFX_NONE;
    s->zone = ZONE_NONE;
    s->handFocus = 0;
    sess_sel_clear(s);
    sess_msg[0] = 0;
}

static void sess_enter_common(SessionState *s, GameState *g)
{
    sess_sel_clear(s);
    sess_clamp_hand_focus(s, g);
    s->cpuState = 0;
    s->cpuTimer = 0;
    s->cpuFlashTimer = 0;
    sess_msg[0] = 0;
    s->msgTimer = 0;
    s->req |= SESS_REQ_ENTER;
}

void sess_new_game(SessionState *s, GameState *g, uint8_t difficulty)
{
    game_init(g);
    g->difficulty = difficulty;
    s->zone = ZONE_HAND;
    s->handFocus = 0;
    s->tableFocus = 0;
    s->actionFocus = 0;
    sess_enter_common(s, g);
    s->sfx = SESS_SFX_DEAL;
    sess_set_msg(s, "DISCARD ONE CARD TO START THE GAME", COL_YELLOW, 90);
}

void sess_resume_game(SessionState *s, GameState *g)
{
    if (g->turn == TURN_HUMAN) {
        if (g->phase == PHASE_DRAW) {
            s->zone = ZONE_ACTIONS;
            s->actionFocus = 0;
        } else {
            s->zone = ZONE_HAND;
        }
    } else {
        s->zone = ZONE_NONE;
    }
    s->handFocus = 0;
    s->tableFocus = 0;
    s->actionFocus = 0;
    sess_enter_common(s, g);
    sess_set_msg(s, "SAVED GAME LOADED", COL_LTGREEN, 60);
}

/* ---------------- game over ---------------- */

int8_t sess_hof_score(const GameState *g, uint8_t won)
{
    return won ? (int8_t)(-g->lastScore) : g->lastScore;
}

void sess_game_over(SessionState *s, GameState *g, uint8_t winner)
{
    s->cpuState = 0;
    s->zone = ZONE_NONE;
    s->handFocus = 0;
    s->tableFocus = 0;
    s->actionFocus = 0;
    s->overWon = (winner == WIN_HUMAN) ? 1 : 0;
    s->overScore = g->lastScore;      /* negative in both cases */
    s->overRounds = g->round;
    s->sfx = s->overWon ? SESS_SFX_WIN : SESS_SFX_LOSE;
    s->req |= SESS_REQ_OVER;
}

/* ---------------- human actions ---------------- */

static void do_draw(SessionState *s, GameState *g, bool fromDiscard)
{
    uint8_t r;
    if (!(g->turn == TURN_HUMAN && g->phase == PHASE_DRAW)) {
        s->sfx = SESS_SFX_INVALID;
        if (g->turn == TURN_HUMAN)
            sess_set_msg(s, "DISCARD A CARD TO END YOUR TURN", COL_LTRED, 60);
        return;
    }
    r = game_draw_card(g, fromDiscard);
    if (r != RES_OK) {
        s->sfx = SESS_SFX_INVALID;
        sess_set_msg(s, sess_res_text(r), COL_LTRED, 70);
        return;
    }
    s->sfx = fromDiscard ? SESS_SFX_MOVE : SESS_SFX_DRAW;
    if (fromDiscard) {
        text_reset(&sbuf);
        text_app(&sbuf, "TOOK ");
        text_app_card(&sbuf, &g->pHand[g->pCount - 1]);
        text_app(&sbuf, " - MUST MELD IT THIS TURN!");
        sess_set_msg(s, sbuf.data, COL_YELLOW, 80);
    } else {
        text_reset(&sbuf);
        text_app(&sbuf, "DREW ");
        text_app_card(&sbuf, &g->pHand[g->pCount - 1]);
        sess_set_msg(s, sbuf.data, COL_LTGREEN, 45);
    }
    s->zone = ZONE_HAND;
    s->handFocus = (int8_t)(g->pCount - 1);
    s->handOp = HAND_OP_FULL;
    s->chg |= CHG_BANNER | CHG_ACTION | CHG_STATUS | CHG_TABLE_HL;
    if (fromDiscard) s->chg2 |= CHG2_DISC;
}

static void do_meld(SessionState *s, GameState *g)
{
    uint8_t ids[MAX_HAND];
    uint8_t n = collect_selected(s, g, ids);
    uint8_t r;
    if (n == 0) {
        s->sfx = SESS_SFX_INVALID;
        sess_set_msg(s, "SELECT CARDS FIRST", COL_LTRED, 60);
        return;
    }
    r = game_attempt_meld(g, ids, n);
    if (r == RES_OK) {
        sess_sel_clear(s);
        if (g->lastWinner == WIN_HUMAN) {
            sess_game_over(s, g, WIN_HUMAN);
            return;
        }
        s->sfx = SESS_SFX_MELD;
        if (!g->hasOpenedHuman) sess_set_msg(s, "MELDS PLACED - CHECK OPENING", COL_LTGREEN, 60);
        else sess_set_msg(s, "MELDED!", COL_LTGREEN, 45);
        sess_clamp_hand_focus(s, g);
        s->handOp = HAND_OP_FULL;
        s->req |= SESS_REQ_MELDS;
        s->req |= SESS_REQ_ACTBAR;
        s->chg |= CHG_STATUS | CHG_TABLE_HL;
    } else {
        s->sfx = SESS_SFX_INVALID;
        sess_set_msg(s, sess_res_text(r), COL_LTRED, 80);
    }
}

static void do_discard(SessionState *s, GameState *g)
{
    uint8_t ids[MAX_HAND];
    uint8_t n = collect_selected(s, g, ids);
    uint8_t r;
    if (n == 0 && s->zone == ZONE_HAND && g->pCount > 0) {
        sess_clamp_hand_focus(s, g);
        ids[0] = g->pHand[s->handFocus].id;
        n = 1;
    }
    if (n != 1) {
        s->sfx = SESS_SFX_INVALID;
        sess_set_msg(s, "SELECT ONE CARD TO DISCARD", COL_LTRED, 60);
        return;
    }
    r = game_attempt_discard(g, ids[0]);
    if (r != RES_OK) {
        s->sfx = SESS_SFX_INVALID;
        sess_set_msg(s, sess_res_text(r), COL_LTRED, 80);
        return;
    }
    sess_sel_clear(s);
    s->sfx = SESS_SFX_DISCARD;
    if (g->lastWinner == WIN_HUMAN) {
        sess_game_over(s, g, WIN_HUMAN);
        return;
    }
    text_reset(&sbuf);
    text_app(&sbuf, "YOU DISCARDED ");
    text_app_card(&sbuf, &g->discard[g->discardLen - 1]);
    text_app(&sbuf, " - CPU'S TURN");
    sess_set_msg(s, sbuf.data, COL_LTGREEN, 60);
    sess_clamp_hand_focus(s, g);
    s->zone = ZONE_NONE;
    s->cpuState = 0;
    s->cpuTimer = 14;
    s->cpuFlashTimer = 0;
    s->handOp = HAND_OP_FULL;
    s->chg |= CHG_BANNER | CHG_ACTION | CHG_STATUS | CHG_TABLE_HL;
    s->chg2 |= CHG2_DISC;
}

static void do_add_to_meld(SessionState *s, GameState *g, uint8_t mi)
{
    uint8_t ids[MAX_HAND];
    uint8_t n = collect_selected(s, g, ids);
    uint8_t r;
    if (n == 0) {
        s->sfx = SESS_SFX_INVALID;
        sess_set_msg(s, "SELECT CARDS, THEN FIRE ON A MELD", COL_LTRED, 60);
        return;
    }
    if (n == 1) {
        uint8_t si = game_find_in_hand(g->pHand, g->pCount, ids[0]);
        r = game_attempt_joker_swap(g, mi, ids[0]);
        if (r == RES_OK) {
            sess_sel_clear(s);
            s->sfx = SESS_SFX_MOVE;
            sess_set_msg(s, sess_res_text(RES_ERR_MUST_MELD_JOKER), COL_YELLOW, 70);
            sess_clamp_hand_focus(s, g);
            s->handOp = HAND_OP_TAIL;
            s->handA = si;
            s->req |= SESS_REQ_MELDS;
            s->req |= SESS_REQ_ACTBAR;
            s->chg |= CHG_STATUS | CHG_TABLE_HL;
            return;
        }
    }
    r = game_add_to_meld(g, mi, ids, n);
    if (r == RES_OK) {
        sess_sel_clear(s);
        if (g->lastWinner == WIN_HUMAN) {
            sess_game_over(s, g, WIN_HUMAN);
            return;
        }
        s->sfx = SESS_SFX_MOVE;
        sess_set_msg(s, "CARD ADDED", COL_LTGREEN, 45);
        sess_clamp_hand_focus(s, g);
        s->handOp = HAND_OP_FULL;
        s->req |= SESS_REQ_MELDS;
        s->req |= SESS_REQ_ACTBAR;
        s->chg |= CHG_STATUS | CHG_TABLE_HL;
    } else {
        s->sfx = SESS_SFX_INVALID;
        sess_set_msg(s, sess_res_text(r), COL_LTRED, 80);
    }
}

static void do_undo(SessionState *s, GameState *g)
{
    int8_t r = game_undo(g);

    if (r == 0) {
        s->sfx = SESS_SFX_INVALID;
        sess_set_msg(s, sess_res_text(RES_ERR_CANNOT_UNDO), COL_LTRED, 50);
        return;
    }
    if (r < 0) {
        sess_set_msg(s, sess_res_text((uint8_t)(-r)), COL_LTRED, 60);
        return;
    }
    sess_sel_clear(s);
    s->sfx = SESS_SFX_SELECT;
    sess_clamp_hand_focus(s, g);
    if (r == GAME_UNDO_MELDS) {
        sess_set_msg(s, "MELDS TAKEN BACK", COL_LTGREEN, 50);
        if (s->zone == ZONE_TABLE) {
            if (g->meldCount == 0) {
                s->zone = ZONE_ACTIONS;
                s->actionFocus = 0;
            } else if (s->tableFocus >= g->meldCount) {
                s->tableFocus = (uint8_t)(g->meldCount - 1);
            }
        }
        s->req |= SESS_REQ_MELDS;
    } else {
        sess_set_msg(s, (r == GAME_UNDO_DRAW) ? "DRAW UNDONE" : "JOLLY CARD RETURNED",
                     COL_LTGREEN, 50);
        s->zone = ZONE_ACTIONS;
        s->actionFocus = 0;
        s->chg2 |= (r == GAME_UNDO_DRAW) ? CHG2_DISC : CHG2_JOLLY;
        s->chg |= CHG_BANNER;
    }
    s->handOp = HAND_OP_FULL;
    s->chg |= CHG_ACTION | CHG_STATUS | CHG_TABLE_HL;
}

static void do_sort(SessionState *s, GameState *g)
{
    int8_t f = (s->zone == ZONE_HAND) ? s->handFocus : 0;
    uint8_t fid = NO_CARD;
    uint8_t i;
    if (g->isJollyTurn) return;
    if (f >= 0 && f < (int8_t)g->pCount) fid = g->pHand[f].id;
    if (sort_hand(g->pHand, g->pCount)) s->handOp = HAND_OP_FULL;
    for (i = 0; i < g->pCount; i++) {
        if (g->pHand[i].id == fid) { s->handFocus = (int8_t)i; break; }
    }
    s->sfx = SESS_SFX_SELECT;
    sess_set_msg(s, "HAND SORTED", COL_LTGREEN, 40);
}

static void do_jolly(SessionState *s, GameState *g)
{
    uint8_t r = game_attempt_jolly(g);
    if (r == RES_OK) {
        sess_sel_clear(s);
        s->sfx = SESS_SFX_JOLLY;
        sess_set_msg(s, "JOLLY HAND! MELD ALL BUT ONE", COL_YELLOW, 100);
        s->zone = ZONE_HAND;
        sess_clamp_hand_focus(s, g);
        s->handOp = HAND_OP_FULL;
        s->chg |= CHG_BANNER | CHG_ACTION | CHG_STATUS | CHG_TABLE_HL;
        s->chg2 |= CHG2_JOLLY;
    } else {
        s->sfx = SESS_SFX_INVALID;
        sess_set_msg(s, sess_res_text(r), COL_LTRED, 80);
    }
}

static void exec_action(SessionState *s, GameState *g, uint8_t id)
{
    switch (id) {
    case ACT_DRAW: do_draw(s, g, false); break;
    case ACT_TAKE:
        if (g->round < 3) { s->sfx = SESS_SFX_INVALID; sess_set_msg(s, take_round_msg, COL_LTRED, 70); }
        else if (g->discardLen == 0) { s->sfx = SESS_SFX_INVALID; sess_set_msg(s, sess_res_text(RES_ERR_NO_DISCARD), COL_LTRED, 60); }
        else do_draw(s, g, true);
        break;
    case ACT_JOLLY:
        if (g->round < 3) { s->sfx = SESS_SFX_INVALID; sess_set_msg(s, sess_res_text(RES_ERR_JOLLY_ROUND), COL_LTRED, 70); }
        else if (g->pCount != 12) { s->sfx = SESS_SFX_INVALID; sess_set_msg(s, sess_res_text(RES_ERR_JOLLY_12CARDS), COL_LTRED, 70); }
        else do_jolly(s, g);
        break;
    case ACT_MELD: do_meld(s, g); break;
    case ACT_DISCARD: do_discard(s, g); break;
    case ACT_UNDO: do_undo(s, g); break;
    case ACT_SORT: do_sort(s, g); break;
    case ACT_MENU: s->req |= SESS_REQ_MENU; break;
    }
}

static void toggle_hand_card(SessionState *s, GameState *g)
{
    if (s->handFocus < 0 || s->handFocus >= (int8_t)g->pCount) return;
    {
        uint8_t id = g->pHand[s->handFocus].id;
        bool on = !sess_sel_get(s, id);
        sel_put(s, id, on);
        s->sfx = on ? SESS_SFX_SELECT : SESS_SFX_MOVE;
        s->handOp = HAND_OP_TOGGLE;
        s->handA = (uint8_t)s->handFocus;
        s->handB = on ? 1 : 0;
        if (g->phase == PHASE_ACTION) s->req |= SESS_REQ_ACTBAR;
        s->chg |= CHG_STATUS;
    }
}

static void enter_table_zone(SessionState *s, GameState *g)
{
    uint8_t mi = NO_CARD;
    if (g->meldCount == 0) {
        s->sfx = SESS_SFX_INVALID;
        return;
    }
    if (g->phase == PHASE_ACTION) {
        uint8_t ids[MAX_HAND];
        if (collect_selected(s, g, ids) == 1) mi = game_find_add_meld(g, ids[0]);
    }
    s->zone = ZONE_TABLE;
    s->tableFocus = (mi != NO_CARD) ? mi : 0;
    s->sfx = SESS_SFX_SELECT;
    s->req |= SESS_REQ_ACTBAR;
    s->chg |= CHG_TABLE_HL | CHG_STATUS;
}

static void table_activate(SessionState *s, GameState *g)
{
    do_add_to_meld(s, g, s->tableFocus);
}

/* ---------------- CPU turn driver ---------------- */

static void enter_human_draw_phase(SessionState *s)
{
    s->cpuState = 0;
    s->cpuTimer = 0;
    s->zone = ZONE_ACTIONS;
    s->actionFocus = 0;
    s->handFocus = 0;
    s->tableFocus = 0;
    s->cpuFlashTimer = 0;
    sess_sel_clear(s);
    sess_msg[0] = 0;
    s->msgTimer = 0;
    s->chg |= CHG_ACTION | CHG_STATUS;
}

void sess_cpu_tick(SessionState *s, GameState *g)
{
    uint8_t oldMelds, w, oldRound;
    if (g->lastWinner != WIN_NONE) return;
    /* cpuState 3 is the wrap-up step after game_cpu_discard() already handed
     * the turn back to the human, so only gate step 0 on turn */
    if (s->cpuState == 0 && g->turn != TURN_CPU) return;
    if (s->cpuTimer > 0) { s->cpuTimer--; return; }

    switch (s->cpuState) {
    case 0: {
        uint8_t src = game_cpu_draw(g);
        if (src == AI_DRAW_DISCARD) {
            s->sfx = SESS_SFX_MOVE;
            sess_set_msg(s, "CPU TAKES FROM THE PILE", COL_CYAN, 40);
        } else if (src == AI_DRAW_JOLLY) {
            s->sfx = SESS_SFX_JOLLY;
            sess_set_msg(s, "CPU TAKES JOLLY CARD", COL_CYAN, 40);
        } else if (src == AI_DRAW_STOCK) {
            s->sfx = SESS_SFX_DRAW;
            sess_set_msg(s, "CPU DRAWS A CARD", COL_CYAN, 30);
        } else {
            sess_set_msg(s, "CPU CANNOT DRAW", COL_CYAN, 40);
        }
        s->cpuState = 1;
        s->cpuTimer = 14;
        s->chg |= CHG_CPUINFO | CHG_STATUS;
        if (src == AI_DRAW_DISCARD) s->chg2 |= CHG2_DISC;
        else if (src == AI_DRAW_JOLLY) s->chg2 |= CHG2_JOLLY;
        break;
    }
    case 1: {
        uint8_t oldCards = 0, newCards = 0, m;
        bool added;
        for (m = 0; m < g->meldCount; m++) oldCards = (uint8_t)(oldCards + g->meldLen[m]);
        oldMelds = g->meldCount;
        game_cpu_think(g);
        for (m = 0; m < g->meldCount; m++) newCards = (uint8_t)(newCards + g->meldLen[m]);
        added = (newCards > oldCards);
        s->cpuFlashBase = oldMelds;
        s->cpuFlashTimer = (g->meldCount > oldMelds) ? 50 : 0;
        if (g->meldCount > oldMelds) {
            text_reset(&sbuf);
            text_app(&sbuf, "CPU MELDS ");
            text_appu(&sbuf, (uint8_t)(g->meldCount - oldMelds));
            text_app(&sbuf, (g->meldCount - oldMelds == 1) ? " COMBINATION!" : " COMBINATIONS!");
            sess_set_msg(s, sbuf.data, COL_CYAN, 55);
            s->sfx = SESS_SFX_MELD;
            s->cpuTimer = 42;
        } else if (added) {
            sess_set_msg(s, "CPU ADDS TO MELD!", COL_CYAN, 55);
            s->sfx = SESS_SFX_MELD;
            s->cpuTimer = 42;
        } else if (g->cpuSwapped) {
            sess_set_msg(s, "CPU SWAPS A JOKER!", COL_CYAN, 55);
            s->sfx = SESS_SFX_MOVE;
            s->cpuTimer = 42;
        } else {
            sess_set_msg(s, cpu_thinking_msg, COL_CYAN, 20);
            s->cpuTimer = 10;
        }
        s->cpuState = 2;
        if (g->meldCount > oldMelds || added) {
            s->req |= SESS_REQ_MELDS;
            s->chg |= CHG_CPUINFO;
        } else if (g->cpuSwapped) {
            s->req |= SESS_REQ_MELDS;
        }
        s->chg |= CHG_STATUS;
        break;
    }
    case 2: {
        oldRound = g->round;
        w = game_cpu_discard(g);
        if (w == WIN_CPU) {
            s->sfx = SESS_SFX_DISCARD;
            s->cpuState = 0;
            sess_game_over(s, g, WIN_CPU);
            return;
        }
        {
            s->sfx = SESS_SFX_DISCARD;
            /* find the discarded card for the message */
            text_reset(&sbuf);
            text_app(&sbuf, "CPU DISCARDS ");
            if (g->discardLen > 0) text_app_card(&sbuf, &g->discard[g->discardLen - 1]);
            else text_app(&sbuf, "?");
            sess_set_msg(s, sbuf.data, COL_CYAN, 30);
        }
        s->cpuState = 3;
        s->cpuTimer = 10;
        /* the discard already handed the turn back to the human, so the
         * action bar switches from MENU to the draw-phase actions now; the
         * hand focus zone arrives with enter_human_draw_phase() */
        s->chg |= CHG_ACTION | CHG_CPUINFO | CHG_BANNER | CHG_STATUS | CHG_TOP;
        s->chg2 |= CHG2_DISC;
        /* the empty-table hint switches from rounds 1-2 to round 3+ text when
         * the round crosses 3; nothing else repaints it because no meld draw
         * is scheduled */
        if (oldRound < 3 && g->round >= 3 && g->meldCount == 0) s->chg2 |= CHG2_MELD_MSG;
        break;
    }
    default:
        enter_human_draw_phase(s);
        break;
    }
}

/* ---------------- game input ---------------- */

void sess_input(SessionState *s, GameState *g, uint16_t mask)
{
    /* overlay hotkeys work any time */
    if (mask & SESS_EV(IN_HELP)) { s->req |= SESS_REQ_HELP; return; }
    if (mask & SESS_EV(IN_MENU)) { s->req |= SESS_REQ_MENU; return; }

    if (g->turn != TURN_HUMAN || g->lastWinner != WIN_NONE) return;

    /* direct hotkeys */
    if (mask & SESS_EV(IN_CANCEL)) {
        if (s->zone == ZONE_HAND) {
            if (sess_count_selected(s, g) > 0) {
                s->handOp = HAND_OP_SELECTED;
                sess_sel_clear(s);
                s->sfx = SESS_SFX_MOVE;
                s->req |= SESS_REQ_ACTBAR;
                s->chg |= CHG_STATUS;
            }
        } else {
            uint8_t was = s->zone;
            s->zone = ZONE_HAND;
            s->sfx = SESS_SFX_SELECT;
            s->handOp = HAND_OP_CARD;
            s->handA = (uint8_t)s->handFocus;
            if (was != ZONE_TABLE) s->req |= SESS_REQ_ACTBAR;
            s->chg |= CHG_TABLE_HL | CHG_STATUS;
        }
        return;
    }
    if (mask & SESS_EV(IN_SORT)) { do_sort(s, g); return; }
    if (g->phase == PHASE_DRAW) {
        if (mask & SESS_EV(IN_DRAW)) { do_draw(s, g, false); return; }
        if (mask & SESS_EV(IN_TAKE)) {
            if (g->round < 3) { s->sfx = SESS_SFX_INVALID; sess_set_msg(s, take_round_msg, COL_LTRED, 70); }
            else if (g->discardLen == 0) { s->sfx = SESS_SFX_INVALID; sess_set_msg(s, sess_res_text(RES_ERR_NO_DISCARD), COL_LTRED, 60); }
            else do_draw(s, g, true);
            return;
        }
        if (mask & SESS_EV(IN_JOLLY)) { do_jolly(s, g); return; }
    } else {
        if (mask & SESS_EV(IN_MELD)) { do_meld(s, g); return; }
        if (mask & SESS_EV(IN_DISCARD)) { do_discard(s, g); return; }
        if (mask & SESS_EV(IN_JOLLY)) { do_jolly(s, g); return; }
        if (mask & SESS_EV(IN_UNDO)) { do_undo(s, g); return; }
    }

    if (s->zone == ZONE_TABLE && g->meldCount == 0) {
        s->zone = ZONE_ACTIONS;
        s->actionFocus = 0;
        s->sfx = SESS_SFX_SELECT;
        s->req |= SESS_REQ_ACTBAR;
        s->chg |= CHG_TABLE_HL | CHG_STATUS;
    }

    switch (s->zone) {
    case ZONE_HAND:
        sess_clamp_hand_focus(s, g);
        if (mask & SESS_EV(IN_LEFT)) {
            if (g->pCount > 1) {
                int8_t old = s->handFocus;
                if (s->handFocus > 0) s->handFocus--; else s->handFocus = (int8_t)(g->pCount - 1);
                s->sfx = SESS_SFX_SELECT;
                s->handOp = HAND_OP_FOCUS;
                s->handA = (uint8_t)old;
                s->handB = (uint8_t)s->handFocus;
            }
        } else if (mask & SESS_EV(IN_RIGHT)) {
            if (g->pCount > 1) {
                int8_t old = s->handFocus;
                if (s->handFocus + 1 < (int8_t)g->pCount) s->handFocus++; else s->handFocus = 0;
                s->sfx = SESS_SFX_SELECT;
                s->handOp = HAND_OP_FOCUS;
                s->handA = (uint8_t)old;
                s->handB = (uint8_t)s->handFocus;
            }
        } else if (mask & SESS_EV(IN_FIRE)) {
            toggle_hand_card(s, g);
        } else if (mask & SESS_EV(IN_UP)) {
            s->handOp = HAND_OP_CARD;
            s->handA = (uint8_t)s->handFocus;
            s->zone = ZONE_ACTIONS;
            s->actionFocus = 0;
            s->sfx = SESS_SFX_SELECT;
            s->req |= SESS_REQ_ACTBAR;
        }
        break;
    case ZONE_TABLE:
        if (mask & SESS_EV(IN_LEFT)) {
            if (g->meldCount > 1) {
                if (s->tableFocus > 0) s->tableFocus--; else s->tableFocus = (uint8_t)(g->meldCount - 1);
                s->sfx = SESS_SFX_SELECT;
                s->chg |= CHG_TABLE_HL | CHG_STATUS;
            }
        } else if (mask & SESS_EV(IN_RIGHT)) {
            if (g->meldCount > 1) {
                if ((uint8_t)(s->tableFocus + 1) < g->meldCount) s->tableFocus++;
                else s->tableFocus = 0;
                s->sfx = SESS_SFX_SELECT;
                s->chg |= CHG_TABLE_HL | CHG_STATUS;
            }
        } else if (mask & SESS_EV(IN_FIRE)) {
            table_activate(s, g);
        } else if (mask & SESS_EV(IN_DOWN)) {
            s->zone = ZONE_ACTIONS;
            s->actionFocus = 0;
            s->sfx = SESS_SFX_SELECT;
            s->req |= SESS_REQ_ACTBAR;
            s->chg |= CHG_TABLE_HL | CHG_STATUS;
        }
        break;
    case ZONE_ACTIONS:
        sess_build_actions(s, g);
        if (mask & SESS_EV(IN_LEFT)) {
            if (s->actionFocus > 0) s->actionFocus--; else s->actionFocus = (uint8_t)(s->actCount - 1);
            s->sfx = SESS_SFX_SELECT;
            s->req |= SESS_REQ_ACTBAR;
        } else if (mask & SESS_EV(IN_RIGHT)) {
            s->actionFocus = (uint8_t)((s->actionFocus + 1) % s->actCount);
            s->sfx = SESS_SFX_SELECT;
            s->req |= SESS_REQ_ACTBAR;
        } else if (mask & SESS_EV(IN_FIRE)) {
            if (s->actionFocus < s->actCount) exec_action(s, g, s->actList[s->actionFocus]);
        } else if (mask & SESS_EV(IN_UP)) {
            enter_table_zone(s, g);
        } else if (mask & SESS_EV(IN_DOWN)) {
            s->zone = ZONE_HAND;
            sess_clamp_hand_focus(s, g);
            s->sfx = SESS_SFX_SELECT;
            s->handOp = HAND_OP_CARD;
            s->handA = (uint8_t)s->handFocus;
            s->req |= SESS_REQ_ACTBAR;
        }
        break;
    default:
        break;
    }
}

void sess_key(SessionState *s, GameState *g, uint8_t in_action)
{
    sess_input(s, g, SESS_EV(in_action));
}

/* ---------------- timers ---------------- */

void sess_tick(SessionState *s, GameState *g)
{
    (void)g;
    if (s->msgTimer > 0) {
        s->msgTimer--;
        if (s->msgTimer == 0) s->chg |= CHG_STATUS;
    }
    if (s->cpuFlashTimer > 0) {
        s->cpuFlashTimer--;
        if (s->cpuFlashTimer == 0) {
            s->flashIndex = s->cpuFlashBase;
            s->cpuFlashBase = 0xFF;
            s->chg2 |= CHG2_FLASH;
        }
    }
}

/* ---------------- action bar model and focus clamping ---------------- */

void sess_clamp_hand_focus(SessionState *s, const GameState *g)
{
    if (g->pCount == 0) { s->handFocus = 0; return; }
    if (s->handFocus < 0) s->handFocus = 0;
    if (s->handFocus >= (int8_t)g->pCount) s->handFocus = (int8_t)(g->pCount - 1);
}

uint8_t sess_build_actions(SessionState *s, const GameState *g)
{
    uint8_t n = 0;
    if (g->turn == TURN_HUMAN && g->phase == PHASE_DRAW) {
        s->actList[n] = ACT_DRAW; s->actEn[n++] = 1;
        s->actList[n] = ACT_TAKE; s->actEn[n++] = (g->round >= 3 && g->discardLen > 0) ? 1 : 0;
        if (g->round >= 3 && !g->hasOpenedHuman && g->hasBottom) {
            s->actList[n] = ACT_JOLLY; s->actEn[n++] = (g->pCount == 12) ? 1 : 0;
        }
        s->actList[n] = ACT_MENU; s->actEn[n++] = 1;
    } else if (g->turn == TURN_HUMAN) {
        uint8_t sc = sess_count_selected(s, g);
        s->actList[n] = ACT_MELD; s->actEn[n++] = (sc >= 1) ? 1 : 0;
        s->actList[n] = ACT_DISCARD; s->actEn[n++] = (sc == 1) ? 1 : 0;
        s->actList[n] = ACT_UNDO; s->actEn[n++] = (game_undo_kind(g) != GAME_UNDO_NONE) ? 1 : 0;
        s->actList[n] = ACT_SORT; s->actEn[n++] = (g->pCount > 1 && !g->isJollyTurn) ? 1 : 0;
        s->actList[n] = ACT_MENU; s->actEn[n++] = 1;
    } else {
        s->actList[n] = ACT_MENU; s->actEn[n++] = 1;
    }
    s->actCount = n;
    if (s->actionFocus >= n) s->actionFocus = (uint8_t)(n - 1);
    return n;
}
