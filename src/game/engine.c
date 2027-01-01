#include "engine.h"
#include "ai.h"
#include <string.h>
#include <stddef.h>

/* Serialized save format: the C64 GameState must stay at exactly 1,173 bytes
 * (host compilers may align the struct to 1,174 bytes; only the C64 layout is
 * written to ZOLIKY.SAV). */
#ifdef __C64__
typedef char engine_assert_game_state[(sizeof(GameState) == 1173) ? 1 : -1];
#endif

/* shared scratch (engine functions are never reentrant) */
#pragma section( bss_high, 0, , , bss )
#pragma bss(bss_high)
static Card   e_sel[MAX_HAND];
static Card   e_cand[MAX_MELD_CARDS];
static AiMove e_move;
#pragma bss(bss)

/* ---------- small helpers ---------- */

uint8_t game_find_in_hand(const Card *hand, uint8_t n, uint8_t id)
{
    uint8_t i;
    for (i = 0; i < n; i++) {
        if (hand[i].id == id) return i;
    }
    return NO_CARD;
}

static bool ids_contain(const uint8_t *ids, uint8_t n, uint8_t id)
{
    uint8_t i;
    for (i = 0; i < n; i++) {
        if (ids[i] == id) return true;
    }
    return false;
}

static void remove_at(Card *arr, uint8_t *n, uint8_t idx)
{
    uint8_t i;
    for (i = idx; i + 1 < *n; i++) arr[i] = arr[i + 1];
    (*n)--;
}

static void remove_ids(Card *arr, uint8_t *n, const uint8_t *ids, uint8_t k)
{
    uint8_t i, m = 0;
    for (i = 0; i < *n; i++) {
        if (!ids_contain(ids, k, arr[i].id)) {
            if (m != i) arr[m] = arr[i];
            m++;
        }
    }
    *n = m;
}

static void observed_set(GameState *g, uint8_t id)
{
    g->observed[id >> 3] |= (uint8_t)(1 << (id & 7));
}

static void observed_clear(GameState *g, uint8_t id)
{
    g->observed[id >> 3] &= (uint8_t)~(1 << (id & 7));
}

static void deck_remove_at(GameState *g, uint8_t idx)
{
    uint8_t i;
    for (i = idx; i + 1 < g->deckLen; i++) g->deck[i] = g->deck[i + 1];
    g->deckLen--;
}

/* ---------- lifecycle ---------- */

void game_reset_turn(GameState *g)
{
    g->turnMeldCount = 0;
    g->turnPoints = 0;
    g->turnAddCount = 0;
    g->addCardCount = 0;
    g->drawnFromDiscardId = NO_CARD;
    g->discardCardUsed = false;
    g->swappedJokerCount = 0;
    g->isJollyTurn = false;
}

void game_init(GameState *g)
{
    uint8_t i;
    int8_t k;
    Card c;

    memset(g, 0, sizeof(*g));
    for (i = 0; i < NUM_CARDS; i++) {
        g->deck[i].id = i;
        g->deck[i].rep = NO_REP;
    }
    g->deckLen = NUM_CARDS;
    shuffle_cards(g->deck, NUM_CARDS);

    g->drawnFromDiscardId = NO_CARD;
    g->drawnCardId = NO_CARD;
    g->lastDiscardId = NO_CARD;
    g->cpuDrawnId = NO_CARD;
    g->cpuDiscardId = NO_CARD;
    g->round = 1;
    g->difficulty = DIFF_MEDIUM;    /* same default as a fresh zoliky-95 GameState */

    /* Joker hunt: look at the bottom three cards before the bottom card is taken */
    for (k = 2; k >= 0; k--) {
        if ((uint8_t)k < g->deckLen && card_id_is_joker(g->deck[k].id)) {
            c = g->deck[k];
            c.rep = NO_REP;
            deck_remove_at(g, (uint8_t)k);
            g->pHand[g->pCount++] = c;
        }
    }

    /* The Jolly Card: bottom card of the deck, left face up */
    if (g->deckLen > 0) {
        g->bottom = g->deck[0];
        g->bottom.rep = NO_REP;
        deck_remove_at(g, 0);
        g->hasBottom = true;
    }

    while (g->pCount < 13 && g->deckLen > 0) {
        c = g->deck[--g->deckLen];
        c.rep = NO_REP;
        g->pHand[g->pCount++] = c;
    }
    while (g->cCount < 12 && g->deckLen > 0) {
        c = g->deck[--g->deckLen];
        c.rep = NO_REP;
        g->cHand[g->cCount++] = c;
    }

    sort_hand(g->pHand, g->pCount);
    sort_hand(g->cHand, g->cCount);

    g->turn = TURN_HUMAN;
    g->phase = PHASE_ACTION;    /* the human opens the game by discarding */
}

/* ---------- checks ---------- */

bool game_is_created_this_turn(const GameState *g, uint8_t meldIndex)
{
    uint8_t i;
    for (i = 0; i < g->turnMeldCount; i++) {
        if (g->turnMelds[i] == meldIndex) return true;
    }
    return false;
}

bool game_has_pure_run_this_turn(const GameState *g)
{
    uint8_t i;
    for (i = 0; i < g->turnMeldCount; i++) {
        uint8_t idx = g->turnMelds[i];
        if (idx < g->meldCount) {
            MeldInfo r = rules_validate(g->melds[idx], g->meldLen[idx]);
            if (r.type == MELD_RUN && r.pure) return true;
        }
    }
    return false;
}

bool game_is_opening_met(const GameState *g)
{
    if (g->hasOpenedHuman) return true;
    if (g->turnPoints < 36) return false;
    return game_has_pure_run_this_turn(g);
}

bool game_can_take_jolly(const GameState *g)
{
    return g->turn == TURN_HUMAN && g->phase == PHASE_DRAW &&
           g->round >= 3 && !g->hasOpenedHuman && g->pCount == 12 && g->hasBottom;
}

/* ---------- turn points ---------- */

static void recalc_turn_points(GameState *g)
{
    uint16_t total = 0;
    uint8_t i, j;
    for (i = 0; i < g->turnMeldCount; i++) {
        uint8_t idx = g->turnMelds[i];
        if (idx < g->meldCount) {
            MeldInfo r = rules_validate(g->melds[idx], g->meldLen[idx]);
            if (r.valid) total = (uint16_t)(total + r.points);
        }
    }
    for (i = 0; i < g->turnAddCount; i++) {
        TurnAdd *a = &g->turnAdds[i];
        for (j = 0; j < a->count; j++) total = (uint16_t)(total + card_value(g->addCards[a->start + j].id));
    }
    g->turnPoints = total;
}

/* ---------- save validation ---------- */

/* scalar fields that only need an upper-bound check: byte offsets within
 * GameState (all are small scalars) and their largest legal value. Staged
 * saves are inspected as raw bytes so invalid bool/enum encodings cannot slip
 * through host/compiler type assumptions. */
typedef struct {
    uint16_t off;
    uint8_t max;
} VLimit;

static const VLimit v_limits[] = {
    { offsetof(GameState, deckLen), NUM_CARDS },
    { offsetof(GameState, discardLen), NUM_CARDS },
    { offsetof(GameState, pCount), MAX_HAND },
    { offsetof(GameState, cCount), MAX_HAND },
    { offsetof(GameState, meldCount), MAX_MELDS },
    { offsetof(GameState, turnMeldCount), MAX_MELDS },
    { offsetof(GameState, turnAddCount), MAX_ADDS },
    { offsetof(GameState, addCardCount), MAX_HAND },
    { offsetof(GameState, swappedJokerCount), MAX_SWAPS },
    { offsetof(GameState, cpuMeldedBase), MAX_MELDS },
    { offsetof(GameState, turn), TURN_CPU },
    { offsetof(GameState, phase), PHASE_ACTION },
    { offsetof(GameState, difficulty), DIFF_HARD },
    { offsetof(GameState, lastWinner), WIN_CPU },
    { offsetof(GameState, hasBottom), 1 },
    { offsetof(GameState, hasOpenedHuman), 1 },
    { offsetof(GameState, hasOpenedCpu), 1 },
    { offsetof(GameState, hasPureHuman), 1 },
    { offsetof(GameState, hasPureCpu), 1 },
    { offsetof(GameState, discardCardUsed), 1 },
    { offsetof(GameState, isJollyTurn), 1 },
    { offsetof(GameState, cpuTookDiscard), 1 },
    { offsetof(GameState, cpuSwapped), 1 }
};

typedef struct {
    uint16_t off;   /* card array start within GameState */
    uint8_t sz;     /* byte offset from the array start to its count byte */
} VCont;

/* packed into the 20-byte gap before mus_r1 to save main-region data space */
#pragma section( ro_gap_low, 0 )
#pragma data( ro_gap_low )
static const VCont v_cont[] = {
    { offsetof(GameState, deck), sizeof(((GameState *)0)->deck) },
    { offsetof(GameState, discard), sizeof(((GameState *)0)->discard) },
    { offsetof(GameState, pHand), sizeof(((GameState *)0)->pHand) },
    { offsetof(GameState, cHand), sizeof(((GameState *)0)->cHand) },
    { offsetof(GameState, bottom), sizeof(((GameState *)0)->bottom) }
};
#pragma data( data )

/* Check card ids/reps, reject duplicate physical cards and mark each id seen.
 * Table melds are the only place jokers may carry a representation. The seen
 * array lives in the tail of the AI scratch area, which is free while a save
 * is being validated (the staged GameState occupies its start). */
static bool seen_cards(const Card *cards, uint8_t n, bool meld, uint8_t *seen)
{
    for (; n; n--, cards++) {
        uint8_t id = cards->id;
        uint8_t rep = cards->rep;
        if (id >= NUM_CARDS) return false;
        if (rep != NO_REP && (!meld || rep >= NUM_CARD_CODES || !card_id_is_joker(id)))
            return false;
        if (seen[id]) return false;
        seen[id] = 1;
    }
    return true;
}

bool game_state_valid(const GameState *sv)
{
    const uint8_t *raw = (const uint8_t *)sv;
    uint8_t *seen = (uint8_t *)ai_scratch() + sizeof(GameState);
    uint8_t i, n;

    for (i = 0; i < sizeof(v_limits) / sizeof(v_limits[0]); i++) {
        if (raw[v_limits[i].off] > v_limits[i].max) return false;
    }
    if ((uint16_t)(sv->round - 1) > 3999) return false;
    if ((uint8_t)(sv->drawnFromDiscardId - NUM_CARDS) < (uint8_t)(NO_CARD - NUM_CARDS)) return false;
    for (i = 0; i < 4; i++) {
        if ((uint8_t)(raw[offsetof(GameState, drawnCardId) + i] - NUM_CARDS) <
            (uint8_t)(NO_CARD - NUM_CARDS)) return false;
    }
    if (sv->observed[(NUM_CARDS + 7) / 8 - 1] & 0xF0u) return false;
    if (sv->turnPoints > 160) return false;
    if ((uint8_t)(sv->lastScore +
        (sv->lastWinner == WIN_NONE ? 0 :
         (sv->lastWinner == WIN_HUMAN ? sv->cCount : sv->pCount))) != 0)
        return false;

    memset(seen, 0, NUM_CARDS);
    for (i = 0; i < sizeof(v_cont) / sizeof(v_cont[0]); i++) {
        const uint8_t *cont = raw + v_cont[i].off;
        if (!seen_cards((const Card *)cont, cont[v_cont[i].sz], false, seen))
            return false;
    }
    {
        const Card *m = sv->melds[0];
        for (i = 0; i < sv->meldCount; i++, m += MAX_MELD_CARDS) {
            n = sv->meldLen[i];
            if (n > MAX_MELD_CARDS) return false;
            if (!seen_cards(m, n, true, seen)) return false;
            if (!rules_validate(m, n).valid) return false;
        }
    }
    for (i = 0; i < NUM_CARDS; i++) {
        if (!seen[i]) return false;
    }

    if (sv->turnMeldCount > sv->meldCount) return false;
    for (i = 0; i < sv->turnMeldCount; i++) {
        if (sv->turnMelds[i] >= sv->meldCount) return false;
    }
    {
        const TurnAdd *a = sv->turnAdds;
        for (i = 0; i < sv->turnAddCount; i++, a++) {
            n = a->count;
            if (a->meldIndex >= sv->meldCount ||
                a->start > MAX_HAND - n) return false;
        }
    }
    for (i = 0; i < sv->addCardCount; i++) {
        if (sv->addCards[i].id >= NUM_CARDS || sv->addCards[i].rep != NO_REP) return false;
    }
    for (i = 0; i < sv->swappedJokerCount; i++) {
        n = sv->swappedJokerIds[i];
        if (n >= NUM_CARDS || ((n & 0xFE) != 52 && (n & 0xFE) != 106)) return false;
    }

    if (sv->drawnFromDiscardId == NO_CARD && sv->discardCardUsed) return false;
    if ((sv->phase == PHASE_DRAW || sv->turn == TURN_CPU) &&
        ((uint8_t)sv->turnMeldCount | (uint8_t)sv->turnAddCount |
         (uint8_t)sv->addCardCount)) return false;
    if (sv->round < 3 && sv->meldCount) return false;
    return true;
}

/* Validate a staged GameState and commit it only when every check passes. */
bool game_state_restore(GameState *dst, const GameState *src)
{
    if (!game_state_valid(src)) return false;
    memcpy(dst, src, sizeof(*dst));
    return true;
}

/*---------- draw requirements bookkeeping ---------- */

static void check_requirement_usage(GameState *g, const uint8_t *ids, uint8_t n)
{
    uint8_t i, m;
    if (g->drawnFromDiscardId != NO_CARD && ids_contain(ids, n, g->drawnFromDiscardId)) {
        g->discardCardUsed = true;
    }
    /* a human card melded/added is no longer in the human hand */
    for (i = 0; i < n; i++) observed_clear(g, ids[i]);
    m = 0;
    for (i = 0; i < g->swappedJokerCount; i++) {
        uint8_t sid = g->swappedJokerIds[i];
        if (ids_contain(ids, n, sid)) continue;     /* consumed by a meld */
        g->swappedJokerIds[m++] = sid;
    }
    g->swappedJokerCount = m;
}

static uint8_t build_selection(const GameState *g, const uint8_t *ids, uint8_t n, Card *sel)
{
    uint8_t i;
    for (i = 0; i < n; i++) {
        uint8_t idx = game_find_in_hand(g->pHand, g->pCount, ids[i]);
        if (idx == NO_CARD) return RES_ERR_CARD_NOT_IN_HAND;
        sel[i] = g->pHand[idx];
        sel[i].rep = NO_REP;
    }
    return RES_OK;
}

/* ---------- human actions ---------- */

uint8_t game_draw_card(GameState *g, bool fromDiscard)
{
    Card card;

    if (g->phase != PHASE_DRAW) return RES_ERR_PHASE;

    if (fromDiscard) {
        if (g->round < 3) return RES_ERR_ROUND;
        if (g->discardLen == 0) return RES_ERR_NO_DISCARD;
    }

    /* check the hand limit before popping or reshuffling so a failed draw
     * never loses a card or changes any state */
    if (g->turn == TURN_HUMAN) {
        if (g->pCount >= MAX_HAND) return RES_ERR_DECK_EMPTY;
    } else {
        if (g->cCount >= MAX_HAND) return RES_ERR_DECK_EMPTY;
    }

    if (fromDiscard) {
        card = g->discard[--g->discardLen];
        g->drawnFromDiscardId = card.id;
    } else {
        if (g->deckLen == 0) {
            if (g->discardLen > 0) {
                memcpy(g->deck, g->discard, (unsigned int)g->discardLen * sizeof(Card));
                g->deckLen = g->discardLen;
                g->discardLen = 0;
                shuffle_cards(g->deck, g->deckLen);
            } else {
                return RES_ERR_DECK_EMPTY;
            }
        }
        card = g->deck[--g->deckLen];
    }
    card.rep = NO_REP;

    if (g->turn == TURN_HUMAN) {
        g->pHand[g->pCount++] = card;
        if (fromDiscard) observed_set(g, card.id);
    } else {
        g->cHand[g->cCount++] = card;
        sort_hand(g->cHand, g->cCount);
    }
    g->phase = PHASE_ACTION;
    g->drawnCardId = card.id;
    return RES_OK;
}

uint8_t game_undo_draw(GameState *g)
{
    uint8_t idx;
    Card card;

    if (g->phase != PHASE_ACTION) return RES_ERR_PHASE;
    if (g->drawnFromDiscardId == NO_CARD) return RES_ERR_CANNOT_UNDO;
    if (g->turnMeldCount > 0 || g->turnAddCount > 0 || g->swappedJokerCount > 0) return RES_ERR_CANNOT_UNDO;

    idx = game_find_in_hand(g->pHand, g->pCount, g->drawnFromDiscardId);
    if (idx == NO_CARD) return RES_ERR_CARD_NOT_IN_HAND;

    card = g->pHand[idx];
    remove_at(g->pHand, &g->pCount, idx);
    card.rep = NO_REP;
    observed_clear(g, card.id);

    g->discard[g->discardLen++] = card;
    g->drawnFromDiscardId = NO_CARD;
    g->phase = PHASE_DRAW;
    return RES_OK;
}

uint8_t game_attempt_meld(GameState *g, const uint8_t *ids, uint8_t n)
{
    Card *sel = e_sel;
    uint8_t r;
    MeldInfo info;

    if (g->phase != PHASE_ACTION) return RES_ERR_PHASE;
    if (g->round < 3) return RES_ERR_ROUND;

    r = build_selection(g, ids, n, sel);
    if (r != RES_OK) return r;

    info = rules_validate(sel, n);
    if (!info.valid) return RES_ERR_INVALID_MELD;

    if (g->meldCount >= MAX_MELDS || n > MAX_MELD_CARDS) return RES_ERR_TABLE_FULL;

    /* emptying the hand with a new meld is only a win if the opening is
     * already met or this meld completes it; reject before mutating anything */
    if (g->pCount == n && !g->hasOpenedHuman) {
        if ((g->turnPoints + info.points) < 36 ||
            !(game_has_pure_run_this_turn(g) || (info.type == MELD_RUN && info.pure)))
            return RES_ERR_CANNOT_WIN_UNOPENED;
    }

    g->lastWinner = WIN_NONE;
    check_requirement_usage(g, ids, n);
    rules_organize(sel, n);

    memcpy(g->melds[g->meldCount], sel, (unsigned int)n * sizeof(Card));
    g->meldLen[g->meldCount] = n;
    g->turnMelds[g->turnMeldCount++] = g->meldCount;
    g->meldCount++;

    recalc_turn_points(g);
    remove_ids(g->pHand, &g->pCount, ids, n);
    if (g->pCount == 0) {
        g->hasOpenedHuman = true;
        g->lastWinner = WIN_HUMAN;
        g->lastScore = (int8_t)(-(int)g->cCount);
    }
    return RES_OK;
}

uint8_t game_add_to_meld(GameState *g, uint8_t meldIndex, const uint8_t *ids, uint8_t n)
{
    Card *sel = e_sel;
    Card *cand = e_cand;
    uint8_t r = 0, m, total, i;
    bool created;
    MeldInfo info;

    if (g->phase != PHASE_ACTION) return RES_ERR_PHASE;
    if (meldIndex >= g->meldCount) return RES_ERR_MELD_INDEX;

    /* a single natural card that takes a joker's represented place is a swap,
     * returning the joker to hand with the must-meld-this-turn obligation */
    if (n == 1) {
        r = game_attempt_joker_swap(g, meldIndex, ids[0]);
        if (r == RES_OK) return RES_OK;
        if (r == RES_ERR_TABLE_FULL) return r;
    }

    created = game_is_created_this_turn(g, meldIndex);
    if (!created && !g->hasOpenedHuman) {
        if (g->turnPoints < 36) return RES_ERR_NEED_36;
        if (!game_has_pure_run_this_turn(g)) return RES_ERR_NEED_PURE_RUN;
    }

    if (build_selection(g, ids, n, sel) != RES_OK) return RES_ERR_CARD_NOT_IN_HAND;

    m = g->meldLen[meldIndex];
    total = (uint8_t)(m + n);
    if (n == 0 || total > MAX_MELD_CARDS) return RES_ERR_CANNOT_ADD;

    memcpy(cand, g->melds[meldIndex], (unsigned int)m * sizeof(Card));
    memcpy(cand + m, sel, (unsigned int)n * sizeof(Card));

    info = rules_validate_fixed(cand, total);
    if (!info.valid && (n != 1 || r != RES_ERR_SET_NOT_FOUR))
        return RES_ERR_CANNOT_ADD;
    rules_organize(cand, total);
    info = rules_validate(cand, total);
    if (!info.valid) return RES_ERR_CANNOT_ADD;

    /* emptying the hand by extending a meld created this turn also requires
     * the opening to be met after this addition; reject without mutating */
    if (created && g->pCount == n && !g->hasOpenedHuman &&
        ((uint16_t)(g->turnPoints - rules_validate(g->melds[meldIndex], m).points + info.points) < 36 ||
         !game_has_pure_run_this_turn(g)))
        return RES_ERR_CANNOT_WIN_UNOPENED;

    g->lastWinner = WIN_NONE;
    if (!created) {
        if (g->turnAddCount >= MAX_ADDS || (uint16_t)g->addCardCount + n > MAX_HAND) return RES_ERR_TABLE_FULL;
        g->turnAdds[g->turnAddCount].meldIndex = meldIndex;
        g->turnAdds[g->turnAddCount].start = g->addCardCount;
        g->turnAdds[g->turnAddCount].count = n;
        g->turnAddCount++;
        for (i = 0; i < n; i++) g->addCards[g->addCardCount++] = sel[i];
    }

    check_requirement_usage(g, ids, n);

    memcpy(g->melds[meldIndex], cand, (unsigned int)total * sizeof(Card));
    g->meldLen[meldIndex] = total;

    recalc_turn_points(g);
    remove_ids(g->pHand, &g->pCount, ids, n);

    if (g->pCount == 0) {
        g->hasOpenedHuman = true;
        g->lastWinner = WIN_HUMAN;
        g->lastScore = (int8_t)(-(int)g->cCount);
    }
    return RES_OK;
}

/* Return the first table meld that could receive one hand card during the
 * human action phase, or NO_CARD. Existing melds require the opening gate
 * (opened or 36+ points with a pure run this turn), while melds created this
 * turn can still be extended unopened. Combined additions are checked with
 * pinned table jokers (rules_validate_fixed), with an explicit matching-joker
 * fallback for swap targets. */
uint8_t game_find_add_meld(const GameState *g, uint8_t cardId)
{
    Card *cand = e_cand;
    bool open = game_is_opening_met(g);
    uint8_t mi;

    for (mi = 0; mi < g->meldCount; mi++) {
        uint8_t len = g->meldLen[mi];
        if (!open && !game_is_created_this_turn(g, mi)) continue;
        if (len < MAX_MELD_CARDS) {
            memcpy(cand, g->melds[mi], (unsigned int)len * sizeof(Card));
            cand[len].id = cardId;
            cand[len].rep = NO_REP;
            if (rules_validate_fixed(cand, (uint8_t)(len + 1)).valid) return mi;
            if (open && rules_has_swap_target(g->melds[mi], len, cardId))
                return mi;
        }
    }
    return NO_CARD;
}

uint8_t game_attempt_joker_swap(GameState *g, uint8_t meldIndex, uint8_t handCardId)
{
    Card *cand = e_cand;
    Card joker, handCard;
    uint8_t m, i, jokerIdx, rep, hidx;
    Card *hand;
    uint8_t hn;
    MeldInfo cur;

    if (g->phase != PHASE_ACTION) return RES_ERR_PHASE;
    if (g->turn == TURN_HUMAN ? !game_is_opening_met(g) : !g->hasOpenedCpu)
        return RES_ERR_MUST_OPEN_SWAP;
    if (meldIndex >= g->meldCount) return RES_ERR_MELD_INDEX;

    m = g->meldLen[meldIndex];
    memcpy(cand, g->melds[meldIndex], (unsigned int)m * sizeof(Card));

    jokerIdx = NO_CARD;
    for (i = 0; i < m; i++) {
        if (card_is_joker(&cand[i])) { jokerIdx = i; break; }
    }
    if (jokerIdx == NO_CARD) return RES_ERR_NO_JOKER;

    rep = cand[jokerIdx].rep;
    if (rep == NO_REP) return RES_ERR_JOKER_NO_POS;

    if (g->turn == TURN_HUMAN) { hand = g->pHand; hn = g->pCount; }
    else { hand = g->cHand; hn = g->cCount; }

    hidx = game_find_in_hand(hand, hn, handCardId);
    if (hidx == NO_CARD) return RES_ERR_CARD_NOT_IN_HAND;

    handCard = hand[hidx];
    handCard.rep = NO_REP;
    if (card_code_of_id(handCard.id) != rep) return RES_ERR_SWAP_MISMATCH;

    cur = rules_validate(cand, m);
    if (!cur.valid) return RES_ERR_INVALID_MELD;
    if (cur.type == MELD_SET && m < 4) return RES_ERR_SET_NOT_FOUR;

    joker = cand[jokerIdx];
    cand[jokerIdx] = handCard;
    rules_organize(cand, m);
    if (!rules_validate(cand, m).valid) return RES_ERR_SWAP_MISMATCH;
    if (g->swappedJokerCount >= MAX_SWAPS) return RES_ERR_TABLE_FULL;

    /* commit */
    memcpy(g->melds[meldIndex], cand, (unsigned int)m * sizeof(Card));
    remove_at(hand, &hn, hidx);
    joker.rep = NO_REP;

    if (g->turn == TURN_HUMAN) {
        g->pCount = hn;
        g->pHand[g->pCount++] = joker;
        g->swappedJokerIds[g->swappedJokerCount++] = joker.id;
        observed_clear(g, handCardId);
    } else {
        g->cCount = hn;
        g->cHand[g->cCount++] = joker;
        sort_hand(g->cHand, g->cCount);
    }
    /* swapping in the card taken from the discard pile fulfils that take:
     * the card is now melded on the table, just like a meld/add-to-meld */
    if (handCardId == g->drawnFromDiscardId) g->discardCardUsed = true;
    return RES_OK;
}

uint8_t game_cancel_turn_melds(GameState *g)
{
    int i, j, k;
    uint8_t m, t, restore;

    /* Refuse before touching anything if the restored cards would overfill
     * the hand; never silently drop a card. */
    if (g->pCount > MAX_HAND || g->addCardCount > (uint8_t)(MAX_HAND - g->pCount))
        return RES_ERR_TABLE_FULL;
    restore = (uint8_t)(g->pCount + g->addCardCount);
    for (t = 0; t < g->turnMeldCount; t++) {
        uint8_t idx = g->turnMelds[t];
        if (idx < g->meldCount) {
            uint8_t len = g->meldLen[idx];
            if (len > (uint8_t)(MAX_HAND - restore)) return RES_ERR_TABLE_FULL;
            restore = (uint8_t)(restore + len);
        }
    }

    /* revert additions to existing melds, newest first */
    for (i = (int)g->turnAddCount - 1; i >= 0; i--) {
        TurnAdd *a = &g->turnAdds[i];
        uint8_t mi = a->meldIndex;
        if (mi < g->meldCount) {
            Card *tmp = e_cand;
            uint8_t lm = 0;
            for (j = 0; j < g->meldLen[mi]; j++) {
                Card *c = &g->melds[mi][j];
                bool remove = false;
                uint8_t q;
                for (q = 0; q < a->count; q++) {
                    if (g->addCards[a->start + q].id == c->id) { remove = true; break; }
                }
                if (!remove) {
                    tmp[lm] = *c;
                    tmp[lm].rep = NO_REP;
                    lm++;
                }
            }
            memcpy(g->melds[mi], tmp, (unsigned int)lm * sizeof(Card));
            g->meldLen[mi] = lm;
            rules_organize(g->melds[mi], lm);
        }
        for (j = 0; j < a->count; j++) {
            Card c = g->addCards[a->start + j];
            c.rep = NO_REP;
            g->pHand[g->pCount++] = c;
        }
    }
    g->turnAddCount = 0;
    g->addCardCount = 0;

    /* revert new melds, newest first */
    for (k = (int)g->turnMeldCount - 1; k >= 0; k--) {
        uint8_t idx = g->turnMelds[k];
        if (idx < g->meldCount) {
            for (j = 0; j < g->meldLen[idx]; j++) {
                Card c = g->melds[idx][j];
                c.rep = NO_REP;
                g->pHand[g->pCount++] = c;
            }
            for (m = idx; m + 1 < g->meldCount; m++) {
                memcpy(g->melds[m], g->melds[m + 1], sizeof(g->melds[0]));
                g->meldLen[m] = g->meldLen[m + 1];
            }
            g->meldCount--;
        }
    }
    g->turnMeldCount = 0;
    g->turnPoints = 0;
    /* Swaps are not undone; if the discard-take card was swapped onto the
     * table it stays fulfilled, otherwise restoring it to the hand clears it. */
    g->discardCardUsed = g->drawnFromDiscardId != NO_CARD &&
        game_find_in_hand(g->pHand, g->pCount, g->drawnFromDiscardId) == NO_CARD;
    return RES_OK;
}

uint8_t game_attempt_discard(GameState *g, uint8_t cardId)
{
    uint8_t idx, i;
    Card card;
    bool opening = false;

    if (g->phase != PHASE_ACTION) return RES_ERR_PHASE;

    if (g->isJollyTurn && g->pCount > 1) return RES_ERR_JOLLY_MUST_MELD;

    if (!g->hasOpenedHuman && g->turnMeldCount > 0) {
        if (g->turnPoints < 36) return RES_ERR_NEED_36;
        if (!game_has_pure_run_this_turn(g)) return RES_ERR_NEED_PURE_RUN;
        opening = true;
    }

    if (g->drawnFromDiscardId != NO_CARD && !g->discardCardUsed) return RES_ERR_MUST_MELD_DISCARD;

    for (i = 0; i < g->swappedJokerCount; i++) {
        uint8_t sid = g->swappedJokerIds[i];
        if (sid != cardId && game_find_in_hand(g->pHand, g->pCount, sid) != NO_CARD) return RES_ERR_MUST_MELD_JOKER;
    }
    for (i = 0; i < g->swappedJokerCount; i++) {
        if (g->swappedJokerIds[i] == cardId) return RES_ERR_CANNOT_DISCARD_JOKER;
    }

    idx = game_find_in_hand(g->pHand, g->pCount, cardId);
    if (idx == NO_CARD) return RES_ERR_CARD_NOT_IN_HAND;

    if (g->pCount == 1 && !g->hasOpenedHuman && !opening && !g->isJollyTurn)
        return RES_ERR_CANNOT_WIN_UNOPENED;

    /* every precondition passed: commit the whole action at once */
    g->lastWinner = WIN_NONE;
    g->lastScore = 0;
    if (opening) {
        g->hasOpenedHuman = true;
        g->turnMeldCount = 0;
        g->turnAddCount = 0;
        g->addCardCount = 0;
    }

    card = g->pHand[idx];
    remove_at(g->pHand, &g->pCount, idx);
    card.rep = NO_REP;
    g->discard[g->discardLen++] = card;
    g->lastDiscardId = card.id;

    if (g->pCount == 0) {
        g->lastWinner = WIN_HUMAN;
        g->lastScore = (int8_t)(-(int)g->cCount);
        return RES_OK;
    }

    observed_clear(g, cardId);

    g->turn = TURN_CPU;
    g->phase = PHASE_DRAW;
    game_reset_turn(g);
    return RES_OK;
}

uint8_t game_attempt_jolly(GameState *g)
{
    if (g->round < 3) return RES_ERR_JOLLY_ROUND;
    if (g->hasOpenedHuman) return RES_ERR_JOLLY_OPENED;
    if (g->pCount != 12) return RES_ERR_JOLLY_12CARDS;
    if (!g->hasBottom) return RES_ERR_JOLLY_NO_BOTTOM;
    if (g->phase != PHASE_DRAW) return RES_ERR_JOLLY_DRAW_ONLY;

    /* bottom keeps the Jolly Card's id while hasBottom is false; undo finds
     * that card by id instead of assuming it is still the last hand card */
    g->pHand[g->pCount++] = g->bottom;
    g->hasBottom = false;
    g->phase = PHASE_ACTION;
    g->isJollyTurn = true;
    return RES_OK;
}

uint8_t game_undo_jolly(GameState *g)
{
    uint8_t idx;
    if (g->phase != PHASE_ACTION) return RES_ERR_JOLLY_UNDO;
    if (!g->isJollyTurn) return RES_ERR_JOLLY_UNDO;
    if (g->turnMeldCount > 0 || g->turnAddCount > 0 || g->swappedJokerCount > 0) return RES_ERR_JOLLY_UNDO;

    idx = game_find_in_hand(g->pHand, g->pCount, g->bottom.id);
    if (idx == NO_CARD) return RES_ERR_JOLLY_UNDO;
    remove_at(g->pHand, &g->pCount, idx);
    g->bottom.rep = NO_REP;
    g->hasBottom = true;
    g->isJollyTurn = false;
    g->phase = PHASE_DRAW;
    return RES_OK;
}

uint8_t game_undo_kind(const GameState *g)
{
    if (g->turn != TURN_HUMAN || g->phase != PHASE_ACTION) return GAME_UNDO_NONE;
    if ((uint8_t)(g->turnMeldCount | g->turnAddCount | g->swappedJokerCount) == 0) {
        if (g->drawnFromDiscardId != NO_CARD) return GAME_UNDO_DRAW;
        if (g->isJollyTurn) return GAME_UNDO_JOLLY;
    }
    if ((g->turnMeldCount | g->turnAddCount) != 0 && !g->hasOpenedHuman)
        return GAME_UNDO_MELDS;
    return GAME_UNDO_NONE;
}

int8_t game_undo(GameState *g)
{
    uint8_t k = game_undo_kind(g);
    uint8_t r;
    switch (k) {
    case GAME_UNDO_DRAW: r = game_undo_draw(g); break;
    case GAME_UNDO_JOLLY: r = game_undo_jolly(g); break;
    case GAME_UNDO_MELDS: r = game_cancel_turn_melds(g); break;
    default: return 0;
    }
    return (r == RES_OK) ? (int8_t)k : (int8_t)(-(int)r);
}

/* ---------- CPU turn ---------- */

uint8_t game_cpu_draw(GameState *g)
{
    bool drawnFromDiscard = false;
    uint8_t choice;

    g->cpuDrawnId = NO_CARD;
    g->cpuTookDiscard = 0;
    g->drawnCardId = NO_CARD;

    if (g->phase != PHASE_DRAW) return 0xFF;

    choice = ai_cpu_draw_choice(g);
    g->drawnFromDiscardId = NO_CARD;

    if (choice == AI_DRAW_JOLLY && g->round >= 3 && !g->hasOpenedCpu &&
        g->cCount == 12 && g->hasBottom) {
        Card jc = g->bottom;
        jc.rep = NO_REP;
        g->cHand[g->cCount++] = jc;
        sort_hand(g->cHand, g->cCount);
        g->hasBottom = false;
        g->isJollyTurn = true;
        g->phase = PHASE_ACTION;
        g->drawnCardId = jc.id;
        g->cpuDrawnId = jc.id;
        return AI_DRAW_JOLLY;
    }

    if (choice == AI_DRAW_DISCARD && g->discardLen > 0) {
        if (game_draw_card(g, true) == RES_OK) drawnFromDiscard = true;
    }
    if (!drawnFromDiscard) {
        if (game_draw_card(g, false) != RES_OK) return 0xFF;
    }
    g->cpuDrawnId = g->drawnCardId;
    g->cpuTookDiscard = drawnFromDiscard ? 1 : 0;
    return drawnFromDiscard ? AI_DRAW_DISCARD : AI_DRAW_STOCK;
}

static void cpu_apply_addition(GameState *g, uint8_t mi, uint8_t cardId)
{
    uint8_t idx, len;
    Card c;

    if (mi >= g->meldCount) return;
    idx = game_find_in_hand(g->cHand, g->cCount, cardId);
    if (idx == NO_CARD) return;
    len = g->meldLen[mi];
    if (len >= MAX_MELD_CARDS) return;
    memcpy(e_cand, g->melds[mi], (unsigned int)len * sizeof(Card));
    c = g->cHand[idx];
    c.rep = NO_REP;
    e_cand[len] = c;
    len++;
    rules_organize(e_cand, len);
    memcpy(g->melds[mi], e_cand, (unsigned int)len * sizeof(Card));
    g->meldLen[mi] = len;
    remove_at(g->cHand, &g->cCount, idx);
}

void game_cpu_think(GameState *g)
{
    AiMove *move = &e_move;
    uint8_t m, i;

    g->cpuDiscardId = NO_CARD;
    g->cpuSwapped = 0;
    g->cpuMeldedBase = g->meldCount;

    ai_cpu_move(g, move);

    if (move->swapCount > 0) {
        if (game_attempt_joker_swap(g, move->swapMeld[0], move->swapCard[0]) == RES_OK) g->cpuSwapped = 1;
    }

    for (m = 0; m < move->meldCount; m++) {
        Card *mc = move->melds[m];
        uint8_t ml = move->meldLen[m];
        uint8_t ids[MAX_AI_MELD_LEN];

        if (!g->hasOpenedCpu) {
            MeldInfo mr = rules_validate(mc, ml);
            if (mr.type == MELD_RUN && mr.pure) g->hasPureCpu = true;
        }
        if (g->meldCount >= MAX_MELDS) continue;

        rules_organize(mc, ml);
        memcpy(g->melds[g->meldCount], mc, (unsigned int)ml * sizeof(Card));
        g->meldLen[g->meldCount] = ml;
        for (i = 0; i < ml; i++) ids[i] = mc[i].id;
        remove_ids(g->cHand, &g->cCount, ids, ml);
        g->meldCount++;
    }

    if (!g->hasOpenedCpu && move->meldCount > 0) g->hasOpenedCpu = true;

    for (i = 0; i < move->addCount; i++) {
        cpu_apply_addition(g, move->addMeld[i], move->addCard[i]);
    }

    if (move->hasDiscard) g->cpuDiscardId = move->discard.id;
}

uint8_t game_cpu_discard(GameState *g)
{
    uint8_t idx;
    Card d;

    g->lastWinner = WIN_NONE;
    g->lastScore = 0;

    if (g->cpuDiscardId != NO_CARD) {
        idx = game_find_in_hand(g->cHand, g->cCount, g->cpuDiscardId);
        if (idx != NO_CARD) {
            d = g->cHand[idx];
            remove_at(g->cHand, &g->cCount, idx);
            d.rep = NO_REP;
            g->discard[g->discardLen++] = d;
            g->lastDiscardId = d.id;
            g->cpuDiscardId = NO_CARD;

            if (g->cCount == 0) {
                g->lastWinner = WIN_CPU;
                g->lastScore = (int8_t)(-(int)g->pCount);
                return WIN_CPU;
            }
            g->round++;
            g->turn = TURN_HUMAN;
            g->phase = PHASE_DRAW;
            game_reset_turn(g);
            return WIN_NONE;
        }
    }

    /* fallback: random discard */
    if (g->cCount > 0) {
        idx = (uint8_t)(rng_next() % g->cCount);
        d = g->cHand[idx];
        remove_at(g->cHand, &g->cCount, idx);
        d.rep = NO_REP;
        g->discard[g->discardLen++] = d;
        g->lastDiscardId = d.id;
        g->cpuDiscardId = NO_CARD;

        if (g->cCount == 0) {
            g->lastWinner = WIN_CPU;
            g->lastScore = (int8_t)(-(int)g->pCount);
            return WIN_CPU;
        }
        g->round++;
        g->turn = TURN_HUMAN;
        g->phase = PHASE_DRAW;
        game_reset_turn(g);
        return WIN_NONE;
    }

    g->lastWinner = WIN_CPU;
    g->lastScore = (int8_t)(-(int)g->pCount);
    return WIN_CPU;
}

void game_cpu_turn(GameState *g)
{
    g->turn = TURN_CPU;
    game_cpu_draw(g);
    game_cpu_think(g);
    game_cpu_discard(g);
}
