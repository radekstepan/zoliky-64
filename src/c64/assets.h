/*
 * assets.h - pixel-art asset declarations (generated data lives in assets_data.c)
 */
#ifndef ZOLIKY_ASSETS_H
#define ZOLIKY_ASSETS_H

#include <stdint.h>

#define FONT_COUNT 80

/* special character codes in UI strings (mapped to glyphs after ASCII 32..95) */
#define CH_TEN    0x01   /* "10" card index */
#define CH_RARR   0x02   /* right arrow   */
#define CH_LARR   0x03   /* left arrow    */
#define CH_UARR   0x04   /* up arrow      */
#define CH_DARR   0x05   /* down arrow    */
#define CH_HEART  0x06
#define CH_DIAM   0x07
#define CH_SPADE  0x08
#define CH_CLUB   0x09
#define CH_STAR   0x0A
#define CH_CHECK  0x0B
#define CH_BULLET 0x0C
#define CH_NOTE   0x0D
#define CH_NOTE2  0x0E
#define CH_BIGDOT 0x0F
#define CH_DOT    0x10

/* frame cell indices (see frame_cells) */
enum {
    FC_TL = 0, FC_T = 1, FC_TR = 2, FC_R = 3,
    FC_B = 4, FC_BR = 5, FC_BL = 6, FC_L = 7
};

extern const uint8_t font_glyphs[FONT_COUNT][8];
extern const uint8_t stock_hdr_cells[4][8]; /* packed 4-cell STOCK header */
extern const uint8_t pip_small[4][8];        /* hearts, spades, diamonds, clubs (7px wide) */
extern const uint8_t pip_bottom[4][8];       /* full-card bottom pip, 1px lower */
extern const uint8_t pip_big[4][4][8];       /* [suit][TL,TR,BL,BR] (title cards) */
extern const uint8_t star_big[4][8];
extern const uint8_t pip_tall[4][2][8];      /* full-card centre pip [suit][top,bottom] */
extern const uint8_t star_tall[2][8];
extern const uint8_t rank_cells[13][8];
extern const uint8_t star_cell[8];
extern const uint8_t expand_nibble[16];
extern const uint8_t frame_cells[8][8];
extern const uint8_t title_corner_cells[4][8];  /* TL, TR, BL, BR (white on blue) */
extern const uint8_t felt_pat[8];
extern const uint8_t back_lat[8];

#endif
