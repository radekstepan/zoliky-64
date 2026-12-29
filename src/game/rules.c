#include "rules.h"

/* scratch arrays for rules_organize (never called recursively) */
#pragma section( bss_high, 0, , , bss )
#pragma bss(bss_high)
static int8_t  o_idx[16];
static Card    o_item[16];
#pragma bss(bss)

static int8_t run_index(uint8_t rank, bool ace_low);

/* ---------- run validation (trySequence from zoliky-95) ---------- */
static MeldInfo try_sequence(const uint8_t *ranks, uint8_t non, uint8_t jokers, bool ace_low)
{
    MeldInfo res;
    uint16_t mask = 0;
    uint8_t i, points = 0, gaps = 0;
    int8_t prev = 0, first = 0, last = 0;

    res.valid = 0; res.points = 0; res.type = MELD_NONE; res.pure = 0;
    for (i = 0; i < non; i++) {
        uint8_t r = ranks[i];
        int8_t pos = run_index(r, ace_low);
        uint16_t bit = (uint16_t)(1u << (uint8_t)(pos + 1));
        if (mask & bit) return res;
        mask |= bit;
        points = (uint8_t)(points + rank_value(r, ace_low));
    }
    i = 0;
    while (!(mask & (uint16_t)(1u << i))) i++;
    first = (int8_t)i - 1;
    prev = first;
    for (i = (uint8_t)(i + 1); i < 14; i++) {
        if (!(mask & (uint16_t)(1u << i))) continue;
        last = (int8_t)i - 1;
        if ((uint8_t)(last - prev) > 2) return res;
        if ((uint8_t)(last - prev) == 2) {
            gaps++;
            points = (uint8_t)(points + rank_value((uint8_t)(prev + 1), ace_low));
        }
        prev = last;
    }
    if (gaps > jokers) return res;
    {
        uint8_t remaining = (uint8_t)(jokers - gaps);
        bool added_r = 0, added_l = 0;
        int8_t right = last, left = first;
        if (remaining > 2) return res;
        while (remaining > 0) {
            if (!added_r && right < RANK_ACE) {
                right++;
                points = (uint8_t)(points + rank_value((uint8_t)right, ace_low));
                added_r = 1;
                remaining--;
            } else if (!added_l && left > (ace_low ? -1 : 0)) {
                left--;
                points = (uint8_t)(points + (left == -1 ? 1 : rank_value((uint8_t)left, ace_low)));
                added_l = 1;
                remaining--;
            } else {
                return res;
            }
        }
    }
    res.valid = 1;
    res.points = points;
    res.type = MELD_RUN;
    res.pure = (jokers == 0) ? 1 : 0;
    return res;
}

MeldInfo rules_validate(const Card *cards, uint8_t n)
{
    MeldInfo res;
    res.valid = 0; res.points = 0; res.type = MELD_NONE; res.pure = 0;
    if (n < 3) return res;

    uint8_t jokers = 0, non = 0;
    uint8_t ranks[16];
    uint8_t suits[16];
    uint8_t i;
    for (i = 0; i < n; i++) {
        if (card_is_joker(&cards[i])) {
            jokers++;
        } else {
            ranks[non] = card_rank(&cards[i]);
            suits[non] = card_suit(&cards[i]);
            non++;
        }
    }
    if (non == 0) return res;

    /* 1. Set check */
    uint8_t first_rank = ranks[0];
    bool same_rank = true;
    for (i = 1; i < non; i++) {
        if (ranks[i] != first_rank) { same_rank = false; break; }
    }
    if (same_rank) {
        if (n > 4) return res;
        uint8_t seen = 0;
        for (i = 0; i < non; i++) {
            uint8_t bit = (uint8_t)(1 << suits[i]);
            if (seen & bit) return res;
            seen |= bit;
        }
        res.valid = 1;
        res.points = (uint8_t)(rank_value(first_rank, false) * n);
        res.type = MELD_SET;
        res.pure = (jokers == 0) ? 1 : 0;
        return res;
    }

    /* 2. Run check */
    uint8_t first_suit = suits[0];
    bool same_suit = true;
    for (i = 1; i < non; i++) {
        if (suits[i] != first_suit) { same_suit = false; break; }
    }
    if (same_suit) {
        res = try_sequence(ranks, non, jokers, false);
        if (res.valid) return res;
        bool has_ace = false;
        for (i = 0; i < non; i++) {
            if (ranks[i] == RANK_ACE) { has_ace = true; break; }
        }
        if (has_ace) {
            res = try_sequence(ranks, non, jokers, true);
            if (res.valid) return res;
        }
    }
    return res;
}

/* ---------- meld organisation (organizeMeld from zoliky-95) ---------- */

static int8_t run_index(uint8_t rank, bool ace_low)
{
    return (int8_t)((ace_low && rank == RANK_ACE) ? -1 : (int8_t)rank);
}

static uint8_t rank_from_run_index(int8_t idx)
{
    return idx < 0 ? RANK_ACE : (uint8_t)idx;
}

uint8_t rules_organize(Card *cards, uint8_t n)
{
    uint8_t i, k, m;
    if (n < 2) return n;
    for (i = 0; i < n; i++) {
        if (card_is_joker(&cards[i]) && cards[i].rep != NO_REP) {
            for (k = 0; k < n; k++) {
                if (card_code_of_id(cards[k].id) == cards[i].rep) {
                    cards[i].rep = NO_REP;
                    break;
                }
            }
        }
    }
    MeldInfo vr = rules_validate(cards, n);
    if (!vr.valid) return n;

    if (vr.type == MELD_SET) {
        static const uint8_t assign_order[4] = { SUIT_HEARTS, SUIT_DIAMONDS, SUIT_CLUBS, SUIT_SPADES };
        uint8_t first_rank = 0, used = 0;
        for (i = 0; i < n; i++) {
            if (!card_is_joker(&cards[i])) { first_rank = card_rank(&cards[i]); break; }
        }
        for (i = 0; i < n; i++) {
            if (!card_is_joker(&cards[i])) used |= (uint8_t)(1 << card_suit(&cards[i]));
            else if (cards[i].rep != NO_REP) used |= (uint8_t)(1 << code_suit(cards[i].rep));
        }
        for (k = 0; k < 4; k++) {
            uint8_t su = assign_order[k];
            if (used & (uint8_t)(1 << su)) continue;
            for (i = 0; i < n; i++) {
                if (card_is_joker(&cards[i]) && cards[i].rep == NO_REP) {
                    cards[i].rep = suit_rank_code(su, first_rank);
                    used |= (uint8_t)(1 << su);
                    break;
                }
            }
        }
        Card *tmp = o_item;
        m = 0;
        for (i = 0; i < n; i++) if (!card_is_joker(&cards[i])) tmp[m++] = cards[i];
        for (i = 0; i < n; i++) if (card_is_joker(&cards[i])) tmp[m++] = cards[i];
        m = 0;
        for (k = 0; k < 5; k++) {
            uint8_t want = (uint8_t)((int8_t)k - 1);
            for (i = 0; i < n; i++) {
                uint8_t kk;
                if (card_is_joker(&tmp[i]))
                    kk = (tmp[i].rep == NO_REP) ? 0xFF : code_suit(tmp[i].rep);
                else
                    kk = card_suit(&tmp[i]);
                if (kk == want) cards[m++] = tmp[i];
            }
        }
        return n;
    }

    if (vr.type == MELD_RUN) {
        uint8_t nj = 0, ni = 0, nav = 0, gaps = 0;
        bool has_ace = false, has_low = false;
        uint8_t suit = 0;
        uint8_t jstore[4];
        for (i = 0; i < n; i++) {
            if (card_is_joker(&cards[i])) jstore[nj++] = i;
            else {
                uint8_t r = card_rank(&cards[i]);
                suit = card_suit(&cards[i]);
                if (r == RANK_ACE) has_ace = true;
                if (r <= 3) has_low = true;
            }
        }
        bool ace_low = has_ace && has_low;
        /* sorted natural run sequence: scan rank positions */
        {
            int8_t pos = ace_low ? -1 : 0;
            int8_t end = ace_low ? 11 : 12;
            for (; pos <= end; pos++) {
                for (i = 0; i < n; i++) {
                    if (card_is_joker(&cards[i])) continue;
                    if (run_index(card_rank(&cards[i]), ace_low) == pos) {
                        o_item[ni] = cards[i];
                        o_idx[ni] = pos;
                        ni++;
                        break;
                    }
                }
            }
        }
        for (i = 0; i + 1 < ni; i++) {
            int8_t diff = (int8_t)(o_idx[i + 1] - o_idx[i]);
            if (diff > 1) gaps = (uint8_t)(gaps + (diff - 1));
        }
        if (gaps == 0) {
            for (k = 0; k < nj; k++) {
                Card *jc = &cards[jstore[k]];
                if (jc->rep == NO_REP) continue;
                int8_t idx = run_index(code_rank(jc->rep), ace_low);
                uint8_t j = ni;
                while (j > 0 && o_idx[j - 1] > idx) {
                    o_idx[j] = o_idx[j - 1];
                    o_item[j] = o_item[j - 1];
                    j--;
                }
                o_idx[j] = idx;
                o_item[j] = *jc;
                ni++;
            }
        }
        for (k = 0; k < nj; k++) {
            Card *jc = &cards[jstore[k]];
            if (gaps > 0) jc->rep = NO_REP;
            if (gaps > 0 || jc->rep == NO_REP) o_item[ni + nav++] = *jc;
        }
        /* Build the final sequence directly in cards[]; available jokers live
         * in o_item[ni..ni+nav) and are consumed in order. */
        uint8_t nf = 0, next = 0;
        for (i = 0; i < ni; i++) {
            if (i > 0) {
                int8_t prev = o_idx[i - 1];
                int8_t diff = (int8_t)(o_idx[i] - prev);
                while (diff > 1 && next < nav) {
                    Card jc = o_item[ni + next++];
                    jc.rep = suit_rank_code(suit, rank_from_run_index((int8_t)(prev + 1)));
                    cards[nf++] = jc;
                    prev++;
                    diff--;
                }
            }
            cards[nf++] = o_item[i];
        }
        {
            Card last = cards[nf - 1], first = cards[0];
            int8_t last_idx = card_is_joker(&last) ? run_index(code_rank(last.rep), ace_low)
                                                   : run_index(card_rank(&last), ace_low);
            int8_t first_idx = card_is_joker(&first) ? run_index(code_rank(first.rep), ace_low)
                                                     : run_index(card_rank(&first), ace_low);
            while (next < nav) {
                Card jc = o_item[ni + next++];
                if (last_idx < RANK_ACE) {
                    last_idx++;
                    jc.rep = suit_rank_code(suit, rank_from_run_index(last_idx));
                    cards[nf++] = jc;
                } else if (first_idx - 1 >= -1) {
                    first_idx--;
                    jc.rep = suit_rank_code(suit, rank_from_run_index(first_idx));
                    for (m = nf; m > 0; m--) cards[m] = cards[m - 1];
                    cards[0] = jc;
                    nf++;
                } else {
                    cards[nf++] = jc;
                }
            }
        }
        return n;
    }
    return n;
}
