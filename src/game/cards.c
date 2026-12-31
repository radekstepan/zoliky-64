#include "cards.h"

#ifdef __C64__
#define CARD_NOINLINE __noinline
#else
#define CARD_NOINLINE
#endif

uint8_t card_code_of_id(uint8_t id)
{
    return id >= 54 ? (uint8_t)(id - 54) : id;
}

bool card_id_is_joker(uint8_t id)
{
    return card_code_of_id(id) >= 52;
}

uint8_t code_suit(uint8_t code)
{
    if (code >= 39) return 3;
    if (code >= 26) return 2;
    if (code >= 13) return 1;
    return 0;
}

uint8_t code_rank(uint8_t code)
{
    uint8_t s = code_suit(code);
    return (uint8_t)(code - s * 13);
}

uint8_t suit_rank_code(uint8_t suit, uint8_t rank)
{
    return (uint8_t)(suit * 13 + rank);
}

CARD_NOINLINE bool card_is_joker(const Card *c)
{
    return card_id_is_joker(c->id);
}

CARD_NOINLINE uint8_t card_suit(const Card *c)
{
    return code_suit(card_code_of_id(c->id));
}

CARD_NOINLINE uint8_t card_rank(const Card *c)
{
    return code_rank(card_code_of_id(c->id));
}

uint8_t card_order(const Card *c)
{
    if (card_is_joker(c)) return 99;
    return card_rank(c);
}

uint8_t card_value(uint8_t id)
{
    uint8_t code = card_code_of_id(id);
    if (code >= 52) return 0;           /* joker: dynamic value handled by meld rules */
    uint8_t r = code_rank(code);
    return r >= 9 ? 10 : (uint8_t)(r + 2);
}

uint8_t rank_value(uint8_t rank, bool ace_low)
{
    if (rank == RANK_ACE) return ace_low ? 1 : 10;
    if (rank >= RANK_JACK) return 10;
    return (uint8_t)(rank + 2);
}

/* Packed sort key: joker 0, natural ((colour-alternating suit + 1) << 4) |
 * rank. Presence masks 0x0B (H,S,C) and 0x0D (H,D,C) swap the one adjacent
 * same-colour pair; 0x0B + (s & 2) selects 0x0B for H/S and 0x0D for D/C. */
static uint8_t sort_key(const Card *c, uint8_t mask)
{
    uint8_t s;
    if (card_is_joker(c)) return 0;
    s = card_suit(c);
    if (mask == (uint8_t)(0x0B + (s & 2))) s ^= 1;
    return (uint8_t)(((s + 1u) << 4) | card_rank(c));
}

/* Stable insertion sort: jokers first, present suits alternate red/black
 * where possible (H-S-D-C normally; H-C-D without spades; S-H-C without
 * diamonds), ranks ascending within each suit. Returns 1 if reordered. */
uint8_t sort_hand(Card *hand, uint8_t n)
{
    uint8_t i, kk, moved = 0, mask = 0;
    Card key, *p, *q;
    for (i = n, p = hand; i > 0; i--, p++) {
        if (!card_is_joker(p))
            mask |= (uint8_t)(1u << card_suit(p));
    }
    for (i = n, p = hand + 1; i > 1; i--, p++) {
        key = *p;
        kk = sort_key(p, mask);
        q = p;
        while (q != hand) {
            if (sort_key(q - 1, mask) <= kk) break;
            *q = *(q - 1);
            moved = 1;
            q--;
        }
        *q = key;
    }
    return moved;
}

void shuffle_cards(Card *cards, uint8_t n)
{
    uint8_t i;
    for (i = (uint8_t)(n - 1); i > 0; i--) {
        uint8_t j = (uint8_t)(rng_next() % (uint8_t)(i + 1));
        Card t = cards[i];
        cards[i] = cards[j];
        cards[j] = t;
    }
}
