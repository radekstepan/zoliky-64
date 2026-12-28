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

/* dirty flags */
#define DIRTY_TOP     0x01
#define DIRTY_TABLE   0x02
#define DIRTY_ACTION  0x04
#define DIRTY_STATUS  0x08
#define DIRTY_HAND    0x10
#define DIRTY_ALL     0x1F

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
static char sbufA[48];
static uint8_t meld_posX[MAX_MELDS];
static uint8_t meld_bandOf[MAX_MELDS];
#pragma bss(bss)

/* UI state and message buffers live in the AI region (free tail before the
 * music blob); bss_ai is not zeroed at boot, so every field is explicitly
 * initialized by ui_init()/game_enter_common()/screen entry before use */
#pragma section( bss_ai, 0, , , bss )
#pragma bss(bss_ai)
static char    g_msg[42];
static char    t_msg[42];
static char    m_msg[42];
static uint8_t screen;
static uint8_t return_scr;
static uint8_t table_color;
static uint8_t g_zone;
static int8_t  g_handFocus;
static uint8_t g_tableFocus;
static uint8_t g_actionFocus;
static uint8_t g_sel[14];
static uint8_t g_dirty;
static uint8_t g_msgColor;
static uint16_t g_msgTimer;
static uint8_t g_cpuState;
static uint8_t g_cpuTimer;
static uint8_t g_cpuFlashBase;
static uint8_t g_cpuFlashTimer;
static uint8_t g_actList[8];
static uint8_t g_actEn[8];
static uint8_t g_actCount;
static uint8_t g_handX0;
static uint8_t t_row, t_col;
static uint8_t t_msgColor;
static uint8_t m_sel;
static uint8_t m_msgColor;
static uint8_t s_sel;
static uint8_t help_page;
static uint8_t over_sel;
static uint8_t over_won;
static int8_t  over_score;
static uint16_t over_rounds;
static uint8_t over_rank;
#pragma bss(bss)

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
void game_start_new(void);

/* ---------------- common art ---------------- */
static const uint8_t dot_pat[8]    = { 0, 0, 0, 0, 0x04, 0, 0, 0 };
static const uint8_t line_bot[8]   = { 0, 0, 0, 0, 0, 0, 0, 0xFF };
static const uint8_t line_top[8]   = { 0xFF, 0, 0, 0, 0, 0, 0, 0 };
static const uint8_t line_left[8]  = { 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01 };
static const uint8_t line_right[8] = { 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80 };
static const uint8_t back_pip[8]   = { 0x7E, 0x66, 0x5A, 0x7E, 0x5A, 0x66, 0x7E, 0 };

static const char *const diff_names[3] = { "EASY", "NORMAL", "HARD" };
static const char *const diff_short = "ENH";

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
    sbufA[0] = 0;
}

static uint8_t s_len(void)
{
    return gfx_strlen(sbufA);
}

static void s_app(const char *s)
{
    uint8_t n = gfx_strlen(sbufA);
    while (*s) sbufA[n++] = *s++;
    sbufA[n] = 0;
}

static void s_appu(uint16_t v)
{
    char tmp[6];
    uint8_t k = 0, n;
    if (v == 0) { s_app("0"); return; }
    while (v > 0) {
        uint16_t d = (uint16_t)(v / 10);
        tmp[k++] = (char)('0' + (uint8_t)(v - d * 10));
        v = d;
    }
    n = gfx_strlen(sbufA);
    while (k > 0) sbufA[n++] = tmp[--k];
    sbufA[n] = 0;
}

static void s_appi(int8_t v)
{
    if (v < 0) {
        s_app("-");
        s_appu((uint16_t)(0 - (int16_t)v));
    } else {
        if (v > 0) s_app("+");
        s_appu((uint16_t)v);
    }
}

static void s_apphex(uint8_t v)
{
    char t[3];
    static const char hx[] = "0123456789ABCDEF";
    t[0] = hx[(v >> 4) & 15];
    t[1] = hx[v & 15];
    t[2] = 0;
    s_app(t);
}

static void card_name(const Card *c, char *out)
{
    uint8_t n = 0;
    if (card_is_joker(c)) {
        if (c->rep != NO_REP) {
            uint8_t r = code_rank(c->rep);
            uint8_t s = code_suit(c->rep);
            out[n++] = 'J'; out[n++] = 'K'; out[n++] = '(';
            if (r == 8) { out[n++] = '1'; out[n++] = '0'; }
            else if (r < 8) out[n++] = (char)('2' + r);
            else out[n++] = "JQKA"[r - 9];
            out[n++] = (s == 0) ? CH_HEART : (s == 1) ? CH_SPADE : (s == 2) ? CH_DIAM : CH_CLUB;
            out[n++] = ')';
        } else {
            out[n++] = 'J'; out[n++] = 'K'; out[n++] = 'R';
        }
        out[n] = 0;
        return;
    }
    {
        uint8_t r = card_rank(c);
        uint8_t s = card_suit(c);
        if (r == 8) { out[n++] = '1'; out[n++] = '0'; }
        else if (r < 8) out[n++] = (char)('2' + r);
        else out[n++] = "JQKA"[r - 9];
        out[n++] = (s == 0) ? CH_HEART : (s == 1) ? CH_SPADE : (s == 2) ? CH_DIAM : CH_CLUB;
        out[n] = 0;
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
    while (s[n] && n < 41) { g_msg[n] = s[n]; n++; }
    g_msg[n] = 0;
    g_msgColor = color;
    g_msgTimer = frames;
    g_dirty |= DIRTY_STATUS;
}

static void t_set_msg(const char *s, uint8_t color)
{
    uint8_t n = 0;
    while (s[n] && n < 41) { t_msg[n] = s[n]; n++; }
    t_msg[n] = 0;
    t_msgColor = color;
}

static void m_set_msg(const char *s, uint8_t color)
{
    uint8_t n = 0;
    while (s[n] && n < 41) { m_msg[n] = s[n]; n++; }
    m_msg[n] = 0;
    m_msgColor = color;
}

/* ============================================================
 *  state validity (for loading saves)
 * ============================================================ */

static bool game_state_valid(const GameState *s)
{
    uint8_t i;
    if (s->pCount > MAX_HAND || s->cCount > MAX_HAND) return false;
    if (s->deckLen > NUM_CARDS || s->discardLen > NUM_CARDS) return false;
    if (s->meldCount > MAX_MELDS || s->round < 1 || s->round > 4000) return false;
    if (s->turn > 1 || s->phase > 1 || s->difficulty > 2) return false;
    if (s->turnMeldCount > MAX_MELDS || s->turnAddCount > MAX_ADDS || s->addCardCount > MAX_HAND) return false;
    if (s->swappedJokerCount > 4 || s->hasBottom > 1 || s->isJollyTurn > 1) return false;
    if (s->drawnFromDiscardId != NO_CARD && s->drawnFromDiscardId >= NUM_CARDS) return false;
    for (i = 0; i < s->meldCount; i++) {
        if (s->meldLen[i] > MAX_MELD_CARDS) return false;
    }
    return true;
}

/* ============================================================
 *  shared screen art: logo, big text, background
 * ============================================================ */

static void logo_cell(uint8_t cx, uint8_t cy, uint8_t *out)
{
    static const char text[] = "ZOLIKY/64";
    uint8_t r, bx;
    for (r = 0; r < 8; r++) {
        uint8_t byte = 0;
        uint8_t py = (uint8_t)(cy * 8 + r);
        uint8_t gy = (uint8_t)(py >> 2);
        for (bx = 0; bx < 8; bx++) {
            uint16_t px = (uint16_t)cx * 8u + bx;
            uint8_t ci = (uint8_t)((uint16_t)(px * 171u) >> 12);
            uint8_t lx, ch, idx;
            if (ci > 8) continue;
            lx = (uint8_t)((px - (uint16_t)ci * 24u) >> 2);
            ch = (uint8_t)text[ci];
            idx = (ch >= 32) ? (uint8_t)(ch - 32) : (uint8_t)(ch + 63);
            if (font_glyphs[idx][gy] & (0x80 >> lx)) byte |= (uint8_t)(0x80 >> bx);
        }
        out[r] = byte;
    }
}

static void draw_logo(void)
{
    uint8_t cx, cy;
    uint8_t pat[8];
    for (cy = 0; cy < 4; cy++) {
        for (cx = 0; cx < 27; cx++) {
            uint8_t fg;
            if (cx >= 18) {
                fg = (cy < 2) ? COL_LTRED : COL_RED;
            } else {
                fg = (cy == 0) ? COL_WHITE : (cy == 3 ? COL_ORANGE : COL_YELLOW);
            }
            logo_cell(cx, cy, pat);
            gfx_cell((uint8_t)(6 + cx), (uint8_t)(2 + cy), pat, fg, COL_BLUE);
        }
    }
}

static void big_text(uint8_t col, uint8_t row, const char *s, uint8_t top, uint8_t bot, uint8_t bg)
{
    while (*s) {
        uint8_t ch = (uint8_t)*s++;
        uint8_t idx = (ch >= 32) ? (uint8_t)(ch - 32) : (uint8_t)(ch + 63);
        const uint8_t *g = font_glyphs[idx];
        uint8_t qx, qy, y, x;
        for (qy = 0; qy < 2; qy++) {
            for (qx = 0; qx < 2; qx++) {
                uint8_t pat[8];
                for (y = 0; y < 8; y++) {
                    uint8_t src = g[qy * 4 + (y >> 1)];
                    uint8_t nib = (qx == 0) ? (uint8_t)(src >> 4) : (uint8_t)(src & 0x0F);
                    uint8_t out = 0;
                    for (x = 0; x < 4; x++) {
                        if (nib & (0x08 >> x)) out |= (uint8_t)(0x03 << (6 - 2 * x));
                    }
                    pat[y] = out;
                }
                gfx_cell((uint8_t)(col + qx), (uint8_t)(row + qy), pat, (qy == 0) ? top : bot, bg);
            }
        }
        col = (uint8_t)(col + 2);
    }
}

static void panel_screen(uint8_t line_color)
{
    gfx_clear(COL_BLUE);
    gfx_box(0, 0, 40, 25, COL_BLUE, line_color);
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
    static const char *const left_items[4] = { "NEW GAME", "DIFF ", "CONTINUE", "HIGH SCORES" };
    static const char *const right_items[3] = { "HOW TO PLAY", "INPUT TEST", "SETTINGS" };
    uint8_t r, c, k;

    /* clear menu area rows 18..22 with the dotted background */
    for (r = 18; r <= 22; r++) title_bg_cells(r, 1, 38);

    for (c = 0; c < 2; c++) {
        uint8_t x0 = (c == 0) ? 2 : 21;
        uint8_t rows = (c == 0) ? 4 : 3;
        for (r = 0; r < rows; r++) {
            const char *label = (c == 0) ? left_items[r] : right_items[r];
            if (c == 0 && r == 1) {
                s_reset();
                s_app("DIFF ");
                s_app(diff_names[cfg.difficulty]);
                label = sbufA;
            }
            if (c == t_col && r == t_row) {
                for (k = 0; k < 16; k++) gfx_cell_zero((uint8_t)(x0 + k), (uint8_t)(18 + r), COL_BLACK, COL_YELLOW);
                gfx_cell(x0, (uint8_t)(18 + r), font_glyphs[63 + CH_RARR], COL_BLACK, COL_YELLOW);
                gfx_text_off((uint8_t)(x0 + 2), (uint8_t)(18 + r), label, COL_BLACK, COL_YELLOW, GFX_TEXT_C6);
            } else {
                uint8_t col = (c == 0 && r == 0) ? COL_WHITE : COL_CYAN;
                gfx_text_off((uint8_t)(x0 + 2), (uint8_t)(18 + r), label, col, COL_BLUE, GFX_TEXT_C6);
            }
        }
    }

    /* hint / message row 23 */
    gfx_bar(1, 23, 38, 1, COL_BLUE, COL_BLUE);
    if (t_msg[0]) {
        gfx_text_center(23, t_msg, t_msgColor, COL_BLUE);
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

    gfx_clear(COL_BLUE);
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

    t_msg[0] = 0;
    title_draw_menu();
}

static void ui_enter_title(void)
{
    screen = SCR_TITLE;
    t_row = 0; t_col = 0;
    t_msg[0] = 0;
    sprites_off();
    title_draw_backdrop();
    input_flush();
}

static void title_activate(void)
{
    uint8_t id;
    if (t_col == 0) id = t_row;
    else id = (uint8_t)(4 + t_row);

    switch (id) {
    case T_NEWGAME:
        game_start_new();
        break;
    case T_DIFFICULTY:
        cfg.difficulty = (uint8_t)((cfg.difficulty + 1) % 3);
        storage_save_settings();
        sfx_play(SFX_SELECT);
        title_draw_menu();
        break;
    case T_CONTINUE:
        if (!save_exists) {
            t_set_msg("NO SAVED GAME ON DISK", COL_LTRED);
            sfx_play(SFX_INVALID);
            title_draw_menu();
        } else {
            t_set_msg("LOADING SAVED GAME...", COL_YELLOW);
            title_draw_menu();
            if (storage_load_game(&game, (uint16_t)sizeof(GameState)) && game_state_valid(&game)) {
                ui_enter_game_loaded();
            } else {
                t_set_msg("CANNOT LOAD SAVED GAME", COL_LTRED);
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
        if (t_row > 0) { t_row--; sfx_play(SFX_SELECT); if (t_msg[0]) { t_msg[0] = 0; } title_draw_menu(); }
    } else if (input_event(IN_DOWN)) {
        uint8_t maxr = (t_col == 0) ? 3 : 2;
        if (t_row < maxr) { t_row++; sfx_play(SFX_SELECT); if (t_msg[0]) t_msg[0] = 0; title_draw_menu(); }
    } else if (input_event(IN_LEFT) || input_event(IN_RIGHT)) {
        uint8_t id = (t_col == 0) ? t_row : (uint8_t)(4 + t_row);
        if (id == T_DIFFICULTY) {
            if (input_event(IN_RIGHT)) cfg.difficulty = (uint8_t)((cfg.difficulty + 1) % 3);
            else cfg.difficulty = (uint8_t)((cfg.difficulty + 2) % 3);
            storage_save_settings();
            sfx_play(SFX_SELECT);
            if (t_msg[0]) t_msg[0] = 0;
            title_draw_menu();
        } else {
            uint8_t nc = (uint8_t)(1 - t_col);
            uint8_t maxr = (nc == 0) ? 3 : 2;
            t_col = nc;
            if (t_row > maxr) t_row = maxr;
            sfx_play(SFX_SELECT);
            if (t_msg[0]) t_msg[0] = 0;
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
    return "CPU IS THINKING...";
}

static void draw_top(void)
{
    uint8_t k;

    gfx_bar(0, 0, 40, 2, COL_BLUE, COL_BLUE);

    gfx_text_off(1, 0, "ZOLIKY/64", COL_YELLOW, COL_BLUE, GFX_TEXT_C6);
    gfx_text_off(16, 0, "CPU", COL_WHITE, COL_BLUE, GFX_TEXT_C6);
    gfx_text_off(23, 0, "(", COL_CYAN, COL_BLUE, GFX_TEXT_C6);
    gfx_text_off(24, 0, diff_names[cfg.difficulty], COL_CYAN, COL_BLUE, GFX_TEXT_C6);
    gfx_text_off((uint8_t)(24 + gfx_strlen(diff_names[cfg.difficulty])), 0, ")", COL_CYAN, COL_BLUE, GFX_TEXT_C6);
    s_reset();
    s_app("ROUND ");
    s_appu(game.round);
    gfx_text_off((uint8_t)(39 - s_len()), 0, sbufA, COL_YELLOW, COL_BLUE, GFX_TEXT_C6);

    /* row 1: CPU card count, card pips, opened state */
    s_reset();
    s_app("CARDS ");
    s_appu(game.cCount);
    gfx_text(1, 1, sbufA, COL_WHITE, COL_BLUE);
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

    /* row 2: banner */
    if (game.turn == TURN_HUMAN && game.lastWinner == WIN_NONE) {
        gfx_bar(0, 2, 40, 1, COL_BLACK, COL_YELLOW);
        gfx_text_center_off(2, banner_text(), COL_BLACK, COL_YELLOW, GFX_TEXT_C6);
    } else {
        gfx_bar(0, 2, 40, 1, COL_CYAN, COL_DKGREY);
        gfx_text_center_off(2, banner_text(), COL_CYAN, COL_DKGREY, GFX_TEXT_C6);
    }
}

/* returns the table target kind: 0 stock, 1 discard, 2 jolly, 3+ meld index = kind-3 */
static uint8_t table_target_count(void)
{
    return (uint8_t)(2 + (game.hasBottom ? 1 : 0) + game.meldCount);
}

static uint8_t table_focus_kind(void)
{
    uint8_t tc = table_target_count();
    uint8_t f = g_tableFocus;
    if (f >= tc) f = (uint8_t)(tc - 1);
    if (f == 0) return 0;
    if (f == 1) return 1;
    if (game.hasBottom) {
        if (f == 2) return 2;
        return (uint8_t)(3 + (f - 3));
    }
    return (uint8_t)(3 + (f - 2));
}

static uint8_t meld_base_target(void)
{
    return (uint8_t)(2 + (game.hasBottom ? 1 : 0));
}

static void draw_piles(void)
{
    gfx_text_off(PILE_STOCK_COL, 3, "STOCK", COL_LTGREEN, COL_BLACK, GFX_TEXT_R1 | GFX_TEXT_C6);
    gfx_text_off(PILE_DISC_COL, 3, "PILE", COL_LTGREEN, COL_BLACK, GFX_TEXT_R1 | GFX_TEXT_C6);

    /* stock card back 4x5 */
    {
        /* highlight the stock back when it is the focused table target */
        uint8_t foc = (g_zone == ZONE_TABLE && table_focus_kind() == 0);
        if (foc) {
            uint8_t x, y;
            for (y = 0; y < 5; y++) {
                for (x = 0; x < 4; x++) {
                    const uint8_t *pat;
                    uint8_t fg, bg;
                    if (y == 0) { pat = frame_cells[x == 0 ? FC_TL : (x == 3 ? FC_TR : FC_T)]; fg = COL_YELLOW; bg = COL_BLACK; }
                    else if (y == 4) { pat = frame_cells[x == 0 ? FC_BL : (x == 3 ? FC_BR : FC_B)]; fg = COL_YELLOW; bg = COL_BLACK; }
                    else if (x == 0) { pat = frame_cells[FC_L]; fg = COL_LTBLUE; bg = COL_BLACK; }
                    else if (x == 3) { pat = frame_cells[FC_R]; fg = COL_LTBLUE; bg = COL_BLACK; }
                    else { pat = back_lat; fg = COL_CYAN; bg = COL_BLUE; }
                    gfx_cell((uint8_t)(PILE_STOCK_COL + x), (uint8_t)(PILE_CARD_ROW + y), pat, fg, bg);
                }
            }
        } else {
            card_draw_back(PILE_STOCK_COL, PILE_CARD_ROW);
        }
    }
    s_reset();
    s_appu(game.deckLen);
    gfx_text(2, 9, sbufA, COL_YELLOW, COL_BLACK);

    /* discard pile top card */
    if (game.discardLen > 0) {
        Card *top = &game.discard[game.discardLen - 1];
        uint8_t outline = (g_zone == ZONE_TABLE && table_focus_kind() == 1) ? COL_CYAN : COL_BLACK;
        card_draw_full(PILE_DISC_COL, PILE_CARD_ROW, top, outline, 4);
    } else {
        gfx_bar(PILE_DISC_COL, PILE_CARD_ROW, 4, 5, COL_DKGREY, COL_DKGREY);
    }

    /* jolly card (face-up bottom card of the stock) */
    gfx_text_off(0, 10, "JOLLY", (game.round >= 3) ? COL_YELLOW : COL_GREY, COL_BLACK, GFX_TEXT_R1);
    if (game.hasBottom) {
        uint8_t outline = (g_zone == ZONE_TABLE && table_focus_kind() == 2) ? COL_CYAN : COL_BLACK;
        card_draw_full(0, 11, &game.bottom, outline, 4);
    }
}

/* pack melds into bands; returns total bands used */
static uint8_t layout_melds(uint8_t *posX, uint8_t *bandOf)
{
    uint8_t i, x = 0, band = 0;
    for (i = 0; i < game.meldCount; i++) {
        uint8_t n = game.meldLen[i];
        uint8_t w = (uint8_t)(2 * (n - 1) + CARD_MINI_W);
        if (x > 0) {
            if (x + 1 + w <= MELD_AREA_W) x++;
            else if (x + w > MELD_AREA_W) { band++; x = 0; }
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

static void draw_melds(void)
{
    uint8_t *posX = meld_posX;
    uint8_t *bandOf = meld_bandOf;
    uint8_t bands, topBand = 0, fi, i, ci;

    gfx_text_off(MELD_X, 3, "MELDS", COL_LTGREEN, COL_BLACK, GFX_TEXT_R1 | GFX_TEXT_C6);

    if (game.meldCount == 0) {
        if (game.round < 3) {
            gfx_text(MELD_X + 1, 8, "NO MELDS IN ROUNDS 1-2", COL_GREY, COL_BLACK);
        } else {
            gfx_text(MELD_X + 4, 8, "EMPTY TABLE", COL_GREY, COL_BLACK);
            gfx_text(MELD_X + 1, 9, "ROUND 3+ MELDS OPEN", COL_GREY, COL_BLACK);
        }
        return;
    }

    bands = layout_melds(posX, bandOf);
    fi = focus_meld_index();
    if (fi != 0xFF && bands > MELD_BANDS) {
        if (bandOf[fi] >= MELD_BANDS) topBand = (uint8_t)(bandOf[fi] - (MELD_BANDS - 1));
    }
    if (topBand > 0 && bands > topBand + MELD_BANDS) {
        /* keep it simple: topBand computed from focus only */
    }

    for (i = 0; i < game.meldCount; i++) {
        uint8_t vis = (uint8_t)(bandOf[i] - topBand);
        uint8_t outline = COL_BLACK;
        uint8_t y;
        if (bandOf[i] < topBand || vis >= MELD_BANDS) continue;
        if (g_zone == ZONE_TABLE && fi == i) outline = COL_CYAN;
        else if (g_cpuFlashTimer > 0 && i >= g_cpuFlashBase) outline = COL_LTGREEN;
        y = (uint8_t)(MELD_Y + vis * CARD_MINI_H);
        for (ci = 0; ci < game.meldLen[i]; ci++) {
            card_draw_mini((uint8_t)(MELD_X + posX[i] + ci * 2), y, &game.melds[i][ci], outline);
        }
    }

    /* meld count / page indicator on the right of the header */
    s_reset();
    s_appu(game.meldCount);
    s_app((game.meldCount == 1) ? " MELD" : " MELDS");
    if (bands > MELD_BANDS) {
        s_app(" ");
        s_appu((uint8_t)(topBand + 1));
        s_app("/");
        s_appu((uint8_t)((bands + MELD_BANDS - 1) / MELD_BANDS));
    }
    gfx_text_off((uint8_t)(40 - s_len()), 3, sbufA, COL_YELLOW, COL_BLACK, GFX_TEXT_R1 | GFX_TEXT_C6);
}

static void draw_table(void)
{
    gfx_felt(0, 3, 40, 13, table_color);
    /* header label plates */
    gfx_bar(0, 3, 4, 1, COL_LTGREEN, COL_BLACK);
    gfx_bar(PILE_DISC_COL, 3, 4, 1, COL_LTGREEN, COL_BLACK);
    gfx_bar(MELD_X, 3, 13, 1, COL_YELLOW, COL_BLACK);
    gfx_bar(26, 3, 14, 1, COL_YELLOW, COL_BLACK);
    draw_piles();
    draw_melds();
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
    case ACT_JOLLY: return "JOLLY";
    case ACT_MELD: return "MELD";
    case ACT_DISCARD: return "DISCARD";
    case ACT_UNDO: return "UNDO";
    case ACT_SORT: return "SORT";
    default: return "MENU";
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
        g_actList[n] = ACT_SORT; g_actEn[n++] = (game.pCount > 1) ? 1 : 0;
        g_actList[n] = ACT_MENU; g_actEn[n++] = 1;
    } else {
        g_actList[n] = ACT_MENU; g_actEn[n++] = 1;
    }
    g_actCount = n;
    if (g_actionFocus >= n) g_actionFocus = (uint8_t)(n - 1);
}

static void draw_action_bar(void)
{
    uint8_t i, col = 1;
    build_actions();
    gfx_bar(0, ACT_ROW, 40, 1, COL_BLACK, COL_BLACK);
    for (i = 0; i < g_actCount; i++) {
        const char *lab = act_label(g_actList[i]);
        uint8_t len = (uint8_t)(gfx_strlen(lab) + 2);
        uint8_t k;
        if (g_zone == ZONE_ACTIONS && i == g_actionFocus) {
            for (k = 0; k < len; k++) gfx_cell_zero((uint8_t)(col + k), ACT_ROW, COL_BLACK, COL_YELLOW);
            gfx_cell_zero(col, ACT_ROW, COL_BLACK, COL_YELLOW);
            gfx_text_off((uint8_t)(col + 1), ACT_ROW, lab, COL_BLACK, COL_YELLOW, GFX_TEXT_C6);
        } else {
            uint8_t bg = g_actEn[i] ? COL_BLUE : COL_DKGREY;
            uint8_t fg = g_actEn[i] ? COL_WHITE : COL_GREY;
            gfx_bar(col, ACT_ROW, len, 1, fg, bg);
            gfx_text_off((uint8_t)(col + 1), ACT_ROW, lab, fg, bg, GFX_TEXT_C6);
        }
        col = (uint8_t)(col + len + 1);
    }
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
                char cn[6];
                card_name(&game.discard[game.discardLen - 1], cn);
                s_reset();
                s_app("PILE: ");
                s_app(cn);
                if (game.phase == PHASE_DRAW && game.round >= 3) s_app(" - FIRE OR P: TAKE IT");
                else s_app(" - TOP CARD");
            } else {
                s_reset();
                s_app("DISCARD PILE IS EMPTY");
            }
        } else if (kind == 2) {
            char cn[6];
            card_name(&game.bottom, cn);
            s_reset();
            s_app("JOLLY CARD: ");
            s_app(cn);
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
            char cn[6];
            s_reset();
            s_app("YOU TOOK ");
            card_name(&game.discard[game.discardLen - 1], cn);
            s_app(cn);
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

static void draw_status(void)
{
    uint8_t color = COL_LTGREEN;
    gfx_bar(0, STATUS_ROW, 40, 1, color, COL_BLACK);
    if (g_msgTimer > 0 && g_msg[0]) {
        gfx_text_center_off(STATUS_ROW, g_msg, g_msgColor, COL_BLACK, GFX_TEXT_C6);
    } else {
        color = status_default();
        if (s_len() > 40) sbufA[40] = 0;
        gfx_text_center_off(STATUS_ROW, sbufA, color, COL_BLACK, GFX_TEXT_C6);
    }
}

/* ---------------- hand ---------------- */

static void clamp_hand_focus(void)
{
    if (game.pCount == 0) { g_handFocus = 0; return; }
    if (g_handFocus < 0) g_handFocus = 0;
    if (g_handFocus >= (int8_t)game.pCount) g_handFocus = (int8_t)(game.pCount - 1);
}

static void draw_hand(void)
{
    uint8_t n = game.pCount;
    uint8_t pitch = (n <= 13) ? 3 : 2;
    uint8_t total, x0, i;
    int8_t focus = -1;

    gfx_bar(0, HAND_TOP, 40, 25 - HAND_TOP, COL_BLACK, COL_BLACK);

    if (g_zone == ZONE_HAND && game.turn == TURN_HUMAN) {
        clamp_hand_focus();
        focus = g_handFocus;
    }
    total = (n > 0) ? (uint8_t)(CARD_FULL_W + (n - 1) * pitch) : 0;
    x0 = (n > 0) ? (uint8_t)((40 - total) >> 1) : 0;
    g_handX0 = x0;

    /* 1. plain cards (last card fully visible) */
    for (i = 0; i < n; i++) {
        if ((int8_t)i == focus) continue;
        if (sel_get(game.pHand[i].id)) continue;
        card_draw_full((uint8_t)(x0 + i * pitch), HAND_ROW, &game.pHand[i], COL_BLACK,
                       (i == n - 1) ? CARD_FULL_W : pitch);
    }
    /* 2. selected cards lifted one row with yellow outline and a tab;
     * the focused card is drawn last on top: yellow if selected, else cyan */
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
        outline = selected ? COL_YELLOW : COL_CYAN;
        if (selected) {
            gfx_cell_zero(c, (uint8_t)(HAND_ROW - 2), COL_YELLOW, COL_YELLOW);
            gfx_cell_zero((uint8_t)(c + 1), (uint8_t)(HAND_ROW - 2), COL_YELLOW, COL_YELLOW);
        }
        card_draw_full(c, (uint8_t)(HAND_ROW - 1), &game.pHand[idx], outline, CARD_FULL_W);
    }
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

static void game_mark(uint8_t flags)
{
    g_dirty |= flags;
}

static void game_render_dirty(void)
{
    if (g_dirty & (DIRTY_TABLE | DIRTY_HAND)) {
        /* render order: table, top, action, status, hand */
    }
    if (g_dirty & DIRTY_TABLE) draw_table();
    if (g_dirty & DIRTY_TOP) draw_top();
    if (g_dirty & DIRTY_ACTION) draw_action_bar();
    if (g_dirty & DIRTY_HAND) draw_hand();
    if (g_dirty & DIRTY_STATUS) draw_status();
    g_dirty = 0;
    ui_update_sprites();
}

/* ============================================================
 *  GAME FLOW
 * ============================================================ */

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
    g_dirty = DIRTY_ALL;
    screen = SCR_GAME;
    sound_init();
    snd_sfx_on = cfg.sfx_on ? true : false;
    snd_music_on = cfg.music_on ? true : false;
    music_start();
    input_flush();
    game_render_dirty();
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
    if (rank > 0) storage_save_settings();
    if (won) sfx_play(SFX_WIN); else sfx_play(SFX_LOSE);
    ui_enter_over();
}

static const char *res_text(uint8_t r)
{
    switch (r) {
    case RES_ERR_PHASE: return "NOT NOW";
    case RES_ERR_ROUND: return "NO MELDING IN ROUNDS 1-2";
    case RES_ERR_INVALID_MELD: return "INVALID MELD - CHECK CARDS";
    case RES_ERR_TABLE_FULL: return "TABLE IS FULL";
    case RES_ERR_NEED_36: return "NEEDS 36+ POINTS TO OPEN";
    case RES_ERR_NEED_PURE_RUN: return "NEEDS A PURE RUN (NO JOKER)";
    case RES_ERR_CANNOT_ADD: return "DOES NOT FIT THAT MELD";
    case RES_ERR_MUST_OPEN_SWAP: return "OPEN FIRST, THEN SWAP JOKERS";
    case RES_ERR_NO_JOKER: return "NO JOKER IN THAT MELD";
    case RES_ERR_JOKER_NO_POS: return "JOKER POSITION UNKNOWN";
    case RES_ERR_CARD_NOT_IN_HAND: return "CARD NOT IN HAND";
    case RES_ERR_SWAP_MISMATCH: return "NEED THE CARD THE JOKER SHOWS";
    case RES_ERR_SET_NOT_FOUR: return "SET NEEDS 4 CARDS TO SWAP A JOKER";
    case RES_ERR_DECK_EMPTY: return "DECK AND PILE ARE EMPTY";
    case RES_ERR_NO_DISCARD: return "PILE IS EMPTY";
    case RES_ERR_JOLLY_MUST_MELD: return "JOLLY HAND: MELD ALL BUT ONE";
    case RES_ERR_MUST_MELD_DISCARD: return "MELD THE CARD YOU TOOK FROM THE PILE";
    case RES_ERR_MUST_MELD_JOKER: return "MELD THE SWAPPED JOKER FIRST";
    case RES_ERR_CANNOT_DISCARD_JOKER: return "CANNOT DISCARD A SWAPPED JOKER";
    case RES_ERR_CANNOT_WIN_UNOPENED: return "OPEN BEFORE GOING OUT";
    case RES_ERR_JOLLY_ROUND: return "JOLLY HAND FROM ROUND 3 ON";
    case RES_ERR_JOLLY_OPENED: return "ALREADY OPENED - NO JOLLY HAND";
    case RES_ERR_JOLLY_12CARDS: return "NEED 12 CARDS FOR JOLLY HAND";
    case RES_ERR_JOLLY_NO_BOTTOM: return "JOLLY CARD ALREADY TAKEN";
    case RES_ERR_JOLLY_DRAW_ONLY: return "TAKE JOLLY CARD AT TURN START";
    case RES_ERR_CANNOT_UNDO: return "NOTHING TO UNDO";
    case RES_ERR_MELD_INDEX: return "NO SUCH MELD";
    default: return "NOT POSSIBLE";
    }
}

/* ---------------- human actions ---------------- */

static void do_draw(bool fromDiscard)
{
    uint8_t r;
    char cn[6];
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
    card_name(&game.pHand[game.pCount - 1], cn);
    if (fromDiscard) {
        s_reset();
        s_app("TOOK ");
        s_app(cn);
        s_app(" - MUST MELD IT THIS TURN!");
        g_set_msg(sbufA, COL_YELLOW, 80);
    } else {
        s_reset();
        s_app("DREW ");
        s_app(cn);
        g_set_msg(sbufA, COL_LTGREEN, 45);
    }
    g_zone = ZONE_HAND;
    g_handFocus = (int8_t)(game.pCount - 1);
    g_dirty |= DIRTY_ALL;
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
        sfx_play(SFX_MELD);
        if (!game.hasOpenedHuman) g_set_msg("MELDS PLACED - CHECK OPENING", COL_LTGREEN, 60);
        else g_set_msg("MELDED!", COL_LTGREEN, 45);
        clamp_hand_focus();
        if (g_zone == ZONE_HAND) clamp_hand_focus();
        g_dirty |= DIRTY_ALL;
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
    char cn[6];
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
    card_name(&game.discard[game.discardLen - 1], cn);
    s_reset();
    s_app("YOU DISCARDED ");
    s_app(cn);
    s_app(" - CPU'S TURN");
    g_set_msg(sbufA, COL_LTGREEN, 60);
    g_zone = ZONE_NONE;
    g_cpuState = 0;
    g_cpuTimer = 14;
    g_cpuFlashTimer = 0;
    g_dirty |= DIRTY_ALL;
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
            g_dirty |= DIRTY_ALL;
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
        g_dirty |= DIRTY_ALL;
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
        g_set_msg("NOTHING TO UNDO", COL_LTRED, 50);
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
        } else g_set_msg(res_text(r), COL_LTRED, 60);
    } else if (game.isJollyTurn && game.turnMeldCount == 0 && game.turnAddCount == 0 && game.swappedJokerCount == 0) {
        r = game_undo_jolly(&game);
        if (r == RES_OK) {
            sel_clear();
            sfx_play(SFX_SELECT);
            g_set_msg("JOLLY CARD RETURNED", COL_LTGREEN, 50);
            g_zone = ZONE_ACTIONS;
            g_actionFocus = 0;
        } else g_set_msg(res_text(r), COL_LTRED, 60);
    } else {
        game_cancel_turn_melds(&game);
        sel_clear();
        sfx_play(SFX_SELECT);
        g_set_msg("MELDS TAKEN BACK", COL_LTGREEN, 50);
        clamp_hand_focus();
    }
    g_dirty |= DIRTY_ALL;
}

static void do_sort(void)
{
    int8_t f = (g_zone == ZONE_HAND) ? g_handFocus : 0;
    uint8_t fid = NO_CARD;
    uint8_t i;
    if (f >= 0 && f < (int8_t)game.pCount) fid = game.pHand[f].id;
    sort_hand(game.pHand, game.pCount);
    for (i = 0; i < game.pCount; i++) {
        if (game.pHand[i].id == fid) { g_handFocus = (int8_t)i; break; }
    }
    sfx_play(SFX_SELECT);
    g_set_msg("HAND SORTED", COL_LTGREEN, 40);
    g_dirty |= DIRTY_ALL;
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
        g_dirty |= DIRTY_ALL;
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
        if (game.round < 3) { sfx_play(SFX_INVALID); g_set_msg("TAKE PILE FROM ROUND 3 ON", COL_LTRED, 70); }
        else if (game.discardLen == 0) { sfx_play(SFX_INVALID); g_set_msg("PILE IS EMPTY", COL_LTRED, 60); }
        else do_draw(true);
        break;
    case ACT_JOLLY:
        if (game.round < 3) { sfx_play(SFX_INVALID); g_set_msg("JOLLY HAND FROM ROUND 3 ON", COL_LTRED, 70); }
        else if (game.pCount != 12) { sfx_play(SFX_INVALID); g_set_msg("NEED 12 CARDS FOR JOLLY HAND", COL_LTRED, 70); }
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
        g_dirty |= DIRTY_HAND | DIRTY_ACTION | DIRTY_STATUS;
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
    g_dirty |= DIRTY_TABLE | DIRTY_ACTION | DIRTY_STATUS;
}

static void table_activate(void)
{
    uint8_t kind = table_focus_kind();
    if (kind == 0) {
        if (game.phase == PHASE_DRAW) do_draw(false);
        else g_set_msg("ALREADY DREW - MELD OR DISCARD", COL_CYAN, 50);
    } else if (kind == 1) {
        if (game.phase == PHASE_DRAW) {
            if (game.round < 3) { sfx_play(SFX_INVALID); g_set_msg("TAKE PILE FROM ROUND 3 ON", COL_LTRED, 70); }
            else if (game.discardLen == 0) { sfx_play(SFX_INVALID); g_set_msg("PILE IS EMPTY", COL_LTRED, 60); }
            else do_draw(true);
        } else {
            g_set_msg("ALREADY DREW - MELD OR DISCARD", COL_CYAN, 50);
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
    g_dirty |= DIRTY_ALL;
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
        g_dirty |= DIRTY_TOP | DIRTY_TABLE | DIRTY_STATUS;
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
            g_set_msg(sbufA, COL_CYAN, 55);
            sfx_play(SFX_MELD);
            g_cpuTimer = 42;
        } else if (game.cpuSwapped) {
            g_set_msg("CPU SWAPS A JOKER!", COL_CYAN, 55);
            sfx_play(SFX_MOVE);
            g_cpuTimer = 42;
        } else {
            g_set_msg("CPU IS THINKING...", COL_CYAN, 20);
            g_cpuTimer = 10;
        }
        g_cpuState = 2;
        g_dirty |= DIRTY_TOP | DIRTY_TABLE | DIRTY_STATUS;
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
            char cn[6];
            sfx_play(SFX_DISCARD);
            /* find the discarded card for the message */
            if (game.discardLen > 0) card_name(&game.discard[game.discardLen - 1], cn);
            else { cn[0] = '?'; cn[1] = 0; }
            s_reset();
            s_app("CPU DISCARDS ");
            s_app(cn);
            g_set_msg(sbufA, COL_CYAN, 30);
        }
        g_cpuState = 3;
        g_cpuTimer = 10;
        g_dirty |= DIRTY_TOP | DIRTY_TABLE | DIRTY_STATUS;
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
            if (count_selected() > 0) { sel_clear(); sfx_play(SFX_MOVE); g_dirty |= DIRTY_HAND | DIRTY_ACTION | DIRTY_STATUS; }
        } else {
            g_zone = ZONE_HAND;
            sfx_play(SFX_SELECT);
            g_dirty |= DIRTY_TABLE | DIRTY_ACTION | DIRTY_STATUS;
        }
        return;
    }
    if (input_event(IN_SORT)) { do_sort(); return; }
    if (game.phase == PHASE_DRAW) {
        if (input_event(IN_DRAW)) { do_draw(false); return; }
        if (input_event(IN_TAKE)) {
            if (game.round < 3) { sfx_play(SFX_INVALID); g_set_msg("TAKE PILE FROM ROUND 3 ON", COL_LTRED, 70); }
            else if (game.discardLen == 0) { sfx_play(SFX_INVALID); g_set_msg("PILE IS EMPTY", COL_LTRED, 60); }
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
                if (g_handFocus > 0) g_handFocus--; else g_handFocus = (int8_t)(game.pCount - 1);
                sfx_play(SFX_SELECT);
                g_dirty |= DIRTY_HAND | DIRTY_STATUS;
            }
        } else if (input_event(IN_RIGHT)) {
            if (game.pCount > 0) {
                if (g_handFocus + 1 < (int8_t)game.pCount) g_handFocus++; else g_handFocus = 0;
                sfx_play(SFX_SELECT);
                g_dirty |= DIRTY_HAND | DIRTY_STATUS;
            }
        } else if (input_event(IN_FIRE)) {
            toggle_hand_card();
        } else if (input_event(IN_UP)) {
            g_zone = ZONE_ACTIONS;
            g_actionFocus = 0;
            sfx_play(SFX_SELECT);
            g_dirty |= DIRTY_HAND | DIRTY_ACTION | DIRTY_STATUS;
        }
        break;
    case ZONE_TABLE:
        if (input_event(IN_LEFT)) {
            if (g_tableFocus > 0) g_tableFocus--; else g_tableFocus = (uint8_t)(tc - 1);
            sfx_play(SFX_SELECT);
            g_dirty |= DIRTY_TABLE | DIRTY_STATUS;
        } else if (input_event(IN_RIGHT)) {
            g_tableFocus = (uint8_t)((g_tableFocus + 1) % tc);
            sfx_play(SFX_SELECT);
            g_dirty |= DIRTY_TABLE | DIRTY_STATUS;
        } else if (input_event(IN_FIRE)) {
            table_activate();
        } else if (input_event(IN_DOWN)) {
            g_zone = ZONE_ACTIONS;
            g_actionFocus = 0;
            sfx_play(SFX_SELECT);
            g_dirty |= DIRTY_TABLE | DIRTY_ACTION | DIRTY_STATUS;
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
            g_dirty |= DIRTY_HAND | DIRTY_ACTION | DIRTY_STATUS;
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
        if (g_cpuFlashTimer == 0) g_dirty |= DIRTY_TABLE;
    }

    if (screen != SCR_GAME) return;

    game_handle_input();
    if (screen != SCR_GAME) return;     /* an overlay was opened */

    cpu_tick();
    if (screen != SCR_GAME) return;     /* game over triggered */

    game_render_dirty();
}

/* ============================================================
 *  HELP SCREEN
 * ============================================================ */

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

static void help_draw(void)
{
    uint8_t r;
    gfx_clear(COL_BLUE);
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, "HOW TO PLAY", COL_YELLOW, COL_BLUE);
    for (r = 1; r <= 38; r++) gfx_cell(r, 2, line_bot, COL_PURPLE, COL_BLUE);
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
    s_app("/");
    s_appu(HELP_PAGES);
    gfx_text_center(20, sbufA, COL_CYAN, COL_BLUE);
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
    "RESUME", "SAVE GAME", "LOAD GAME", "HOW TO PLAY", "SETTINGS", "QUIT TO TITLE"
};

static void menu_draw(void)
{
    uint8_t i;
    gfx_clear(COL_BLUE);
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, "PAUSED", COL_YELLOW, COL_BLUE);
    for (i = 1; i <= 38; i++) gfx_cell(i, 2, line_bot, COL_PURPLE, COL_BLUE);
    gfx_text_center(4, "THE TABLE WAITS...", COL_CYAN, COL_BLUE);

    for (i = 0; i < MENU_ITEMS; i++) {
        uint8_t row = (uint8_t)(7 + i * 2);
        uint8_t en = 1;
        uint8_t col;
        if (i == 2) en = save_exists ? 1 : 0;
        if (i == 1) en = (game.turn == TURN_HUMAN && game.lastWinner == WIN_NONE) ? 1 : 0;
        col = en ? COL_CYAN : COL_GREY;
        if (i == m_sel) {
            uint8_t k;
            for (k = 0; k < 22; k++) gfx_cell_zero((uint8_t)(9 + k), row, COL_BLACK, COL_YELLOW);
            gfx_cell(9, row, font_glyphs[63 + CH_RARR], COL_BLACK, COL_YELLOW);
            gfx_text_off(11, row, menu_labels[i], COL_BLACK, COL_YELLOW, GFX_TEXT_C6);
        } else {
            gfx_text_off(11, row, menu_labels[i], col, COL_BLUE, GFX_TEXT_C6);
        }
    }
    /* message / hint row */
    gfx_bar(1, 21, 38, 1, COL_BLUE, COL_BLUE);
    if (m_msg[0]) gfx_text_center(21, m_msg, m_msgColor, COL_BLUE);
    else gfx_text_center(21, "", COL_YELLOW, COL_BLUE);
    for (i = 1; i <= 38; i++) gfx_cell(i, 22, line_top, COL_PURPLE, COL_BLUE);
    gfx_text_center(23, "FIRE: SELECT   DEL / RUN-STOP: RESUME", COL_LTGREY, COL_BLUE);
}

static void ui_enter_menu(void)
{
    screen = SCR_MENU;
    return_scr = SCR_GAME;
    m_sel = 0;
    m_msg[0] = 0;
    m_msgColor = COL_YELLOW;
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
            m_set_msg("NO SAVED GAME ON DISK", COL_LTRED);
            sfx_play(SFX_INVALID);
            menu_draw();
        } else {
            m_set_msg("LOADING SAVED GAME...", COL_YELLOW);
            menu_draw();
            if (storage_load_game(&game, (uint16_t)sizeof(GameState)) && game_state_valid(&game)) {
                sfx_play(SFX_MELD);
                ui_enter_game_loaded();
            } else {
                m_set_msg("CANNOT LOAD SAVED GAME", COL_LTRED);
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
        if (m_msg[0]) m_msg[0] = 0;
        sfx_play(SFX_SELECT);
        menu_draw();
    } else if (input_event(IN_DOWN)) {
        m_sel = (uint8_t)((m_sel + 1) % MENU_ITEMS);
        if (m_msg[0]) m_msg[0] = 0;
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
    if (return_scr == SCR_MENU) {
        screen = SCR_MENU;
        return_scr = SCR_GAME;
        m_msg[0] = 0;
        menu_draw();
        input_flush();
    } else if (return_scr == SCR_TITLE) {
        screen = SCR_TITLE;
        input_flush();
        title_draw_backdrop();
    } else {
        screen = SCR_GAME;
        g_dirty |= DIRTY_ALL;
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
    gfx_clear(COL_BLUE);
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, "SETTINGS", COL_YELLOW, COL_BLUE);
    for (i = 1; i <= 38; i++) gfx_cell(i, 2, line_bot, COL_PURPLE, COL_BLUE);
    gfx_text_center(4, "CHANGES SAVE TO DISK AUTOMATICALLY", COL_CYAN, COL_BLUE);

    for (i = 0; i < SET_ITEMS; i++) {
        uint8_t row = (uint8_t)(7 + i * 2);
        s_reset();
        if (i == 0) { s_app("SOUND FX:  "); s_app(cfg.sfx_on ? "ON" : "OFF"); }
        else if (i == 1) { s_app("MUSIC:     "); s_app(cfg.music_on ? "ON" : "OFF"); }
        else if (i == 2) { s_app("TABLE:     "); s_app(cfg.table_color ? "BLUE" : "GREEN"); }
        else { s_app("BACK"); }
        if (i == s_sel) {
            uint8_t k;
            for (k = 0; k < 22; k++) gfx_cell_zero((uint8_t)(9 + k), row, COL_BLACK, COL_YELLOW);
            gfx_cell(9, row, font_glyphs[63 + CH_RARR], COL_BLACK, COL_YELLOW);
            gfx_text_off(11, row, sbufA, COL_BLACK, COL_YELLOW, GFX_TEXT_C6);
        } else {
            gfx_text_off(11, row, sbufA, COL_CYAN, COL_BLUE, GFX_TEXT_C6);
        }
    }
    for (i = 1; i <= 38; i++) gfx_cell(i, 21, line_top, COL_PURPLE, COL_BLUE);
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
    storage_save_settings();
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
    gfx_clear(COL_BLUE);
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, "HALL OF FAME", COL_YELLOW, COL_BLUE);
    for (i = 1; i <= 38; i++) gfx_cell(i, 2, line_bot, COL_PURPLE, COL_BLUE);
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
        gfx_text(4, row, sbufA, (i == 0) ? COL_YELLOW : COL_WHITE, COL_BLUE);
        gfx_text(16, row, diff_names[e->difficulty <= 2 ? e->difficulty : 1], COL_CYAN, COL_BLUE);
        s_reset();
        s_app("R");
        s_appu(e->rounds);
        gfx_text(24, row, sbufA, COL_LTBLUE, COL_BLUE);
        gfx_text(31, row, e->won ? "WIN" : "LOSS", e->won ? COL_LTGREEN : COL_LTRED, COL_BLUE);
    }
    for (i = 1; i <= 38; i++) gfx_cell(i, 21, line_top, COL_PURPLE, COL_BLUE);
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
    uint8_t i;
    gfx_clear(COL_BLUE);
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, "INPUT DIAGNOSTIC", COL_YELLOW, COL_BLUE);
    for (i = 1; i <= 38; i++) gfx_cell(i, 2, line_bot, COL_PURPLE, COL_BLUE);
    gfx_text_center(3, "JOYSTICK / GAMEPAD ON PORT 2 - LIVE", COL_CYAN, COL_BLUE);
}

static void diag_draw_dynamic(void)
{
    uint8_t j = input_joy_raw;
    uint8_t up = (j & 0x01) == 0;
    uint8_t dn = (j & 0x02) == 0;
    uint8_t lf = (j & 0x04) == 0;
    uint8_t rt = (j & 0x08) == 0;
    uint8_t fr = (j & 0x10) == 0;
    uint8_t i;

    diag_indicator(3, 5, "UP", up);
    diag_indicator(13, 5, "DOWN", dn);
    diag_indicator(25, 5, "LEFT", lf);
    diag_indicator(3, 6, "RIGHT", rt);
    diag_indicator(13, 6, "FIRE", fr);

    s_reset();
    s_app("RAW PORT A $DC00: ");
    s_apphex((uint8_t)(0xE0 | (j >> 4)));
    s_apphex(j);
    s_app("  SENSE: ");
    s_apphex((uint8_t)(0xF0 | (j >> 4)));
    s_apphex(j);
    gfx_text(3, 8, sbufA, COL_WHITE, COL_BLUE);

    gfx_text(4, 10, "KEYBOARD / JOYSTICK ACTIONS:", COL_CYAN, COL_BLUE);
    /* show logical held states as compact indicator letters */
    s_reset();
    if (input_held[IN_UP]) s_app("UP ");
    if (input_held[IN_DOWN]) s_app("DOWN ");
    if (input_held[IN_LEFT]) s_app("LEFT ");
    if (input_held[IN_RIGHT]) s_app("RIGHT ");
    if (input_held[IN_FIRE]) s_app("FIRE ");
    if (input_held[IN_DRAW]) s_app("D ");
    if (input_held[IN_TAKE]) s_app("P ");
    if (input_held[IN_MELD]) s_app("M ");
    if (input_held[IN_DISCARD]) s_app("X ");
    if (input_held[IN_JOLLY]) s_app("J ");
    if (input_held[IN_UNDO]) s_app("U ");
    if (input_held[IN_SORT]) s_app("S ");
    if (input_held[IN_HELP]) s_app("HELP ");
    if (input_held[IN_MENU]) s_app("MENU ");
    if (input_held[IN_CANCEL]) s_app("DEL ");
    if (s_len() == 0) s_app("(NONE)");
    gfx_bar(4, 11, 32, 1, COL_BLACK, COL_BLACK);
    gfx_text(4, 11, sbufA, COL_YELLOW, COL_BLACK);

    gfx_text(4, 14, "MOVE THE STICK AND PRESS BUTTONS.", COL_LTBLUE, COL_BLUE);
    gfx_text(4, 15, "KEYBOARD KEYS ARE TESTED TOO.", COL_LTBLUE, COL_BLUE);
    gfx_text(3, 17, "XBOX PAD NEEDS A USB-TO-DB9 BRIDGE", COL_LTGREY, COL_BLUE);
    gfx_text(3, 18, "(MOUSTER CLASS) ON PORT 2.", COL_LTGREY, COL_BLUE);
    gfx_text(3, 19, "ANY DB9 PAD OR THE KEYBOARD WORKS.", COL_LTGREY, COL_BLUE);

    /* keyboard columns hex dump (8 bytes) */
    s_reset();
    s_app("KEY MATRIX:");
    for (i = 0; i < 8; i++) {
        s_app(" ");
        s_apphex(input_key_cols[i]);
    }
    gfx_text(3, 21, sbufA, COL_LTGREY, COL_BLUE);

    for (i = 1; i <= 38; i++) gfx_cell(i, 22, line_top, COL_PURPLE, COL_BLUE);
    gfx_text_center(23, "RUN/STOP OR DEL: BACK", COL_LTGREY, COL_BLUE);
}

static void ui_enter_diag(void)
{
    return_scr = SCR_TITLE;
    screen = SCR_DIAG;
    sprites_off();
    diag_draw_static();
    diag_draw_dynamic();
    input_flush();
}

static void diag_frame(void)
{
    if (input_event(IN_CANCEL) || input_event(IN_MENU)) {
        ui_leave_overlay();
        return;
    }
    diag_draw_dynamic();
}

/* ============================================================
 *  ROUND OVER / MATCH OVER SCREEN
 * ============================================================ */

static void over_draw(void)
{
    uint8_t i;
    gfx_clear(COL_BLUE);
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
        s_app(" CARDS LEFT.");
        gfx_text_center(8, sbufA, COL_LTBLUE, COL_BLUE);
        s_reset();
        s_app("SCORE  +");
        s_appu((uint8_t)(-over_score));
        gfx_text_center(9, sbufA, COL_YELLOW, COL_BLUE);
    } else {
        s_reset();
        s_app("YOU HAD ");
        s_appu((uint8_t)(-over_score));
        s_app(" CARDS LEFT.");
        gfx_text_center(8, sbufA, COL_LTBLUE, COL_BLUE);
        s_reset();
        s_app("SCORE  ");
        s_appi(over_score);
        gfx_text_center(9, sbufA, COL_LTRED, COL_BLUE);
    }
    s_reset();
    s_app("ROUNDS PLAYED: ");
    s_appu(over_rounds);
    s_app("   LEVEL: ");
    s_app(diff_names[cfg.difficulty]);
    gfx_text_center(11, sbufA, COL_LTBLUE, COL_BLUE);

    if (over_rank > 0) {
        s_reset();
        s_app("NEW HIGH SCORE!  RANK #");
        s_appu(over_rank);
        gfx_text_center(13, sbufA, COL_LTGREEN, COL_BLUE);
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
        gfx_text_off(7, 16, "PLAY AGAIN", fg0, bg0, GFX_TEXT_C6);
        for (k = 0; k < 14; k++) gfx_cell_zero((uint8_t)(21 + k), 16, COL_BLACK, bg1);
        gfx_text_off(22, 16, "MAIN MENU", fg1, bg1, GFX_TEXT_C6);
    }
    for (i = 1; i <= 38; i++) gfx_cell(i, 21, line_top, COL_PURPLE, COL_BLUE);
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
        if (over_sel == 0) game_start_new();
        else ui_enter_title();
    } else if (input_event(IN_CANCEL) || input_event(IN_MENU)) {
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
    g_msg[0] = 0;
    g_msgTimer = 0;
    g_cpuState = 0;
    g_cpuTimer = 0;
    g_cpuFlashTimer = 0;
    music_start();
    ui_enter_title();
}

void ui_frame(void)
{
    switch (screen) {
    case SCR_TITLE: title_frame(); break;
    case SCR_GAME: game_frame(); break;
    case SCR_HELP: help_frame(); break;
    case SCR_MENU: menu_frame(); break;
    case SCR_SETTINGS: settings_frame(); break;
    case SCR_HOF: hof_frame(); break;
    case SCR_DIAG: diag_frame(); break;
    case SCR_OVER: over_frame(); break;
    default: break;
    }
}

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 16 || SCRIPT_STEP == 17)
/* test-build-only hook used by tests/vice/script_main.c (never compiled into
 * the shipped PRG): inspect the current screen */
uint8_t ui_hook_screen(void)
{
    return screen;
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 11 || SCRIPT_STEP == 12)
void ui_hook_game_over(uint8_t won, int8_t score)
{
    game.lastWinner = won ? WIN_HUMAN : WIN_CPU;
    game.lastScore = score;
    handle_game_over(game.lastWinner);
}
#endif

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 13 || SCRIPT_STEP == 14)
static void hook_card(Card *c, uint8_t id)
{
    c->id = id;
    c->rep = NO_REP;
}

static void hook_add_meld(uint8_t len, uint8_t a, uint8_t b, uint8_t c)
{
    uint8_t m = game.meldCount++;
    game.meldLen[m] = len;
    hook_card(&game.melds[m][0], a);
    hook_card(&game.melds[m][1], b);
    hook_card(&game.melds[m][2], c);
}

/* crafted mid-game position for testing the melding UI with real inputs:
 * round 3, human action phase, unopened; hand has the pure run 9-10-J-Q-K of
 * clubs (49 pts, opens), 8 of clubs (adds to the table set of 8s) and 6 of
 * hearts (swaps the joker in the table run 5-joker-7 of hearts). */
void ui_hook_meld_demo(uint8_t opened)
{
    static const uint8_t hand[13] = { 4, 45, 46, 47, 48, 49, 50, 26, 14, 15, 35, 23, 0 };
    uint8_t i;

    memset(&game, 0, sizeof(game));
    game.turn = TURN_HUMAN;
    game.phase = PHASE_ACTION;
    game.round = 3;
    game.difficulty = cfg.difficulty;
    game.drawnFromDiscardId = NO_CARD;
    game.drawnCardId = NO_CARD;
    game.lastDiscardId = NO_CARD;
    game.cpuDrawnId = NO_CARD;
    game.cpuDiscardId = NO_CARD;
    game.lastWinner = WIN_NONE;
    game.hasOpenedCpu = true;
    game.hasOpenedHuman = opened ? true : false;
    game.hasPureHuman = opened ? true : false;

    for (i = 0; i < 13; i++) hook_card(&game.pHand[game.pCount++], hand[i]);

    /* table: meld 0 = set 8-8-8, meld 1 = run 5 - joker(6) - 7 of hearts */
    hook_add_meld(3, 6, 19, 32);
    hook_add_meld(3, 3, 52, 5);
    game.melds[1][1].rep = 4;          /* joker stands in for 6 of hearts (code 4) */

    hook_card(&game.discard[game.discardLen++], 42);
    game.lastDiscardId = 42;

    for (i = 0; i < 12; i++) hook_card(&game.cHand[game.cCount++], (uint8_t)(54 + i));
    for (i = 66; i < 108; i++) hook_card(&game.deck[game.deckLen++], (uint8_t)i);

    table_color = cfg.table_color;
    screen = SCR_GAME;
    g_cpuState = 0;
    g_cpuTimer = 0;
    g_cpuFlashTimer = 0;
    g_cpuFlashBase = 0;
    g_zone = ZONE_HAND;
    g_handFocus = 0;
    g_tableFocus = 0;
    g_actionFocus = 0;
    sel_clear();
    g_msg[0] = 0;
    g_msgTimer = 0;
    g_dirty = DIRTY_ALL;
    input_flush();
    game_render_dirty();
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
    game.phase = PHASE_DRAW;
    game.round = 3;
    game.difficulty = DIFF_HARD;
    game.hasOpenedHuman = true;
    game.drawnFromDiscardId = NO_CARD;
    game.drawnCardId = NO_CARD;
    game.lastDiscardId = 20;
    game.cpuDrawnId = NO_CARD;
    game.cpuDiscardId = NO_CARD;
    for (i = 0; i < 12; i++) {
        game.cHand[game.cCount].id = ch[i];
        game.cHand[game.cCount++].rep = NO_REP;
    }
    game.deck[0].id = 2; game.deck[0].rep = NO_REP; game.deckLen = 1;
    game.discard[0].id = 20; game.discard[0].rep = NO_REP; game.discardLen = 1;
    table_color = cfg.table_color;
    screen = SCR_GAME;
    g_zone = ZONE_NONE;
    g_handFocus = 0; g_tableFocus = 0; g_actionFocus = 0;
    g_cpuState = 0; g_cpuTimer = 0; g_cpuFlashTimer = 0; g_cpuFlashBase = 0;
    g_msg[0] = 0; g_msgTimer = 0; g_dirty = DIRTY_ALL;
    sel_clear();
    input_flush();
    game_render_dirty();
}

uint8_t ui_hook_cpu_ai_ok(void)
{
    return (game.turn == TURN_HUMAN && game.round == 4 && game.hasOpenedCpu &&
            game.meldCount == 1 && game.cCount == 7 && game.lastWinner == WIN_NONE) ? 1 : 0;
}
#endif
