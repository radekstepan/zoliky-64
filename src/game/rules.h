/*
 * rules.h - meld validation and organisation (port of zoliky-95 src/core/rules.ts)
 */
#ifndef ZOLIKY_RULES_H
#define ZOLIKY_RULES_H

#include "cards.h"

#define MELD_NONE 0
#define MELD_SET  1
#define MELD_RUN  2

typedef struct {
    uint8_t valid;
    uint8_t points;
    uint8_t type;   /* MELD_SET / MELD_RUN */
    uint8_t pure;   /* no jokers */
} MeldInfo;

/* validateMeld(): sets (3-4 same rank, unique suits), runs (3+ consecutive,
 * same suit, A low A-2-3 or high Q-K-A, jokers never adjacent) */
MeldInfo rules_validate(const Card *cards, uint8_t n);

/* organizeMeld(): resolves joker representations and orders cards.
 * Rewrites cards[0..n-1] in place and returns the (unchanged) count.
 * Invalid melds are returned untouched except that joker reps conflicting
 * with real cards are cleared, exactly like zoliky-95. */
uint8_t rules_organize(Card *cards, uint8_t n);

#endif
