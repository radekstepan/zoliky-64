#include "rules.h"

/* scratch arrays for rules_organize (never called recursively) */
#pragma section( bss_high, 0, , , bss )
#pragma bss(bss_high)
static Card    o_tmp[16];
static Card    o_nonj[16];
static uint8_t o_joker[16];
static int8_t  o_idx[16];
static Card    o_item[16];
static uint8_t o_avail[16];
static Card    o_final[16];
#pragma bss(bss)

/* ---------- run validation (trySequence from zoliky-95) ---------- */
static MeldInfo try_sequence(const uint8_t *ranks, uint8_t non, uint8_t jokers, bool ace_low)
{
    MeldInfo res;
    res.valid = 0; res.points = 0; res.type = MELD_NONE; res.pure = 0;

    /* sorted by index: getIdx(rank) = (ace_low && rank == ACE) ? -1 : rank */
    uint8_t sorted[16];
    uint8_t i, k;
    for (i = 0; i < non; i++) {
        uint8_t r = ranks[i];
        int8_t idx = (int8_t)((ace_low && r == RANK_ACE) ? -1 : r);
        uint8_t j = i;
        while (j > 0) {
            uint8_t pr = sorted[j - 1];
            int8_t pidx = (int8_t)((ace_low && pr == RANK_ACE) ? -1 : pr);
            if (pidx <= idx) break;
            sorted[j] = sorted[j - 1];
            j--;
        }
        sorted[j] = r;
    }

    uint8_t points = 0;
    for (i = 0; i < non; i++) points = (uint8_t)(points + rank_value(sorted[i], ace_low));

    uint8_t gaps = 0;
    for (i = 0; i + 1 < non; i++) {
        int8_t a = (int8_t)((ace_low && sorted[i] == RANK_ACE) ? -1 : sorted[i]);
        int8_t b = (int8_t)((ace_low && sorted[i + 1] == RANK_ACE) ? -1 : sorted[i + 1]);
        int8_t diff = (int8_t)(b - a);
        if (diff < 1) return res;       /* duplicate rank */
        if (diff > 2) return res;       /* would need adjacent jokers */
        uint8_t missing = (uint8_t)(diff - 1);
        gaps = (uint8_t)(gaps + missing);
        for (k = 1; k <= missing; k++) {
            int8_t midx = (int8_t)(a + k);
            if (midx == -1) points = (uint8_t)(points + 1);
            else points = (uint8_t)(points + rank_value((uint8_t)midx, ace_low));
        }
    }

    if (gaps > jokers) return res;

    uint8_t remaining = (uint8_t)(jokers - gaps);
    if (remaining > 2) return res;

    int8_t left_idx = (int8_t)((ace_low && sorted[0] == RANK_ACE) ? -1 : sorted[0]);
    int8_t right_idx = (int8_t)((ace_low && sorted[non - 1] == RANK_ACE) ? -1 : sorted[non - 1]);
    uint8_t added_right = 0, added_left = 0;
    uint8_t pending = remaining;

    while (pending > 0) {
        uint8_t placed = 0;
        if (added_right == 0 && right_idx < RANK_ACE) {
            right_idx++;
            added_right++;
            points = (uint8_t)(points + rank_value((uint8_t)right_idx, ace_low));
            placed = 1;
            pending--;
        } else if (added_left == 0 && left_idx > (ace_low ? -1 : 0)) {
            left_idx--;
            added_left++;
            if (left_idx == -1) points = (uint8_t)(points + 1);
            else points = (uint8_t)(points + rank_value((uint8_t)left_idx, ace_low));
            placed = 1;
            pending--;
        }
        if (!placed && pending > 0) return res;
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
    uint8_t i, k;
    if (n < 2) return n;

    /* 1. reset joker reps that conflict with a real card of the same suit/rank */
    for (i = 0; i < n; i++) {
        if (card_is_joker(&cards[i]) && cards[i].rep != NO_REP) {
            for (k = 0; k < n; k++) {
                if (!card_is_joker(&cards[k]) && card_code_of_id(cards[k].id) == cards[i].rep) {
                    cards[i].rep = NO_REP;
                    break;
                }
            }
        }
    }

    MeldInfo vr = rules_validate(cards, n);
    if (!vr.valid) return n;

    if (vr.type == MELD_SET) {
        uint8_t first_rank = 0;
        for (i = 0; i < n; i++) {
            if (!card_is_joker(&cards[i])) { first_rank = card_rank(&cards[i]); break; }
        }
        uint8_t used = 0;
        for (i = 0; i < n; i++) {
            if (!card_is_joker(&cards[i])) used |= (uint8_t)(1 << card_suit(&cards[i]));
            else if (cards[i].rep != NO_REP) used |= (uint8_t)(1 << code_suit(cards[i].rep));
        }
        static const uint8_t assign_order[4] = { SUIT_HEARTS, SUIT_DIAMONDS, SUIT_CLUBS, SUIT_SPADES };
        for (k = 0; k < 4; k++) {
            uint8_t s = assign_order[k];
            if (used & (uint8_t)(1 << s)) continue;
            for (i = 0; i < n; i++) {
                if (card_is_joker(&cards[i]) && cards[i].rep == NO_REP) {
                    cards[i].rep = suit_rank_code(s, first_rank);
                    used |= (uint8_t)(1 << s);
                    break;
                }
            }
        }
        /* combined = nonJokers then jokers (each original relative order), sorted by SUITS index */
        Card *tmp = o_tmp;
        uint8_t m = 0;
        for (i = 0; i < n; i++) if (!card_is_joker(&cards[i])) tmp[m++] = cards[i];
        for (i = 0; i < n; i++) if (card_is_joker(&cards[i])) tmp[m++] = cards[i];
        for (i = 1; i < n; i++) {
            Card key = tmp[i];
            int8_t kk = card_is_joker(&key) ? (key.rep != NO_REP ? (int8_t)code_suit(key.rep) : (int8_t)-1)
                                            : (int8_t)card_suit(&key);
            uint8_t j = i;
            while (j > 0) {
                Card p = tmp[j - 1];
                int8_t pk = card_is_joker(&p) ? (p.rep != NO_REP ? (int8_t)code_suit(p.rep) : (int8_t)-1)
                                              : (int8_t)card_suit(&p);
                if (pk <= kk) break;
                tmp[j] = tmp[j - 1];
                j--;
            }
            tmp[j] = key;
        }
        for (i = 0; i < n; i++) cards[i] = tmp[i];
        return n;
    }

    if (vr.type == MELD_RUN) {
        /* non-joker cards sorted by order (ace low -> -1) */
        Card *nonj = o_nonj;
        uint8_t nj = 0;
        uint8_t *joker_idx = o_joker;
        uint8_t njk = 0;
        for (i = 0; i < n; i++) {
            if (!card_is_joker(&cards[i])) {
                uint8_t r = card_rank(&cards[i]);
                int8_t idx = (int8_t)r;
                uint8_t j = nj;
                /* ace-low detection happens below; first sort by high order */
                while (j > 0) {
                    int8_t pidx = (int8_t)card_rank(&nonj[j - 1]);
                    if (pidx <= idx) break;
                    nonj[j] = nonj[j - 1];
                    j--;
                }
                nonj[j] = cards[i];
                nj++;
            } else {
                joker_idx[njk++] = i;
            }
        }

        bool has_ace = false, has_low = false;
        for (i = 0; i < nj; i++) {
            uint8_t r = card_rank(&nonj[i]);
            if (r == RANK_ACE) has_ace = true;
            if (r <= 3) has_low = true;     /* 2,3,4,5 */
        }
        bool ace_low = has_ace && has_low;

        if (ace_low) {
            /* re-sort with ace as -1 (move aces to the front; others keep order) */
            Card *tmp = o_tmp;
            uint8_t m = 0;
            for (i = 0; i < nj; i++) if (card_rank(&nonj[i]) == RANK_ACE) tmp[m++] = nonj[i];
            for (i = 0; i < nj; i++) if (card_rank(&nonj[i]) != RANK_ACE) tmp[m++] = nonj[i];
            for (i = 0; i < nj; i++) nonj[i] = tmp[i];
        }

        uint8_t gaps_to_fill = 0;
        for (i = 0; i + 1 < nj; i++) {
            int8_t a = run_index(card_rank(&nonj[i]), ace_low);
            int8_t b = run_index(card_rank(&nonj[i + 1]), ace_low);
            if (b - a > 1) gaps_to_fill = (uint8_t)(gaps_to_fill + (b - a - 1));
        }

        /* joker bookkeeping: start from current representations */
        uint8_t suit = card_suit(&nonj[0]);

        /* sequence items: (signed idx, card) */
        int8_t *item_idx = o_idx;
        Card *item_card = o_item;
        uint8_t ni = 0;
        for (i = 0; i < nj; i++) {
            int8_t idx = run_index(card_rank(&nonj[i]), ace_low);
            uint8_t j = ni;
            while (j > 0 && item_idx[j - 1] > idx) {
                item_idx[j] = item_idx[j - 1];
                item_card[j] = item_card[j - 1];
                j--;
            }
            item_idx[j] = idx;
            item_card[j] = nonj[i];
            ni++;
        }
        /* jokers that already carry a valid representation (stable after non-jokers) */
        if (gaps_to_fill == 0) {
            for (k = 0; k < njk; k++) {
                Card *jc = &cards[joker_idx[k]];
                if (jc->rep == NO_REP) continue;
                int8_t idx = run_index(code_rank(jc->rep), ace_low);
                uint8_t j = ni;
                while (j > 0 && item_idx[j - 1] > idx) {
                    item_idx[j] = item_idx[j - 1];
                    item_card[j] = item_card[j - 1];
                    j--;
                }
                item_idx[j] = idx;
                item_card[j] = *jc;
                ni++;
            }
        }

        /* available jokers = those without representation (all jokers when gaps exist) */
        uint8_t *avail_idx = o_avail;
        uint8_t nav = 0;
        for (k = 0; k < njk; k++) {
            Card *jc = &cards[joker_idx[k]];
            if (gaps_to_fill > 0) {
                jc->rep = NO_REP;
                avail_idx[nav++] = joker_idx[k];
            } else if (jc->rep == NO_REP) {
                avail_idx[nav++] = joker_idx[k];
            }
        }
        /* also clear reps of remaining jokers when gaps exist (done above) */

        Card *final_seq = o_final;
        uint8_t nf = 0;
        uint8_t next_avail = 0;

        for (i = 0; i < ni; i++) {
            if (i == 0) {
                final_seq[nf++] = item_card[0];
            } else {
                int8_t prev = item_idx[i - 1];
                int8_t diff = (int8_t)(item_idx[i] - prev);
                if (diff > 1) {
                    uint8_t needed = (uint8_t)(diff - 1);
                    for (k = 0; k < needed; k++) {
                        if (next_avail < nav) {
                            Card *jc = &cards[avail_idx[next_avail++]];
                            int8_t rep_idx = (int8_t)(prev + 1 + (int8_t)k);
                            jc->rep = suit_rank_code(suit, rank_from_run_index(rep_idx));
                            final_seq[nf++] = *jc;
                        }
                    }
                }
                final_seq[nf++] = item_card[i];
            }
        }

        /* remaining jokers go to the high end first, then the low end */
        while (next_avail < nav) {
            Card *jc = &cards[avail_idx[next_avail++]];
            int8_t last_idx;
            Card last = final_seq[nf - 1];
            if (card_is_joker(&last) && last.rep != NO_REP) last_idx = run_index(code_rank(last.rep), ace_low);
            else if (!card_is_joker(&last)) last_idx = run_index(card_rank(&last), ace_low);
            else last_idx = (ni > 0) ? item_idx[ni - 1] : 0;

            if (last_idx + 1 < RANK_ACE + 1) {
                jc->rep = suit_rank_code(suit, rank_from_run_index((int8_t)(last_idx + 1)));
                final_seq[nf++] = *jc;
            } else {
                int8_t first_idx;
                Card first = final_seq[0];
                if (card_is_joker(&first) && first.rep != NO_REP) first_idx = run_index(code_rank(first.rep), ace_low);
                else if (!card_is_joker(&first)) first_idx = run_index(card_rank(&first), ace_low);
                else first_idx = 99;

                if (first_idx - 1 >= -1) {
                    jc->rep = suit_rank_code(suit, rank_from_run_index((int8_t)(first_idx - 1)));
                    uint8_t m;
                    for (m = nf; m > 0; m--) final_seq[m] = final_seq[m - 1];
                    final_seq[0] = *jc;
                    nf++;
                } else {
                    final_seq[nf++] = *jc;
                }
            }
        }

        for (i = 0; i < n && i < nf; i++) cards[i] = final_seq[i];
        return n;
    }
    return n;
}
