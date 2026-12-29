/*
 * ui_art.c - shared screen art primitives for the UI modules
 */
#include "ui_internal.h"
#include "gfx.h"
#include "assets.h"
#include "cards_render.h"

/* shared horizontal rule patterns (data section) */
const uint8_t line_bot[8]   = { 0, 0, 0, 0, 0, 0, 0, 0xFF };
const uint8_t line_top[8]   = { 0xFF, 0, 0, 0, 0, 0, 0, 0 };
const uint8_t line_left[8]  = { 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01 };
const uint8_t line_right[8] = { 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80 };

/* horizontal separator line spanning the play area (cols 1-38) */
void hline(uint8_t row, const uint8_t *pat)
{
    uint8_t i;
    for (i = 1; i <= 38; i++) gfx_cell(i, row, pat, COL_PURPLE, COL_BLUE);
}

/* the arrow sprite is only shown above the focused hand card on the table */
void sprites_off(void)
{
    gfx_sprite_hide(0);
    gfx_sprite_hide(1);
    gfx_sprite_hide(2);
}

/* yellow selection bar with a right arrow and compact label */
void draw_highlight(uint8_t col, uint8_t row, uint8_t w, const char *s)
{
    uint8_t k;
    for (k = 0; k < w; k++)
        gfx_cell_zero((uint8_t)(col + k), row, COL_BLACK, COL_YELLOW);
    gfx_cell(col, row, font_glyphs[63 + CH_RARR], COL_BLACK, COL_YELLOW);
    gfx_text_c6((uint8_t)(col + 2), row, s, COL_BLACK, COL_YELLOW);
}
