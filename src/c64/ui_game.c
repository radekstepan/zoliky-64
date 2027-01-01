/*
 * ui_game.c - game screen flow, human actions, undo wiring and CPU pacing
 */
#include "ui_internal.h"
#include "gfx.h"
#include "input.h"
#include "sound.h"
#include "storage.h"
#include "../game/cards.h"
#include "../game/rules.h"
#include "../game/engine.h"
#include "../game/ai.h"
#include "../game/text.h"
#include <string.h>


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
UI_STATIC_ASSERT(res_msgs_count, sizeof(res_msgs) / sizeof(res_msgs[0]) == 27);
UI_STATIC_ASSERT(res_msgs_order, RES_ERR_MELD_INDEX == 26 && RES_ERR_CANNOT_UNDO == 27 &&
                 RES_ERR_JOLLY_UNDO == 28);


#pragma section( bss_ai, 0, , , bss )
#pragma bss( bss_ai )
uint8_t g_zone;
int8_t  g_handFocus;
uint8_t g_tableFocus;
uint8_t g_actionFocus;
static uint8_t g_sel[14];
char g_msg[UI_MSG_CAP];
uint8_t g_msgColor;
uint16_t g_msgTimer;
uint8_t g_cpuState;
uint8_t g_cpuTimer;
uint8_t g_cpuFlashBase;
uint8_t g_cpuFlashTimer;
uint8_t g_actList[6];
uint8_t g_actEn[6];
uint8_t g_actCount;
#pragma bss( bss )
UI_STATIC_ASSERT(g_msg_cap, sizeof(g_msg) == UI_MSG_CAP);
UI_STATIC_ASSERT(g_sel_size, sizeof(g_sel) == 14);


void sel_clear(void)
{
    memset(g_sel, 0, sizeof(g_sel));
}

bool sel_get(uint8_t id)
{
    return ((g_sel[id >> 3] >> (id & 7)) & 1) != 0;
}

static void sel_put(uint8_t id, bool on)
{
    if (on) g_sel[id >> 3] |= (uint8_t)(1u << (id & 7));
    else g_sel[id >> 3] &= (uint8_t)~(1u << (id & 7));
}

uint8_t count_selected(void)
{
    uint8_t i, n = 0;
    for (i = 0; i < game.pCount; i++) {
        if (sel_get(game.pHand[i].id)) n++;
    }
    return n;
}

static uint8_t collect_selected(uint8_t *ids)
{
    uint8_t i, n = 0;
    for (i = 0; i < game.pCount; i++) {
        if (sel_get(game.pHand[i].id)) ids[n++] = game.pHand[i].id;
    }
    return n;
}

void g_set_msg(const char *s, uint8_t color, uint16_t frames)
{
    text_copy(g_msg, UI_MSG_CAP, s);
    g_msgColor = color;
    g_msgTimer = frames;
    g_dirty |= DIRTY_STATUS;
}


static void game_enter_common(void)
{
    table_color = cfg.table_color;
    sel_clear();
    clamp_hand_focus();
    g_cpuState = 0;
    g_cpuTimer = 0;
    g_cpuFlashTimer = 0;
    g_msg[0] = 0;
    g_msgTimer = 0;
    game_schedule_full();
    screen = SCR_GAME;
    sound_init();
    snd_sfx_on = cfg.sfx_on ? true : false;
    snd_music_on = cfg.music_on ? true : false;
    music_start();
    input_flush();
}

void game_start_new(void)
{
    game_init(&game);
    game.difficulty = cfg.difficulty;
    g_zone = ZONE_HAND;
    g_handFocus = 0;
    g_tableFocus = 0;
    g_actionFocus = 0;
    game_enter_common();
    sfx_play(SFX_DEAL);
    g_set_msg("DISCARD ONE CARD TO START THE GAME", COL_YELLOW, 90);
}

void ui_enter_game_loaded(void)
{
    if (game.turn == TURN_HUMAN) {
        if (game.phase == PHASE_DRAW) {
            g_zone = ZONE_ACTIONS;
            g_actionFocus = 0;
        } else {
            g_zone = ZONE_HAND;
        }
    } else {
        g_zone = ZONE_NONE;
    }
    g_handFocus = 0;
    g_tableFocus = 0;
    g_actionFocus = 0;
    game_enter_common();
    g_set_msg("SAVED GAME LOADED", COL_LTGREEN, 60);
}

static void handle_game_over(uint8_t winner)
{
    uint8_t won = (winner == WIN_HUMAN) ? 1 : 0;
    int8_t hscore;
    uint8_t rank;

    g_cpuState = 0;
    g_zone = ZONE_NONE;
    over_won = won;
    over_score = game.lastScore;      /* negative in both cases */
    over_rounds = game.round;
    hscore = won ? (int8_t)(-game.lastScore) : game.lastScore;
    rank = hof_submit(hscore, game.round, cfg.difficulty, won);
    over_rank = rank;
    if (rank > 0) storage_settings_touch();
    if (won) sfx_play(SFX_WIN); else sfx_play(SFX_LOSE);
    ui_enter_over();
}

static const char *res_text(uint8_t r)
{
    if (r == 0 || r > 27) return "NOT POSSIBLE";
    return res_msgs[r - 1];
}


/* ---------------- human actions ---------------- */

static void do_draw(bool fromDiscard)
{
    uint8_t r;
    if (!(game.turn == TURN_HUMAN && game.phase == PHASE_DRAW)) {
        sfx_play(SFX_INVALID);
        if (game.turn == TURN_HUMAN) g_set_msg("DISCARD A CARD TO END YOUR TURN", COL_LTRED, 60);
        return;
    }
    r = game_draw_card(&game, fromDiscard);
    if (r != RES_OK) {
        sfx_play(SFX_INVALID);
        g_set_msg(res_text(r), COL_LTRED, 70);
        return;
    }
    sfx_play(fromDiscard ? SFX_MOVE : SFX_DRAW);
    if (fromDiscard) {
        text_reset(&sbuf);
        text_app(&sbuf, "TOOK ");
        text_app_card(&sbuf, &game.pHand[game.pCount - 1]);
        text_app(&sbuf, " - MUST MELD IT THIS TURN!");
        g_set_msg(sbuf.data, COL_YELLOW, 80);
    } else {
        text_reset(&sbuf);
        text_app(&sbuf, "DREW ");
        text_app_card(&sbuf, &game.pHand[game.pCount - 1]);
        g_set_msg(sbuf.data, COL_LTGREEN, 45);
    }
    g_zone = ZONE_HAND;
    g_handFocus = (int8_t)(game.pCount - 1);
    mark_hand_full();
    g_dirty |= DIRTY_BANNER | DIRTY_ACTION | DIRTY_STATUS | DIRTY_TABLE_HL;
    if (fromDiscard) g_dirty2 |= D2_DISC;
}

static void do_meld(void)
{
    uint8_t ids[MAX_HAND];
    uint8_t n = collect_selected(ids);
    uint8_t r;
    if (n == 0) {
        sfx_play(SFX_INVALID);
        g_set_msg("SELECT CARDS FIRST", COL_LTRED, 60);
        return;
    }
    r = game_attempt_meld(&game, ids, n);
    if (r == RES_OK) {
        sel_clear();
        if (game.lastWinner == WIN_HUMAN) {
            handle_game_over(WIN_HUMAN);
            return;
        }
        sfx_play(SFX_MELD);
        if (!game.hasOpenedHuman) g_set_msg("MELDS PLACED - CHECK OPENING", COL_LTGREEN, 60);
        else g_set_msg("MELDED!", COL_LTGREEN, 45);
        clamp_hand_focus();
        mark_hand_full();
        mark_melds_full();
        action_recolor();
        g_dirty |= DIRTY_STATUS | DIRTY_TABLE_HL;
    } else {
        sfx_play(SFX_INVALID);
        g_set_msg(res_text(r), COL_LTRED, 80);
    }
}

static void do_discard(void)
{
    uint8_t ids[MAX_HAND];
    uint8_t n = collect_selected(ids);
    uint8_t r;
    if (n == 0 && g_zone == ZONE_HAND && game.pCount > 0) {
        clamp_hand_focus();
        ids[0] = game.pHand[g_handFocus].id;
        n = 1;
    }
    if (n != 1) {
        sfx_play(SFX_INVALID);
        g_set_msg("SELECT ONE CARD TO DISCARD", COL_LTRED, 60);
        return;
    }
    r = game_attempt_discard(&game, ids[0]);
    if (r != RES_OK) {
        sfx_play(SFX_INVALID);
        g_set_msg(res_text(r), COL_LTRED, 80);
        return;
    }
    sel_clear();
    sfx_play(SFX_DISCARD);
    if (game.lastWinner == WIN_HUMAN) {
        handle_game_over(WIN_HUMAN);
        return;
    }
    text_reset(&sbuf);
    text_app(&sbuf, "YOU DISCARDED ");
    text_app_card(&sbuf, &game.discard[game.discardLen - 1]);
    text_app(&sbuf, " - CPU'S TURN");
    g_set_msg(sbuf.data, COL_LTGREEN, 60);
    g_zone = ZONE_NONE;
    g_cpuState = 0;
    g_cpuTimer = 14;
    g_cpuFlashTimer = 0;
    mark_hand_full();
    g_dirty |= DIRTY_BANNER | DIRTY_ACTION | DIRTY_STATUS | DIRTY_TABLE_HL;
    g_dirty2 |= D2_DISC;
}

static void do_add_to_meld(uint8_t mi)
{
    uint8_t ids[MAX_HAND];
    uint8_t n = collect_selected(ids);
    uint8_t r;
    if (n == 0) {
        sfx_play(SFX_INVALID);
        g_set_msg("SELECT CARDS, THEN FIRE ON A MELD", COL_LTRED, 60);
        return;
    }
    if (n == 1) {
        uint8_t si = game_find_in_hand(game.pHand, game.pCount, ids[0]);
        r = game_attempt_joker_swap(&game, mi, ids[0]);
        if (r == RES_OK) {
            sel_clear();
            sfx_play(SFX_MOVE);
            g_set_msg(res_text(RES_ERR_MUST_MELD_JOKER), COL_YELLOW, 70);
            clamp_hand_focus();
            mark_hand_tail(si);
            mark_melds_full();
            action_recolor();
            g_dirty |= DIRTY_STATUS | DIRTY_TABLE_HL;
            return;
        }
    }
    r = game_add_to_meld(&game, mi, ids, n);
    if (r == RES_OK) {
        sel_clear();
        if (game.lastWinner == WIN_HUMAN) {
            handle_game_over(WIN_HUMAN);
            return;
        }
        sfx_play(SFX_MOVE);
        g_set_msg("CARD ADDED", COL_LTGREEN, 45);
        clamp_hand_focus();
        mark_hand_full();
        mark_melds_full();
        action_recolor();
        g_dirty |= DIRTY_STATUS | DIRTY_TABLE_HL;
    } else {
        sfx_play(SFX_INVALID);
        g_set_msg(res_text(r), COL_LTRED, 80);
    }
}

static void do_undo(void)
{
    int8_t r = game_undo(&game);

    if (r == 0) {
        sfx_play(SFX_INVALID);
        g_set_msg(res_text(RES_ERR_CANNOT_UNDO), COL_LTRED, 50);
        return;
    }
    if (r < 0) {
        g_set_msg(res_text((uint8_t)(-r)), COL_LTRED, 60);
        return;
    }
    sel_clear();
    sfx_play(SFX_SELECT);
    if (r == GAME_UNDO_MELDS) {
        g_set_msg("MELDS TAKEN BACK", COL_LTGREEN, 50);
        clamp_hand_focus();
        if (g_zone == ZONE_TABLE) {
            if (game.meldCount == 0) {
                g_zone = ZONE_ACTIONS;
                g_actionFocus = 0;
            } else if (g_tableFocus >= game.meldCount) {
                g_tableFocus = (uint8_t)(game.meldCount - 1);
            }
        }
        mark_melds_full();
    } else {
        g_set_msg((r == GAME_UNDO_DRAW) ? "DRAW UNDONE" : "JOLLY CARD RETURNED",
                  COL_LTGREEN, 50);
        g_zone = ZONE_ACTIONS;
        g_actionFocus = 0;
        g_dirty2 |= (r == GAME_UNDO_DRAW) ? D2_DISC : D2_JOLLY;
        g_dirty |= DIRTY_BANNER;
    }
    mark_hand_full();
    g_dirty |= DIRTY_ACTION | DIRTY_STATUS | DIRTY_TABLE_HL;
}

static void do_sort(void)
{
    int8_t f = (g_zone == ZONE_HAND) ? g_handFocus : 0;
    uint8_t fid = NO_CARD;
    uint8_t i;
    if (game.isJollyTurn) return;
    if (f >= 0 && f < (int8_t)game.pCount) fid = game.pHand[f].id;
    if (sort_hand(game.pHand, game.pCount)) mark_hand_full();
    for (i = 0; i < game.pCount; i++) {
        if (game.pHand[i].id == fid) { g_handFocus = (int8_t)i; break; }
    }
    sfx_play(SFX_SELECT);
    g_set_msg("HAND SORTED", COL_LTGREEN, 40);
}

static void do_jolly(void)
{
    uint8_t r = game_attempt_jolly(&game);
    if (r == RES_OK) {
        sel_clear();
        sfx_play(SFX_JOLLY);
        g_set_msg("JOLLY HAND! MELD ALL BUT ONE", COL_YELLOW, 100);
        g_zone = ZONE_HAND;
        clamp_hand_focus();
        mark_hand_full();
        g_dirty |= DIRTY_BANNER | DIRTY_ACTION | DIRTY_STATUS | DIRTY_TABLE_HL;
        g_dirty2 |= D2_JOLLY;
    } else {
        sfx_play(SFX_INVALID);
        g_set_msg(res_text(r), COL_LTRED, 80);
    }
}

static void exec_action(uint8_t id)
{
    switch (id) {
    case ACT_DRAW: do_draw(false); break;
    case ACT_TAKE:
        if (game.round < 3) { sfx_play(SFX_INVALID); g_set_msg(take_round_msg, COL_LTRED, 70); }
        else if (game.discardLen == 0) { sfx_play(SFX_INVALID); g_set_msg(res_text(RES_ERR_NO_DISCARD), COL_LTRED, 60); }
        else do_draw(true);
        break;
    case ACT_JOLLY:
        if (game.round < 3) { sfx_play(SFX_INVALID); g_set_msg(res_text(RES_ERR_JOLLY_ROUND), COL_LTRED, 70); }
        else if (game.pCount != 12) { sfx_play(SFX_INVALID); g_set_msg(res_text(RES_ERR_JOLLY_12CARDS), COL_LTRED, 70); }
        else do_jolly();
        break;
    case ACT_MELD: do_meld(); break;
    case ACT_DISCARD: do_discard(); break;
    case ACT_UNDO: do_undo(); break;
    case ACT_SORT: do_sort(); break;
    case ACT_MENU: ui_enter_menu(); break;
    }
}

static void toggle_hand_card(void)
{
    if (g_handFocus < 0 || g_handFocus >= (int8_t)game.pCount) return;
    {
        uint8_t id = game.pHand[g_handFocus].id;
        bool on = !sel_get(id);
        sel_put(id, on);
        sfx_play(on ? SFX_SELECT : SFX_MOVE);
        mark_hand_toggle(g_handFocus, on);
        if (game.phase == PHASE_ACTION) action_recolor();
        g_dirty |= DIRTY_STATUS;
    }
}

static void enter_table_zone(void)
{
    uint8_t mi = NO_CARD;
    if (game.meldCount == 0) {
        sfx_play(SFX_INVALID);
        return;
    }
    if (game.phase == PHASE_ACTION) {
        uint8_t ids[MAX_HAND];
        if (collect_selected(ids) == 1) mi = game_find_add_meld(&game, ids[0]);
    }
    g_zone = ZONE_TABLE;
    g_tableFocus = (mi != NO_CARD) ? mi : 0;
    sfx_play(SFX_SELECT);
    action_recolor();
    g_dirty |= DIRTY_TABLE_HL | DIRTY_STATUS;
}

static void table_activate(void)
{
    do_add_to_meld(g_tableFocus);
}

/* ---------------- CPU turn driver ---------------- */

static void enter_human_draw_phase(void)
{
    g_cpuState = 0;
    g_cpuTimer = 0;
    g_zone = ZONE_ACTIONS;
    g_actionFocus = 0;
    g_handFocus = 0;
    g_tableFocus = 0;
    g_cpuFlashTimer = 0;
    sel_clear();
    g_msg[0] = 0;
    g_msgTimer = 0;
    g_dirty |= DIRTY_ACTION | DIRTY_STATUS;
}

static void cpu_tick(void)
{
    uint8_t oldMelds, w;
    if (game.lastWinner != WIN_NONE) return;
    /* g_cpuState 3 is the wrap-up step after game_cpu_discard() already
     * handed the turn back to the human, so only gate step 0 on turn */
    if (g_cpuState == 0 && game.turn != TURN_CPU) return;
    if (g_cpuTimer > 0) { g_cpuTimer--; return; }

    switch (g_cpuState) {
    case 0: {
        uint8_t src = game_cpu_draw(&game);
        if (src == AI_DRAW_DISCARD) {
            sfx_play(SFX_MOVE);
            g_set_msg("CPU TAKES FROM THE PILE", COL_CYAN, 40);
        } else if (src == AI_DRAW_JOLLY) {
            sfx_play(SFX_JOLLY);
            g_set_msg("CPU TAKES JOLLY CARD", COL_CYAN, 40);
        } else if (src == AI_DRAW_STOCK) {
            sfx_play(SFX_DRAW);
            g_set_msg("CPU DRAWS A CARD", COL_CYAN, 30);
        } else {
            g_set_msg("CPU CANNOT DRAW", COL_CYAN, 40);
        }
        g_cpuState = 1;
        g_cpuTimer = 14;
        g_dirty |= DIRTY_CPUINFO | DIRTY_STATUS;
        if (src == AI_DRAW_DISCARD) g_dirty2 |= D2_DISC;
        else if (src == AI_DRAW_JOLLY) g_dirty2 |= D2_JOLLY;
        break;
    }
    case 1: {
        uint8_t oldCards = 0, newCards = 0, m;
        bool added;
        for (m = 0; m < game.meldCount; m++) oldCards = (uint8_t)(oldCards + game.meldLen[m]);
        oldMelds = game.meldCount;
        game_cpu_think(&game);
        for (m = 0; m < game.meldCount; m++) newCards = (uint8_t)(newCards + game.meldLen[m]);
        added = (newCards > oldCards);
        g_cpuFlashBase = oldMelds;
        g_cpuFlashTimer = (game.meldCount > oldMelds) ? 50 : 0;
        if (game.meldCount > oldMelds) {
            text_reset(&sbuf);
            text_app(&sbuf, "CPU MELDS ");
            text_appu(&sbuf, (uint8_t)(game.meldCount - oldMelds));
            text_app(&sbuf, (game.meldCount - oldMelds == 1) ? " COMBINATION!" : " COMBINATIONS!");
            g_set_msg(sbuf.data, COL_CYAN, 55);
            sfx_play(SFX_MELD);
            g_cpuTimer = 42;
        } else if (added) {
            g_set_msg("CPU ADDS TO MELD!", COL_CYAN, 55);
            sfx_play(SFX_MELD);
            g_cpuTimer = 42;
        } else if (game.cpuSwapped) {
            g_set_msg("CPU SWAPS A JOKER!", COL_CYAN, 55);
            sfx_play(SFX_MOVE);
            g_cpuTimer = 42;
        } else {
            g_set_msg(cpu_thinking_msg, COL_CYAN, 20);
            g_cpuTimer = 10;
        }
        g_cpuState = 2;
        if (game.meldCount > oldMelds || added) {
            mark_melds_full();
            g_dirty |= DIRTY_CPUINFO;
        } else if (game.cpuSwapped) {
            mark_melds_full();
        }
        g_dirty |= DIRTY_STATUS;
        break;
    }
    case 2: {
        w = game_cpu_discard(&game);
        if (w == WIN_CPU) {
            sfx_play(SFX_DISCARD);
            g_cpuState = 0;
            handle_game_over(WIN_CPU);
            return;
        }
        {
            sfx_play(SFX_DISCARD);
            /* find the discarded card for the message */
            text_reset(&sbuf);
            text_app(&sbuf, "CPU DISCARDS ");
            if (game.discardLen > 0) text_app_card(&sbuf, &game.discard[game.discardLen - 1]);
            else text_app(&sbuf, "?");
            g_set_msg(sbuf.data, COL_CYAN, 30);
        }
        g_cpuState = 3;
        g_cpuTimer = 10;
        g_dirty |= DIRTY_CPUINFO | DIRTY_BANNER | DIRTY_STATUS | DIRTY_TOP0;
        g_dirty2 |= D2_DISC;
        break;
    }
    default:
        enter_human_draw_phase();
        break;
    }
}

/* ---------------- game input ---------------- */

static void game_handle_input(void)
{
    /* overlay hotkeys work any time */
    if (input_event(IN_HELP)) { ui_enter_help(SCR_GAME, 0); return; }
    if (input_event(IN_MENU)) { ui_enter_menu(); return; }

    if (game.turn != TURN_HUMAN || game.lastWinner != WIN_NONE) return;

    /* direct hotkeys */
    if (input_event(IN_CANCEL)) {
        if (g_zone == ZONE_HAND) {
            if (count_selected() > 0) {
                mark_hand_selected();
                sel_clear();
                sfx_play(SFX_MOVE);
                action_recolor();
                g_dirty |= DIRTY_STATUS;
            }
        } else {
            uint8_t was = g_zone;
            g_zone = ZONE_HAND;
            sfx_play(SFX_SELECT);
            mark_hand_card(g_handFocus);
            if (was != ZONE_TABLE) action_recolor();
            g_dirty |= DIRTY_TABLE_HL | DIRTY_STATUS;
        }
        return;
    }
    if (input_event(IN_SORT)) { do_sort(); return; }
    if (game.phase == PHASE_DRAW) {
        if (input_event(IN_DRAW)) { do_draw(false); return; }
        if (input_event(IN_TAKE)) {
            if (game.round < 3) { sfx_play(SFX_INVALID); g_set_msg(take_round_msg, COL_LTRED, 70); }
            else if (game.discardLen == 0) { sfx_play(SFX_INVALID); g_set_msg(res_text(RES_ERR_NO_DISCARD), COL_LTRED, 60); }
            else do_draw(true);
            return;
        }
        if (input_event(IN_JOLLY)) { do_jolly(); return; }
    } else {
        if (input_event(IN_MELD)) { do_meld(); return; }
        if (input_event(IN_DISCARD)) { do_discard(); return; }
        if (input_event(IN_JOLLY)) { do_jolly(); return; }
        if (input_event(IN_UNDO)) { do_undo(); return; }
    }

    if (g_zone == ZONE_TABLE && game.meldCount == 0) {
        g_zone = ZONE_ACTIONS;
        g_actionFocus = 0;
        sfx_play(SFX_SELECT);
        action_recolor();
        g_dirty |= DIRTY_TABLE_HL | DIRTY_STATUS;
    }

    switch (g_zone) {
    case ZONE_HAND:
        clamp_hand_focus();
        if (input_event(IN_LEFT)) {
            if (game.pCount > 1) {
                int8_t old = g_handFocus;
                if (g_handFocus > 0) g_handFocus--; else g_handFocus = (int8_t)(game.pCount - 1);
                sfx_play(SFX_SELECT);
                mark_hand_focus(old, g_handFocus);
            }
        } else if (input_event(IN_RIGHT)) {
            if (game.pCount > 1) {
                int8_t old = g_handFocus;
                if (g_handFocus + 1 < (int8_t)game.pCount) g_handFocus++; else g_handFocus = 0;
                sfx_play(SFX_SELECT);
                mark_hand_focus(old, g_handFocus);
            }
        } else if (input_event(IN_FIRE)) {
            toggle_hand_card();
        } else if (input_event(IN_UP)) {
            mark_hand_card(g_handFocus);
            g_zone = ZONE_ACTIONS;
            g_actionFocus = 0;
            sfx_play(SFX_SELECT);
            action_recolor();
        }
        break;
    case ZONE_TABLE:
        if (input_event(IN_LEFT)) {
            if (game.meldCount > 1) {
                if (g_tableFocus > 0) g_tableFocus--; else g_tableFocus = (uint8_t)(game.meldCount - 1);
                sfx_play(SFX_SELECT);
                g_dirty |= DIRTY_TABLE_HL | DIRTY_STATUS;
            }
        } else if (input_event(IN_RIGHT)) {
            if (game.meldCount > 1) {
                if ((uint8_t)(g_tableFocus + 1) < game.meldCount) g_tableFocus++;
                else g_tableFocus = 0;
                sfx_play(SFX_SELECT);
                g_dirty |= DIRTY_TABLE_HL | DIRTY_STATUS;
            }
        } else if (input_event(IN_FIRE)) {
            table_activate();
        } else if (input_event(IN_DOWN)) {
            g_zone = ZONE_ACTIONS;
            g_actionFocus = 0;
            sfx_play(SFX_SELECT);
            action_recolor();
            g_dirty |= DIRTY_TABLE_HL | DIRTY_STATUS;
        }
        break;
    case ZONE_ACTIONS:
        build_actions();
        if (input_event(IN_LEFT)) {
            if (g_actionFocus > 0) g_actionFocus--; else g_actionFocus = (uint8_t)(g_actCount - 1);
            sfx_play(SFX_SELECT);
            action_recolor();
        } else if (input_event(IN_RIGHT)) {
            g_actionFocus = (uint8_t)((g_actionFocus + 1) % g_actCount);
            sfx_play(SFX_SELECT);
            action_recolor();
        } else if (input_event(IN_FIRE)) {
            if (g_actionFocus < g_actCount) exec_action(g_actList[g_actionFocus]);
        } else if (input_event(IN_UP)) {
            enter_table_zone();
        } else if (input_event(IN_DOWN)) {
            g_zone = ZONE_HAND;
            clamp_hand_focus();
            sfx_play(SFX_SELECT);
            mark_hand_card(g_handFocus);
            action_recolor();
        }
        break;
    default:
        break;
    }
}

static void game_frame(void)
{
    /* timers */
    if (g_msgTimer > 0) {
        g_msgTimer--;
        if (g_msgTimer == 0) g_dirty |= DIRTY_STATUS;
    }
    if (g_cpuFlashTimer > 0) {
        g_cpuFlashTimer--;
        if (g_cpuFlashTimer == 0) { g_flashIndex = g_cpuFlashBase; g_cpuFlashBase = 0xFF; g_dirty2 |= D2_FLASH; }
    }

    if (screen != SCR_GAME) return;

    game_handle_input();
    if (screen != SCR_GAME) return;     /* an overlay was opened */

    cpu_tick();
}

void ui_game_frame(void)
{
    if (!(g_dirty | g_dirty2)) game_frame();
    if (screen == SCR_GAME && (g_dirty | g_dirty2)) {
        game_render_next();
        ui_update_sprites();
    }
}


#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 11 || SCRIPT_STEP == 12 || SCRIPT_STEP == 28)
void ui_hook_game_over(uint8_t won, int8_t score)
{
    game.lastWinner = won ? WIN_HUMAN : WIN_CPU;
    game.lastScore = score;
    handle_game_over(game.lastWinner);
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 13 || SCRIPT_STEP == 14 || SCRIPT_STEP == 44)
/* crafted mid-game position for testing the melding UI with real inputs:
 * round 3, human action phase, unopened; hand has the pure run 9-10-J-Q-K of
 * clubs (49 pts, opens), 8 of clubs (adds to the table set of 8s) and 6 of
 * hearts (swaps the joker in the table run 5-joker-7 of hearts). Natural
 * cards' rep is ignored by the UI and engine, so only ids are set.
 * opened == 2 leaves the player unopened but opening-met via a pure run meld
 * so adding 6H to the joker run must return the joker during the opening turn. */
void ui_hook_meld_demo(uint8_t opened)
{
    static const uint8_t setup[19] = {
        4, 45, 46, 47, 48, 49, 50, 26, 14, 15, 35, 23, 0,
        6, 19, 32, 3, 52, 5
    };
    uint8_t i;

    game_init(&game);
    game.round = 3;
    game.hasBottom = false;
    game.hasOpenedHuman = opened == 1;

    for (i = 0; i < 13; i++) game.pHand[i].id = setup[i];

    /* table: meld 0 = set 8-8-8, meld 1 = run 5 - joker(6) - 7 of hearts */
    for (i = 0; i < 3; i++) {
        game.melds[0][i].id = setup[13 + i];
        game.melds[1][i].id = setup[16 + i];
    }
    game.meldCount = 2;
    game.meldLen[0] = 3;
    game.meldLen[1] = 3;
    game.melds[1][1].rep = 4;          /* joker stands in for 6 of hearts (code 4) */

    if (opened == 2) {
        game.meldCount = 3;
        game.meldLen[2] = 4;
        for (i = 0; i < 4; i++) game.melds[2][i].id = (uint8_t)(46 + i);
        game.turnMeldCount = 1;
        game.turnMelds[0] = 2;
        game.turnPoints = 40;          /* pure 10-J-Q-K clubs, opening met */
    }
    ui_enter_game_loaded();
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 44)
uint8_t ui_hook_joker_add_ok(void)
{
    uint8_t i;
    if (game.meldLen[1] != 3 || game.swappedJokerCount != 1 ||
        game.swappedJokerIds[0] != 52) return 0;
    for (i = 0; i < 3; i++)
        if (game.melds[1][i].id != (uint8_t)(3 + i)) return 0;
    if (game_find_in_hand(game.pHand, game.pCount, 52) == NO_CARD) return 0;
    if (game_attempt_discard(&game, 0) != RES_ERR_MUST_MELD_JOKER) return 0;
    return 1;
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 45)
/* sort scenario: hand has hearts, clubs and diamonds (no spades); pressing
 * SORT must alternate red/black as H,C,D with jokers first and ranks ascending */
void ui_hook_sort_demo(void)
{
    static const uint8_t setup[8] = { 37, 0, 52, 46, 12, 29, 39, 51 };
    uint8_t i;
    game_init(&game);
    game.round = 3;
    game.hasBottom = false;
    game.pCount = 8;
    for (i = 0; i < 8; i++) {
        game.pHand[i].id = setup[i];
        game.pHand[i].rep = NO_REP;
    }
    ui_enter_game_loaded();
}

uint8_t ui_hook_sort_ok(void)
{
    static const uint8_t want[8] = { 52, 0, 12, 39, 46, 51, 29, 37 };
    uint8_t i;
    for (i = 0; i < 8; i++)
        if (game.pHand[i].id != want[i]) return 0;
    return 1;
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 22)
/* worst-case CPU AI budget regression: a Hard hand with four jokers must
 * trip the per-turn budget, still keep a legal discard and record the
 * diagnostic counter */
void ui_hook_cpu_budget_test(void)
{
    static const uint8_t hand[13] = {
        52, 53, 106, 107, 8, 21, 34, 47, 60, 73, 86, 99, 62
    };
    AiMove mv;
    uint8_t i;

    memset(&game, 0, sizeof(game));
    game.round = 3;
    game.difficulty = DIFF_HARD;
    game.hasOpenedCpu = 1;
    for (i = 0; i < 13; i++) {
        game.cHand[i].id = hand[i];
        game.cHand[i].rep = NO_REP;
    }
    game.cCount = 13;
    *((volatile uint8_t *)0xCFF0) = 0x11;
    ai_cpu_move(&game, &mv);
    *((volatile uint8_t *)0xCFF0) = 0x22;
    if (!mv.hasDiscard || ai_budget_hits == 0) {
        gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
        for (;;) gfx_wait_frame();
    }
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 26)
uint8_t ui_hook_keyedge_ok(void)
{
    return count_selected() != 0;
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 20)
/* round-3 CPU AI regression: 13-card hard hand with one pure run and no other
 * melds; exercises the deepest recursive DP on the constrained C64 stack */
void ui_hook_cpu_ai_setup(void)
{
    static const uint8_t ch[12] = { 46, 47, 48, 49, 50, 0, 15, 31, 7, 18, 36, 22 };
    uint8_t i;
    memset(&game, 0, sizeof(game));
    game.turn = TURN_CPU;
    game.round = 3;
    game.difficulty = DIFF_HARD;
    for (i = 0; i < 12; i++) game.cHand[i].id = ch[i];
    game.cCount = 12;
    game.deck[0].id = 2; game.deckLen = 1;
    ui_enter_game_loaded();
}

uint8_t ui_hook_cpu_ai_ok(void)
{
    return (game.turn == TURN_HUMAN && game.round == 4 && game.hasOpenedCpu &&
            game.meldCount == 1 && game.cCount == 7) ? 1 : 0;
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 29)
/* task 3 regression: melding the whole hand through the real UI input path
 * must open the round-over screen instead of leaving an empty hand stuck */
void ui_hook_win_demo(void)
{
    memset(&game, 0, sizeof(game));
    game.turn = TURN_HUMAN;
    game.phase = PHASE_ACTION;
    game.round = 3;
    game.hasOpenedHuman = 1;
    game.pCount = 3;
    game.pHand[0].id = 9;
    game.pHand[1].id = 10;
    game.pHand[2].id = 11;
    game.cCount = 5;
    ui_enter_game_loaded();
}

uint8_t ui_hook_win_ok(void)
{
    return (screen == SCR_OVER && game.lastWinner == WIN_HUMAN &&
            over_won && over_score == -5 && game.pCount == 0 &&
            game.meldCount == 1) ? 1 : 0;
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 48)
/* focus-jump demo: hand holds 7H selected; table meld 0 is a set of 8s,
 * meld 1 is the 4-5-6H run (first fit), meld 2 is an 8-9-10H run (also fits);
 * pressing up from the action bar must land on meld 1, then Fire adds 7H */
void ui_hook_focus_jump_demo(void)
{
    static const uint8_t setup[11] = {
        5, 39,             /* hand: 7H, 2C */
        19, 32, 45,        /* meld 0: 8S 8D 8C */
        2, 3, 4,           /* meld 1: 4H 5H 6H */
        6, 7, 8            /* meld 2: 8H 9H 10H */
    };
    uint8_t i;

    memset(&game, 0, sizeof(game));
    game.turn = TURN_HUMAN;
    game.phase = PHASE_ACTION;
    game.round = 3;
    game.hasOpenedHuman = 1;
    game.pCount = 2;
    game.pHand[0].id = setup[0];
    game.pHand[1].id = setup[1];
    game.meldCount = 3;
    for (i = 0; i < 3; i++) {
        game.meldLen[i] = 3;
        game.melds[0][i].id = setup[2 + i];
        game.melds[1][i].id = setup[5 + i];
        game.melds[2][i].id = setup[8 + i];
    }
    ui_enter_game_loaded();
}

uint8_t ui_hook_focus_jump_ok(uint8_t phase)
{
    if (g_zone != ZONE_TABLE || g_tableFocus != 1) return 0;
    if (phase == 0) return game.meldLen[1] == 3 ? 1 : 2;
    return (game.meldLen[1] == 4 && game.pCount == 1 &&
            game_find_in_hand(game.melds[1], 4, 5) != NO_CARD) ? 1 : 2;
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 50)
/* table navigation demo: round-3 draw phase with stock, discard, face-up
 * Jolly Card and two table melds; Up/Down moves hand -> action bar -> melds
 * only, Left/Right wraps across the two melds, and Up with no melds stays on
 * the action bar */
void ui_hook_nav_demo(void)
{
    static const uint8_t setup[8] = {
        5, 39,             /* hand: 7H, 2C */
        19, 32, 45,        /* meld 0: 8S 8D 8C */
        2, 3, 4            /* meld 1: 4H 5H 6H */
    };
    uint8_t i;

    memset(&game, 0, sizeof(game));
    game.turn = TURN_HUMAN;
    game.phase = PHASE_DRAW;
    game.round = 3;
    game.pCount = 2;
    game.deckLen = 1;
    game.deck[0].id = 40;
    game.discardLen = 1;
    game.discard[0].id = 41;
    game.hasBottom = true;
    game.bottom.id = 52;
    game.pHand[0].id = setup[0];
    game.pHand[1].id = setup[1];
    game.meldCount = 2;
    game.meldLen[0] = 3;
    game.meldLen[1] = 3;
    for (i = 0; i < 3; i++) {
        game.melds[0][i].id = setup[2 + i];
        game.melds[1][i].id = setup[5 + i];
    }
    ui_enter_game_loaded();
    g_zone = ZONE_HAND;             /* new-game hand focus during draw phase */
}

uint8_t ui_hook_nav_check(uint8_t phase)
{
    if (phase == 0)
        return (g_zone == ZONE_ACTIONS && g_actionFocus == 0) ? 1 : 0;
    if (phase == 3)
        return (g_zone == ZONE_ACTIONS && g_actionFocus == 0 &&
                game.meldCount == 0) ? 1 : 0;
    if (g_zone != ZONE_TABLE || game.meldCount != 2) return 0;
    return (g_tableFocus == (uint8_t)(phase - 1)) ? 1 : 0;
}

void ui_hook_nav_nomeld(void)
{
    game.meldCount = 0;
    mark_melds_full();
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 32)
/* task 6 end-to-end regression: save a state with a valid header/checksum but
 * a semantic violation, then load it through the real storage path; the
 * staged validator must reject it and leave the live game untouched */
static uint16_t game_digest(void)
{
    const uint8_t *p = (const uint8_t *)&game;
    uint16_t s = 0x5A5Au, i;
    for (i = 0; i < (uint16_t)sizeof(game); i++)
        s = (uint16_t)((uint16_t)((s << 1) | (s >> 15)) + p[i]);
    return s;
}

uint8_t ui_hook_corrupt_save(void)
{
    uint8_t *scratch = (uint8_t *)ai_scratch();
    GameState *bad = (GameState *)scratch;
    uint16_t sum;

    game_start_new();
    sum = game_digest();
    memcpy(bad, &game, sizeof(game));
    bad->pCount = MAX_HAND + 1;
    if (!storage_save_game(bad, (uint16_t)sizeof(game))) return 0;
    if (storage_load_game(&game)) return 0;
    return game_digest() == sum ? 1 : 0;
}
#endif
