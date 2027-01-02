/*
 * view.c - pure content producers for the Zoliky/64 game screen
 *
 * Everything here is platform-neutral: no pixels, no colour RAM, no hard-
 * ware. The C64 renderer turns these values into cells and bitmaps; the host
 * harness prints them as a 40-column text screen.
 */
#include "view.h"
#include "rules.h"
#include <string.h>

/* shared with the C64 UI screens (declared in ui_internal.h and view.h) */
#pragma data( data )
const char *const diff_names[3] = { "EASY", "NORMAL", "HARD" };
const char txt_jolly[] = "JOLLY";
const char txt_menu[] = "MENU";
#pragma data( data )

void view_card_face(const Card *c, uint8_t place, CardFace *out)
{
    uint8_t joker = card_is_joker(c) ? 1 : 0;
    uint8_t ghost = (joker && place == PLACE_MELD && c->rep != NO_REP) ? 1 : 0;
    uint8_t suit;

    out->ghost = ghost;
    out->joker = (joker && !ghost) ? 1 : 0;
    if (joker && !ghost) {
        out->rank = 0xFF;
        out->suit = 0xFF;
        out->red = 0;
        return;
    }
    if (ghost) {
        suit = code_suit(c->rep);
        out->rank = code_rank(c->rep);
        out->suit = suit;
    } else {
        suit = card_suit(c);
        out->rank = card_rank(c);
        out->suit = suit;
    }
    out->red = (suit == SUIT_HEARTS || suit == SUIT_DIAMONDS) ? 1 : 0;
}

void view_hand(const GameState *g, const SessionState *s, ViewHand *out)
{
    uint8_t i;

    out->count = g->pCount;
    out->focusShown = (g->turn == TURN_HUMAN && s->zone == ZONE_HAND &&
                       g->pCount > 0) ? 1 : 0;
    out->focus = out->focusShown ? s->handFocus : (int8_t)-1;
    if (out->focusShown) {
        if (out->focus < 0) out->focus = 0;
        if (out->focus >= (int8_t)g->pCount) out->focus = (int8_t)(g->pCount - 1);
    }
    for (i = 0; i < g->pCount; i++) {
        ViewCard *vc = &out->cards[i];
        vc->id = g->pHand[i].id;
        view_card_face(&g->pHand[i], PLACE_HAND, &vc->face);
        vc->selected = sess_sel_get(s, vc->id) ? 1 : 0;
        vc->focused = (out->focusShown && (int8_t)i == out->focus) ? 1 : 0;
    }
}

void view_meld(const GameState *g, uint8_t mi, const SessionState *s, ViewMeld *out)
{
    uint8_t i;
    uint8_t len = (mi < g->meldCount) ? g->meldLen[mi] : 0;

    out->id = mi;
    out->count = len;
    out->focused = (s->zone == ZONE_TABLE && s->tableFocus == mi &&
                    mi < g->meldCount) ? 1 : 0;
    for (i = 0; i < len; i++) {
        ViewCard *vc = &out->cards[i];
        vc->id = g->melds[mi][i].id;
        view_card_face(&g->melds[mi][i], PLACE_MELD, &vc->face);
        vc->selected = 0;
        vc->focused = 0;
    }
}

void view_pile(const GameState *g, uint8_t which, ViewPile *out)
{
    out->present = 0;
    out->card.id = NO_CARD;
    out->card.selected = 0;
    out->card.focused = 0;
    memset(&out->card.face, 0, sizeof(out->card.face));
    if (which == VIEW_STOCK) {
        /* the stock pile is always drawn as a card back */
        out->present = 1;
    } else if (which == VIEW_DISCARD) {
        if (g->discardLen > 0) {
            out->present = 1;
            out->card.id = g->discard[g->discardLen - 1].id;
            view_card_face(&g->discard[g->discardLen - 1], PLACE_PILE, &out->card.face);
        }
    } else if (which == VIEW_JOLLY) {
        if (g->hasBottom) {
            out->present = 1;
            out->card.id = g->bottom.id;
            view_card_face(&g->bottom, PLACE_PILE, &out->card.face);
        }
    }
}

uint8_t view_actions(SessionState *s, const GameState *g, ViewActions *out)
{
    uint8_t i;
    uint8_t n = sess_build_actions(s, g);

    out->count = n;
    for (i = 0; i < n; i++) {
        out->id[i] = s->actList[i];
        out->enabled[i] = s->actEn[i];
    }
    out->focus = (s->zone == ZONE_ACTIONS && s->actionFocus < n) ? s->actionFocus : 0xFF;
    return n;
}

static const char *status_default(const GameState *g, const SessionState *s, uint8_t *kc)
{
    *kc = COL_LTGREEN;

    if (g->turn != TURN_HUMAN) {
        *kc = COL_CYAN;
        return "WATCH THE TABLE - CPU IS PLAYING";
    }
    if (s->zone == ZONE_TABLE && g->meldCount > 0) {
        uint8_t mi = (s->tableFocus < g->meldCount) ? s->tableFocus : 0;
        MeldInfo r = rules_validate(g->melds[mi], g->meldLen[mi]);
        *kc = COL_CYAN;
        text_reset(&sbuf);
        text_app(&sbuf, "MELD ");
        text_appu(&sbuf, (uint8_t)(mi + 1));
        text_app(&sbuf, (r.type == MELD_RUN) ? " RUN " : " SET ");
        text_appu(&sbuf, r.points);
        text_app(&sbuf, "P - FIRE: ADD OR SWAP");
        return sbuf.data;
    }
    if (g->phase == PHASE_DRAW) {
        if (g->round < 3) return "ROUNDS 1-2: DRAW AND DISCARD ONLY";
        if (game_can_take_jolly(g)) {
            *kc = COL_YELLOW;
            return "JOLLY HAND READY! PRESS J OR FIRE";
        }
        return "DRAW: D=STOCK  P=TAKE PILE  UP=MELDS";
    }
    {
        uint8_t sc = sess_count_selected(s, g);
        if (g->isJollyTurn) {
            *kc = COL_YELLOW;
            return "JOLLY: MELD ALL BUT ONE, THEN DISCARD";
        }
        if (!g->hasOpenedHuman && (g->turnMeldCount > 0 || g->turnPoints > 0)) {
            *kc = COL_YELLOW;
            text_reset(&sbuf);
            text_app(&sbuf, "OPENING: ");
            text_appu(&sbuf, g->turnPoints);
            text_app(&sbuf, "/36 PTS  PURE RUN: ");
            text_app(&sbuf, game_has_pure_run_this_turn(g) ? "YES" : "NO");
                return sbuf.data;
        }
        if (g->drawnFromDiscardId != NO_CARD && !g->discardCardUsed) {
            *kc = COL_YELLOW;
            text_reset(&sbuf);
            text_app(&sbuf, "YOU TOOK ");
            text_app_card(&sbuf, &g->discard[g->discardLen - 1]);
            text_app(&sbuf, " - MELD IT THIS TURN!");
                return sbuf.data;
        }
        if (g->swappedJokerCount > 0) {
            *kc = COL_YELLOW;
            return "MELD THE SWAPPED JOKER BEFORE DISCARDING";
        }
        if (sc == 0) return "SELECT CARDS, THEN MELD OR ADD THEM";
        if (sc == 1) return "1 CARD: X=DISCARD  FIRE ON MELD=ADD/SWAP";
        text_reset(&sbuf);
        text_appu(&sbuf, sc);
        text_app(&sbuf, " SELECTED - M=MELD  UP=ADD TO MELD");
        return sbuf.data;
    }
}

void view_status(const GameState *g, const SessionState *s, ViewText *out)
{
    if (s->msgTimer > 0 && sess_msg[0]) {
        out->text = sess_msg;
        out->color = s->msgColor;
        return;
    }
    out->text = status_default(g, s, &out->color);
}

const char *view_banner(const GameState *g)
{
    if (g->lastWinner != WIN_NONE) return "GAME OVER";
    if (g->turn == TURN_HUMAN) {
        if (g->phase == PHASE_DRAW) return "YOUR TURN: DRAW A CARD";
        return "YOUR TURN: MELD, EXTEND OR DISCARD";
    }
    return cpu_thinking_msg;
}

const char *view_act_label(uint8_t id)
{
    switch (id) {
    case ACT_DRAW: return "DRAW";
    case ACT_TAKE: return "TAKE PILE";
    case ACT_JOLLY: return txt_jolly;
    case ACT_MELD: return "MELD";
    case ACT_DISCARD: return "DISCARD";
    case ACT_UNDO: return "UNDO";
    case ACT_SORT: return "SORT";
    default: return txt_menu;
    }
}

const char *view_res_text(uint8_t r)
{
    return sess_res_text(r);
}

const char *view_diff_name(uint8_t difficulty)
{
    return diff_names[difficulty < 3 ? difficulty : 1];
}

void view_round_text(const GameState *g, TextBuf *out)
{
    text_reset(out);
    text_app(out, "ROUND ");
    text_appu(out, g->round);
}

void view_cpu_open(const GameState *g, ViewText *out)
{
    if (g->hasOpenedCpu) {
        out->text = "OPENED";
        out->color = COL_LTGREEN;
    } else if (g->round < 3) {
        out->text = "NO MELDS YET";
        out->color = COL_GREY;
    } else {
        out->text = "NOT OPENED";
        out->color = COL_LTRED;
    }
}

void view_cpu_cards(const GameState *g, TextBuf *out)
{
    text_reset(out);
    text_app(out, "CARDS ");
    text_appu(out, g->cCount);
}

void view_meld_header(const GameState *g, TextBuf *out)
{
    uint8_t i;
    text_reset(out);
    text_appu(out, g->meldCount);
    text_app(out, (g->meldCount == 1) ? " MELD" : " MELDS");
    for (i = 0; i < g->meldCount; i++) {
        if (g->meldLen[i] > 13) { text_app(out, "+"); break; }
    }
}

void view_meld_msgs(const GameState *g, ViewMeldMsgs *out)
{
    out->line1 = 0;
    out->line2 = 0;
    if (g->meldCount != 0) return;
    if (g->round < 3) {
        out->line1 = "NO MELDS IN ROUNDS 1-2";
    } else {
        out->line1 = "EMPTY TABLE";
        out->line2 = "ROUND 3+ MELDS OPEN";
    }
}
