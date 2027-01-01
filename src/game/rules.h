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

/* Like rules_validate(), but jokers with a known rep are pinned to that
 * represented card instead of being wildcards. Unset jokers (NO_REP) remain
 * wildcards; every physical joker still counts for pure and the four-joker
 * limit. Additions that would move a pinned joker (multi-joker melds, mixed
 * pinned/unpinned jokers, or long runs where ace high/low can reinterpret)
 * are rejected. */
MeldInfo rules_validate_fixed(const Card *cards, uint8_t n);

/* True when meld contains a joker representing cardId's card code (used as a
 * matching-swap focus target). Kept out of line so the hot UI/engine inlining
 * does not shift the IEC timing code across 6502 page boundaries. */
bool rules_has_swap_target(const Card *meld, uint8_t n, uint8_t cardId);

/* organizeMeld(): resolves joker representations and orders cards.
 * Rewrites cards[0..n-1] in place and returns the (unchanged) count.
 * Invalid melds are returned untouched. */
uint8_t rules_organize(Card *cards, uint8_t n);

#endif
