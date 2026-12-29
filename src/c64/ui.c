/*
 * ui.c - Zoliky/64 screens, game HUD, overlays, input handling and CPU pacing
 */
#include "ui.h"
#include "gfx.h"
#include "assets.h"
#include "input.h"
#include "sound.h"
#include "storage.h"
#include "cards_render.h"
#include "../game/cards.h"
#include "../game/rules.h"
#include "../game/engine.h"
#include "../game/ai.h"
#include "../game/text.h"

#include <string.h>

/* string forms of the special glyphs */
#define G_RARR  "\002"
#define G_LARR  "\003"
#define G_UARR  "\004"
#define G_DARR  "\005"
#define G_HEART "\006"
#define G_DIAM  "\007"
#define G_SPADE "\010"
#define G_CLUB  "\011"
#define G_STAR  "\012"
#define G_CHECK "\013"
#define G_BULL  "\014"

/* screen layout constants (must match tools/art/mock_game.py) */
#define PILE_STOCK_COL 0
#define PILE_DISC_COL  5
#define PILE_CARD_ROW  4
#define MELD_X         11
#define MELD_Y         4
#define MELD_AREA_W    29
#define MELD_BANDS     3
#define ACT_ROW        16
#define STATUS_ROW     17
#define HAND_ROW       20
#define HAND_TOP       18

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

/* zones */
#define ZONE_NONE     0
#define ZONE_HAND     1
#define ZONE_TABLE    2
#define ZONE_ACTIONS  3

/* action ids */
#define ACT_DRAW      0
#define ACT_TAKE      1
#define ACT_JOLLY     2
#define ACT_MELD      3
#define ACT_DISCARD   4
#define ACT_UNDO      5
#define ACT_SORT      6
#define ACT_MENU      7

/* title menu ids (linear index col*4 + row) */
#define T_NEWGAME     0
#define T_DIFFICULTY  1
#define T_CONTINUE    2
#define T_SCORES      3
#define T_HELP        4
#define T_INPUT       5
#define T_SETTINGS    6

/* help pages */
#define HELP_PAGES    4
#define HELP_LINES_MAX 12

/* game state and UI buffers live in the always-visible $C000-$CBFF region (bss_high) */
#pragma section( bss_high, 0, , , bss )
#pragma bss(bss_high)
static GameState game;
static TextBuf sbuf;
static uint8_t diag_cols[8];
static uint8_t meld_posX[MAX_MELDS];
static uint8_t meld_bandOf[MAX_MELDS];
#pragma bss(bss)

/* UI state and message buffers live in the AI region (free tail before the
 * music blob); bss_ai is not zeroed at boot, so every field is explicitly
 * initialized by ui_init()/game_enter_common()/screen entry before use */
#pragma section( bss_ai, 0, , , bss )
#pragma bss(bss_ai)
#define UI_MSG_CAP 42
static char    g_msg[UI_MSG_CAP];
static char    tm_msg[UI_MSG_CAP];
static uint8_t screen;
static uint8_t return_scr;
static uint8_t table_color;
static uint8_t g_zone;
static int8_t  g_handFocus;
static uint8_t g_tableFocus;
static uint8_t g_actionFocus;
static uint8_t g_sel[14];
static uint8_t g_dirty, g_dirty2;
static uint8_t g_msgColor;
static uint8_t tm_msgColor;
static uint16_t g_msgTimer;
static uint8_t g_cpuState;
static uint8_t g_cpuTimer;
static uint8_t g_cpuFlashBase;
static uint8_t g_cpuFlashTimer;
static uint8_t g_actList[6];
static uint8_t g_actEn[6];
static uint8_t g_actCount;
static uint8_t g_handX0;
static uint8_t t_row, t_col;
static uint8_t m_sel;
static uint8_t s_sel;
static uint8_t help_page;
static uint8_t over_sel;
static uint8_t over_won;
static int8_t  over_score;
static uint16_t over_rounds;
static uint8_t over_rank;
static uint8_t ui_status_seen;
static uint8_t diag_joy, diag_valid;
static uint8_t g_feltRow;
static uint8_t g_handL, g_handR, g_handBand;
static uint8_t g_meldTile, g_meldMi;
static uint8_t g_meldFresh;
static uint8_t g_tableHlShown;
static uint8_t g_flashIndex;
static uint8_t g_flashCi;
static uint8_t g_splitPhase;
static uint8_t g_meldCi;
#pragma bss(bss)

/* compile-time buffer size checks (guards against the old cn[6] / sbuf
 * overflow class if a buffer or capacity constant is ever shrunk) */
#define UI_STATIC_ASSERT(name, cond) typedef char ui_assert_##name[(cond) ? 1 : -1]
UI_STATIC_ASSERT(sbuf_cap, sizeof(sbuf.data) == TEXT_CAP);
UI_STATIC_ASSERT(sbuf_len_u8, sizeof(sbuf.len) == 1);
UI_STATIC_ASSERT(g_msg_cap, sizeof(g_msg) == UI_MSG_CAP);
UI_STATIC_ASSERT(t_msg_cap, sizeof(tm_msg) == UI_MSG_CAP);
UI_STATIC_ASSERT(m_msg_cap, sizeof(tm_msg) == UI_MSG_CAP);

/* forward declarations */
static const char *res_text(uint8_t r);
static void ui_leave_overlay(void);
static void ui_enter_help(uint8_t from, uint8_t page);
static void ui_enter_menu(void);
static void ui_enter_settings(uint8_t from);
static void ui_enter_hof(void);
static void ui_enter_diag(void);
static void ui_enter_over(void);
static void ui_enter_game_loaded(void);
static void handle_game_over(uint8_t winner);
static void mark_hand_full(void);
static void mark_hand_cols(uint8_t l, uint8_t r);
static void mark_hand_card(int8_t idx);
static void mark_hand_focus(int8_t oldi, int8_t newi);
static void mark_melds_full(void);
static void draw_table_target(uint8_t target);
void game_start_new(void);

/* ---------------- common art ---------------- */
#pragma section( ro_gap_mid, 0 )
#pragma data( ro_gap_mid )
static const uint8_t dot_pat[8]    = { 0, 0, 0, 0, 0x04, 0, 0, 0 };
#pragma data( data )
static const uint8_t line_bot[8]   = { 0, 0, 0, 0, 0, 0, 0, 0xFF };
static const uint8_t line_top[8]   = { 0xFF, 0, 0, 0, 0, 0, 0, 0 };
static const uint8_t line_left[8]  = { 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01 };
static const uint8_t line_right[8] = { 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80 };
static const uint8_t back_pip[8]   = { 0x7E, 0x66, 0x5A, 0x7E, 0x5A, 0x66, 0x7E, 0 };

static const char *const diff_names[3] = { "EASY", "NORMAL", "HARD" };
static const char *const disk_fail_msg = "SAVE FAILED - CHECK DRIVE 8!";
static const char *const take_round_msg = "TAKE PILE FROM ROUND 3 ON";
#pragma data( ro_gap_ai )
static const char already_drew_msg[] = "ALREADY DREW - MELD OR DISCARD";
static const char settings_msg[] = "SETTINGS";
#pragma data( ro_gap_hi )
static const char loading_msg[] = "LOADING SAVED GAME...";
static const char cpu_thinking_msg[] = "CPU IS THINKING...";
#pragma data( data )
static const char logo_text[] = "ZOLIKY/64";
static const char howto_play_msg[] = "HOW TO PLAY";
static const char no_save_msg[] = "NO SAVED GAME ON DISK";
static const char load_fail_msg[] = "CANNOT LOAD SAVED GAME";
/* shared strings: keep one copy of repeated literals in the main data region */
static const char txt_diff[] = "DIFF ";
static const char txt_jolly[] = "JOLLY";
static const char txt_up[] = "UP";
static const char txt_down[] = "DOWN";
static const char txt_left[] = "LEFT";
static const char txt_right[] = "RIGHT";
static const char txt_fire[] = "FIRE";
static const char txt_menu[] = "MENU";
static const char txt_on[] = "ON";
static const char txt_off[] = "OFF";
static const char txt_cards_left[] = " CARDS LEFT.";
static const char txt_space[] = " ";
static const char txt_slash[] = "/";

/* horizontal separator line spanning the play area (cols 1-38) */
static void hline(uint8_t row, const uint8_t *pat)
{
    uint8_t i;
    for (i = 1; i <= 38; i++) gfx_cell(i, row, pat, COL_PURPLE, COL_BLUE);
}

/* the arrow sprite is only shown above the focused hand card on the table */
static void sprites_off(void)
{
    gfx_sprite_hide(0);
    gfx_sprite_hide(1);
    gfx_sprite_hide(2);
}

/* ============================================================
 *  small string helpers
 * ============================================================ */

static void s_reset(void)
{
    text_reset(&sbuf);
}

static uint8_t s_len(void)
{
    return sbuf.len;
}

static void s_app(const char *s)
{
    text_app(&sbuf, s);
}

static void s_appu(uint16_t v)
{
    text_appu(&sbuf, v);
}

static void s_appi(int8_t v)
{
    text_appi(&sbuf, v);
}

static void s_apphex(uint8_t v)
{
    text_apphex(&sbuf, v);
}

static void s_app_card(const Card *c)
{
    text_app_card(&sbuf, c);
}

static void s_trunc(uint8_t max)
{
    if (sbuf.len > max) {
        sbuf.len = max;
        sbuf.data[max] = 0;
    }
}

/* ============================================================
 *  selection helpers
 * ============================================================ */

static void sel_clear(void)
{
    memset(g_sel, 0, sizeof(g_sel));
}

static bool sel_get(uint8_t id)
{
    return ((g_sel[id >> 3] >> (id & 7)) & 1) != 0;
}

static void sel_put(uint8_t id, bool on)
{
    if (on) g_sel[id >> 3] |= (uint8_t)(1u << (id & 7));
    else g_sel[id >> 3] &= (uint8_t)~(1u << (id & 7));
}

static uint8_t count_selected(void)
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

/* ============================================================
 *  messages
 * ============================================================ */

static void g_set_msg(const char *s, uint8_t color, uint16_t frames)
{
    uint8_t n = 0;
    while (s[n] && n < UI_MSG_CAP - 1) { g_msg[n] = s[n]; n++; }
    g_msg[n] = 0;
    g_msgColor = color;
    g_msgTimer = frames;
    g_dirty |= DIRTY_STATUS;
}

static void t_set_msg(const char *s, uint8_t color)
{
    uint8_t n = 0;
    while (s[n] && n < UI_MSG_CAP - 1) { tm_msg[n] = s[n]; n++; }
    tm_msg[n] = 0;
    tm_msgColor = color;
}

static void m_set_msg(const char *s, uint8_t color)
{
    uint8_t n = 0;
    while (s[n] && n < UI_MSG_CAP - 1) { tm_msg[n] = s[n]; n++; }
    tm_msg[n] = 0;
    tm_msgColor = color;
}

/* saving/saved/failure status row (also used by the round-over screen) */
static bool disk_status_row(uint8_t row)
{
    uint8_t st = storage_status();
    if (st == STOR_FAILED) {
        gfx_text_center(row, disk_fail_msg, COL_LTRED, COL_BLUE);
    } else if (st == STOR_SAVING) {
        gfx_text_center(row, "SAVING TO DISK...", COL_YELLOW, COL_BLUE);
    } else {
        return false;
    }
    return true;
}

/* ============================================================
 *  shared screen art: logo, big text, background
 * ============================================================ */

static void logo_cell(uint8_t ci, uint8_t cc, uint8_t cy, uint8_t *out)
{
    const uint8_t *g = font_glyphs[(uint8_t)(logo_text[ci] - 32)];
    uint8_t r, m0 = (uint8_t)(0x80 >> (cc * 2)), m1 = (uint8_t)(0x40 >> (cc * 2));
    for (r = 0; r < 8; r++) {
        uint8_t src = g[cy * 2 + (r >> 2)];
        out[r] = (uint8_t)((src & m0 ? 0xF0 : 0) | (src & m1 ? 0x0F : 0));
    }
}

static void draw_logo(void)
{
    uint8_t ci, cc, cy;
    uint8_t pat[8];
    for (cy = 0; cy < 4; cy++) {
        for (ci = 0; ci < 9; ci++) {
            for (cc = 0; cc < 3; cc++) {
                uint8_t fg;
                if (ci >= 6) fg = (cy < 2) ? COL_LTRED : COL_RED;
                else fg = (cy == 0) ? COL_WHITE : (cy == 3 ? COL_ORANGE : COL_YELLOW);
                logo_cell(ci, cc, cy, pat);
                gfx_cell((uint8_t)(6 + ci * 3 + cc), (uint8_t)(2 + cy), pat, fg, COL_BLUE);
            }
        }
    }
}

static void big_text(uint8_t col, uint8_t row, const char *s, uint8_t top, uint8_t bot, uint8_t bg)
{
    while (*s) {
        uint8_t ch = (uint8_t)*s++;
        uint8_t idx = (ch >= 32) ? (uint8_t)(ch - 32) : (uint8_t)(ch + 63);
        const uint8_t *g = font_glyphs[idx];
        uint8_t qx, qy, y;
        for (qy = 0; qy < 2; qy++) {
            for (qx = 0; qx < 2; qx++) {
                uint8_t pat[8];
                for (y = 0; y < 8; y++) {
                    uint8_t src = g[qy * 4 + (y >> 1)];
                    pat[y] = expand_nibble[(qx == 0) ? (uint8_t)(src >> 4) : (uint8_t)(src & 0x0F)];
                }
                gfx_cell((uint8_t)(col + qx), (uint8_t)(row + qy), pat, (qy == 0) ? top : bot, bg);
            }
        }
        col = (uint8_t)(col + 2);
    }
}

static void panel_screen(uint8_t line_color)
{
    gfx_box(0, 0, 40, 25, COL_BLUE, line_color);
}

/* yellow selection bar with a right arrow and compact label */
static void draw_highlight(uint8_t col, uint8_t row, uint8_t w, const char *s)
{
    uint8_t k;
    for (k = 0; k < w; k++)
        gfx_cell_zero((uint8_t)(col + k), row, COL_BLACK, COL_YELLOW);
    gfx_cell(col, row, font_glyphs[63 + CH_RARR], COL_BLACK, COL_YELLOW);
    gfx_text_c6((uint8_t)(col + 2), row, s, COL_BLACK, COL_YELLOW);
}

/* ============================================================
 *  TITLE SCREEN
 * ============================================================ */

static void title_bg_cells(uint8_t row, uint8_t c0, uint8_t c1)
{
    uint8_t c;
    uint8_t ph = (uint8_t)(row % 3);
    c = c0;
    while (ph != 0) { ph++; if (ph == 3) ph = 0; }
    for (c = c0; c <= c1; c++) {
        gfx_cell(c, row, dot_pat, (ph == 0) ? COL_LTBLUE : COL_BLUE, COL_BLUE);
        ph++;
        if (ph == 3) ph = 0;
    }
}

static void title_draw_menu(void)
{
    static const char *const left_items[4] = { "NEW GAME", txt_diff, "CONTINUE", "HIGH SCORES" };
    static const char *const right_items[3] = { howto_play_msg, "INPUT TEST", settings_msg };
    uint8_t r, c;

    /* clear menu area rows 18..22 with the dotted background */
    for (r = 18; r <= 22; r++) title_bg_cells(r, 1, 38);

    for (c = 0; c < 2; c++) {
        uint8_t x0 = (c == 0) ? 2 : 21;
        uint8_t rows = (c == 0) ? 4 : 3;
        for (r = 0; r < rows; r++) {
            const char *label = (c == 0) ? left_items[r] : right_items[r];
            if (c == 0 && r == 1) {
                s_reset();
                s_app(txt_diff);
                s_app(diff_names[cfg.difficulty]);
                label = sbuf.data;
            }
            if (c == t_col && r == t_row) {
                draw_highlight(x0, (uint8_t)(18 + r), 16, label);
            } else {
                uint8_t col = (c == 0 && r == 0) ? COL_WHITE : COL_CYAN;
                gfx_text_c6((uint8_t)(x0 + 2), (uint8_t)(18 + r), label, col, COL_BLUE);
            }
        }
    }

    /* hint / message row 23 */
    gfx_bar(1, 23, 38, 1, COL_BLUE, COL_BLUE);
    if (tm_msg[0]) {
        gfx_text_center(23, tm_msg, tm_msgColor, COL_BLUE);
    } else {
        gfx_text_center(23, "FIRE: SELECT  LEFT/RIGHT: DIFFICULTY", COL_LTGREY, COL_BLUE);
    }
}

static void title_draw_backdrop(void)
{
    uint8_t r, c;
    Card cd;
    static const uint8_t dys[5] = { 1, 0, 0, 0, 1 };
    static const uint8_t fan_suit[5] = { SUIT_HEARTS, SUIT_SPADES, 0xFF, SUIT_DIAMONDS, SUIT_CLUBS };
    static const uint8_t fan_rank[5] = { RANK_ACE, RANK_KING, 0, RANK_QUEEN, RANK_JACK };

    for (r = 0; r < 25; r++) title_bg_cells(r, 0, 39);

    /* purple frame line */
    for (c = 1; c <= 38; c++) {
        gfx_cell(c, 0, line_bot, COL_PURPLE, COL_BLUE);
        gfx_cell(c, 24, line_top, COL_PURPLE, COL_BLUE);
    }
    for (r = 1; r <= 23; r++) {
        gfx_cell(0, r, line_left, COL_PURPLE, COL_BLUE);
        gfx_cell(39, r, line_right, COL_PURPLE, COL_BLUE);
    }

    draw_logo();
    gfx_text_center(6, "CZECH RUMMY - THE LOST DISKETTE", COL_CYAN, COL_BLUE);

    /* fan of five big cards */
    for (c = 0; c < 5; c++) {
        if (fan_suit[c] == 0xFF) {
            cd.id = 52; cd.rep = NO_REP;
        } else {
            cd.id = suit_rank_code(fan_suit[c], fan_rank[c]);
            cd.rep = NO_REP;
        }
        card_draw_full_scaled((uint8_t)(2 + c * 7), (uint8_t)(7 + dys[c]), &cd);
    }

    tm_msg[0] = 0;
    title_draw_menu();
}

static void ui_enter_title(void)
{
    screen = SCR_TITLE;
    t_row = 0; t_col = 0;
    tm_msg[0] = 0;
    music_start();
    sprites_off();
    title_draw_backdrop();
    input_flush();
}

static void title_activate(void)
{
    uint8_t id;
    if (t_col == 0) id = t_row;
    else id = (uint8_t)(4 + t_row);
    if (id != T_DIFFICULTY) storage_flush_settings();

    switch (id) {
    case T_NEWGAME:
        game_start_new();
        break;
    case T_DIFFICULTY:
        cfg.difficulty = (uint8_t)((cfg.difficulty + 1) % 3);
        storage_settings_touch();
        sfx_play(SFX_SELECT);
        title_draw_menu();
        break;
    case T_CONTINUE:
        if (!save_exists) {
            t_set_msg(no_save_msg, COL_LTRED);
            sfx_play(SFX_INVALID);
            title_draw_menu();
        } else {
            t_set_msg(loading_msg, COL_YELLOW);
            title_draw_menu();
            if (storage_load_game(&game)) {
                ui_enter_game_loaded();
            } else {
                t_set_msg(load_fail_msg, COL_LTRED);
                sfx_play(SFX_INVALID);
                title_draw_menu();
            }
        }
        break;
    case T_SCORES:
        ui_enter_hof();
        break;
    case T_HELP:
        ui_enter_help(SCR_TITLE, 0);
        break;
    case T_INPUT:
        ui_enter_diag();
        break;
    case T_SETTINGS:
        ui_enter_settings(SCR_TITLE);
        break;
    }
}

static void title_frame(void)
{
    if (input_event(IN_UP)) {
        if (t_row > 0) { t_row--; sfx_play(SFX_SELECT); if (tm_msg[0]) { tm_msg[0] = 0; } title_draw_menu(); }
    } else if (input_event(IN_DOWN)) {
        uint8_t maxr = (t_col == 0) ? 3 : 2;
        if (t_row < maxr) { t_row++; sfx_play(SFX_SELECT); if (tm_msg[0]) tm_msg[0] = 0; title_draw_menu(); }
    } else if (input_event(IN_LEFT) || input_event(IN_RIGHT)) {
        uint8_t id = (t_col == 0) ? t_row : (uint8_t)(4 + t_row);
        if (id == T_DIFFICULTY) {
            if (input_event(IN_RIGHT)) cfg.difficulty = (uint8_t)((cfg.difficulty + 1) % 3);
            else cfg.difficulty = (uint8_t)((cfg.difficulty + 2) % 3);
            storage_settings_touch();
            sfx_play(SFX_SELECT);
            if (tm_msg[0]) tm_msg[0] = 0;
            title_draw_menu();
        } else {
            uint8_t nc = (uint8_t)(1 - t_col);
            uint8_t maxr = (nc == 0) ? 3 : 2;
            t_col = nc;
            if (t_row > maxr) t_row = maxr;
            sfx_play(SFX_SELECT);
            if (tm_msg[0]) tm_msg[0] = 0;
            title_draw_menu();
        }
    } else if (input_event(IN_FIRE)) {
        title_activate();
    }
}

/* ============================================================
 *  GAME SCREEN RENDERING
 * ============================================================ */

static const char *banner_text(void)
{
    if (game.lastWinner != WIN_NONE) return "GAME OVER";
    if (game.turn == TURN_HUMAN) {
        if (game.phase == PHASE_DRAW) return "YOUR TURN: DRAW A CARD";
        return "YOUR TURN: MELD, EXTEND OR DISCARD";
    }
    return cpu_thinking_msg;
}

#define HAND_BAND_W 2

static void mark_hand_cols(uint8_t l, uint8_t r)
{
    if (l > 39) l = 39;
    if (r > 39) r = 39;
    if (l > r) return;
    if (!(g_dirty & DIRTY_HAND)) {
        g_handL = l; g_handR = r; g_handBand = l;
    } else {
        if (l < g_handL) { g_handL = l; g_handBand = l; }
        if (r > g_handR) g_handR = r;
    }
    g_dirty |= DIRTY_HAND;
}

static void mark_hand_full(void)
{
    g_handL = 0; g_handR = 39; g_handBand = 0;
    g_dirty |= DIRTY_HAND;
}

static uint8_t hand_x(uint8_t idx)
{
    uint8_t n = game.pCount;
    uint8_t pitch = (n <= 13) ? 3 : 2;
    uint8_t total = (n > 0) ? (uint8_t)(CARD_FULL_W + (n - 1) * pitch) : 0;
    uint8_t x0 = (n > 0) ? (uint8_t)((40 - total) >> 1) : 0;
    return (uint8_t)(x0 + idx * pitch);
}

static void mark_hand_card(int8_t idx)
{
    uint8_t c;
    if (idx < 0 || idx >= (int8_t)game.pCount) return;
    c = hand_x((uint8_t)idx);
    mark_hand_cols(c, (uint8_t)(c + 3));
}

static void mark_hand_focus(int8_t oldi, int8_t newi)
{
    uint8_t l = 39, r = 0, c;
    if (oldi >= 0 && oldi < (int8_t)game.pCount) {
        c = hand_x((uint8_t)oldi);
        if (c < l) l = c;
        if ((uint8_t)(c + 3) > r) r = (uint8_t)(c + 3);
    }
    if (newi >= 0 && newi < (int8_t)game.pCount) {
        c = hand_x((uint8_t)newi);
        if (c < l) l = c;
        if ((uint8_t)(c + 3) > r) r = (uint8_t)(c + 3);
    }
    if (l <= r) mark_hand_cols(l, r);
}

static void mark_melds_full(void)
{
    g_meldTile = 0;
    g_meldMi = 0xFF;
    g_meldFresh = 0;
    g_dirty |= DIRTY_MELDS;
    g_dirty2 |= D2_MELD_HDR;
}

static uint8_t current_table_target(void)
{
    uint8_t tc;
    if (g_zone != ZONE_TABLE) return 0xFF;
    tc = (uint8_t)(2 + (game.hasBottom ? 1 : 0) + game.meldCount);
    if (g_tableFocus >= tc) return (uint8_t)(tc - 1);
    return g_tableFocus;
}

static void draw_top0(void)
{
    gfx_bar(0, 0, 40, 1, COL_BLUE, COL_BLUE);
    gfx_text_c6(1, 0, logo_text, COL_YELLOW, COL_BLUE);
    gfx_text_c6(16, 0, "CPU", COL_WHITE, COL_BLUE);
    gfx_text_c6(23, 0, "(", COL_CYAN, COL_BLUE);
    gfx_text_c6(24, 0, diff_names[cfg.difficulty], COL_CYAN, COL_BLUE);
    gfx_text_c6((uint8_t)(24 + gfx_strlen(diff_names[cfg.difficulty])), 0, ")", COL_CYAN, COL_BLUE);
    s_reset();
    s_app("ROUND ");
    s_appu(game.round);
    gfx_text_c6((uint8_t)(39 - s_len()), 0, sbuf.data, COL_YELLOW, COL_BLUE);
}

static void draw_cpuinfo(void)
{
    uint8_t k;
    gfx_bar(0, 1, 40, 1, COL_BLUE, COL_BLUE);
    s_reset();
    s_app("CARDS ");
    s_appu(game.cCount);
    gfx_text(1, 1, sbuf.data, COL_WHITE, COL_BLUE);
    for (k = 0; k < game.cCount && k < 12; k++) {
        uint8_t col = (uint8_t)(9 + k);
        if (col < 20) gfx_cell(col, 1, back_pip, COL_LTBLUE, COL_BLUE);
    }
    if (game.hasOpenedCpu) {
        gfx_text(24, 1, "OPENED", COL_LTGREEN, COL_BLUE);
    } else if (game.round < 3) {
        gfx_text(24, 1, "NO MELDS YET", COL_GREY, COL_BLUE);
    } else {
        gfx_text_right(39, 1, "NOT OPENED", COL_LTRED, COL_BLUE);
    }
}

static void draw_banner(void)
{
    if (game.turn == TURN_HUMAN && game.lastWinner == WIN_NONE) {
        gfx_bar(0, 2, 40, 1, COL_BLACK, COL_YELLOW);
        gfx_text_center_c6(2, banner_text(), COL_BLACK, COL_YELLOW);
    } else {
        gfx_bar(0, 2, 40, 1, COL_CYAN, COL_DKGREY);
        gfx_text_center_c6(2, banner_text(), COL_CYAN, COL_DKGREY);
    }
}

/* returns the table target kind: 0 stock, 1 discard, 2 jolly, 3+ meld index = kind-3 */
static uint8_t table_target_count(void)
{
    return (uint8_t)(2 + (game.hasBottom ? 1 : 0) + game.meldCount);
}

static uint8_t table_target_kind(uint8_t f)
{
    uint8_t tc = table_target_count();
    if (f >= tc) f = (uint8_t)(tc - 1);
    if (f == 0) return 0;
    if (f == 1) return 1;
    if (game.hasBottom) {
        if (f == 2) return 2;
        return (uint8_t)(3 + (f - 3));
    }
    return (uint8_t)(3 + (f - 2));
}

static uint8_t table_focus_kind(void)
{
    return table_target_kind(g_tableFocus);
}

static uint8_t meld_base_target(void)
{
    return (uint8_t)(2 + (game.hasBottom ? 1 : 0));
}

static void draw_headers(void)
{
    gfx_bar(0, 3, 4, 1, COL_LTGREEN, COL_BLACK);
    gfx_bar(PILE_DISC_COL, 3, 4, 1, COL_LTGREEN, COL_BLACK);
    gfx_bar(MELD_X, 3, 13, 1, COL_YELLOW, COL_BLACK);
    gfx_bar(26, 3, 14, 1, COL_YELLOW, COL_BLACK);
    gfx_text_c6_r1(PILE_STOCK_COL, 3, "STOCK", COL_LTGREEN, COL_BLACK);
    gfx_text_c6_r1(PILE_DISC_COL, 3, "PILE", COL_LTGREEN, COL_BLACK);
    gfx_text_c6_r1(MELD_X, 3, "MELDS", COL_LTGREEN, COL_BLACK);
}

static void draw_stock(void)
{
    uint8_t foc = (g_zone == ZONE_TABLE && table_focus_kind() == 0);
    card_draw_back(PILE_STOCK_COL, PILE_CARD_ROW, foc ? COL_YELLOW : COL_LTBLUE);
    s_reset();
    s_appu(game.deckLen);
    gfx_text(2, 9, sbuf.data, COL_YELLOW, COL_BLACK);
}

static void draw_discard(void)
{
    if (game.discardLen > 0) {
        uint8_t outline = (g_zone == ZONE_TABLE && table_focus_kind() == 1) ? COL_CYAN : COL_BLACK;
        card_draw_full(PILE_DISC_COL, PILE_CARD_ROW, &game.discard[game.discardLen - 1], outline, 4);
    } else {
        gfx_bar(PILE_DISC_COL, PILE_CARD_ROW, 4, 5, COL_DKGREY, COL_DKGREY);
    }
}

static void draw_jolly(void)
{
    gfx_text_r1(0, 10, txt_jolly, (game.round >= 3) ? COL_YELLOW : COL_GREY, COL_BLACK);
    if (game.hasBottom) {
        uint8_t outline = (g_zone == ZONE_TABLE && table_focus_kind() == 2) ? COL_CYAN : COL_BLACK;
        card_draw_full(0, 11, &game.bottom, outline, 4);
    } else {
        gfx_felt(0, 11, 4, 5, table_color);
    }
}

/* pack melds into bands; returns total bands used */
static uint8_t layout_melds(uint8_t *posX, uint8_t *bandOf)
{
    uint8_t i, x = 0, band = 0;
    for (i = 0; i < game.meldCount; i++) {
        uint8_t w = (uint8_t)(2 * (game.meldLen[i] + 1));
        uint8_t rem;
        if (w > MELD_AREA_W) w = MELD_AREA_W;
        rem = (uint8_t)(MELD_AREA_W - x);
        if (x > 0) {
            if (w < rem) x++;
            else if (w > rem) { band++; x = 0; }
        }
        posX[i] = x;
        bandOf[i] = band;
        x = (uint8_t)(x + w);
    }
    return (uint8_t)(game.meldCount ? band + 1 : 0);
}

static uint8_t focus_meld_index(void)
{
    uint8_t base = meld_base_target();
    uint8_t tc = table_target_count();
    if (g_zone != ZONE_TABLE) return 0xFF;
    if (g_tableFocus >= tc) return 0xFF;
    if (g_tableFocus < base) return 0xFF;
    return (uint8_t)(g_tableFocus - base);
}

static uint8_t meld_top_band(uint8_t bands)
{
    uint8_t fi = focus_meld_index();
    if (fi != 0xFF && bands > MELD_BANDS && meld_bandOf[fi] >= MELD_BANDS)
        return (uint8_t)(meld_bandOf[fi] - (MELD_BANDS - 1));
    return 0;
}

static uint8_t meld_outline(uint8_t i, uint8_t fi)
{
    if (g_zone == ZONE_TABLE && fi == i) return COL_CYAN;
    if (g_cpuFlashTimer > 0 && i >= g_cpuFlashBase) return COL_LTGREEN;
    return COL_BLACK;
}

static void draw_meld_card(uint8_t mi, uint8_t ci)
{
    uint8_t bands, topBand, fi, vis, y, outline;
    if (mi >= game.meldCount || ci >= game.meldLen[mi]) return;
    bands = layout_melds(meld_posX, meld_bandOf);
    topBand = meld_top_band(bands);
    fi = focus_meld_index();
    if (meld_bandOf[mi] < topBand) return;
    vis = (uint8_t)(meld_bandOf[mi] - topBand);
    if (vis >= MELD_BANDS) return;
    outline = meld_outline(mi, fi);
    y = (uint8_t)(MELD_Y + vis * CARD_MINI_H);
    card_draw_mini((uint8_t)(MELD_X + meld_posX[mi] + ci * 2), y, &game.melds[mi][ci], outline);
}

static void draw_table_target(uint8_t target)
{
    uint8_t kind;
    if (target >= table_target_count()) return;
    kind = table_target_kind(target);
    if (kind == 0) draw_stock();
    else if (kind == 1) draw_discard();
    else if (kind == 2) draw_jolly();
}

/* redraw the stale and new table focus targets over two frames (meld focus
 * changes schedule the incremental meld redraw instead of painting a whole
 * meld at once) */
static bool sync_table_highlight(void)
{
    uint8_t old = g_tableHlShown;
    uint8_t neu = current_table_target();
    if (g_splitPhase == 2) { g_splitPhase = 0; return true; }
    if (g_splitPhase == 1) {
        g_splitPhase = 0;
        if (neu != 0xFF) draw_table_target(neu);
        return true;
    }
    if (old == neu) return true;
    {
        bool oldMeld = (old != 0xFF && table_target_kind(old) >= 3);
        bool neuMeld = (neu != 0xFF && table_target_kind(neu) >= 3);
        if (old != 0xFF && !oldMeld) draw_table_target(old);
        if (oldMeld || neuMeld) mark_melds_full();
        g_tableHlShown = neu;
        if (neuMeld) { g_splitPhase = 2; return false; }
        if (neu != 0xFF) { g_splitPhase = 1; return false; }
        return true;
    }
}

static void draw_meld_hdr(void)
{
    uint8_t bands, topBand, i;
    gfx_bar(26, 3, 14, 1, COL_YELLOW, COL_BLACK);
    if (game.meldCount == 0) return;
    bands = layout_melds(meld_posX, meld_bandOf);
    topBand = meld_top_band(bands);
    s_reset();
    s_appu(game.meldCount);
    s_app((game.meldCount == 1) ? " MELD" : " MELDS");
    for (i = 0; i < game.meldCount; i++) {
        if (game.meldLen[i] > 13) { s_app("+"); break; }
    }
    if (bands > MELD_BANDS) {
        s_app(txt_space);
        s_appu((uint8_t)(topBand + 1));
        s_app(txt_slash);
        s_appu((uint8_t)((bands + MELD_BANDS - 1) / MELD_BANDS));
    }
    gfx_text_c6_r1((uint8_t)(40 - s_len()), 3, sbuf.data, COL_YELLOW, COL_BLACK);
}

static void draw_meld_msgs(void)
{
    if (game.meldCount != 0) return;
    if (game.round < 3) {
        gfx_text(MELD_X + 1, 8, "NO MELDS IN ROUNDS 1-2", COL_GREY, COL_BLACK);
    } else {
        gfx_text(MELD_X + 4, 8, "EMPTY TABLE", COL_GREY, COL_BLACK);
        gfx_text(MELD_X + 1, 9, "ROUND 3+ MELDS OPEN", COL_GREY, COL_BLACK);
    }
}

static void draw_meld_tile(void)
{
    uint8_t bands, topBand, fi, i;
    if (g_meldTile >= MELD_BANDS) { g_dirty &= (uint8_t)~DIRTY_MELDS; return; }
    if (g_meldMi == 0xFF) {
        uint8_t y = (uint8_t)(MELD_Y + g_meldTile * CARD_MINI_H);
        if (g_meldFresh == 2) {
            gfx_felt(MELD_X + 15, y, 14, CARD_MINI_H, table_color);
        } else if (g_meldFresh == 0) {
            gfx_felt(MELD_X, y, 15, CARD_MINI_H, table_color);
            g_meldFresh = 2;
            return;
        }
        g_meldFresh = 0;
        g_meldMi = 0;
        g_meldCi = 0;
        return;
    }
    bands = layout_melds(meld_posX, meld_bandOf);
    topBand = meld_top_band(bands);
    fi = focus_meld_index();
    while (g_meldMi < game.meldCount) {
        i = g_meldMi;
        if (meld_bandOf[i] >= topBand && (uint8_t)(meld_bandOf[i] - topBand) == g_meldTile) {
            uint8_t y = (uint8_t)(MELD_Y + g_meldTile * CARD_MINI_H);
            uint8_t outline = meld_outline(i, fi);
            card_draw_mini((uint8_t)(MELD_X + meld_posX[i] + g_meldCi * 2), y, &game.melds[i][g_meldCi], outline);
            g_meldCi++;
            if (g_meldCi >= game.meldLen[i]) { g_meldCi = 0; g_meldMi++; }
            return;
        }
        g_meldMi++;
    }
    g_meldTile++;
    g_meldMi = 0xFF;
    if (g_meldTile >= MELD_BANDS) {
        g_dirty &= (uint8_t)~DIRTY_MELDS;
        g_dirty2 |= D2_MELD_HDR;
        if (game.meldCount == 0) g_dirty2 |= D2_MELD_MSG;
    }
}

/* ---------------- action bar ---------------- */

static bool can_undo(void)
{
    if (game.turn != TURN_HUMAN || game.phase != PHASE_ACTION) return false;
    if (game.drawnFromDiscardId != NO_CARD && game.turnMeldCount == 0 && game.turnAddCount == 0 && game.swappedJokerCount == 0) return true;
    if (game.isJollyTurn && game.turnMeldCount == 0 && game.turnAddCount == 0 && game.swappedJokerCount == 0) return true;
    if ((game.turnMeldCount > 0 || game.turnAddCount > 0) && !game.hasOpenedHuman) return true;
    return false;
}

static const char *act_label(uint8_t id)
{
    switch (id) {
    case ACT_DRAW: return "DRAW";
    case ACT_TAKE: return "TAKE PILE";
    case ACT_JOLLY: return txt_jolly;
    case ACT_MELD: return "MELD";
    case ACT_DISCARD: return "DISCARD";
    case ACT_UNDO: return "UNDO";
    case ACT_SORT: return "SORT";
    default: return txt_menu;
    }
}

static void build_actions(void)
{
    uint8_t n = 0;
    if (game.turn == TURN_HUMAN && game.phase == PHASE_DRAW) {
        g_actList[n] = ACT_DRAW; g_actEn[n++] = 1;
        g_actList[n] = ACT_TAKE; g_actEn[n++] = (game.round >= 3 && game.discardLen > 0) ? 1 : 0;
        if (game.round >= 3 && !game.hasOpenedHuman && game.hasBottom) {
            g_actList[n] = ACT_JOLLY; g_actEn[n++] = (game.pCount == 12) ? 1 : 0;
        }
        g_actList[n] = ACT_MENU; g_actEn[n++] = 1;
    } else if (game.turn == TURN_HUMAN) {
        uint8_t sc = count_selected();
        g_actList[n] = ACT_MELD; g_actEn[n++] = (sc >= 1) ? 1 : 0;
        g_actList[n] = ACT_DISCARD; g_actEn[n++] = (sc == 1) ? 1 : 0;
        g_actList[n] = ACT_UNDO; g_actEn[n++] = can_undo() ? 1 : 0;
        g_actList[n] = ACT_SORT; g_actEn[n++] = (game.pCount > 1 && !game.isJollyTurn) ? 1 : 0;
        g_actList[n] = ACT_MENU; g_actEn[n++] = 1;
    } else {
        g_actList[n] = ACT_MENU; g_actEn[n++] = 1;
    }
    g_actCount = n;
    if (g_actionFocus >= n) g_actionFocus = (uint8_t)(n - 1);
}

static bool draw_action_bar(void)
{
    uint8_t i, col = 1, phase = g_splitPhase;
    g_splitPhase = (uint8_t)(phase ? 0 : 1);
    build_actions();
    if (!phase) gfx_bar(0, ACT_ROW, 1, 1, COL_BLACK, COL_BLACK);
    for (i = 0; i < g_actCount; i++) {
        const char *lab = act_label(g_actList[i]);
        uint8_t len = (uint8_t)(gfx_strlen(lab) + 2);
        uint8_t bg = g_actEn[i] ? COL_BLUE : COL_DKGREY;
        uint8_t fg = g_actEn[i] ? COL_WHITE : COL_GREY;
        if (g_zone == ZONE_ACTIONS && i == g_actionFocus) {
            bg = COL_YELLOW;
            fg = COL_BLACK;
        }
        if (phase) {
            gfx_text_c6((uint8_t)(col + 1), ACT_ROW, lab, fg, bg);
        } else {
            gfx_bar(col, ACT_ROW, len, 1, fg, bg);
        }
        col = (uint8_t)(col + len);
        if (col < 40) {
            if (!phase) gfx_bar(col, ACT_ROW, 1, 1, COL_BLACK, COL_BLACK);
            col++;
        }
    }
    if (!phase && col < 40) gfx_bar(col, ACT_ROW, (uint8_t)(40 - col), 1, COL_BLACK, COL_BLACK);
    return phase != 0;
}

/* ---------------- status line ---------------- */

static uint8_t status_default(void)
{
    uint8_t kc = COL_LTGREEN;

    if (game.turn != TURN_HUMAN) {
        s_reset();
        s_app("WATCH THE TABLE - CPU IS PLAYING");
        kc = COL_CYAN;
    } else if (g_zone == ZONE_TABLE) {
        uint8_t kind = table_focus_kind();
        if (kind == 0) {
            s_reset();
            s_app("STOCK: ");
            s_appu(game.deckLen);
            if (game.phase == PHASE_DRAW) s_app(" - FIRE OR D: DRAW");
            else s_app(" CARDS");
        } else if (kind == 1) {
            if (game.discardLen > 0) {
                s_reset();
                s_app("PILE: ");
                s_app_card(&game.discard[game.discardLen - 1]);
                if (game.phase == PHASE_DRAW && game.round >= 3) s_app(" - FIRE OR P: TAKE IT");
                else s_app(" - TOP CARD");
            } else {
                s_reset();
                s_app("DISCARD PILE IS EMPTY");
            }
        } else if (kind == 2) {
            s_reset();
            s_app("JOLLY CARD: ");
            s_app_card(&game.bottom);
            if (game_can_take_jolly(&game)) s_app(" - FIRE OR J: TAKE IT!");
            else s_app(" - JOLLY HAND CARD");
        } else {
            uint8_t mi = (uint8_t)(kind - 3);
            MeldInfo r = rules_validate(game.melds[mi], game.meldLen[mi]);
            s_reset();
            s_app("MELD ");
            s_appu((uint8_t)(mi + 1));
            s_app((r.type == MELD_RUN) ? " RUN " : " SET ");
            s_appu(r.points);
            s_app("P - FIRE: ADD OR SWAP");
        }
        kc = COL_CYAN;
    } else if (game.phase == PHASE_DRAW) {
        if (game.round < 3) {
            s_reset();
            s_app("ROUNDS 1-2: DRAW AND DISCARD ONLY");
        } else if (game_can_take_jolly(&game)) {
            s_reset();
            s_app("JOLLY HAND READY! PRESS J OR FIRE");
            kc = COL_YELLOW;
        } else {
            s_reset();
            s_app("DRAW: D=STOCK  P=TAKE PILE  UP=TABLE");
        }
    } else {
        uint8_t sc = count_selected();
        if (game.isJollyTurn) {
            s_reset();
            s_app("JOLLY: MELD ALL BUT ONE, THEN DISCARD");
            kc = COL_YELLOW;
        } else if (!game.hasOpenedHuman && (game.turnMeldCount > 0 || game.turnPoints > 0)) {
            s_reset();
            s_app("OPENING: ");
            s_appu(game.turnPoints);
            s_app("/36 PTS  PURE RUN: ");
            s_app(game_has_pure_run_this_turn(&game) ? "YES" : "NO");
            kc = COL_YELLOW;
        } else if (game.drawnFromDiscardId != NO_CARD && !game.discardCardUsed) {
            s_reset();
            s_app("YOU TOOK ");
            s_app_card(&game.discard[game.discardLen - 1]);
            s_app(" - MELD IT THIS TURN!");
            kc = COL_YELLOW;
        } else if (game.swappedJokerCount > 0) {
            s_reset();
            s_app("MELD THE SWAPPED JOKER BEFORE DISCARDING");
            kc = COL_YELLOW;
        } else if (sc == 0) {
            s_reset();
            s_app("SELECT CARDS, THEN MELD OR ADD THEM");
        } else if (sc == 1) {
            s_reset();
            s_app("1 CARD: X=DISCARD  FIRE ON MELD=ADD/SWAP");
        } else {
            s_reset();
            s_appu(sc);
            s_app(" SELECTED - M=MELD  UP=ADD TO MELD");
        }
    }
    return kc;
}

static bool draw_status(void)
{
    uint8_t color;
    if (g_splitPhase == 0) {
        gfx_bar(0, STATUS_ROW, 40, 1, COL_LTGREEN, COL_BLACK);
        g_splitPhase = 1;
        return false;
    }
    g_splitPhase = 0;
    if (g_msgTimer > 0 && g_msg[0]) {
        gfx_text_center_c6(STATUS_ROW, g_msg, g_msgColor, COL_BLACK);
    } else {
        color = status_default();
        s_trunc(40);
        gfx_text_center_c6(STATUS_ROW, sbuf.data, color, COL_BLACK);
    }
    return true;
}

/* ---------------- hand ---------------- */

static void clamp_hand_focus(void)
{
    if (game.pCount == 0) { g_handFocus = 0; return; }
    if (g_handFocus < 0) g_handFocus = 0;
    if (g_handFocus >= (int8_t)game.pCount) g_handFocus = (int8_t)(game.pCount - 1);
}

static void draw_hand_band(uint8_t bx0, uint8_t bx1)
{
    uint8_t n = game.pCount;
    uint8_t pitch = (n <= 13) ? 3 : 2;
    uint8_t total, x0, i;
    int8_t focus = -1;

    if (bx0 > bx1) return;
    gfx_bar(bx0, HAND_TOP, (uint8_t)(bx1 - bx0 + 1), 25 - HAND_TOP, COL_BLACK, COL_BLACK);
    if (g_zone == ZONE_HAND && game.turn == TURN_HUMAN) {
        clamp_hand_focus();
        focus = g_handFocus;
    }
    total = (n > 0) ? (uint8_t)(CARD_FULL_W + (n - 1) * pitch) : 0;
    x0 = (n > 0) ? (uint8_t)((40 - total) >> 1) : 0;
    g_handX0 = x0;

    for (i = 0; i < n; i++) {
        uint8_t c;
        if ((int8_t)i == focus) continue;
        if (sel_get(game.pHand[i].id)) continue;
        c = (uint8_t)(x0 + i * pitch);
        if (c > bx1 || (uint8_t)(c + 3) < bx0) continue;
        card_draw_full_band(c, HAND_ROW, &game.pHand[i], COL_BLACK,
                            (i == n - 1) ? CARD_FULL_W : pitch, bx0, bx1);
    }
    for (i = 0; i <= n; i++) {
        int8_t idx;
        uint8_t c, outline;
        bool selected;
        if (i == n) {
            if (focus < 0 || focus >= (int8_t)n) continue;
            idx = focus;
        } else {
            idx = (int8_t)i;
            if (idx == focus) continue;
            if (!sel_get(game.pHand[idx].id)) continue;
        }
        selected = sel_get(game.pHand[idx].id);
        c = (uint8_t)(x0 + (uint8_t)idx * pitch);
        if (c > bx1 || (uint8_t)(c + 3) < bx0) continue;
        outline = selected ? COL_YELLOW : COL_CYAN;
        if (selected) {
            if (c >= bx0 && c <= bx1) gfx_cell_zero(c, (uint8_t)(HAND_ROW - 2), COL_YELLOW, COL_YELLOW);
            if ((uint8_t)(c + 1) >= bx0 && (uint8_t)(c + 1) <= bx1)
                gfx_cell_zero((uint8_t)(c + 1), (uint8_t)(HAND_ROW - 2), COL_YELLOW, COL_YELLOW);
        }
        card_draw_full_band(c, (uint8_t)(HAND_ROW - 1), &game.pHand[idx], outline, CARD_FULL_W, bx0, bx1);
    }
}

static void draw_hand_band_step(void)
{
    uint8_t l = g_handBand;
    uint8_t r = (uint8_t)(l + HAND_BAND_W - 1);
    if (l < g_handL) l = g_handL;
    if (r > g_handR) r = g_handR;
    if (l > g_handR) {
        g_dirty &= (uint8_t)~DIRTY_HAND;
        return;
    }
    draw_hand_band(l, r);
    if (r >= g_handR) g_dirty &= (uint8_t)~DIRTY_HAND;
    else g_handBand = (uint8_t)(r + 1);
}

static void ui_update_sprites(void)
{
    if (screen == SCR_GAME && g_zone == ZONE_HAND && game.turn == TURN_HUMAN && game.pCount > 0) {
        uint8_t c;
        clamp_hand_focus();
        c = (uint8_t)(g_handX0 + (uint8_t)g_handFocus * ((game.pCount <= 13) ? 3 : 2));
        gfx_sprite_show(0, (int16_t)(24 + c * 8 + 4), (uint8_t)(50 + HAND_TOP * 8));
    } else {
        gfx_sprite_hide(0);
    }
    gfx_sprite_hide(1);
    gfx_sprite_hide(2);
}

static void game_render_next(void)
{
    if (g_dirty2 & D2_TABLE) {
        uint8_t y = g_feltRow ? g_feltRow : 3;
        uint8_t h = (y == 15) ? 1 : 2;
        gfx_felt(0, y, 40, h, table_color);
        g_feltRow = (uint8_t)(y + h);
        if (g_feltRow > 15) {
            g_feltRow = 0;
            g_dirty2 &= (uint8_t)~D2_TABLE;
            g_dirty &= (uint8_t)~DIRTY_MELDS;
            g_dirty2 |= D2_HEADERS | D2_STOCK | D2_DISC | D2_JOLLY | D2_MELD_HDR;
            if (game.meldCount > 0) {
                g_meldTile = 0; g_meldMi = 0xFF; g_meldFresh = 1; g_dirty |= DIRTY_MELDS;
            } else {
                g_dirty2 |= D2_MELD_MSG;
            }
            g_tableHlShown = current_table_target();
        }

        return;
    }
    if (g_dirty2 & D2_HEADERS) {
        draw_headers(); g_dirty2 &= (uint8_t)~D2_HEADERS; return;
    }
    if (g_dirty & DIRTY_TOP0) {
        draw_top0(); g_dirty &= (uint8_t)~DIRTY_TOP0; return;
    }
    if (g_dirty & DIRTY_CPUINFO) {
        draw_cpuinfo(); g_dirty &= (uint8_t)~DIRTY_CPUINFO; return;
    }
    if (g_dirty & DIRTY_BANNER) {
        draw_banner(); g_dirty &= (uint8_t)~DIRTY_BANNER; return;
    }
    if (g_dirty2 & D2_STOCK) {
        draw_stock(); g_dirty2 &= (uint8_t)~D2_STOCK; return;
    }
    if (g_dirty2 & D2_DISC) {
        draw_discard(); g_dirty2 &= (uint8_t)~D2_DISC; return;
    }
    if (g_dirty2 & D2_JOLLY) {
        draw_jolly(); g_dirty2 &= (uint8_t)~D2_JOLLY; return;
    }
    if (g_dirty & DIRTY_MELDS) {
        draw_meld_tile(); return;
    }
    if (g_dirty & DIRTY_TABLE_HL) {
        if (sync_table_highlight()) g_dirty &= (uint8_t)~DIRTY_TABLE_HL;
        return;
    }
    if (g_dirty & DIRTY_ACTION) {
        if (draw_action_bar()) g_dirty &= (uint8_t)~DIRTY_ACTION;
        return;
    }
    if (g_dirty & DIRTY_HAND) {
        draw_hand_band_step(); return;
    }
    if (g_dirty & DIRTY_STATUS) {
        if (draw_status()) g_dirty &= (uint8_t)~DIRTY_STATUS;
        return;
    }
    if (g_dirty2 & D2_FLASH) {
        if (g_flashIndex < game.meldCount) {
            draw_meld_card(g_flashIndex, g_flashCi);
            g_flashCi++;
            if (g_flashCi >= game.meldLen[g_flashIndex]) { g_flashCi = 0; g_flashIndex++; }
        }
        if (g_flashIndex >= game.meldCount) g_dirty2 &= (uint8_t)~D2_FLASH;
        return;
    }
    if (g_dirty2 & D2_MELD_HDR) {
        draw_meld_hdr(); g_dirty2 &= (uint8_t)~D2_MELD_HDR; return;
    }
    if (g_dirty2 & D2_MELD_MSG) {
        draw_meld_msgs(); g_dirty2 &= (uint8_t)~D2_MELD_MSG; return;
    }

}

bool ui_busy(void)
{
    return (screen == SCR_GAME) && ((g_dirty | g_dirty2) != 0);
}

/* ============================================================
 *  GAME FLOW
 * ============================================================ */

static void game_schedule_full(void)
{
    g_dirty = DIRTY_ALL;
    g_dirty2 = D2_ALL;
    g_feltRow = 0;
    g_handL = 0; g_handR = 39; g_handBand = 0;
    g_meldTile = 0; g_meldMi = 0xFF; g_meldFresh = 0;
    g_tableHlShown = 0xFF;
    g_flashIndex = 0;
    g_flashCi = 0;
    g_splitPhase = 0;
    g_meldCi = 0;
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
    g_dirty |= DIRTY_STATUS;
}

static void ui_enter_game_loaded(void)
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
    g_dirty |= DIRTY_STATUS;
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

#pragma section( ro_gap_hi, 0 )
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
/* keep the table in RES_ERR_* numeric order (1..27) */
UI_STATIC_ASSERT(res_msgs_count, sizeof(res_msgs) / sizeof(res_msgs[0]) == 27);
UI_STATIC_ASSERT(res_msgs_order, RES_ERR_MELD_INDEX == 26 && RES_ERR_CANNOT_UNDO == 27 &&
                 RES_ERR_JOLLY_UNDO == 28);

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
        s_reset();
        s_app("TOOK ");
        s_app_card(&game.pHand[game.pCount - 1]);
        s_app(" - MUST MELD IT THIS TURN!");
        g_set_msg(sbuf.data, COL_YELLOW, 80);
    } else {
        s_reset();
        s_app("DREW ");
        s_app_card(&game.pHand[game.pCount - 1]);
        g_set_msg(sbuf.data, COL_LTGREEN, 45);
    }
    g_zone = ZONE_HAND;
    g_handFocus = (int8_t)(game.pCount - 1);
    mark_hand_full();
    g_dirty |= DIRTY_BANNER | DIRTY_ACTION | DIRTY_STATUS | DIRTY_TABLE_HL;
    if (fromDiscard) g_dirty2 |= D2_DISC; else g_dirty2 |= D2_STOCK;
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
        g_dirty |= DIRTY_ACTION | DIRTY_STATUS | DIRTY_TABLE_HL;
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
    s_reset();
    s_app("YOU DISCARDED ");
    s_app_card(&game.discard[game.discardLen - 1]);
    s_app(" - CPU'S TURN");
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
        r = game_attempt_joker_swap(&game, mi, ids[0]);
        if (r == RES_OK) {
            sel_clear();
            sfx_play(SFX_MOVE);
            g_set_msg("JOKER SWAPPED - MELD IT THIS TURN!", COL_YELLOW, 70);
            clamp_hand_focus();
            mark_hand_full();
            mark_melds_full();
            g_dirty |= DIRTY_ACTION | DIRTY_STATUS | DIRTY_TABLE_HL;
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
        g_set_msg("CARD ADDED TO THE MELD", COL_LTGREEN, 45);
        clamp_hand_focus();
        mark_hand_full();
        mark_melds_full();
        g_dirty |= DIRTY_ACTION | DIRTY_STATUS | DIRTY_TABLE_HL;
    } else {
        sfx_play(SFX_INVALID);
        g_set_msg(res_text(r), COL_LTRED, 80);
    }
}

static void do_undo(void)
{
    uint8_t r;
    if (!can_undo()) {
        sfx_play(SFX_INVALID);
        g_set_msg(res_text(RES_ERR_CANNOT_UNDO), COL_LTRED, 50);
        return;
    }
    if (game.drawnFromDiscardId != NO_CARD && game.turnMeldCount == 0 && game.turnAddCount == 0 && game.swappedJokerCount == 0) {
        r = game_undo_draw(&game);
        if (r == RES_OK) {
            sel_clear();
            sfx_play(SFX_SELECT);
            g_set_msg("DRAW UNDONE", COL_LTGREEN, 50);
            g_zone = ZONE_ACTIONS;
            g_actionFocus = 0;
            mark_hand_full();
            g_dirty |= DIRTY_BANNER | DIRTY_ACTION | DIRTY_STATUS | DIRTY_TABLE_HL;
            g_dirty2 |= D2_STOCK | D2_DISC;
        } else g_set_msg(res_text(r), COL_LTRED, 60);
    } else if (game.isJollyTurn && game.turnMeldCount == 0 && game.turnAddCount == 0 && game.swappedJokerCount == 0) {
        r = game_undo_jolly(&game);
        if (r == RES_OK) {
            sel_clear();
            sfx_play(SFX_SELECT);
            g_set_msg("JOLLY CARD RETURNED", COL_LTGREEN, 50);
            g_zone = ZONE_ACTIONS;
            g_actionFocus = 0;
            mark_hand_full();
            g_dirty |= DIRTY_BANNER | DIRTY_ACTION | DIRTY_STATUS | DIRTY_TABLE_HL;
            g_dirty2 |= D2_JOLLY;
        } else g_set_msg(res_text(r), COL_LTRED, 60);
    } else {
        r = game_cancel_turn_melds(&game);
        if (r == RES_OK) {
            sel_clear();
            sfx_play(SFX_SELECT);
            g_set_msg("MELDS TAKEN BACK", COL_LTGREEN, 50);
            clamp_hand_focus();
            mark_hand_full();
            mark_melds_full();
            g_dirty |= DIRTY_BANNER | DIRTY_ACTION | DIRTY_STATUS | DIRTY_TABLE_HL;
        } else {
            g_set_msg(res_text(r), COL_LTRED, 60);
        }
    }
}

static void do_sort(void)
{
    int8_t f = (g_zone == ZONE_HAND) ? g_handFocus : 0;
    uint8_t fid = NO_CARD;
    uint8_t i;
    if (game.isJollyTurn) return;
    if (f >= 0 && f < (int8_t)game.pCount) fid = game.pHand[f].id;
    sort_hand(game.pHand, game.pCount);
    for (i = 0; i < game.pCount; i++) {
        if (game.pHand[i].id == fid) { g_handFocus = (int8_t)i; break; }
    }
    sfx_play(SFX_SELECT);
    g_set_msg("HAND SORTED", COL_LTGREEN, 40);
    mark_hand_full();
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
        g_dirty |= DIRTY_ACTION | DIRTY_STATUS | DIRTY_TABLE_HL;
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
        mark_hand_card(g_handFocus);
        g_dirty |= DIRTY_ACTION | DIRTY_STATUS;
    }
}

static void enter_table_zone(void)
{
    uint8_t tc = table_target_count();
    g_zone = ZONE_TABLE;
    if (game.phase == PHASE_DRAW) {
        if (game_can_take_jolly(&game) && game.hasBottom) g_tableFocus = 2;
        else if (game.discardLen > 0 && game.round >= 3) g_tableFocus = 1;
        else g_tableFocus = 0;
    } else {
        g_tableFocus = (game.meldCount > 0) ? meld_base_target() : 0;
    }
    if (g_tableFocus >= tc) g_tableFocus = (uint8_t)(tc - 1);
    sfx_play(SFX_SELECT);
    g_dirty |= DIRTY_TABLE_HL | DIRTY_ACTION | DIRTY_STATUS;
}

static void table_activate(void)
{
    uint8_t kind = table_focus_kind();
    if (kind == 0) {
        if (game.phase == PHASE_DRAW) do_draw(false);
        else g_set_msg(already_drew_msg, COL_CYAN, 50);
    } else if (kind == 1) {
        if (game.phase == PHASE_DRAW) {
            if (game.round < 3) { sfx_play(SFX_INVALID); g_set_msg(take_round_msg, COL_LTRED, 70); }
            else if (game.discardLen == 0) { sfx_play(SFX_INVALID); g_set_msg(res_text(RES_ERR_NO_DISCARD), COL_LTRED, 60); }
            else do_draw(true);
        } else {
            g_set_msg(already_drew_msg, COL_CYAN, 50);
        }
    } else if (kind == 2) {
        do_jolly();
    } else {
        do_add_to_meld((uint8_t)(kind - 3));
    }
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
    g_dirty |= DIRTY_BANNER | DIRTY_ACTION | DIRTY_STATUS;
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
        if (src == 1) {
            sfx_play(SFX_MOVE);
            g_set_msg("CPU TAKES FROM THE PILE", COL_CYAN, 40);
        } else if (src == 0) {
            sfx_play(SFX_DRAW);
            g_set_msg("CPU DRAWS A CARD", COL_CYAN, 30);
        } else {
            g_set_msg("CPU CANNOT DRAW", COL_CYAN, 40);
        }
        g_cpuState = 1;
        g_cpuTimer = 14;
        g_dirty |= DIRTY_CPUINFO | DIRTY_STATUS;
        g_dirty2 |= (src == 1) ? D2_DISC : D2_STOCK;
        break;
    }
    case 1: {
        oldMelds = game.meldCount;
        game_cpu_think(&game);
        g_cpuFlashBase = oldMelds;
        g_cpuFlashTimer = (game.meldCount > oldMelds) ? 50 : 0;
        if (game.meldCount > oldMelds) {
            s_reset();
            s_app("CPU MELDS ");
            s_appu((uint8_t)(game.meldCount - oldMelds));
            s_app((game.meldCount - oldMelds == 1) ? " COMBINATION!" : " COMBINATIONS!");
            g_set_msg(sbuf.data, COL_CYAN, 55);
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
        if (game.meldCount > oldMelds) {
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
            s_reset();
            s_app("CPU DISCARDS ");
            if (game.discardLen > 0) s_app_card(&game.discard[game.discardLen - 1]);
            else s_app("?");
            g_set_msg(sbuf.data, COL_CYAN, 30);
        }
        g_cpuState = 3;
        g_cpuTimer = 10;
        g_dirty |= DIRTY_CPUINFO | DIRTY_BANNER | DIRTY_STATUS;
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
    uint8_t i, tc;

    /* overlay hotkeys work any time */
    if (input_event(IN_HELP)) { ui_enter_help(SCR_GAME, 0); return; }
    if (input_event(IN_MENU)) { ui_enter_menu(); return; }

    if (game.turn != TURN_HUMAN || game.lastWinner != WIN_NONE) return;

    /* direct hotkeys */
    if (input_event(IN_CANCEL)) {
        if (g_zone == ZONE_HAND) {
            if (count_selected() > 0) { sel_clear(); sfx_play(SFX_MOVE); mark_hand_full(); g_dirty |= DIRTY_ACTION | DIRTY_STATUS; }
        } else {
            g_zone = ZONE_HAND;
            sfx_play(SFX_SELECT);
            mark_hand_card(g_handFocus);
            g_dirty |= DIRTY_TABLE_HL | DIRTY_ACTION | DIRTY_STATUS;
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

    tc = table_target_count();
    if (g_tableFocus >= tc) g_tableFocus = (uint8_t)(tc - 1);

    switch (g_zone) {
    case ZONE_HAND:
        clamp_hand_focus();
        if (input_event(IN_LEFT)) {
            if (game.pCount > 0) {
                int8_t old = g_handFocus;
                if (g_handFocus > 0) g_handFocus--; else g_handFocus = (int8_t)(game.pCount - 1);
                sfx_play(SFX_SELECT);
                mark_hand_focus(old, g_handFocus);
            }
        } else if (input_event(IN_RIGHT)) {
            if (game.pCount > 0) {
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
            g_dirty |= DIRTY_ACTION;
        }
        break;
    case ZONE_TABLE:
        if (input_event(IN_LEFT)) {
            if (g_tableFocus > 0) g_tableFocus--; else g_tableFocus = (uint8_t)(tc - 1);
            sfx_play(SFX_SELECT);
            g_dirty |= DIRTY_TABLE_HL | DIRTY_STATUS;
        } else if (input_event(IN_RIGHT)) {
            g_tableFocus = (uint8_t)((g_tableFocus + 1) % tc);
            sfx_play(SFX_SELECT);
            g_dirty |= DIRTY_TABLE_HL | DIRTY_STATUS;
        } else if (input_event(IN_FIRE)) {
            table_activate();
        } else if (input_event(IN_DOWN)) {
            g_zone = ZONE_ACTIONS;
            g_actionFocus = 0;
            sfx_play(SFX_SELECT);
            g_dirty |= DIRTY_TABLE_HL | DIRTY_ACTION | DIRTY_STATUS;
        }
        break;
    case ZONE_ACTIONS:
        build_actions();
        if (input_event(IN_LEFT)) {
            if (g_actionFocus > 0) g_actionFocus--; else g_actionFocus = (uint8_t)(g_actCount - 1);
            sfx_play(SFX_SELECT);
            g_dirty |= DIRTY_ACTION;
        } else if (input_event(IN_RIGHT)) {
            g_actionFocus = (uint8_t)((g_actionFocus + 1) % g_actCount);
            sfx_play(SFX_SELECT);
            g_dirty |= DIRTY_ACTION;
        } else if (input_event(IN_FIRE)) {
            if (g_actionFocus < g_actCount) exec_action(g_actList[g_actionFocus]);
        } else if (input_event(IN_UP)) {
            enter_table_zone();
        } else if (input_event(IN_DOWN)) {
            g_zone = ZONE_HAND;
            clamp_hand_focus();
            sfx_play(SFX_SELECT);
            mark_hand_card(g_handFocus);
            g_dirty |= DIRTY_ACTION;
        }
        break;
    default:
        break;
    }
    (void)i;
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
        if (g_cpuFlashTimer == 0) { g_flashIndex = g_cpuFlashBase; g_flashCi = 0; g_dirty2 |= D2_FLASH; }
    }

    if (screen != SCR_GAME) return;

    game_handle_input();
    if (screen != SCR_GAME) return;     /* an overlay was opened */

    cpu_tick();
}

/* ============================================================
 *  HELP SCREEN
 * ============================================================ */

#pragma section( ro_gap_ai, 0 )
#pragma data( ro_gap_ai )
static const char *const help_lines[HELP_PAGES][12] = {
    {
        "ZOLIKY (JOLLY) IS CZECH RUMMY FOR ONE",
        "PLAYER AGAINST THE COMPUTER: TWO DECKS",
        "AND FOUR JOKERS.",
        "ROUNDS 1-2: DRAW AND DISCARD ONLY - NO",
        "MELDING. FROM ROUND 3: MELD AND TRY TO",
        "GO OUT.",
        "TURN: DRAW A CARD, MELD OR ADD TO A",
        "MELD, THEN DISCARD ONE CARD TO END",
        "YOUR TURN.",
        "WIN: DISCARD YOUR LAST CARD AFTER",
        "OPENING. SCORE: + RIVAL CARDS LEFT ON",
        "A WIN, - YOUR OWN ON A LOSS.",
    },
    {
        "RUN: 3+ CONSECUTIVE CARDS OF ONE SUIT",
        "(A-2-3 LOW OR Q-K-A HIGH, NEVER",
        "AROUND).",
        "SET: 3 OR 4 CARDS OF THE SAME RANK,",
        "ALL DIFFERENT SUITS.",
        "JOKERS REPLACE ANY CARD BUT NEVER SIT",
        "NEXT TO EACH OTHER IN A RUN. A JOKER",
        "SCORES AS THE CARD IT REPLACES. ACE: 1",
        "POINT LOW, 10 OTHERWISE.",
        "SWAP (ONCE OPENED): PLAY THE REAL CARD",
        "ON A MELD JOKER. SETS NEED 4 CARDS TO",
        "SWAP. MELD A SWAPPED JOKER AT ONCE.",
    },
    {
        "OPENING: NEW MELDS IN ONE TURN MUST",
        "TOTAL 36+ POINTS AND INCLUDE A PURE",
        "RUN (NO JOKER).",
        "FROM THE PILE (ROUND 3+): YOU MUST",
        "MELD THE CARD YOU TOOK. U UNDOES THE",
        "DRAW.",
        "JOLLY HAND (ROUND 3+, NOT OPENED, 12",
        "CARDS): TAKE THE FACE-UP JOLLY CARD,",
        "MELD ALL BUT ONE, THEN DISCARD THE",
        "LAST CARD TO WIN AT ONCE!",
        "OPENED PLAYERS MAY ADD CARDS TO ANY",
        "MELD ON THE TABLE.",
    },
    {
        "KEYBOARD: CURSOR KEYS + SHIFT = MOVE,",
        "SPACE/RETURN = SELECT, D = DRAW, P =",
        "TAKE PILE, M = MELD, X = DISCARD, J =",
        "JOLLY, U = UNDO, S = SORT, H/F1 =",
        "HELP, Q OR RUN/STOP = MENU, DEL =",
        "BACK.",
        "JOYSTICK PORT 2: STICK MOVES, FIRE",
        "SELECTS. UP/DOWN SWITCH BETWEEN TABLE,",
        "ACTION BAR AND HAND.",
        "THE WHOLE GAME IS PLAYABLE WITH A",
        "ONE-BUTTON JOYSTICK.",
        "",
    },
};
#pragma data( data )

static void help_draw(void)
{
    uint8_t r;
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, howto_play_msg, COL_YELLOW, COL_BLUE);
    hline(2, line_bot);
    for (r = 0; r < HELP_LINES_MAX; r++) {
        const char *ln = help_lines[help_page][r];
        if (ln[0]) {
            uint8_t len = gfx_strlen(ln);
            gfx_text((uint8_t)((40 - len) >> 1), (uint8_t)(5 + r), ln, (r == 0) ? COL_WHITE : COL_LTBLUE, COL_BLUE);
        }
    }
    s_reset();
    s_app("PAGE ");
    s_appu((uint8_t)(help_page + 1));
    s_app(txt_slash);
    s_appu(HELP_PAGES);
    gfx_text_center(20, sbuf.data, COL_CYAN, COL_BLUE);
    gfx_text_center(23, "LEFT/RIGHT: PAGE  FIRE: NEXT  DEL: BACK", COL_LTGREY, COL_BLUE);
    for (r = 0; r < HELP_PAGES; r++) {
        gfx_cell((uint8_t)(18 + r * 2), 21, font_glyphs[63 + ((r == help_page) ? CH_BIGDOT : CH_DOT)],
                 (r == help_page) ? COL_YELLOW : COL_GREY, COL_BLUE);
    }
}

static void ui_enter_help(uint8_t from, uint8_t page)
{
    return_scr = from;
    help_page = page;
    screen = SCR_HELP;
    sprites_off();
    help_draw();
    input_flush();
}

static void help_frame(void)
{
    if (input_event(IN_LEFT) || input_event(IN_UP)) {
        if (help_page > 0) help_page--; else help_page = HELP_PAGES - 1;
        sfx_play(SFX_SELECT);
        help_draw();
    } else if (input_event(IN_RIGHT) || input_event(IN_DOWN)) {
        help_page = (uint8_t)((help_page + 1) % HELP_PAGES);
        sfx_play(SFX_SELECT);
        help_draw();
    } else if (input_event(IN_FIRE)) {
        if (help_page + 1 < HELP_PAGES) {
            help_page++;
            sfx_play(SFX_SELECT);
            help_draw();
        } else {
            ui_leave_overlay();
        }
    } else if (input_event(IN_CANCEL) || input_event(IN_MENU) || input_event(IN_HELP)) {
        ui_leave_overlay();
    }
}

/* ============================================================
 *  PAUSE MENU
 * ============================================================ */

#define MENU_ITEMS 6
static const char *const menu_labels[MENU_ITEMS] = {
    "RESUME", "SAVE GAME", "LOAD GAME", howto_play_msg, settings_msg, "QUIT TO TITLE"
};

static void menu_draw(void)
{
    uint8_t i;
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, "PAUSED", COL_YELLOW, COL_BLUE);
    hline(2, line_bot);
    gfx_text_center(4, "THE TABLE WAITS...", COL_CYAN, COL_BLUE);

    for (i = 0; i < MENU_ITEMS; i++) {
        uint8_t row = (uint8_t)(7 + i * 2);
        uint8_t en = 1;
        uint8_t col;
        if (i == 2) en = save_exists ? 1 : 0;
        if (i == 1) en = (game.turn == TURN_HUMAN && game.lastWinner == WIN_NONE) ? 1 : 0;
        col = en ? COL_CYAN : COL_GREY;
        if (i == m_sel) {
            draw_highlight(9, row, 22, menu_labels[i]);
        } else {
            gfx_text_c6(11, row, menu_labels[i], col, COL_BLUE);
        }
    }
    /* message / hint row */
    gfx_bar(1, 21, 38, 1, COL_BLUE, COL_BLUE);
    if (tm_msg[0]) gfx_text_center(21, tm_msg, tm_msgColor, COL_BLUE);
    else gfx_text_center(21, "", COL_YELLOW, COL_BLUE);
    hline(22, line_top);
    gfx_text_center(23, "FIRE: SELECT   DEL / RUN-STOP: RESUME", COL_LTGREY, COL_BLUE);
}

static void ui_enter_menu(void)
{
    screen = SCR_MENU;
    return_scr = SCR_GAME;
    m_sel = 0;
    tm_msg[0] = 0;
    tm_msgColor = COL_YELLOW;
    sprites_off();
    menu_draw();
    input_flush();
}

static void menu_activate(void)
{
    switch (m_sel) {
    case 0:
        ui_leave_overlay();
        break;
    case 1:
        if (game.turn != TURN_HUMAN || game.lastWinner != WIN_NONE) {
            m_set_msg("YOU CAN ONLY SAVE ON YOUR OWN TURN", COL_LTRED);
            sfx_play(SFX_INVALID);
            menu_draw();
        } else {
            m_set_msg("SAVING GAME TO DISK...", COL_YELLOW);
            menu_draw();
            if (storage_save_game(&game, (uint16_t)sizeof(game))) {
                m_set_msg("GAME SAVED TO DISK", COL_LTGREEN);
                sfx_play(SFX_MELD);
            } else {
                m_set_msg("SAVE FAILED - DISK OR DRIVE?", COL_LTRED);
                sfx_play(SFX_INVALID);
            }
            menu_draw();
        }
        break;
    case 2:
        if (!save_exists) {
            m_set_msg(no_save_msg, COL_LTRED);
            sfx_play(SFX_INVALID);
            menu_draw();
        } else {
            m_set_msg(loading_msg, COL_YELLOW);
            menu_draw();
            if (storage_load_game(&game)) {
                sfx_play(SFX_MELD);
                ui_enter_game_loaded();
            } else {
                m_set_msg(load_fail_msg, COL_LTRED);
                sfx_play(SFX_INVALID);
                menu_draw();
            }
        }
        break;
    case 3:
        ui_enter_help(SCR_MENU, 0);
        break;
    case 4:
        ui_enter_settings(SCR_MENU);
        break;
    case 5:
        ui_enter_title();
        break;
    }
}

static void menu_frame(void)
{
    if (input_event(IN_UP)) {
        if (m_sel > 0) m_sel--; else m_sel = MENU_ITEMS - 1;
        if (tm_msg[0]) tm_msg[0] = 0;
        sfx_play(SFX_SELECT);
        menu_draw();
    } else if (input_event(IN_DOWN)) {
        m_sel = (uint8_t)((m_sel + 1) % MENU_ITEMS);
        if (tm_msg[0]) tm_msg[0] = 0;
        sfx_play(SFX_SELECT);
        menu_draw();
    } else if (input_event(IN_FIRE)) {
        menu_activate();
    } else if (input_event(IN_CANCEL) || input_event(IN_MENU)) {
        ui_leave_overlay();
    }
}

static void ui_leave_overlay(void)
{
    if (screen == SCR_SETTINGS) storage_flush_settings();
    if (return_scr == SCR_MENU) {
        screen = SCR_MENU;
        return_scr = SCR_GAME;
        tm_msg[0] = 0;
        menu_draw();
        input_flush();
    } else if (return_scr == SCR_TITLE) {
        screen = SCR_TITLE;
        input_flush();
        title_draw_backdrop();
    } else {
        screen = SCR_GAME;
        game_schedule_full();
        input_flush();
    }
}

/* ============================================================
 *  SETTINGS
 * ============================================================ */

#define SET_ITEMS 4

static void settings_draw(void)
{
    uint8_t i;
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, settings_msg, COL_YELLOW, COL_BLUE);
    hline(2, line_bot);
    if (!disk_status_row(4))
        gfx_text_center(4, "CHANGES SAVE TO DISK AUTOMATICALLY", COL_CYAN, COL_BLUE);

    for (i = 0; i < SET_ITEMS; i++) {
        uint8_t row = (uint8_t)(7 + i * 2);
        s_reset();
        if (i == 0) { s_app("SOUND FX:  "); s_app(cfg.sfx_on ? txt_on : txt_off); }
        else if (i == 1) { s_app("MUSIC:     "); s_app(cfg.music_on ? txt_on : txt_off); }
        else if (i == 2) { s_app("TABLE:     "); s_app(cfg.table_color ? "BLUE" : "GREEN"); }
        else { s_app("BACK"); }
        if (i == s_sel) {
            draw_highlight(9, row, 22, sbuf.data);
        } else {
            gfx_text_c6(11, row, sbuf.data, COL_CYAN, COL_BLUE);
        }
    }
    hline(21, line_top);
    gfx_text_center(23, "UP/DOWN: CHOOSE  FIRE: CHANGE", COL_LTGREY, COL_BLUE);
}

static void ui_enter_settings(uint8_t from)
{
    return_scr = from;
    screen = SCR_SETTINGS;
    s_sel = 0;
    sprites_off();
    settings_draw();
    input_flush();
}

static void settings_toggle(uint8_t item)
{
    if (item == 0) {
        cfg.sfx_on = cfg.sfx_on ? 0 : 1;
        snd_sfx_on = cfg.sfx_on ? true : false;
    } else if (item == 1) {
        cfg.music_on = cfg.music_on ? 0 : 1;
        snd_music_on = cfg.music_on ? true : false;
        if (cfg.music_on && screen == SCR_SETTINGS) music_start();
        else if (!cfg.music_on) music_stop();
    } else if (item == 2) {
        cfg.table_color = cfg.table_color ? 0 : 1;
        table_color = cfg.table_color;
    }
    storage_settings_touch();
    sfx_play(SFX_SELECT);
    settings_draw();
}

static void settings_frame(void)
{
    if (input_event(IN_UP)) {
        if (s_sel > 0) s_sel--; else s_sel = SET_ITEMS - 1;
        sfx_play(SFX_SELECT);
        settings_draw();
    } else if (input_event(IN_DOWN)) {
        s_sel = (uint8_t)((s_sel + 1) % SET_ITEMS);
        sfx_play(SFX_SELECT);
        settings_draw();
    } else if (input_event(IN_FIRE) || input_event(IN_LEFT) || input_event(IN_RIGHT)) {
        if (s_sel == SET_ITEMS - 1) {
            ui_leave_overlay();
        } else {
            settings_toggle(s_sel);
        }
    } else if (input_event(IN_CANCEL) || input_event(IN_MENU)) {
        ui_leave_overlay();
    }
}

/* ============================================================
 *  HALL OF FAME
 * ============================================================ */

static void hof_draw(void)
{
    uint8_t i;
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, "HALL OF FAME", COL_YELLOW, COL_BLUE);
    hline(2, line_bot);
    gfx_text(4, 4, "RANK  SCORE LEVEL   ROUNDS RESULT", COL_CYAN, COL_BLUE);
    if (cfg.hofCount == 0) {
        gfx_text_center(9, "NO SCORES YET.", COL_LTGREY, COL_BLUE);
        gfx_text_center(10, "WIN A GAME TO GET LISTED!", COL_LTGREY, COL_BLUE);
    }
    for (i = 0; i < cfg.hofCount && i < HOF_MAX; i++) {
        const HofEntry *e = &cfg.hof[i];
        uint8_t row = (uint8_t)(6 + i * 2);
        s_reset();
        s_app("#");
        s_appu((uint8_t)(i + 1));
        s_app("    ");
        s_appi(e->score);
        gfx_text(4, row, sbuf.data, (i == 0) ? COL_YELLOW : COL_WHITE, COL_BLUE);
        gfx_text(16, row, diff_names[e->difficulty <= 2 ? e->difficulty : 1], COL_CYAN, COL_BLUE);
        s_reset();
        s_app("R");
        s_appu(e->rounds);
        gfx_text(24, row, sbuf.data, COL_LTBLUE, COL_BLUE);
        gfx_text(31, row, e->won ? "WIN" : "LOSS", e->won ? COL_LTGREEN : COL_LTRED, COL_BLUE);
    }
    hline(21, line_top);
    gfx_text_center(23, "FIRE / DEL: BACK", COL_LTGREY, COL_BLUE);
}

static void ui_enter_hof(void)
{
    return_scr = SCR_TITLE;
    screen = SCR_HOF;
    sprites_off();
    hof_draw();
    input_flush();
}

static void hof_frame(void)
{
    if (input_event(IN_FIRE) || input_event(IN_CANCEL) || input_event(IN_MENU)) {
        ui_leave_overlay();
    }
}

/* ============================================================
 *  INPUT DIAGNOSTIC
 * ============================================================ */

static uint8_t hex_nib(uint8_t v)
{
    v &= 15;
    return (v < 10) ? (char)('0' + v) : (char)('A' + v - 10);
}

static void diag_indicator(uint8_t col, uint8_t row, const char *label, uint8_t on)
{
    uint8_t len = gfx_strlen(label);
    gfx_text(col, row, label, on ? COL_YELLOW : COL_CYAN, COL_BLUE);
    col = (uint8_t)(col + len + 1);
    gfx_cell_zero(col, row, on ? COL_LTGREEN : COL_DKGREY, on ? COL_LTGREEN : COL_DKGREY);
    gfx_cell_zero((uint8_t)(col + 1), row, on ? COL_LTGREEN : COL_DKGREY, on ? COL_LTGREEN : COL_DKGREY);
}

static void diag_draw_static(void)
{
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, "INPUT DIAGNOSTIC", COL_YELLOW, COL_BLUE);
    hline(2, line_bot);
    gfx_text_center(3, "JOYSTICK / GAMEPAD ON PORT 2 - LIVE", COL_CYAN, COL_BLUE);
    gfx_text(4, 14, "MOVE THE STICK AND PRESS BUTTONS.", COL_LTBLUE, COL_BLUE);
    gfx_text(4, 15, "KEYBOARD KEYS ARE TESTED TOO.", COL_LTBLUE, COL_BLUE);
    gfx_text(3, 17, "XBOX PAD NEEDS A USB-TO-DB9 BRIDGE", COL_LTGREY, COL_BLUE);
    gfx_text(3, 18, "(MOUSTER CLASS) ON PORT 2.", COL_LTGREY, COL_BLUE);
    gfx_text(3, 19, "ANY DB9 PAD OR THE KEYBOARD WORKS.", COL_LTGREY, COL_BLUE);
    gfx_text(3, 21, "KEY MATRIX:", COL_LTGREY, COL_BLUE);
    hline(22, line_top);
    gfx_text_center(23, "RUN/STOP OR DEL: BACK", COL_LTGREY, COL_BLUE);
}

static void diag_draw_dynamic(void)
{
    static const char *const joy_labels[5] = { txt_up, txt_down, txt_left, txt_right, txt_fire };
    static const uint8_t joy_pos[10] = { 3, 5, 13, 5, 25, 5, 3, 6, 13, 6 };
    uint8_t j = input_joy_raw;
    uint8_t i;

    for (i = 0; i < 5; i++) {
        diag_indicator(joy_pos[i * 2], joy_pos[i * 2 + 1], joy_labels[i], (j & (1u << i)) == 0);
    }

    s_reset();
    s_app("RAW JOY $DC00/01: ");
    s_apphex((uint8_t)(0xE0 | (j >> 4)));
    s_apphex(j);
    s_app("  SENSE: ");
    s_apphex((uint8_t)(0xF0 | (j >> 4)));
    s_apphex(j);
    gfx_text(3, 8, sbuf.data, COL_WHITE, COL_BLUE);

    gfx_text(4, 10, "KEYBOARD / JOYSTICK ACTIONS:", COL_CYAN, COL_BLUE);
    {
        static const char *const held_names[IN_COUNT] = {
            txt_up, txt_down, txt_left, txt_right, txt_fire, "D", "P", "M",
            "X", "J", "U", "S", "HELP", txt_menu, "DEL"
        };
        s_reset();
        for (i = 0; i < IN_COUNT; i++) {
            if (input_held[i]) { s_app(held_names[i]); s_app(txt_space); }
        }
        if (s_len() == 0) s_app("(NONE)");
    }
    gfx_bar(4, 11, 32, 1, COL_BLACK, COL_BLACK);
    gfx_text(4, 11, sbuf.data, COL_YELLOW, COL_BLACK);

    /* keyboard columns hex dump (8 bytes) */
    s_reset();
    for (i = 0; i < 8; i++) {
        if (i) s_app(txt_space);
        s_apphex(input_key_cols[i]);
    }
    gfx_bar(15, 21, 23, 1, COL_BLUE, COL_BLUE);
    gfx_text(15, 21, sbuf.data, COL_LTGREY, COL_BLUE);
}

static void ui_enter_diag(void)
{
    return_scr = SCR_TITLE;
    screen = SCR_DIAG;
    sprites_off();
    diag_draw_static();
    diag_valid = 0;
    diag_draw_dynamic();
    diag_joy = input_joy_raw;
    for (uint8_t i = 0; i < 8; i++) diag_cols[i] = input_key_cols[i];
    diag_valid = 1;
    input_flush();
}

static void diag_frame(void)
{
    if (input_event(IN_CANCEL) || input_event(IN_MENU)) {
        ui_leave_overlay();
        return;
    }
    {
        uint8_t changed = (!diag_valid || input_joy_raw != diag_joy), i;
        for (i = 0; i < 8 && !changed; i++) {
            if (input_key_cols[i] != diag_cols[i]) changed = 1;
        }
        if (changed) {
            diag_joy = input_joy_raw;
            for (i = 0; i < 8; i++) diag_cols[i] = input_key_cols[i];
            diag_valid = 1;
            diag_draw_dynamic();
        }
    }
}

/* ============================================================
 *  ROUND OVER / MATCH OVER SCREEN
 * ============================================================ */

static void over_draw(void)
{
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(2, over_won ? "ROUND COMPLETE" : "ROUND OVER", COL_CYAN, COL_BLUE);

    if (over_won) {
        big_text(12, 4, "YOU WIN!", COL_WHITE, COL_YELLOW, COL_BLUE);
    } else {
        big_text(9, 4, "CPU WINS!", COL_CYAN, COL_LTBLUE, COL_BLUE);
    }

    if (over_won) {
        s_reset();
        s_app("CPU HAD ");
        s_appu((uint8_t)(-over_score));
        s_app(txt_cards_left);
        gfx_text_center(8, sbuf.data, COL_LTBLUE, COL_BLUE);
        s_reset();
        s_app("SCORE  +");
        s_appu((uint8_t)(-over_score));
        gfx_text_center(9, sbuf.data, COL_YELLOW, COL_BLUE);
    } else {
        s_reset();
        s_app("YOU HAD ");
        s_appu((uint8_t)(-over_score));
        s_app(txt_cards_left);
        gfx_text_center(8, sbuf.data, COL_LTBLUE, COL_BLUE);
        s_reset();
        s_app("SCORE  ");
        s_appi(over_score);
        gfx_text_center(9, sbuf.data, COL_LTRED, COL_BLUE);
    }
    s_reset();
    s_app("ROUNDS PLAYED: ");
    s_appu(over_rounds);
    s_app("   LEVEL: ");
    s_app(diff_names[cfg.difficulty]);
    gfx_text_center(11, sbuf.data, COL_LTBLUE, COL_BLUE);

    disk_status_row(18);
    if (over_rank > 0) {
        s_reset();
        s_app("NEW HIGH SCORE!  RANK #");
        s_appu(over_rank);
        gfx_text_center(13, sbuf.data, COL_LTGREEN, COL_BLUE);
    } else if (over_won) {
        gfx_text_center(13, "WELL PLAYED!", COL_LTGREEN, COL_BLUE);
    } else {
        gfx_text_center(13, "BETTER LUCK NEXT GAME!", COL_LTGREY, COL_BLUE);
    }

    /* buttons */
    {
        uint8_t k;
        uint8_t bg0 = (over_sel == 0) ? COL_YELLOW : COL_BLUE;
        uint8_t fg0 = (over_sel == 0) ? COL_BLACK : COL_CYAN;
        uint8_t bg1 = (over_sel == 1) ? COL_YELLOW : COL_BLUE;
        uint8_t fg1 = (over_sel == 1) ? COL_BLACK : COL_CYAN;
        for (k = 0; k < 14; k++) gfx_cell_zero((uint8_t)(6 + k), 16, COL_BLACK, bg0);
        gfx_text_c6(7, 16, "PLAY AGAIN", fg0, bg0);
        for (k = 0; k < 14; k++) gfx_cell_zero((uint8_t)(21 + k), 16, COL_BLACK, bg1);
        gfx_text_c6(22, 16, "MAIN MENU", fg1, bg1);
    }
    hline(21, line_top);
    gfx_text_center(23, "LEFT/RIGHT: CHOOSE   FIRE: CONFIRM", COL_LTGREY, COL_BLUE);
}

static void ui_enter_over(void)
{
    screen = SCR_OVER;
    over_sel = 0;
    music_stop();
    sprites_off();
    over_draw();
    input_flush();
}

static void over_frame(void)
{
    if (input_event(IN_LEFT) || input_event(IN_RIGHT)) {
        over_sel = (uint8_t)(1 - over_sel);
        sfx_play(SFX_SELECT);
        over_draw();
    } else if (input_event(IN_FIRE)) {
        storage_flush_settings();
        if (over_sel == 0) game_start_new();
        else ui_enter_title();
    } else if (input_event(IN_CANCEL) || input_event(IN_MENU)) {
        storage_flush_settings();
        ui_enter_title();
    }
}

/* ============================================================
 *  public entry points
 * ============================================================ */

void ui_init(void)
{
    table_color = cfg.table_color;
    snd_sfx_on = cfg.sfx_on ? true : false;
    snd_music_on = cfg.music_on ? true : false;
    g_zone = ZONE_NONE;
    g_dirty = 0;
    g_dirty2 = 0;
    g_msg[0] = 0;
    g_msgTimer = 0;
    g_cpuState = 0;
    g_cpuTimer = 0;
    g_cpuFlashTimer = 0;
    ui_status_seen = storage_status();
    ui_enter_title();
}

void ui_frame(void)
{
    uint8_t st = storage_status();
    if (st != ui_status_seen) {
        ui_status_seen = st;
        if (screen == SCR_SETTINGS) settings_draw();
        else if (screen == SCR_OVER) over_draw();
        else if (st == STOR_FAILED) {
            if (screen == SCR_TITLE) {
                t_set_msg(disk_fail_msg, COL_LTRED);
                title_draw_menu();
            } else if (screen == SCR_MENU) {
                m_set_msg(disk_fail_msg, COL_LTRED);
                menu_draw();
            } else if (screen == SCR_GAME) {
                g_set_msg(disk_fail_msg, COL_LTRED, 120);
            }
        }
    }
    switch (screen) {
    case SCR_TITLE: title_frame(); break;
    case SCR_GAME:
        if (!(g_dirty | g_dirty2)) game_frame();
        break;
    case SCR_HELP: help_frame(); break;
    case SCR_MENU: menu_frame(); break;
    case SCR_SETTINGS: settings_frame(); break;
    case SCR_HOF: hof_frame(); break;
    case SCR_DIAG: diag_frame(); break;
    case SCR_OVER: over_frame(); break;
    default: break;
    }
    if (screen == SCR_GAME && (g_dirty | g_dirty2)) { game_render_next(); ui_update_sprites(); }
}

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 16 || SCRIPT_STEP == 17 || SCRIPT_STEP == 28)
/* test-build-only hook used by tests/vice/script_main.c (never compiled into
 * the shipped PRG): inspect the current screen */
uint8_t ui_hook_screen(void)
{
    return screen;
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 11 || SCRIPT_STEP == 12 || SCRIPT_STEP == 28)
void ui_hook_game_over(uint8_t won, int8_t score)
{
    game.lastWinner = won ? WIN_HUMAN : WIN_CPU;
    game.lastScore = score;
    handle_game_over(game.lastWinner);
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 13 || SCRIPT_STEP == 14)
/* crafted mid-game position for testing the melding UI with real inputs:
 * round 3, human action phase, unopened; hand has the pure run 9-10-J-Q-K of
 * clubs (49 pts, opens), 8 of clubs (adds to the table set of 8s) and 6 of
 * hearts (swaps the joker in the table run 5-joker-7 of hearts). Natural
 * cards' rep is ignored by the UI and engine, so only ids are set. */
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
    game.hasOpenedHuman = opened;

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

    ui_enter_game_loaded();
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 22)
/* worst-case CPU AI budget regression: a Hard hand with four jokers must
 * trip the per-turn work budget, still keep a legal discard and record the
 * diagnostic budget counter */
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

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 25 || SCRIPT_STEP == 26 || SCRIPT_STEP == 27)
/* worst-case render state for the frame-budget and key-edge scenarios:
 * 13 overlapping hand cards plus a 13-card table run */
static void ui_hook_heavy_setup(void)
{
    uint8_t i;
    memset(&game, 0, sizeof(game));
    game.turn = TURN_HUMAN;
    game.phase = PHASE_ACTION;
    game.round = 3;
    game.difficulty = DIFF_HARD;
    game.pCount = 13;
    for (i = 0; i < 13; i++) game.pHand[i].id = (uint8_t)(26 + i);
    game.meldCount = 1;
    game.meldLen[0] = 13;
    for (i = 0; i < 13; i++) game.melds[0][i].id = i;
    game.discardLen = 1;
    game.discard[0].id = 40;
    game.deckLen = 20;
    g_zone = ZONE_HAND;
    g_handFocus = 0;
    g_actionFocus = 0;
    sel_clear();
    screen = SCR_GAME;
    game_schedule_full();
}
#if SCRIPT_STEP == 25
void ui_hook_frame_budget(void)
{
    volatile uint8_t *m0 = (volatile uint8_t *)0xCFF0;
    volatile uint8_t *m1 = (volatile uint8_t *)0xCFF1;
    uint8_t step = 0;
    ui_hook_heavy_setup();
    while ((g_dirty | g_dirty2) && step < 100) {
        *m0 = step;
        game_render_next();
        *m1 = step;
        step++;
    }
}
#endif
#if SCRIPT_STEP == 26
void ui_hook_keyedge_setup(void)
{
    ui_hook_heavy_setup();
    *((volatile uint8_t *)0xCFF0) = 0x55;
}
uint8_t ui_hook_keyedge_ok(void)
{
    return count_selected() != 0;
}
#endif
#if SCRIPT_STEP == 27
/* 14-card run (13 natural hearts + joker) must stay inside the 29-column
 * meld area: sentinel the stock column cells a column-40 wrap would hit,
 * isolate the meld redraw, then schedule the full screen for the scenario */
void ui_hook_wide_meld(void)
{
    volatile uint8_t *s = (volatile uint8_t *)0xCC00u;
    volatile uint8_t *b = (volatile uint8_t *)0xE000u;
    uint8_t step = 0;

    ui_hook_heavy_setup();
    game.hasOpenedHuman = 1;
    game.melds[0][13].id = 52;
    game.melds[0][13].rep = NO_REP;
    game.meldLen[0] = 14;
    rules_organize(game.melds[0], 14);

    s[200] = 0xA5; s[240] = 0xA5; s[280] = 0xA5; s[320] = 0xA5;
    b[1600] = 0xA5; b[1920] = 0xA5; b[2240] = 0xA5; b[2560] = 0xA5;
    g_dirty = DIRTY_MELDS;
    g_dirty2 = 0;
    g_meldTile = 0; g_meldMi = 0xFF; g_meldFresh = 0; g_meldCi = 0;
    while ((g_dirty & DIRTY_MELDS) && step < 40) { draw_meld_tile(); step++; }
    if (s[200] != 0xA5 || s[240] != 0xA5 || s[280] != 0xA5 || s[320] != 0xA5 ||
        b[1600] != 0xA5 || b[1920] != 0xA5 || b[2240] != 0xA5 || b[2560] != 0xA5) {
        gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
        for (;;) gfx_wait_frame();
    }
    game_schedule_full();
}
#endif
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
