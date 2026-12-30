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

/* suit sort key: SUITS.indexOf(): hearts 0, spades 1, diamonds 2, clubs 3, joker -1 */
static int8_t sort_suit_key(const Card *c)
{
    if (card_is_joker(c)) return -1;
    return (int8_t)card_suit(c);
}

uint8_t sort_hand(Card *hand, uint8_t n)
{
    uint8_t i, j, moved = 0;
    for (i = 1; i < n; i++) {
        Card key = hand[i];
        int8_t ks = sort_suit_key(&key);
        uint8_t ko = card_order(&key);
        j = i;
        while (j > 0) {
            int8_t ps = sort_suit_key(&hand[j - 1]);
            uint8_t po = card_order(&hand[j - 1]);
            if (ps < ks || (ps == ks && po <= ko)) break;
            hand[j] = hand[j - 1];
            moved = 1;
            j--;
        }
        hand[j] = key;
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
