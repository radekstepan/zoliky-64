/*
 * cards_render.h - playing card and card-back drawing on the hires bitmap
 */
#ifndef ZOLIKY_CARDS_RENDER_H
#define ZOLIKY_CARDS_RENDER_H

#include "../game/cards.h"

#define CARD_FULL_W 4
#define CARD_FULL_H 5
#define CARD_MINI_W 4
#define CARD_MINI_H 4

/* full card 4x5 cells (32x40 px); visibleCols draws only the left N columns
 * (used for overlapped hand cards); outline = frame colour (black/yellow/cyan) */
void card_draw_full(uint8_t col, uint8_t row, const Card *c, uint8_t outline, uint8_t visibleCols);
void card_draw_full_band(uint8_t col, uint8_t row, const Card *c, uint8_t outline,
                         uint8_t visibleCols, uint8_t clipL, uint8_t clipR);
void card_draw_full_scaled(uint8_t col, uint8_t row, const Card *c);
void card_draw_mini(uint8_t col, uint8_t row, const Card *c, uint8_t outline);
void card_draw_back(uint8_t col, uint8_t row, uint8_t frame_col);

#endif
