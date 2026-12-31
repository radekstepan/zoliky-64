/*
 * cards.h - compact card model for Zoliky/64
 *
 * Mechanics are a faithful port of the sibling "zoliky-95" rules engine:
 *   - 2 x standard 52-card decks + 4 jokers = 108 cards
 *   - Card id 0..107; id % 54 gives the card inside one deck
 *     (0..51 natural cards, 52..53 jokers)
 *   - Natural card code = suit * 13 + rank
 *   - Suit order matches zoliky-95 SUITS: hearts, spades, diamonds, clubs
 *   - Rank indices 0..12 = 2,3,4,5,6,7,8,9,10,J,Q,K,A
 *
 * The same code compiles on the C64 (Oscar64) and on the host (unit tests).
 */
#ifndef ZOLIKY_CARDS_H
#define ZOLIKY_CARDS_H

#include <stdint.h>
#include <stdbool.h>

#define NUM_CARDS       108
#define NUM_SUITS       4
#define NUM_RANKS       13
#define NUM_CARD_CODES  52
#define NO_REP          0xFF
#define NO_CARD         0xFF

#define SUIT_HEARTS     0
#define SUIT_SPADES     1
#define SUIT_DIAMONDS   2
#define SUIT_CLUBS      3

#define RANK_TWO        0
#define RANK_TEN        8
#define RANK_JACK       9
#define RANK_QUEEN      10
#define RANK_KING       11
#define RANK_ACE        12

typedef struct {
    uint8_t id;     /* physical card 0..107 */
    uint8_t rep;    /* joker only: represented card code 0..51, or NO_REP */
} Card;

/* --- basic card code helpers (code = 0..53) --- */
uint8_t card_code_of_id(uint8_t id);        /* id % 54 */
bool card_id_is_joker(uint8_t id);
uint8_t code_suit(uint8_t code);            /* 0..51 -> 0..3 */
uint8_t code_rank(uint8_t code);            /* 0..51 -> 0..12 */
uint8_t suit_rank_code(uint8_t suit, uint8_t rank); /* 0..51 */

/* --- card helpers --- */
bool card_is_joker(const Card *c);
uint8_t card_suit(const Card *c);
uint8_t card_rank(const Card *c);
uint8_t card_order(const Card *c);          /* rank index, joker = 99 */
uint8_t card_value(uint8_t id);             /* static value used by discard heuristic */
uint8_t rank_value(uint8_t rank, bool ace_low);

/* Hand sorting: jokers first, present suits alternate red/black where
 * possible (H,S,D,C; H,C,D without spades; S,H,C without diamonds), then rank.
 * Stable; returns nonzero when the hand changed. */
uint8_t sort_hand(Card *hand, uint8_t n);

/* Fisher-Yates shuffle using rng_next() */
void shuffle_cards(Card *cards, uint8_t n);

/* Random byte, implemented by the platform layer (or deterministic host stub) */
uint8_t rng_next(void);
void rng_seed(uint16_t seed);

#endif
