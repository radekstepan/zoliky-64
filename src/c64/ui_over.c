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
static const uint8_t conf_col[7] = {
    COL_WHITE, COL_YELLOW, COL_CYAN, COL_RED, COL_PURPLE, COL_LTGREEN, COL_ORANGE
};
#pragma data( data )

/* Falling win-screen confetti uses hardware sprites 1-7 with a shared 4x4
 * block pattern in sprite block $FE ($FF80), leaving sprite 0's arrow alone. */
static void over_confetti_init(void)
{
    volatile uint8_t *pat = (volatile uint8_t *)0xFF80u;
    volatile uint8_t *sptr = (volatile uint8_t *)0xCFF9u;
    volatile uint8_t *xreg = (volatile uint8_t *)0xD002u;
    volatile uint8_t *yreg = (volatile uint8_t *)0xD003u;
    volatile uint8_t *creg = (volatile uint8_t *)0xD028u;
    uint8_t *st = (uint8_t *)tm_msg;
    /* VIC sprite X = 24 is screen pixel 0; 48, 93, ... 318 cover the full
     * width (visible 24..294), with sprites 6-7 in the +256 MSB range. */
    uint8_t x = 48, y = 46, i;
    for (i = 0; i < 4; i++) pat[i * 3] = 0xF0;
    for (i = 0; i < 7; i++) {
        sptr[i] = 0xFE;
        creg[i] = conf_col[i];
        st[i] = y;
        xreg[i * 2] = x;
        yreg[i * 2] = y;
        x = (uint8_t)(x + 45);
        y = (uint8_t)(y + 8);
    }
    *((volatile uint8_t *)0xD010u) = 0xC0;   /* sprites 6-7 x MSB */
    *((volatile uint8_t *)0xD015u) = 0xFE;   /* enable sprites 1-7 */
}

static void over_confetti_step(void)
{
    volatile uint8_t *yreg = (volatile uint8_t *)0xD003u;
    uint8_t *st = (uint8_t *)tm_msg;
    uint8_t i, j = 0, spd = 1;
    for (i = 0; i < 7; i++) {
        uint8_t y = (uint8_t)(st[i] + spd);
        if (y >= 250) y = (uint8_t)(y - 200);
        st[i] = y;
        yreg[j] = y;
        j = (uint8_t)(j + 2);
        spd = (uint8_t)(3 - spd);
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
    if (over_won) over_confetti_init();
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
    gfx_text_center(10, sbuf.data, over_won ? COL_YELLOW : COL_LTRED, COL_BLUE);

    text_reset(&sbuf);
    text_app(&sbuf, "ROUNDS PLAYED: ");
    text_appu(&sbuf, over_rounds);
    text_app(&sbuf, "   LEVEL: ");
    text_app(&sbuf, diff_names[cfg.difficulty]);
    gfx_text_center(12, sbuf.data, COL_LTBLUE, COL_BLUE);

    over_draw_status();
    if (over_rank > 0) {
        text_reset(&sbuf);
        text_app(&sbuf, "NEW HIGH SCORE!  RANK #");
        text_appu(&sbuf, over_rank);
        gfx_text_center(14, sbuf.data, COL_LTGREEN, COL_BLUE);
    } else if (over_won) {
        gfx_text_center(14, "WELL PLAYED!", COL_LTGREEN, COL_BLUE);
    } else {
        gfx_text_center(14, "BETTER LUCK NEXT GAME!", COL_LTGREY, COL_BLUE);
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
    over_confetti_step();
    if (input_event(IN_LEFT) || input_event(IN_RIGHT)) {
        over_sel = (uint8_t)(1 - over_sel);
        sfx_play(SFX_SELECT);
        over_draw_choice();
    } else if (input_event(IN_FIRE)) {
        storage_flush_settings();
        if (over_sel == 0) { sprites_off(); game_start_new(); }
        else ui_enter_title();
    } else if (input_event(IN_CANCEL) || input_event(IN_MENU)) {
        storage_flush_settings();
        ui_enter_title();
    }
}
