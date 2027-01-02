/*
 * session.h - platform-neutral game session for Zoliky/64
 *
 * The session is everything the player interacts with, minus pixels and
 * hardware: focus zones, the card selection, the status message, the action
 * bar model, CPU turn pacing and the command handlers behind each IN_* input.
 * It is compiled unchanged into the C64 PRG (behind the thin adapter in
 * src/c64/ui_game.c) and into the host harness and tests, and includes only
 * the game layer headers next to it.
 *
 * The C64 adapter owns the side effects the session only requests:
 *   - ses.sfx  : one SESS_SFX_* code to play (reset to SESS_SFX_NONE)
 *   - ses.req  : SESS_REQ_* bits (screen transition, action-bar recolour)
 *   - ses.chg / ses.chg2 : semantic change bits the redraw scheduler consumes
 *   - ses.handOp / handA / handB : the hand repaint request (range hints keep
 *     the incremental hand redraws on the C64)
 * The platform must also provide rng_next()/rng_seed() (cards.h).
 */
#ifndef ZOLIKY_SESSION_H
#define ZOLIKY_SESSION_H

#include <stdint.h>
#include <stdbool.h>
#include "cards.h"
#include "engine.h"
#include "text.h"
#include "input_codes.h"
#include "colors.h"

/* status message buffer capacity, including the terminating NUL */
#define SESS_MSG_CAP 42

#define SESS_STATIC_ASSERT(name, cond) typedef char sess_assert_##name[(cond) ? 1 : -1]

/* focus zones and action ids */
#define ZONE_NONE     0
#define ZONE_HAND     1
#define ZONE_TABLE    2
#define ZONE_ACTIONS  3

#define ACT_DRAW      0
#define ACT_TAKE      1
#define ACT_JOLLY     2
#define ACT_MELD      3
#define ACT_DISCARD   4
#define ACT_UNDO      5
#define ACT_SORT      6
#define ACT_MENU      7

/* semantic change bits, split across two bytes exactly like the renderer's
 * redraw scheduler flags so the C64 adapter is a straight copy; every bit has
 * a consumer in ui_game_render.c (see tests/host/test_session.c) */
#define CHG_STATUS    0x01u
#define CHG_ACTION    0x02u
#define CHG_HAND      0x04u
#define CHG_TABLE_HL  0x08u
#define CHG_BANNER    0x10u
#define CHG_CPUINFO   0x20u
#define CHG_MELDS     0x40u
#define CHG_TOP       0x80u
#define CHG_ALL       0xFFu

#define CHG2_STOCK    0x01u
#define CHG2_DISC     0x02u
#define CHG2_JOLLY    0x04u
#define CHG2_TABLE    0x08u
#define CHG2_HEADERS  0x10u
#define CHG2_FLASH    0x20u
#define CHG2_MELD_HDR 0x40u
#define CHG2_MELD_MSG 0x80u
#define CHG2_ALL      0xFFu

/* sound effects: values asserted equal to the C64 SFX_* enum in ui_game.c */
#define SESS_SFX_NONE    0xFFu
#define SESS_SFX_SELECT  0u
#define SESS_SFX_MOVE    1u
#define SESS_SFX_DEAL    2u
#define SESS_SFX_DRAW    3u
#define SESS_SFX_DISCARD 4u
#define SESS_SFX_MELD    5u
#define SESS_SFX_INVALID 6u
#define SESS_SFX_JOLLY   7u
#define SESS_SFX_WIN     8u
#define SESS_SFX_LOSE    9u

/* adapter requests (a bitmask: a game-over screen switch and the action-bar
 * recolour can be raised by the same command) */
#define SESS_REQ_NONE   0u
#define SESS_REQ_HELP   0x01u
#define SESS_REQ_MENU   0x02u
#define SESS_REQ_OVER   0x04u
#define SESS_REQ_ACTBAR 0x08u
#define SESS_REQ_MELDS  0x10u
#define SESS_REQ_ENTER  0x20u

/* hand repaint requests: what changed in the hand (HAND_OP_FULL.. reschedule
 * the hand band through the renderer's column ranges, HAND_OP_TOGGLE patches
 * the focused card's outline in colour RAM without redrawing its bitmap) */
#define HAND_OP_NONE     0u
#define HAND_OP_FULL     1u
#define HAND_OP_CARD     2u
#define HAND_OP_FOCUS    3u
#define HAND_OP_TOGGLE   4u
#define HAND_OP_SELECTED 5u
#define HAND_OP_TAIL     6u

#define SESS_ACT_MAX 6

typedef struct {
    /* round-over summary (the adapter hands these to the round-over screen) */
    uint8_t overWon;
    int8_t  overScore;
    uint16_t overRounds;
    /* focus and selection */
    uint8_t zone;
    int8_t  handFocus;
    uint8_t tableFocus;
    uint8_t actionFocus;
    uint8_t msgColor;
    uint16_t msgTimer;
    /* action bar model */
    uint8_t actList[SESS_ACT_MAX];
    uint8_t actEn[SESS_ACT_MAX];
    uint8_t actCount;
    /* CPU turn pacing and meld flash */
    uint8_t cpuState;
    uint8_t cpuTimer;
    uint8_t cpuFlashBase;
    uint8_t cpuFlashTimer;
    uint8_t flashIndex;
    /* outputs for the platform adapter */
    uint8_t sfx;
    uint8_t req;
    uint8_t chg, chg2;
    uint8_t handOp, handA, handB;
} SessionState;

/* the single session instance, defined in session.c */
extern SessionState sess;

/* selection bitmap and status message buffers: on the C64 these stay in
 * bss_ai where ui_game.c kept g_sel/g_msg, keeping the hot scalar fields of
 * SessionState in zero page. The game screen runs one session at a time. */
extern uint8_t sess_sel[14];
extern char sess_msg[SESS_MSG_CAP];

/* the shared bounded string builder every text producer formats into
 * (defined in session.c, bss_high on the C64 like it was in ui.c) */
extern TextBuf sbuf;

void sess_init(SessionState *s);

/* Start a fresh game on g (difficulty is the platform's cfg.difficulty) or
 * resume the state already loaded into g. Both queue a full redraw and the
 * matching status message. */
void sess_new_game(SessionState *s, GameState *g, uint8_t difficulty);
void sess_resume_game(SessionState *s, GameState *g);

/* round-over bookkeeping: the session scores, the platform ranks and switches
 * to the round-over screen when SESS_REQ_OVER is raised */
void sess_game_over(SessionState *s, GameState *g, uint8_t winner);

void sess_set_msg(SessionState *s, const char *text, uint8_t color, uint16_t frames);

/* per-frame timers (message timeout, meld flash) */
void sess_tick(SessionState *s, GameState *g);
/* input: one frame's pending IN_* bitmask, or a single IN_* action */
void sess_input(SessionState *s, GameState *g, uint16_t in_mask);
void sess_key(SessionState *s, GameState *g, uint8_t in_action);
/* CPU turn pacing: call once per frame while the game screen is active */
void sess_cpu_tick(SessionState *s, GameState *g);

/* selection helpers (also used by the renderer for the hand highlights) */
void sess_sel_clear(SessionState *s);
bool sess_sel_get(const SessionState *s, uint8_t id);
uint8_t sess_count_selected(const SessionState *s, const GameState *g);

/* action bar model and focus clamping */
uint8_t sess_build_actions(SessionState *s, const GameState *g);
void sess_clamp_hand_focus(SessionState *s, const GameState *g);

/* high-score score for the round-over screen: positive cards left of the
 * opponent on a win, negative own cards on a loss */
int8_t sess_hof_score(const GameState *g, uint8_t won);

/* status text for a game result code (RES_OK..RES_ERR_JOLLY_UNDO) */
const char *sess_res_text(uint8_t r);

/* shared CPU thinking banner string (also used by the renderer) */
extern const char cpu_thinking_msg[];

#endif
