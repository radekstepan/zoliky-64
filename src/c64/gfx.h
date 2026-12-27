/*
 * gfx.h - VIC-II hires bitmap renderer (320x200, 40x25 cells, 2 colours per cell)
 *
 * Memory map (VIC bank 3 = $C000-$FFFF):
 *   $CC00-$CFE7  screen colour matrix (1000 bytes), sprite pointers at $CFF8
 *   $E000-$FF3F  bitmap (8000 bytes, RAM under the KERNAL ROM: write with $01=$35)
 *   $FF40-$FF7F  sprite pattern (unused tail of the bitmap block)
 */
#ifndef ZOLIKY_GFX_H
#define ZOLIKY_GFX_H

#include <stdint.h>
#include <stdbool.h>

enum {
    COL_BLACK = 0, COL_WHITE, COL_RED, COL_CYAN, COL_PURPLE, COL_GREEN, COL_BLUE, COL_YELLOW,
    COL_ORANGE, COL_BROWN, COL_LTRED, COL_DKGREY, COL_GREY, COL_LTGREEN, COL_LTBLUE, COL_LTGREY
};

void gfx_init(void);
void gfx_wait_frame(void);

void gfx_clear(uint8_t bg);
void gfx_bar(uint8_t col, uint8_t row, uint8_t w, uint8_t h, uint8_t fg, uint8_t bg);
void gfx_felt(uint8_t col, uint8_t row, uint8_t w, uint8_t h, uint8_t style);
void gfx_box(uint8_t col, uint8_t row, uint8_t w, uint8_t h, uint8_t fill, uint8_t line);

void gfx_cell_zero(uint8_t col, uint8_t row, uint8_t fg, uint8_t bg);
void gfx_cell_solid(uint8_t col, uint8_t row, uint8_t fg, uint8_t bg);
void gfx_cell(uint8_t col, uint8_t row, const uint8_t *pat, uint8_t fg, uint8_t bg);
void gfx_cell_color(uint8_t col, uint8_t row, uint8_t fg, uint8_t bg);
void gfx_cell_packed(uint8_t col, uint8_t row, const uint8_t *pat, uint8_t colbyte);

uint8_t gfx_strlen(const char *s);
void gfx_text(uint8_t col, uint8_t row, const char *s, uint8_t fg, uint8_t bg);
void gfx_text_center(uint8_t row, const char *s, uint8_t fg, uint8_t bg);
void gfx_text_right(uint8_t right_col, uint8_t row, const char *s, uint8_t fg, uint8_t bg);
/* text rendering options: GFX_TEXT_R1 shifts the glyphs 1px right (left
 * padding); GFX_TEXT_C6 renders a compact 6px-high glyph (font row 5 is
 * dropped) with 1px blank scanlines above and below inside the cell */
#define GFX_TEXT_R1 0x01
#define GFX_TEXT_C6 0x02
void gfx_text_off(uint8_t col, uint8_t row, const char *s, uint8_t fg, uint8_t bg, uint8_t flags);
void gfx_text_center_off(uint8_t row, const char *s, uint8_t fg, uint8_t bg, uint8_t flags);

/* hardware sprites (0..7) */
void gfx_sprite_setup(uint8_t i, const uint8_t *pat64, uint8_t color);
void gfx_sprite_show(uint8_t i, int16_t x, uint8_t y);
void gfx_sprite_hide(uint8_t i);

#endif
