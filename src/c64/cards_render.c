#include "cards_render.h"
#include "gfx.h"
#include "assets.h"
#include <string.h>

static uint8_t stamp_pat[25][8];
static uint8_t stamp_col[25];

static void st_cell(uint8_t x, uint8_t y, const uint8_t *pat, uint8_t fg, uint8_t bg)
{
    uint8_t i = (uint8_t)(y * 5 + x);
    for (uint8_t k = 0; k < 8; k++) stamp_pat[i][k] = pat[k];
    stamp_col[i] = (uint8_t)((fg << 4) | (bg & 15));
}

/* like st_cell but the pattern is shifted 1px right (1px left inset) */
static void st_cell_r(uint8_t x, uint8_t y, const uint8_t *pat, uint8_t fg, uint8_t bg)
{
    uint8_t i = (uint8_t)(y * 5 + x);
    for (uint8_t k = 0; k < 8; k++) stamp_pat[i][k] = (uint8_t)(pat[k] >> 1);
    stamp_col[i] = (uint8_t)((fg << 4) | (bg & 15));
}

static void st_zero(uint8_t x, uint8_t y, uint8_t fg, uint8_t bg)
{
    uint8_t i = (uint8_t)(y * 5 + x);
    for (uint8_t k = 0; k < 8; k++) stamp_pat[i][k] = 0;
    stamp_col[i] = (uint8_t)((fg << 4) | (bg & 15));
}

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

/* build the 5x5 full card stamp */
static void build_full(const Card *c, uint8_t outline)
{
    uint8_t white = COL_WHITE;
    uint8_t ghost = 0;
    uint8_t joker = card_is_joker(c);
    uint8_t x, y;

    if (joker && c->rep != NO_REP) ghost = 1;
    if (ghost) white = COL_LTGREY;

    /* frame + white interior: pure border cells keep every side intact,
     * the face lives inside columns 1..3 */
    for (y = 0; y < 5; y++) {
        for (x = 0; x < 5; x++) {
            const uint8_t *pat = 0;
            if (y == 0) pat = frame_cells[x == 0 ? FC_TL : (x == 4 ? FC_TR : FC_T)];
            else if (y == 4) pat = frame_cells[x == 0 ? FC_BL : (x == 4 ? FC_BR : FC_B)];
            else if (x == 0) pat = frame_cells[FC_L];
            else if (x == 4) pat = frame_cells[FC_R];
            if (pat) st_cell(x, y, pat, white, outline);
            else st_zero(x, y, white, white);
        }
    }

    if (joker) {
        uint8_t ink = ghost ? COL_GREY : COL_PURPLE;
        uint8_t ink2 = ghost ? COL_GREY : COL_ORANGE;
        /* corner index has a 1px left inset */
        st_cell_r(1, 1, font_glyphs[63 + CH_STAR], ink, white);
        st_cell_r(1, 2, font_glyphs[63 + CH_STAR], ink2, white);
        st_cell(2, 1, star_big[0], ink, white);
        st_cell(3, 1, star_big[1], ink, white);
        st_cell(2, 2, star_big[2], ink, white);
        st_cell(3, 2, star_big[3], ink, white);
        st_cell(2, 3, font_glyphs[63 + CH_STAR], ink2, white);
        return;
    } else {
        uint8_t suit = card_suit(c);
        uint8_t rank = card_rank(c);
        uint8_t ink = ghost ? COL_GREY : (suit_is_red(suit) ? COL_RED : COL_BLACK);
        /* corner index: 1px left inset; bottom pip: 1px lower so it clears the big pip */
        st_cell_r(1, 1, font_glyphs[rank_glyph(rank)], ink, white);
        st_cell_r(1, 2, pip_small[suit], ink, white);
        st_cell(2, 1, pip_big[suit][0], ink, white);
        st_cell(3, 1, pip_big[suit][1], ink, white);
        st_cell(2, 2, pip_big[suit][2], ink, white);
        st_cell(3, 2, pip_big[suit][3], ink, white);
        st_cell(2, 3, pip_bottom[suit], ink, white);
    }
}

static void blit_cell(uint8_t col, uint8_t row, const uint8_t *pat, uint8_t colbyte)
{
    gfx_cell_packed(col, row, pat, colbyte);
}

void card_draw_full(uint8_t col, uint8_t row, const Card *c, uint8_t outline, uint8_t visibleCols)
{
    uint8_t x, y;
    build_full(c, outline);
    for (y = 0; y < 5; y++) {
        for (x = 0; x < visibleCols && x < 5; x++) {
            uint8_t i = (uint8_t)(y * 5 + x);
            blit_cell((uint8_t)(col + x), (uint8_t)(row + y), stamp_pat[i], stamp_col[i]);
        }
    }
}

/* a 4-bit nibble -> 8-bit byte with every bit doubled (2x pixel scale) */
static uint8_t expand_nibble(uint8_t n)
{
    uint8_t x = (uint8_t)(n & 15);
    x = (uint8_t)((x | (x << 2)) & 0x33);
    x = (uint8_t)((x | (x << 1)) & 0x55);
    return (uint8_t)((x << 1) | x);
}

/* draw an 8x9-cell rounded title card frame: white face with a black 1px
 * outline; the four outer corners are rounded white shapes on the blue
 * backdrop (a hires cell only holds two colours, so the corner geometry
 * lives in its own cell). */
static void title_card_frame(uint8_t col, uint8_t row)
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

/* draw a big 8x9-cell title card: rounded 1px frame around the white
 * interior, with the 3x3-cell face (rank, small pip, 16x16 centre pip,
 * bottom pip) pixel-doubled into 6x6 cells inside the frame. */
void card_draw_full_scaled(uint8_t col, uint8_t row, const Card *c)
{
    uint8_t dx, dy, rr, sx, sy;
    uint8_t pat[8];

    build_full(c, COL_BLACK);

    title_card_frame(col, row);

    for (sy = 1; sy <= 3; sy++) {
        for (sx = 1; sx <= 3; sx++) {
            uint8_t i = (uint8_t)(sy * 5 + sx);
            uint8_t ox = (uint8_t)(1 + (sx - 1) * 2);
            for (dy = 0; dy < 2; dy++) {
                for (dx = 0; dx < 2; dx++) {
                    for (rr = 0; rr < 8; rr++) {
                        uint8_t src = stamp_pat[i][(uint8_t)(dy * 4 + (rr >> 1))];
                        pat[rr] = expand_nibble((dx == 0) ? (uint8_t)(src >> 4)
                                                         : (uint8_t)(src & 0x0F));
                    }
                    gfx_cell_packed((uint8_t)(col + ox + dx),
                                    (uint8_t)(row + sy * 2 + dy), pat, stamp_col[i]);
                }
            }
        }
    }
}

static void cell_r(uint8_t col, uint8_t row, const uint8_t *pat, uint8_t fg, uint8_t bg)
{
    uint8_t s[8];
    for (uint8_t k = 0; k < 8; k++) s[k] = (uint8_t)(pat[k] >> 1);
    gfx_cell(col, row, s, fg, bg);
}

void card_draw_mini(uint8_t col, uint8_t row, const Card *c, uint8_t outline)
{
    uint8_t white = COL_WHITE;
    uint8_t ghost = 0;
    uint8_t joker = card_is_joker(c);
    uint8_t x, y;

    if (joker && c->rep != NO_REP) ghost = 1;
    if (ghost) white = COL_LTGREY;

    for (y = 0; y < 4; y++) {
        for (x = 0; x < 4; x++) {
            const uint8_t *pat = 0;
            if (y == 0) pat = frame_cells[x == 0 ? FC_TL : (x == 3 ? FC_TR : FC_T)];
            else if (y == 3) pat = frame_cells[x == 0 ? FC_BL : (x == 3 ? FC_BR : FC_B)];
            else if (x == 0) pat = frame_cells[FC_L];
            else if (x == 3) pat = frame_cells[FC_R];
            if (pat) gfx_cell((uint8_t)(col + x), (uint8_t)(row + y), pat, white, outline);
            else gfx_cell_zero((uint8_t)(col + x), (uint8_t)(row + y), white, white);
        }
    }

    if (joker) {
        uint8_t ink = ghost ? COL_GREY : COL_PURPLE;
        uint8_t ink2 = ghost ? COL_GREY : COL_ORANGE;
        if (ghost) {
            uint8_t rs = code_suit(c->rep);
            uint8_t rr = code_rank(c->rep);
            cell_r((uint8_t)(col + 1), (uint8_t)(row + 1), font_glyphs[rank_glyph(rr)], COL_GREY, white);
            gfx_cell((uint8_t)(col + 2), (uint8_t)(row + 1), pip_small[rs], COL_GREY, white);
            gfx_cell((uint8_t)(col + 1), (uint8_t)(row + 2), font_glyphs[63 + CH_STAR], ink, white);
            gfx_cell((uint8_t)(col + 2), (uint8_t)(row + 2), font_glyphs[63 + CH_STAR], ink2, white);
        } else {
            gfx_cell((uint8_t)(col + 1), (uint8_t)(row + 1), font_glyphs[63 + CH_STAR], ink, white);
            gfx_cell((uint8_t)(col + 2), (uint8_t)(row + 1), font_glyphs[63 + CH_STAR], ink2, white);
            gfx_cell((uint8_t)(col + 1), (uint8_t)(row + 2), font_glyphs[63 + CH_STAR], ink2, white);
            gfx_cell((uint8_t)(col + 2), (uint8_t)(row + 2), font_glyphs[63 + CH_STAR], ink, white);
        }
        return;
    } else {
        uint8_t suit = card_suit(c);
        uint8_t rank = card_rank(c);
        uint8_t ink = ghost ? COL_GREY : (suit_is_red(suit) ? COL_RED : COL_BLACK);
        cell_r((uint8_t)(col + 1), (uint8_t)(row + 1), font_glyphs[rank_glyph(rank)], ink, white);
        cell_r((uint8_t)(col + 1), (uint8_t)(row + 2), pip_small[suit], ink, white);
        gfx_cell_zero((uint8_t)(col + 2), (uint8_t)(row + 1), white, white);
        gfx_cell((uint8_t)(col + 2), (uint8_t)(row + 2), pip_small[suit], ink, white);
    }
}

void card_draw_back(uint8_t col, uint8_t row)
{
    uint8_t x, y;
    for (y = 0; y < 5; y++) {
        for (x = 0; x < 5; x++) {
            const uint8_t *pat;
            uint8_t fg, bg;
            if (y == 0) { pat = frame_cells[x == 0 ? FC_TL : (x == 4 ? FC_TR : FC_T)]; fg = COL_LTBLUE; bg = COL_BLACK; }
            else if (y == 4) { pat = frame_cells[x == 0 ? FC_BL : (x == 4 ? FC_BR : FC_B)]; fg = COL_LTBLUE; bg = COL_BLACK; }
            else if (x == 0) { pat = frame_cells[FC_L]; fg = COL_LTBLUE; bg = COL_BLACK; }
            else if (x == 4) { pat = frame_cells[FC_R]; fg = COL_LTBLUE; bg = COL_BLACK; }
            else { pat = back_lat; fg = COL_CYAN; bg = COL_BLUE; }
            gfx_cell((uint8_t)(col + x), (uint8_t)(row + y), pat, fg, bg);
        }
    }
}
