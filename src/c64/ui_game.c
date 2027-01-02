/*
 * ui_game.c - C64 adapter around the platform-neutral game session
 *
 * Everything the player can do on the game screen (focus zones, selection,
 * command handlers, CPU pacing, status message, action bar model) lives in
 * src/game/session.c so it can be exercised by host tests and the replay
 * harness. This file is the thin hardware half: it feeds the frame's input
 * mask into the session and applies what the session asks for -- sound
 * effects, screen switches, hand repaint ranges and the redraw scheduler's
 * dirty bits (which are the session's own change bits).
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
#include "../game/session.h"
#include <string.h>

/* the session's neutral sound codes are the C64 SFX_* enum values */
UI_STATIC_ASSERT(sfx_code_map,
    SESS_SFX_SELECT == SFX_SELECT && SESS_SFX_MOVE == SFX_MOVE &&
    SESS_SFX_DEAL == SFX_DEAL && SESS_SFX_DRAW == SFX_DRAW &&
    SESS_SFX_DISCARD == SFX_DISCARD && SESS_SFX_MELD == SFX_MELD &&
    SESS_SFX_INVALID == SFX_INVALID && SESS_SFX_JOLLY == SFX_JOLLY &&
    SESS_SFX_WIN == SFX_WIN && SESS_SFX_LOSE == SFX_LOSE);

/* ---------------- applying the session's outputs ---------------- */

static void apply_hand_op(void)
{
    switch (sess.handOp) {
    case HAND_OP_FULL:     mark_hand_full(); break;
    case HAND_OP_CARD:     mark_hand_card((int8_t)sess.handA); break;
    case HAND_OP_FOCUS:    mark_hand_focus((int8_t)sess.handA, (int8_t)sess.handB); break;
    case HAND_OP_TOGGLE:   mark_hand_toggle((int8_t)sess.handA, sess.handB != 0); break;
    case HAND_OP_SELECTED: mark_hand_selected(); break;
    case HAND_OP_TAIL:     mark_hand_tail(sess.handA); break;
    default: break;
    }
    sess.handOp = HAND_OP_NONE;
}

static void apply_sfx(void)
{
    uint8_t id = sess.sfx;
    if (id == SESS_SFX_NONE) return;
    sess.sfx = SESS_SFX_NONE;
    if (id <= SESS_SFX_LOSE) sfx_play(id);
}

/* game_enter_common() of the old ui_game.c: switch to the game screen */
static void enter_game_screen(void)
{
    table_color = cfg.table_color;
    game_schedule_full();           /* full repaint covers anything set earlier */
    screen = SCR_GAME;
    sound_init();
    snd_sfx_on = cfg.sfx_on ? true : false;
    snd_music_on = cfg.music_on ? true : false;
    music_start();
    input_flush();
}

static void apply_outputs(void)
{
    uint8_t req = sess.req;

    sess.req = SESS_REQ_NONE;
    apply_hand_op();
    if (req & SESS_REQ_ENTER) enter_game_screen();
    apply_sfx();
    if (req & SESS_REQ_HELP) { ui_enter_help(SCR_GAME, 0); return; }
    if (req & SESS_REQ_MENU) { ui_enter_menu(); return; }
    if (req & SESS_REQ_OVER) {
        uint8_t rank = hof_submit(sess_hof_score(&game, sess.overWon),
                                  game.round, cfg.difficulty, sess.overWon);
        over_rank = rank;
        if (rank > 0) storage_settings_touch();
        ui_enter_over();
        return;
    }
    if (req & SESS_REQ_MELDS) mark_melds_full();
    if (req & SESS_REQ_ACTBAR) action_recolor();
}

/* ---------------- screen entry ---------------- */

void game_start_new(void)
{
    sess_new_game(&sess, &game, cfg.difficulty);
    apply_outputs();
}

void ui_enter_game_loaded(void)
{
    sess_resume_game(&sess, &game);
    apply_outputs();
}

/* ---------------- frame ---------------- */

static void game_frame(void)
{
    sess_tick(&sess, &game);
    if (screen != SCR_GAME) return;

    sess_input(&sess, &game, input_pending());
    apply_outputs();
    if (screen != SCR_GAME) return;     /* an overlay or round-over screen opened */

    sess_cpu_tick(&sess, &game);
    apply_outputs();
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
    sess_game_over(&sess, &game, game.lastWinner);
    apply_outputs();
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
    /* the joker stands in for 6 of hearts: let the rules resolve and order
     * the run instead of writing the representation by hand */
    rules_organize(game.melds[1], 3);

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
    return sess_count_selected(&sess, &game) != 0;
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
