/*
 * ui_over.c - round-over screen
 */
#include "ui_internal.h"
#include "gfx.h"
#include "assets.h"
#include "input.h"
#include "sound.h"
#include "storage.h"
#include "../game/text.h"

#pragma section( bss_ai, 0, , , bss )
#pragma bss( bss_ai )
static uint8_t over_sel;
uint8_t over_won;
int8_t  over_score;
uint16_t over_rounds;
uint8_t over_rank;
#pragma bss( bss )

#pragma data( data )
/* win-screen confetti: six 2x2 pieces per selected cell; each entry is a
 * column byte followed by a byte holding the row (high 5 bits) and colour */
static const uint8_t conf_pat[8] = {
    0xCC, 0xCC, 0x33, 0x33, 0x00, 0x00, 0xC3, 0xC3
};
static const uint8_t conf_pos[32] = {
    0x04, 0x0F, 0x1F, 0x0B, 0x0A, 0x19, 0x1B, 0x1A,
    0x02, 0x35, 0x20, 0x37, 0x12, 0x3B, 0x06, 0x52,
    0x23, 0x51, 0x15, 0x67, 0x0A, 0x74, 0x25, 0x73,
    0x1A, 0x7A, 0x16, 0x9D, 0x24, 0xA7, 0x0B, 0xB1,
};
#pragma data( data )

static void over_confetti(void)
{
    uint8_t i;
    for (i = 0; i < 32; i += 2) {
        uint8_t b = conf_pos[i + 1];
        gfx_cell(conf_pos[i], (uint8_t)(b >> 3), conf_pat, (uint8_t)(b & 7), COL_BLUE);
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

void over_draw_status(void)
{
    disk_status_row(18);
}

static void over_draw_choice(void)
{
    uint8_t k;
    uint8_t bg0 = (over_sel == 0) ? COL_YELLOW : COL_BLUE;
    uint8_t fg0 = (over_sel == 0) ? COL_BLACK : COL_CYAN;
    uint8_t bg1 = (over_sel == 1) ? COL_YELLOW : COL_BLUE;
    uint8_t fg1 = (over_sel == 1) ? COL_BLACK : COL_CYAN;
    for (k = 0; k < 14; k++) {
        gfx_cell_zero((uint8_t)(6 + k), 16, COL_BLACK, bg0);
        gfx_cell_zero((uint8_t)(21 + k), 16, COL_BLACK, bg1);
    }
    gfx_text_c6(7, 16, "PLAY AGAIN", fg0, bg0);
    gfx_text_c6(22, 16, "MAIN MENU", fg1, bg1);
}

void over_draw(void)
{
    int8_t sc;

    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    if (over_won) over_confetti();
    gfx_text_center(2, over_won ? "ROUND COMPLETE" : "ROUND OVER", COL_CYAN, COL_BLUE);

    if (over_won) {
        big_text(12, 4, "YOU WIN!", COL_WHITE, COL_YELLOW, COL_BLUE);
    } else {
        big_text(9, 4, "CPU WINS!", COL_CYAN, COL_LTBLUE, COL_BLUE);
    }

    text_reset(&sbuf);
    text_app(&sbuf, over_won ? "CPU HAD " : "YOU HAD ");
    text_appu(&sbuf, (uint8_t)(-over_score));
    text_app(&sbuf, txt_cards_left);
    gfx_text_center(8, sbuf.data, COL_LTBLUE, COL_BLUE);

    sc = over_won ? (int8_t)(-over_score) : over_score;
    text_reset(&sbuf);
    text_app(&sbuf, "SCORE  ");
    text_appi(&sbuf, sc);
    gfx_text_center(9, sbuf.data, over_won ? COL_YELLOW : COL_LTRED, COL_BLUE);

    text_reset(&sbuf);
    text_app(&sbuf, "ROUNDS PLAYED: ");
    text_appu(&sbuf, over_rounds);
    text_app(&sbuf, "   LEVEL: ");
    text_app(&sbuf, diff_names[cfg.difficulty]);
    gfx_text_center(11, sbuf.data, COL_LTBLUE, COL_BLUE);

    over_draw_status();
    if (over_rank > 0) {
        text_reset(&sbuf);
        text_app(&sbuf, "NEW HIGH SCORE!  RANK #");
        text_appu(&sbuf, over_rank);
        gfx_text_center(13, sbuf.data, COL_LTGREEN, COL_BLUE);
    } else if (over_won) {
        gfx_text_center(13, "WELL PLAYED!", COL_LTGREEN, COL_BLUE);
    } else {
        gfx_text_center(13, "BETTER LUCK NEXT GAME!", COL_LTGREY, COL_BLUE);
    }

    over_draw_choice();
    hline(21, line_top);
    gfx_text_center(23, "LEFT/RIGHT: CHOOSE   FIRE: CONFIRM", COL_LTGREY, COL_BLUE);
}

void ui_enter_over(void)
{
    screen = SCR_OVER;
    over_sel = 0;
    music_stop();
    sprites_off();
    over_draw();
    input_flush();
}

void ui_over_frame(void)
{
    if (input_event(IN_LEFT) || input_event(IN_RIGHT)) {
        over_sel = (uint8_t)(1 - over_sel);
        sfx_play(SFX_SELECT);
        over_draw_choice();
    } else if (input_event(IN_FIRE)) {
        storage_flush_settings();
        if (over_sel == 0) game_start_new();
        else ui_enter_title();
    } else if (input_event(IN_CANCEL) || input_event(IN_MENU)) {
        storage_flush_settings();
        ui_enter_title();
    }
}
