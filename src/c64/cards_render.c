#include "cards_render.h"
#include "gfx.h"
#include "assets.h"
#include <string.h>

#define GFX_SCREEN ((volatile uint8_t *)0xCC00u)
#define GFX_BITMAP ((volatile uint8_t *)0xE000u)


/* returns font glyph index for a rank 0..12 (2..A) */
static uint8_t rank_glyph(uint8_t r)
{
    if (r == 8) return 64;               /* CH_TEN = 0x01 -> glyph index 63 + 1 */
    if (r < 8) return (uint8_t)(18 + r); /* '2' is ASCII 50 -> index 50 - 32 = 18 */
    switch (r) {                         /* glyph indices: J = 42, Q = 49, K = 43, A = 33 */
    case 9: return 42;
    case 10: return 49;
    case 11: return 43;
    default: return 33;
    }
}

static uint8_t suit_is_red(uint8_t s)
{
    return (s == SUIT_HEARTS || s == SUIT_DIAMONDS) ? 1 : 0;
}

/* blit one 8x8 cell pattern and its packed colour byte to the destination */
static void card_put(volatile uint8_t *dsp, volatile uint8_t *ddp,
                                const uint8_t *cpat, uint8_t ccb)
{
    __asm volatile {
        ldy #0
        lda (cpat),y
        sta (ddp),y
        iny
        lda (cpat),y
        sta (ddp),y
        iny
        lda (cpat),y
        sta (ddp),y
        iny
        lda (cpat),y
        sta (ddp),y
        iny
        lda (cpat),y
        sta (ddp),y
        iny
        lda (cpat),y
        sta (ddp),y
        iny
        lda (cpat),y
        sta (ddp),y
        iny
        lda (cpat),y
        sta (ddp),y
        ldy #0
        lda ccb
        sta (dsp),y
    }
    (void)dsp; (void)ddp; (void)cpat; (void)ccb;
}

/* draw a 4-cell-wide card face; clipL/clipR restrict the painted cell
 * columns (inclusive) and mini selects the shorter 4x4 table meld card. */
static void card_draw_front(uint8_t col, uint8_t row, const Card *c, uint8_t outline,
                            uint8_t visibleCols, uint8_t clipL, uint8_t clipR, uint8_t mini)
{
    uint8_t white, ghost = 0, joker, suit = 0, rank = 0, ink = 0, ink2 = 0;
    uint8_t gy, cx, x0, x1, lastRow = 4;
    uint16_t rowidx;
    const Card *card = c;
    const uint8_t *cpat;
    volatile uint8_t *dsp;
    volatile uint8_t *ddp;
    uint8_t ccb;

    joker = card_is_joker(card);
    if (joker && card->rep != NO_REP) ghost = 1;
    white = ghost ? COL_LTGREY : COL_WHITE;
    if (mini) {
        lastRow = 3;
        visibleCols = CARD_FULL_W;
        clipL = 0;
        clipR = 39;
    }
    if (visibleCols > CARD_FULL_W) visibleCols = CARD_FULL_W;
    if (col > clipR) return;
    x0 = 0;
    x1 = visibleCols;
    if (clipL > col) x0 = (uint8_t)(clipL - col);
    if (clipR < (uint8_t)(col + visibleCols - 1)) x1 = (uint8_t)(clipR - col + 1);
    if (x0 >= x1) return;

    if (joker) {
        ink = ghost ? COL_GREY : COL_PURPLE;
        ink2 = ghost ? COL_GREY : COL_ORANGE;
        /* table meld cards overlap by half a card: draw a ghost joker's
         * represented rank/pip in the visible left half like a natural card,
         * with the second pip filling the right half when it is the last card */
        if (ghost && mini) {
            suit = code_suit(card->rep);
            rank = code_rank(card->rep);
            joker = 0;
        }
    } else {
        suit = card_suit(card);
        rank = card_rank(card);
        ink = suit_is_red(suit) ? COL_RED : COL_BLACK;
    }

    rowidx = (uint16_t)((uint16_t)row * 40u + col);
    for (gy = 0; gy <= lastRow; gy++) {
        dsp = GFX_SCREEN + (uint16_t)(rowidx + x0);
        ddp = GFX_BITMAP + ((uint16_t)(rowidx + x0) << 3);
        for (cx = x0; cx < x1; cx++) {
            if (gy == 0) {
                cpat = (cx == 0) ? frame_cells[FC_TL] : (cx == 3 ? frame_cells[FC_TR] : frame_cells[FC_T]);
                ccb = (uint8_t)((white << 4) | outline);
            } else if (gy == lastRow) {
                cpat = (cx == 0) ? frame_cells[FC_BL] : (cx == 3 ? frame_cells[FC_BR] : frame_cells[FC_B]);
                ccb = (uint8_t)((white << 4) | outline);
            } else if (cx == 0) {
                cpat = frame_cells[FC_L];
                ccb = (uint8_t)((white << 4) | outline);
            } else if (cx == 3) {
                cpat = frame_cells[FC_R];
                ccb = (uint8_t)((white << 4) | outline);
            } else {
                cpat = font_glyphs[0];
                ccb = (uint8_t)((white << 4) | white);
                if (gy == 1 && cx == 1) {
                    if (!joker) cpat = rank_cells[rank];
                    else if (!mini) cpat = star_cell;
                    else cpat = font_glyphs[63 + CH_STAR];
                    ccb = (uint8_t)((ink << 4) | white);
                } else if (gy == 1 && cx == 2) {
                    if (joker) {
                        if (!mini) { cpat = star_tall[0]; ccb = (uint8_t)((ink << 4) | white); }
                        else { cpat = font_glyphs[63 + CH_STAR]; ccb = (uint8_t)((ink2 << 4) | white); }
                    } else if (!mini) {
                        cpat = pip_tall[suit][0];
                        ccb = (uint8_t)((ink << 4) | white);
                    }
                } else if (gy == 2 && cx == 1) {
                    if (joker) {
                        cpat = mini ? font_glyphs[63 + CH_STAR] : star_cell;
                        ccb = (uint8_t)((ink2 << 4) | white);
                    } else {
                        cpat = pip_small[suit];
                        ccb = (uint8_t)((ink << 4) | white);
                    }
                } else if (gy == 2 && cx == 2) {
                    if (joker) {
                        cpat = mini ? font_glyphs[63 + CH_STAR] : star_tall[1];
                        ccb = (uint8_t)(((mini ? ink : ink2) << 4) | white);
                    } else {
                        cpat = mini ? pip_small[suit] : pip_tall[suit][1];
                        ccb = (uint8_t)((ink << 4) | white);
                    }
                } else if (!mini && gy == 3 && cx == 2) {
                    cpat = joker ? font_glyphs[63 + CH_STAR] : pip_bottom[suit];
                    ccb = (uint8_t)(((joker ? ink2 : ink) << 4) | white);
                }
            }
            card_put(dsp, ddp, cpat, ccb);
            dsp++;
            ddp += 8;
        }
        rowidx = (uint16_t)(rowidx + 40u);
    }
}

void card_draw_full_band(uint8_t col, uint8_t row, const Card *c, uint8_t outline,
                         uint8_t visibleCols, uint8_t clipL, uint8_t clipR)
{
    card_draw_front(col, row, c, outline, visibleCols, clipL, clipR, 0);
}

/* draw an 8x9-cell rounded title card frame: white face with a black 1px
 * outline; the four outer corners are rounded white shapes on the blue
 * backdrop (a hires cell only holds two colours, so the corner geometry
 * lives in its own cell). */
static __noinline void title_card_frame(uint8_t col, uint8_t row)
{
    uint8_t x, y;
    for (y = 0; y < 9; y++) {
        for (x = 0; x < 8; x++) {
            const uint8_t *pat;
            uint8_t bg = COL_BLACK;
            if (y == 0 || y == 8) {
                if (x == 0 || x == 7) {
                    pat = title_corner_cells[(uint8_t)((y ? 2 : 0) + (x ? 1 : 0))];
                    bg = COL_BLUE;
                } else pat = frame_cells[(y == 0) ? FC_T : FC_B];
            } else if (x == 0) pat = frame_cells[FC_L];
            else if (x == 7) pat = frame_cells[FC_R];
            else {
                gfx_cell_zero((uint8_t)(col + x), (uint8_t)(row + y), COL_WHITE, COL_WHITE);
                continue;
            }
            gfx_cell((uint8_t)(col + x), (uint8_t)(row + y), pat, COL_WHITE, bg);
        }
    }
}

/* source cell of the 3x3 title-card face (index column + 16x16 centre pip);
 * returns the 8x8 bitmap and packed colour byte, with shift for inset cells. */
static const uint8_t *title_face_pat(const Card *c, uint8_t x, uint8_t y,
                                     uint8_t *colbyte, uint8_t *shift)
{
    uint8_t fg;
    uint8_t joker = card_is_joker(c);
    const uint8_t *pat = font_glyphs[0];
    const uint8_t white = COL_WHITE;
    uint8_t ink, suit = 0, rank = 0;

    *shift = 0;
    if (joker) {
        if (x == 0 && y == 0) { pat = font_glyphs[63 + CH_STAR]; fg = COL_PURPLE; *shift = 1; }
        else if (x == 0 && y == 1) { pat = font_glyphs[63 + CH_STAR]; fg = COL_ORANGE; *shift = 1; }
        else if (y < 2) { pat = star_big[((y ? 2 : 0) + (x == 2 ? 1 : 0))]; fg = COL_PURPLE; }
        else if (x == 1) { pat = font_glyphs[63 + CH_STAR]; fg = COL_ORANGE; }
        else fg = white;
    } else {
        suit = card_suit(c);
        rank = card_rank(c);
        ink = suit_is_red(suit) ? COL_RED : COL_BLACK;
        if (x == 0 && y == 0) { pat = font_glyphs[rank_glyph(rank)]; fg = ink; *shift = 1; }
        else if (x == 0 && y == 1) { pat = pip_small[suit]; fg = ink; *shift = 1; }
        else if (y < 2) { pat = pip_big[suit][((y ? 2 : 0) + (x == 2 ? 1 : 0))]; fg = ink; }
        else if (x == 1) { pat = pip_bottom[suit]; fg = ink; }
        else fg = white;
    }
    *colbyte = (uint8_t)((fg << 4) | white);
    return pat;
}

/* draw a big 8x9-cell title card: rounded 1px frame around the white
 * interior, with the 3x3-cell face (rank, small pip, 16x16 centre pip,
 * bottom pip) pixel-doubled into 6x6 cells inside the frame. */
__noinline void card_draw_full_scaled(uint8_t col, uint8_t row, const Card *c)
{
    uint8_t dx, dy, rr, fx, fy;
    uint8_t pat[8];
    uint8_t colbyte, shift;

    title_card_frame(col, row);

    for (fy = 0; fy < 3; fy++) {
        for (fx = 0; fx < 3; fx++) {
            const uint8_t *srcpat = title_face_pat(c, fx, fy, &colbyte, &shift);
            uint8_t ox = (uint8_t)(1 + fx * 2);
            for (dy = 0; dy < 2; dy++) {
                for (dx = 0; dx < 2; dx++) {
                    for (rr = 0; rr < 8; rr++) {
                        uint8_t src = srcpat[(uint8_t)(dy * 4 + (rr >> 1))];
                        if (shift) src = (uint8_t)(src >> 1);
                        pat[rr] = expand_nibble[(dx == 0) ? (uint8_t)(src >> 4) : (uint8_t)(src & 0x0F)];
                    }
                    gfx_cell((uint8_t)(col + ox + dx),
                             (uint8_t)(row + 2 + fy * 2 + dy), pat,
                             (uint8_t)(colbyte >> 4), (uint8_t)(colbyte & 15));
                }
            }
        }
    }
}

void card_draw_full(uint8_t col, uint8_t row, const Card *c, uint8_t outline, uint8_t visibleCols)
{
    card_draw_full_band(col, row, c, outline, visibleCols, 0, 39);
}

void card_draw_mini(uint8_t col, uint8_t row, const Card *c, uint8_t outline)
{
    card_draw_front(col, row, c, outline, CARD_FULL_W, 0, 39, 1);
}

void card_draw_back(uint8_t col, uint8_t row, uint8_t frame_col)
{
    uint8_t x, y;
    for (y = 0; y < CARD_FULL_H; y++) {
        for (x = 0; x < CARD_FULL_W; x++) {
            const uint8_t *pat;
            uint8_t fg, bg;
            if (y == 0) { pat = frame_cells[x == 0 ? FC_TL : (x == 3 ? FC_TR : FC_T)]; fg = frame_col; bg = COL_BLACK; }
            else if (y == 4) { pat = frame_cells[x == 0 ? FC_BL : (x == 3 ? FC_BR : FC_B)]; fg = frame_col; bg = COL_BLACK; }
            else if (x == 0) { pat = frame_cells[FC_L]; fg = frame_col; bg = COL_BLACK; }
            else if (x == 3) { pat = frame_cells[FC_R]; fg = frame_col; bg = COL_BLACK; }
            else { pat = back_lat; fg = COL_CYAN; bg = COL_BLUE; }
            gfx_cell((uint8_t)(col + x), (uint8_t)(row + y), pat, fg, bg);
        }
    }
}
