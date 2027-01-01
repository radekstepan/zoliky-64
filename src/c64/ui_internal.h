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

#define UI_MSG_CAP 42

#define UI_STATIC_ASSERT(name, cond) typedef char ui_assert_##name[(cond) ? 1 : -1]

/* dirty flags split across two bytes so common UI updates stay compact on 6502 */
#define DIRTY_STATUS    0x01u
#define DIRTY_ACTION    0x02u
#define DIRTY_HAND      0x04u
#define DIRTY_TABLE_HL  0x08u
#define DIRTY_BANNER    0x10u
#define DIRTY_CPUINFO   0x20u
#define DIRTY_MELDS     0x40u
#define DIRTY_TOP0      0x80u
#define DIRTY_ALL       0xFFu

#define D2_STOCK        0x01u
#define D2_DISC         0x02u
#define D2_JOLLY        0x04u
#define D2_TABLE        0x08u
#define D2_HEADERS      0x10u
#define D2_FLASH        0x20u
#define D2_MELD_HDR     0x40u
#define D2_MELD_MSG     0x80u
#define D2_ALL          0xFFu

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

/* shared state defined in ui.c (bss_high / bss_ai) */
extern GameState game;
extern TextBuf sbuf;
extern uint8_t screen;
extern uint8_t return_scr;
extern uint8_t table_color;
extern char tm_msg[UI_MSG_CAP];
extern uint8_t tm_msgColor;

/* game screen state shared between ui_game.c and ui_game_render.c */
extern uint8_t over_won;
extern int8_t over_score;
extern uint16_t over_rounds;
extern uint8_t over_rank;

extern uint8_t g_dirty, g_dirty2;
extern uint8_t g_zone;
extern int8_t  g_handFocus;
extern uint8_t g_tableFocus;
extern uint8_t g_actionFocus;
extern char g_msg[UI_MSG_CAP];
extern uint8_t g_msgColor;
extern uint16_t g_msgTimer;
extern uint8_t g_cpuState;
extern uint8_t g_cpuTimer;
extern uint8_t g_cpuFlashBase;
extern uint8_t g_cpuFlashTimer;
extern uint8_t g_flashIndex, g_flashCi;
extern uint8_t g_actList[6];
extern uint8_t g_actEn[6];
extern uint8_t g_actCount;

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
void g_set_msg(const char *s, uint8_t color, uint16_t frames);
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
void clamp_hand_focus(void);
void build_actions(void);
uint8_t table_target_count(void);
uint8_t table_focus_kind(void);
uint8_t meld_base_target(void);
void game_render_next(void);
void ui_update_sprites(void);

/* selection helpers (ui_game.c) shared with the renderer */
void sel_clear(void);
bool sel_get(uint8_t id);
uint8_t count_selected(void);

#endif
