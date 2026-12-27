#include "gfx.h"
#include "assets.h"
#include <c64/vic.h>
#include <c64/cia.h>

/* VIC bank 3 ($C000-$FFFF): colour matrix $CC00, bitmap $E000 (RAM under the
 * KERNAL ROM, written while $01=$35). The 8000-byte visible bitmap ends at
 * $FF3F; the unused tail $FF40-$FFFF holds the sprite pattern and CPU vectors. */
#define GFX_SCREEN ((volatile uint8_t *)0xCC00u)
#define GFX_BITMAP ((volatile uint8_t *)0xE000u)
#define GFX_SPRITES ((volatile uint8_t *)0xFF40u)
#define GFX_SPR_BLOCK 0xFDu      /* sprite data block number: ($FF40-$C000)/64 */

/* 9-slice box patterns: TL, T, TR, L, C, R, BL, B, BR */
static const uint8_t box_pats[9][8] = {
    { 0xFF, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80 },
    { 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
    { 0xFF, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01 },
    { 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80 },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
    { 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01 },
    { 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0xFF },
    { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF },
    { 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0xFF },
};

/* pointer arrow sprite (24x21, 1bpp) */
static const uint8_t arrow_spr[64] = {
    0x03, 0xFF, 0xC0, 0x03, 0xFF, 0xC0,
    0x01, 0xFF, 0x80, 0x01, 0xFF, 0x80,
    0x00, 0xFF, 0x00, 0x00, 0xFF, 0x00,
    0x00, 0x7E, 0x00, 0x00, 0x3C, 0x00,
    0x00, 0x18, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

void gfx_init(void)
{
    uint16_t i;

    /* VIC bank 3 ($C000-$FFFF): colour matrix $CC00, bitmap $E000.
     * The two VIC bank bits in CIA2 PRA are inverted: 00 = bank 3. */
    cia2.pra = (uint8_t)(cia2.pra & 0xFC);
    vic.memptr = 0x38;                  /* screen at bank+$0C00 ($CC00), bitmap at bank+$2000 ($E000) */
    vic.ctrl1 = 0x3B;                   /* BMM=1, DEN=1, RSEL=1, YSCROLL=3 */
    vic.ctrl2 = 0x08;                   /* CSEL=1, MCM=0, XSCROLL=0 */
    vic.color_border = COL_BLACK;
    vic.color_back = COL_BLACK;
    vic.spr_enable = 0;
    vic.spr_multi = 0;
    vic.spr_expand_x = 0;
    vic.spr_expand_y = 0;

    /* clear bitmap + screen colours */
    for (i = 0; i < 8000; i++) GFX_BITMAP[i] = 0;
    for (i = 0; i < 1000; i++) GFX_SCREEN[i] = 0x00;

    /* all sprite pointers use the shared pattern in the bitmap tail ($FF40) */
    for (i = 0; i < 8; i++) GFX_SCREEN[0x3F8 + i] = GFX_SPR_BLOCK;

    /* default sprites: 0 = pointer, 1 = pointer, 2 = marker */
    gfx_sprite_setup(0, arrow_spr, COL_YELLOW);
    gfx_sprite_setup(1, arrow_spr, COL_CYAN);
    gfx_sprite_setup(2, arrow_spr, COL_LTGREEN);
}

void gfx_wait_frame(void)
{
    /* wait for the vertical blanking start (raster line 0); each call waits
     * at most one PAL frame (the loop body always takes longer than 63 cycles) */
    while (vic.raster != 0) ;
}

void gfx_clear(uint8_t bg)
{
    uint16_t i;
    uint8_t c = (uint8_t)((bg << 4) | (bg & 15));
    for (i = 0; i < 8000; i++) GFX_BITMAP[i] = 0;
    for (i = 0; i < 1000; i++) GFX_SCREEN[i] = c;
}

/* C64 hires bitmap layout: each 8x8 character cell is 8 consecutive bytes.
 * cell (col,row) lives at bitmap offset ((row * 40 + col) * 8). */
#define GFX_CELLPTR(col, row) (GFX_BITMAP + ((((uint16_t)(row) * 40u + (uint16_t)(col)) << 3)))
#define GFX_SCRPTR(col, row)  (GFX_SCREEN + ((uint16_t)(row) * 40u + (uint16_t)(col)))

void gfx_bar(uint8_t col, uint8_t row, uint8_t w, uint8_t h, uint8_t fg, uint8_t bg)
{
    uint8_t cbyte = (uint8_t)((fg << 4) | (bg & 15));
    uint8_t r, c, y;
    for (r = 0; r < h; r++) {
        volatile uint8_t *sp = GFX_SCRPTR(col, (uint8_t)(row + r));
        volatile uint8_t *dp = GFX_CELLPTR(col, (uint8_t)(row + r));
        for (c = 0; c < w; c++) {
            sp[c] = cbyte;
            dp[0] = 0; dp[1] = 0; dp[2] = 0; dp[3] = 0;
            dp[4] = 0; dp[5] = 0; dp[6] = 0; dp[7] = 0;
            dp += 8;
        }
    }
}

void gfx_felt(uint8_t col, uint8_t row, uint8_t w, uint8_t h, uint8_t style)
{
    uint8_t fg = (style == 0) ? COL_GREEN : COL_BLACK;
    uint8_t bg = (style == 0) ? COL_BLACK : COL_BLUE;
    uint8_t cbyte = (uint8_t)((fg << 4) | bg);
    uint8_t r, c;
    for (r = 0; r < h; r++) {
        volatile uint8_t *sp = GFX_SCRPTR(col, (uint8_t)(row + r));
        volatile uint8_t *dp = GFX_CELLPTR(col, (uint8_t)(row + r));
        for (c = 0; c < w; c++) {
            sp[c] = cbyte;
            dp[0] = felt_pat[0]; dp[1] = felt_pat[1]; dp[2] = felt_pat[2]; dp[3] = felt_pat[3];
            dp[4] = felt_pat[4]; dp[5] = felt_pat[5]; dp[6] = felt_pat[6]; dp[7] = felt_pat[7];
            dp += 8;
        }
    }
}

void gfx_cell_color(uint8_t col, uint8_t row, uint8_t fg, uint8_t bg)
{
    *GFX_SCRPTR(col, row) = (uint8_t)((fg << 4) | (bg & 15));
}

void gfx_cell_zero(uint8_t col, uint8_t row, uint8_t fg, uint8_t bg)
{
    volatile uint8_t *d = GFX_CELLPTR(col, row);
    d[0] = 0; d[1] = 0; d[2] = 0; d[3] = 0; d[4] = 0; d[5] = 0; d[6] = 0; d[7] = 0;
    *GFX_SCRPTR(col, row) = (uint8_t)((fg << 4) | (bg & 15));
}

void gfx_cell_solid(uint8_t col, uint8_t row, uint8_t fg, uint8_t bg)
{
    volatile uint8_t *d = GFX_CELLPTR(col, row);
    d[0] = 0xFF; d[1] = 0xFF; d[2] = 0xFF; d[3] = 0xFF; d[4] = 0xFF; d[5] = 0xFF; d[6] = 0xFF; d[7] = 0xFF;
    *GFX_SCRPTR(col, row) = (uint8_t)((fg << 4) | (bg & 15));
}

void gfx_cell(uint8_t col, uint8_t row, const uint8_t *pat, uint8_t fg, uint8_t bg)
{
    volatile uint8_t *d = GFX_CELLPTR(col, row);
    d[0] = pat[0]; d[1] = pat[1]; d[2] = pat[2]; d[3] = pat[3];
    d[4] = pat[4]; d[5] = pat[5]; d[6] = pat[6]; d[7] = pat[7];
    *GFX_SCRPTR(col, row) = (uint8_t)((fg << 4) | (bg & 15));
}

void gfx_cell_packed(uint8_t col, uint8_t row, const uint8_t *pat, uint8_t colbyte)
{
    volatile uint8_t *d = GFX_CELLPTR(col, row);
    d[0] = pat[0]; d[1] = pat[1]; d[2] = pat[2]; d[3] = pat[3];
    d[4] = pat[4]; d[5] = pat[5]; d[6] = pat[6]; d[7] = pat[7];
    *GFX_SCRPTR(col, row) = colbyte;
}

void gfx_box(uint8_t col, uint8_t row, uint8_t w, uint8_t h, uint8_t fill, uint8_t line)
{
    uint8_t i;
    gfx_bar(col, row, w, h, fill, fill);
    for (i = 0; i < w; i++) {
        gfx_cell((uint8_t)(col + i), row, box_pats[i == 0 ? 0 : (i == w - 1 ? 2 : 1)], line, fill);
        gfx_cell((uint8_t)(col + i), (uint8_t)(row + h - 1), box_pats[i == 0 ? 6 : (i == w - 1 ? 8 : 7)], line, fill);
    }
    for (i = 1; i + 1 < h; i++) {
        gfx_cell(col, (uint8_t)(row + i), box_pats[3], line, fill);
        gfx_cell((uint8_t)(col + w - 1), (uint8_t)(row + i), box_pats[5], line, fill);
    }
}

uint8_t gfx_strlen(const char *s)
{
    uint8_t n = 0;
    while (s[n]) n++;
    return n;
}

void gfx_text(uint8_t col, uint8_t row, const char *s, uint8_t fg, uint8_t bg)
{
    uint8_t n = gfx_strlen(s);
    uint8_t cb = (uint8_t)((fg << 4) | (bg & 15));
    uint8_t i, ch;
    volatile uint8_t *sp = GFX_SCRPTR(col, row);
    volatile uint8_t *dp = GFX_CELLPTR(col, row);

    for (i = 0; i < n && (uint8_t)(col + i) < 40; i++) {
        const uint8_t *g;
        ch = (uint8_t)s[i];
        if (ch >= 32) ch = (uint8_t)(ch - 32);
        else ch = (uint8_t)(ch + 63);
        g = font_glyphs[ch];
        sp[i] = cb;
        dp[0] = g[0]; dp[1] = g[1]; dp[2] = g[2]; dp[3] = g[3];
        dp[4] = g[4]; dp[5] = g[5]; dp[6] = g[6]; dp[7] = g[7];
        dp += 8;
    }
}

void gfx_text_center(uint8_t row, const char *s, uint8_t fg, uint8_t bg)
{
    uint8_t n = gfx_strlen(s);
    uint8_t col = (n < 40) ? (uint8_t)((40 - n) >> 1) : 0;
    gfx_text(col, row, s, fg, bg);
}

void gfx_text_off(uint8_t col, uint8_t row, const char *s, uint8_t fg, uint8_t bg, uint8_t flags)
{
    uint8_t n = gfx_strlen(s);
    uint8_t cb = (uint8_t)((fg << 4) | (bg & 15));
    uint8_t i, ch, k;
    volatile uint8_t *sp = GFX_SCRPTR(col, row);
    volatile uint8_t *dp = GFX_CELLPTR(col, row);

    for (i = 0; i < n && (uint8_t)(col + i) < 40; i++) {
        const uint8_t *g;
        ch = (uint8_t)s[i];
        if (ch >= 32) ch = (uint8_t)(ch - 32);
        else ch = (uint8_t)(ch + 63);
        g = font_glyphs[ch];
        sp[i] = cb;
        for (k = 0; k < 8; k++) {
            uint8_t v;
            if (flags & GFX_TEXT_C6) {
                v = (k == 0 || k == 7) ? 0 : g[(k == 6) ? 6 : (uint8_t)(k - 1)];
            } else {
                v = g[k];
            }
            if (flags & GFX_TEXT_R1) v = (uint8_t)(v >> 1);
            dp[k] = v;
        }
        dp += 8;
    }
}

void gfx_text_center_off(uint8_t row, const char *s, uint8_t fg, uint8_t bg, uint8_t flags)
{
    uint8_t n = gfx_strlen(s);
    uint8_t col = (n < 40) ? (uint8_t)((40 - n) >> 1) : 0;
    gfx_text_off(col, row, s, fg, bg, flags);
}

void gfx_text_right(uint8_t right_col, uint8_t row, const char *s, uint8_t fg, uint8_t bg)
{
    uint8_t n = gfx_strlen(s);
    uint8_t col = (n <= right_col + 1) ? (uint8_t)(right_col + 1 - n) : 0;
    gfx_text(col, row, s, fg, bg);
}

void gfx_sprite_setup(uint8_t i, const uint8_t *pat64, uint8_t color)
{
    volatile uint8_t *d = GFX_SPRITES;
    uint8_t k;
    for (k = 0; k < 64; k++) d[k] = pat64[k];
    GFX_SCREEN[0x3F8 + i] = GFX_SPR_BLOCK;
    vic.spr_color[i] = color;
}

void gfx_sprite_show(uint8_t i, int16_t x, uint8_t y)
{
    if (x < 0) x = 0;
    vic.spr_pos[i].x = (uint8_t)(x & 0xFF);
    vic.spr_pos[i].y = y;
    if (x & 0x100) vic.spr_msbx |= (uint8_t)(1 << i);
    else vic.spr_msbx &= (uint8_t)~(1 << i);
    vic.spr_enable |= (uint8_t)(1 << i);
}

void gfx_sprite_hide(uint8_t i)
{
    vic.spr_enable &= (uint8_t)~(1 << i);
}
