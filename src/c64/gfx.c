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

/* cell index = row * 40 + col; screen = $CC00 + idx, bitmap = $E000 + idx * 8 */
#define CELL_IDX(col, row) ((uint16_t)((uint16_t)(col) + (uint16_t)(row) * 40u))
#define BITMAP_IDX(idx)    ((uint16_t)((uint16_t)(idx) << 3))

void gfx_bar(uint8_t col, uint8_t row, uint8_t w, uint8_t h, uint8_t fg, uint8_t bg)
{
    uint16_t idx = CELL_IDX(col, row);
    volatile uint8_t *rowsp = GFX_SCREEN + idx;
    volatile uint8_t *rowbp = GFX_BITMAP + BITMAP_IDX(idx);
    volatile uint8_t *sp;
    volatile uint8_t *bp;
    uint8_t cb = (uint8_t)((fg << 4) | (bg & 15));
    __asm volatile {
        lda w
        beq gb_done
        lda h
        beq gb_done
    gb_row:
        lda rowsp
        sta sp
        lda rowsp+1
        sta sp+1
        lda rowbp
        sta bp
        lda rowbp+1
        sta bp+1
        ldx w
    gb_cell:
        ldy #0
        lda cb
        sta (sp),y
        lda #0
        sta (bp),y
        iny
        sta (bp),y
        iny
        sta (bp),y
        iny
        sta (bp),y
        iny
        sta (bp),y
        iny
        sta (bp),y
        iny
        sta (bp),y
        iny
        sta (bp),y
        inc sp
        bne gb_sp_ok
        inc sp+1
    gb_sp_ok:
        clc
        lda bp
        adc #8
        sta bp
        bcc gb_bp_ok
        inc bp+1
    gb_bp_ok:
        dex
        bne gb_cell
        lda rowsp
        clc
        adc #40
        sta rowsp
        bcc gb_rsp_ok
        inc rowsp+1
    gb_rsp_ok:
        lda rowbp
        clc
        adc #$40
        sta rowbp
        lda rowbp+1
        adc #1
        sta rowbp+1
        dec h
        bne gb_row
    gb_done:
    }
    (void)sp; (void)bp;
}

void gfx_felt(uint8_t col, uint8_t row, uint8_t w, uint8_t h, uint8_t style)
{
    uint16_t idx = CELL_IDX(col, row);
    uint8_t fg = (style == 0) ? COL_GREEN : COL_BLACK;
    uint8_t bg = (style == 0) ? COL_BLACK : COL_BLUE;
    volatile uint8_t *rowsp = GFX_SCREEN + idx;
    volatile uint8_t *rowbp = GFX_BITMAP + BITMAP_IDX(idx);
    volatile uint8_t *sp;
    volatile uint8_t *bp;
    uint8_t cb = (uint8_t)((fg << 4) | bg);
    __asm volatile {
        lda w
        beq gf_done
        lda h
        beq gf_done
    gf_row:
        lda rowsp
        sta sp
        lda rowsp+1
        sta sp+1
        lda rowbp
        sta bp
        lda rowbp+1
        sta bp+1
        ldx w
    gf_cell:
        ldy #0
        lda cb
        sta (sp),y
        lda #$80
        sta (bp),y
        iny
        lda #$00
        sta (bp),y
        iny
        lda #$08
        sta (bp),y
        iny
        lda #$00
        sta (bp),y
        iny
        lda #$20
        sta (bp),y
        iny
        lda #$00
        sta (bp),y
        iny
        lda #$01
        sta (bp),y
        iny
        lda #$00
        sta (bp),y
        inc sp
        bne gf_sp_ok
        inc sp+1
    gf_sp_ok:
        clc
        lda bp
        adc #8
        sta bp
        bcc gf_bp_ok
        inc bp+1
    gf_bp_ok:
        dex
        bne gf_cell
        lda rowsp
        clc
        adc #40
        sta rowsp
        bcc gf_rsp_ok
        inc rowsp+1
    gf_rsp_ok:
        lda rowbp
        clc
        adc #$40
        sta rowbp
        lda rowbp+1
        adc #1
        sta rowbp+1
        dec h
        bne gf_row
    gf_done:
    }
    (void)sp; (void)bp;
}

void gfx_cell_zero(uint8_t col, uint8_t row, uint8_t fg, uint8_t bg)
{
    uint16_t idx = CELL_IDX(col, row);
    volatile uint8_t *sp = GFX_SCREEN + idx;
    volatile uint8_t *dp = GFX_BITMAP + BITMAP_IDX(idx);
    uint8_t cb = (uint8_t)((fg << 4) | (bg & 15));
    __asm volatile {
        ldy #0
        lda cb
        sta (sp),y
        lda #0
        sta (dp),y
        iny
        sta (dp),y
        iny
        sta (dp),y
        iny
        sta (dp),y
        iny
        sta (dp),y
        iny
        sta (dp),y
        iny
        sta (dp),y
        iny
        sta (dp),y
    }
    (void)sp; (void)dp;
}

void gfx_cell(uint8_t col, uint8_t row, const uint8_t *pat, uint8_t fg, uint8_t bg)
{
    uint16_t idx = CELL_IDX(col, row);
    volatile uint8_t *sp = GFX_SCREEN + idx;
    volatile uint8_t *dp = GFX_BITMAP + BITMAP_IDX(idx);
    uint8_t cb = (uint8_t)((fg << 4) | (bg & 15));
    __asm volatile {
        ldy #0
        lda (pat),y
        sta (dp),y
        iny
        lda (pat),y
        sta (dp),y
        iny
        lda (pat),y
        sta (dp),y
        iny
        lda (pat),y
        sta (dp),y
        iny
        lda (pat),y
        sta (dp),y
        iny
        lda (pat),y
        sta (dp),y
        iny
        lda (pat),y
        sta (dp),y
        iny
        lda (pat),y
        sta (dp),y
        ldy #0
        lda cb
        sta (sp),y
    }
    (void)sp; (void)dp;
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

/* mode bits: 1 = shift 1px right, 2 = compact 6px glyph */
static __noinline void gfx_text_draw(uint8_t col, uint8_t row, const char *s,
                                     uint8_t fg, uint8_t bg, uint8_t mode)
{
    uint16_t idx = CELL_IDX(col, row);
    volatile uint8_t *sp = GFX_SCREEN + idx;
    volatile uint8_t *dp = GFX_BITMAP + BITMAP_IDX(idx);
    const char *p = s;
    uint8_t cb = (uint8_t)((fg << 4) | (bg & 15));
    uint8_t max = (uint8_t)(40 - col);
    volatile uint8_t *g = (volatile uint8_t *)font_glyphs;
    uint8_t tmp = 0;

    __asm volatile {
    gtx_loop:
        ldy #0
        lda max
        bne gtx_go
        jmp gtx_done
    gtx_go:
        lda (p),y
        bne gtx_ch
        jmp gtx_done
    gtx_ch:
        inc p
        bne gtx_p_ok
        inc p+1
    gtx_p_ok:
        cmp #32
        bcc gtx_spc
        sbc #32
        jmp gtx_map
    gtx_spc:
        adc #63
    gtx_map:
        tax
        asl
        asl
        asl
        sta g
        txa
        lsr
        lsr
        lsr
        lsr
        lsr
        sta tmp
        lda g
        clc
        adc #<font_glyphs
        sta g
        lda tmp
        adc #>font_glyphs
        sta g+1
        ldy #0
        lda cb
        sta (sp),y
        inc sp
        bne gtx_sp_ok
        inc sp+1
    gtx_sp_ok:
        lda mode
        and #2
        beq gtx_try_r1
        jmp gtx_c6
    gtx_try_r1:
        lda mode
        and #1
        beq gtx_norm
        jmp gtx_r1
    gtx_norm:
        lda (g),y
        sta (dp),y
        iny
        lda (g),y
        sta (dp),y
        iny
        lda (g),y
        sta (dp),y
        iny
        lda (g),y
        sta (dp),y
        iny
        lda (g),y
        sta (dp),y
        iny
        lda (g),y
        sta (dp),y
        iny
        lda (g),y
        sta (dp),y
        iny
        lda (g),y
        sta (dp),y
        jmp gtx_adv
    gtx_c6:
        lda mode
        and #1
        beq gtx_c6_plain
        jmp gtx_c6_r1
    gtx_c6_plain:
        lda #0
        sta (dp),y
        lda (g),y
        iny
        sta (dp),y
        lda (g),y
        iny
        sta (dp),y
        lda (g),y
        iny
        sta (dp),y
        lda (g),y
        iny
        sta (dp),y
        lda (g),y
        iny
        sta (dp),y
        ldy #6
        lda (g),y
        sta (dp),y
        ldy #7
        lda #0
        sta (dp),y
        jmp gtx_adv
    gtx_r1:
        lda (g),y
        lsr
        sta (dp),y
        iny
        lda (g),y
        lsr
        sta (dp),y
        iny
        lda (g),y
        lsr
        sta (dp),y
        iny
        lda (g),y
        lsr
        sta (dp),y
        iny
        lda (g),y
        lsr
        sta (dp),y
        iny
        lda (g),y
        lsr
        sta (dp),y
        iny
        lda (g),y
        lsr
        sta (dp),y
        iny
        lda (g),y
        lsr
        sta (dp),y
        jmp gtx_adv
    gtx_c6_r1:
        lda #0
        sta (dp),y
        lda (g),y
        lsr
        iny
        sta (dp),y
        lda (g),y
        lsr
        iny
        sta (dp),y
        lda (g),y
        lsr
        iny
        sta (dp),y
        lda (g),y
        lsr
        iny
        sta (dp),y
        lda (g),y
        lsr
        iny
        sta (dp),y
        ldy #6
        lda (g),y
        lsr
        sta (dp),y
        ldy #7
        lda #0
        sta (dp),y
    gtx_adv:
        clc
        lda dp
        adc #8
        sta dp
        bcc gtx_dp_ok
        inc dp+1
    gtx_dp_ok:
        dec max
        jmp gtx_loop
    gtx_done:
    }
    (void)sp; (void)dp; (void)p; (void)g; (void)tmp;
}

__noinline void gfx_text(uint8_t col, uint8_t row, const char *s, uint8_t fg, uint8_t bg)
{
    gfx_text_draw(col, row, s, fg, bg, 0);
}

void gfx_text_center(uint8_t row, const char *s, uint8_t fg, uint8_t bg)
{
    uint8_t n = gfx_strlen(s);
    uint8_t col = (n < 40) ? (uint8_t)((40 - n) >> 1) : 0;
    gfx_text(col, row, s, fg, bg);
}

void gfx_text_c6(uint8_t col, uint8_t row, const char *s, uint8_t fg, uint8_t bg)
{
    gfx_text_draw(col, row, s, fg, bg, 2);
}

void gfx_text_c6_r1(uint8_t col, uint8_t row, const char *s, uint8_t fg, uint8_t bg)
{
    gfx_text_draw(col, row, s, fg, bg, 3);
}

void gfx_text_r1(uint8_t col, uint8_t row, const char *s, uint8_t fg, uint8_t bg)
{
    gfx_text_draw(col, row, s, fg, bg, 1);
}

void gfx_text_center_c6(uint8_t row, const char *s, uint8_t fg, uint8_t bg)
{
    uint8_t n = gfx_strlen(s);
    uint8_t col = (n < 40) ? (uint8_t)((40 - n) >> 1) : 0;
    gfx_text_c6(col, row, s, fg, bg);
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
