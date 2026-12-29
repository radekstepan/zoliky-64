/*
 * ui_title.c - title screen and menu
 */
#include "ui_internal.h"
#include "gfx.h"
#include "assets.h"
#include "input.h"
#include "sound.h"
#include "storage.h"
#include "cards_render.h"
#include "../game/cards.h"
#include "../game/engine.h"
#include "../game/text.h"

#define T_NEWGAME     0
#define T_DIFFICULTY  1
#define T_CONTINUE    2
#define T_SCORES      3
#define T_HELP        4
#define T_INPUT       5
#define T_SETTINGS    6

#pragma section( ro_gap_mid, 0 )
#pragma data( ro_gap_mid )
static const uint8_t dot_pat[8]    = { 0, 0, 0, 0, 0x04, 0, 0, 0 };
#pragma data( data )

#pragma section( bss_ai, 0, , , bss )
#pragma bss( bss_ai )
static uint8_t t_row, t_col;
#pragma bss( bss )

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

void title_draw_menu(void)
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
                text_reset(&sbuf);
                text_app(&sbuf, txt_diff);
                text_app(&sbuf, diff_names[cfg.difficulty]);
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

void title_draw_backdrop(void)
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

void ui_enter_title(void)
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
            ui_temp_msg(no_save_msg, COL_LTRED);
            sfx_play(SFX_INVALID);
            title_draw_menu();
        } else {
            ui_temp_msg(loading_msg, COL_YELLOW);
            title_draw_menu();
            if (storage_load_game(&game)) {
                ui_enter_game_loaded();
            } else {
                ui_temp_msg(load_fail_msg, COL_LTRED);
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

void ui_title_frame(void)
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
