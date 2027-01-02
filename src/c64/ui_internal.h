/*
 * ui_internal.h - shared state and module interfaces for the UI screens
 */
#ifndef ZOLIKY_UI_INTERNAL_H
#define ZOLIKY_UI_INTERNAL_H

#include <stdint.h>
#include <stdbool.h>
#include "ui.h"
#include "../game/cards.h"
#include "../game/engine.h"
#include "../game/text.h"
#include "../game/session.h"

#define UI_MSG_CAP 42

#define UI_STATIC_ASSERT(name, cond) typedef char ui_assert_##name[(cond) ? 1 : -1]

/* the renderer's redraw flags are the session's change bits: one definition
 * (session.h) so the scheduler and the host tests cannot drift apart */
#define DIRTY_STATUS    CHG_STATUS
#define DIRTY_ACTION    CHG_ACTION
#define DIRTY_HAND      CHG_HAND
#define DIRTY_TABLE_HL  CHG_TABLE_HL
#define DIRTY_BANNER    CHG_BANNER
#define DIRTY_CPUINFO   CHG_CPUINFO
#define DIRTY_MELDS     CHG_MELDS
#define DIRTY_TOP0      CHG_TOP
#define DIRTY_ALL       CHG_ALL

#define D2_STOCK        CHG2_STOCK
#define D2_DISC         CHG2_DISC
#define D2_JOLLY        CHG2_JOLLY
#define D2_TABLE        CHG2_TABLE
#define D2_HEADERS      CHG2_HEADERS
#define D2_FLASH        CHG2_FLASH
#define D2_MELD_HDR     CHG2_MELD_HDR
#define D2_MELD_MSG     CHG2_MELD_MSG
#define D2_ALL          CHG2_ALL

/* shared state defined in ui.c (bss_high / bss_ai) */
extern GameState game;
extern TextBuf sbuf;
extern uint8_t screen;
extern uint8_t return_scr;
extern uint8_t table_color;
extern char tm_msg[UI_MSG_CAP];
extern uint8_t tm_msgColor;

/* the round-over summary lives in the session too (ui_over.c reads it) */
#define over_won     sess.overWon
#define over_score   sess.overScore
#define over_rounds  sess.overRounds
extern uint8_t over_rank;

/* game screen state: owned by the platform-neutral session (src/game/session.c),
 * still referenced under the renderer's historical names */
#define g_dirty         sess.chg
#define g_dirty2        sess.chg2
#define g_zone          sess.zone
#define g_handFocus     sess.handFocus
#define g_tableFocus    sess.tableFocus
#define g_actionFocus   sess.actionFocus
#define g_msg           sess_msg
#define g_msgColor      sess.msgColor
#define g_msgTimer      sess.msgTimer
#define g_cpuState      sess.cpuState
#define g_cpuTimer      sess.cpuTimer
#define g_cpuFlashBase  sess.cpuFlashBase
#define g_cpuFlashTimer sess.cpuFlashTimer
#define g_flashIndex    sess.flashIndex
#define g_actList       sess.actList
#define g_actEn         sess.actEn
#define g_actCount      sess.actCount

/* shared strings defined in ui.c */
extern const char *const diff_names[3];
extern const char *const disk_fail_msg;
extern const char loading_msg[];
extern const char settings_msg[];
extern const char logo_text[];
extern const char howto_play_msg[];
extern const char no_save_msg[];
extern const char load_fail_msg[];
extern const char txt_diff[];
extern const char txt_jolly[];
extern const char txt_up[];
extern const char txt_down[];
extern const char txt_left[];
extern const char txt_right[];
extern const char txt_fire[];
extern const char txt_menu[];
extern const char txt_on[];
extern const char txt_off[];
extern const char txt_cards_left[];
extern const char txt_space[];
extern const char txt_slash[];
extern const char cpu_thinking_msg[];

/* shared screen art defined in ui_art.c */
extern const uint8_t line_bot[8];
extern const uint8_t line_top[8];
extern const uint8_t line_left[8];
extern const uint8_t line_right[8];
void hline(uint8_t row, const uint8_t *pat);
void sprites_off(void);
void draw_highlight(uint8_t col, uint8_t row, uint8_t w, const char *s);

/* shared UI helpers defined in ui.c */
void ui_temp_msg(const char *s, uint8_t color);
bool disk_status_row(uint8_t row);
void ui_leave_overlay(void);

/* screen entries, frames and redraws (one module per screen) */
void ui_enter_title(void);
void ui_title_frame(void);
void title_draw_menu(void);
void title_draw_hint(void);
void title_draw_backdrop(void);

void ui_enter_help(uint8_t from, uint8_t page);
void ui_help_frame(void);

void ui_enter_menu(void);
void ui_menu_frame(void);
void menu_draw(void);
void menu_draw_message(void);

void ui_enter_settings(uint8_t from);
void ui_settings_frame(void);
void settings_draw(void);
void settings_draw_status(void);

void ui_enter_hof(void);
void ui_hof_frame(void);

void ui_enter_diag(void);
void ui_diag_frame(void);

void ui_enter_over(void);
void ui_over_frame(void);
void over_draw(void);
void over_draw_status(void);

void ui_enter_game_loaded(void);
void game_start_new(void);
void ui_game_frame(void);
void game_schedule_full(void);

/* game screen render module (ui_game_render.c) exports */
void mark_hand_cols(uint8_t l, uint8_t r);
void mark_hand_full(void);
void mark_hand_card(int8_t idx);
void mark_hand_toggle(int8_t idx, bool selected);
void mark_hand_focus(int8_t oldi, int8_t newi);
void mark_hand_tail(uint8_t idx);
void mark_hand_selected(void);
void mark_melds_full(void);
void action_recolor(void);
void game_render_next(void);
void ui_update_sprites(void);

/* session helpers under their historical names (src/game/session.c) */
#define sel_clear()        sess_sel_clear(&sess)
#define sel_get(id)        sess_sel_get(&sess, (id))
#define count_selected()   sess_count_selected(&sess, &game)
#define clamp_hand_focus() sess_clamp_hand_focus(&sess, &game)
#define build_actions()    sess_build_actions(&sess, &game)
#define g_set_msg(s, c, f) sess_set_msg(&sess, (s), (c), (f))

#endif
