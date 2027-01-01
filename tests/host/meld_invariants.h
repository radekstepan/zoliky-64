/*
 * Shared host-test invariant: a table meld must be rules-valid, ordered
 * canonically and every ghost joker must carry the exact card code shown by
 * its position (same suit as a run, same rank/suit slot for a set). It also
 * checks that the displayed card values sum to rules_validate().points.
 */
#ifndef ZOLIKY_TEST_MELD_INVARIANTS_H
#define ZOLIKY_TEST_MELD_INVARIANTS_H

#include "../../src/game/cards.h"
#include "../../src/game/rules.h"

/* Compare two organized melds by visible card content, ignoring which
 * physical joker id occupies equivalent ghost slots. */
static inline int meld_same_display(const Card *a, const Card *b, uint8_t n)
{
    uint8_t i;
    for (i = 0; i < n; i++) {
        bool ja = card_is_joker(&a[i]);
        bool jb = card_is_joker(&b[i]);
        if (ja != jb) return 0;
        if (ja) {
            if (a[i].rep != b[i].rep) return 0;
        } else if (card_code_of_id(a[i].id) != card_code_of_id(b[i].id)) {
            return 0;
        }
    }
    return 1;
}

static inline int meld_canonical(const Card *cards, uint8_t n)
{
    MeldInfo v = rules_validate(cards, n);
    uint8_t i;
    if (!v.valid) return 0;

    if (v.type == MELD_SET) {
        uint8_t first_rank = 0xFF, used = 0, prev_suit = 0;
        for (i = 0; i < n; i++) {
            const Card *c = &cards[i];
            if (card_is_joker(c)) continue;
            if (c->rep != NO_REP) return 0;
            if (first_rank == 0xFF) first_rank = card_rank(c);
            else if (card_rank(c) != first_rank) return 0;
        }
        if (first_rank == 0xFF) return 0;
        for (i = 0; i < n; i++) {
            const Card *c = &cards[i];
            uint8_t r, su;
            if (card_is_joker(c)) {
                if (c->rep == NO_REP || c->rep >= NUM_CARD_CODES) return 0;
                r = code_rank(c->rep);
                su = code_suit(c->rep);
            } else {
                r = card_rank(c);
                su = card_suit(c);
            }
            if (r != first_rank) return 0;
            if (used & (uint8_t)(1u << su)) return 0;
            used |= (uint8_t)(1u << su);
            if (i > 0 && su < prev_suit) return 0;
            prev_suit = su;
        }
        if (v.points != (uint8_t)(rank_value(first_rank, false) * n)) return 0;
        return 1;
    }

    if (v.type == MELD_RUN) {
        uint8_t suit = 0xFF, ranks[16], prev;
        uint16_t points = 0;
        int ace_low = 0;
        for (i = 0; i < n; i++) {
            const Card *c = &cards[i];
            if (card_is_joker(c)) continue;
            if (c->rep != NO_REP) return 0;
            if (suit == 0xFF) suit = card_suit(c);
            else if (card_suit(c) != suit) return 0;
        }
        if (suit == 0xFF) return 0;
        for (i = 0; i < n; i++) {
            const Card *c = &cards[i];
            if (card_is_joker(c)) {
                if (c->rep == NO_REP || c->rep >= NUM_CARD_CODES) return 0;
                if (code_suit(c->rep) != suit) return 0;
                ranks[i] = code_rank(c->rep);
            } else {
                ranks[i] = card_rank(c);
            }
        }
        if (n >= 2 && ranks[0] == RANK_ACE && ranks[1] == RANK_TWO) {
            ace_low = 1;
            for (i = 0; i < n; i++) {
                uint8_t expect = (i == 0 || i == 13) ? RANK_ACE : (uint8_t)(i - 1);
                if (ranks[i] != expect) return 0;
            }
        } else {
            prev = ranks[0];
            for (i = 1; i < n; i++) {
                if (ranks[i] != (uint8_t)(prev + 1)) return 0;
                prev = ranks[i];
            }
        }
        for (i = 0; i < n; i++) {
            points = (uint16_t)(points + rank_value(ranks[i], ace_low != 0));
        }
        if (points != v.points) return 0;
        return 1;
    }
    return 0;
}

static inline int meld_preserves_jokers(const Card *old, uint8_t old_n,
                                        const Card *nw, uint8_t n)
{
    uint8_t i, j;
    for (i = 0; i < old_n; i++) {
        if (!card_is_joker(&old[i])) continue;
        for (j = 0; j < n; j++) if (nw[j].id == old[i].id) break;
        if (j == n || nw[j].rep != old[i].rep) return 0;
    }
    return 1;
}

#endif
