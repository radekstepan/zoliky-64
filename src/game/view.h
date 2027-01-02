/*
 * view.h - pure content producers for the Zoliky/64 game screen
 *
 * Both the C64 renderer (src/c64/ui_game_render.c) and the host text harness
 * (tests/host/session_harness.c) read what is on the screen through these
 * functions, so host assertions describe exactly what the C64 draws.
 *
 * The interface is platform-neutral: it includes only src/game headers and
 * uses the shared bounded string builder `sbuf` for multi-part strings.
 */
#ifndef ZOLIKY_VIEW_H
#define ZOLIKY_VIEW_H

#include <stdint.h>
#include <stdbool.h>
#include "cards.h"
#include "engine.h"
#include "session.h"
#include "text.h"

/* where a card sits decides whether a joker shows its represented face:
 * only table melds draw a ghost joker; hand, discard and Jolly Card pile
 * cards never do */
#define PLACE_HAND   0
#define PLACE_MELD   1
#define PLACE_PILE   2
#define PLACE_TITLE  3

/* pile selectors for view_pile */
#define VIEW_STOCK   0
#define VIEW_DISCARD 1
#define VIEW_JOLLY   2

typedef struct {
    uint8_t rank;   /* RANK_* (0..12) for natural/ghost cards, 0xFF for a joker face */
    uint8_t suit;   /* SUIT_* (0..3) for natural/ghost cards, 0xFF for a joker face */
    uint8_t joker;  /* 1 = draw the joker star face */
    uint8_t ghost;  /* 1 = meld joker shown grey as its represented card */
    uint8_t red;    /* 1 = red ink (hearts/diamonds) */
} CardFace;

typedef struct {
    uint8_t id;
    CardFace face;
    uint8_t selected;
    uint8_t focused;
} ViewCard;

typedef struct {
    uint8_t count;
    ViewCard cards[MAX_HAND];
    int8_t focus;
    uint8_t focusShown;   /* 1 when the focused card outline is drawn */
} ViewHand;

typedef struct {
    uint8_t id;
    uint8_t count;
    uint8_t focused;
    ViewCard cards[MAX_MELD_CARDS];
} ViewMeld;

typedef struct {
    uint8_t present;
    ViewCard card;
} ViewPile;

typedef struct {
    uint8_t count;
    uint8_t id[SESS_ACT_MAX];
    uint8_t enabled[SESS_ACT_MAX];
    uint8_t focus;         /* index into id[], or 0xFF when the zone is inactive */
} ViewActions;

typedef struct {
    const char *text;
    uint8_t color;
} ViewText;

typedef struct {
    const char *line1;
    const char *line2;
} ViewMeldMsgs;

/* card face as drawn in the given place (ghost jokers only at PLACE_MELD) */
void view_card_face(const Card *c, uint8_t place, CardFace *out);

/* hand contents with selection and focus flags */
void view_hand(const GameState *g, const SessionState *s, ViewHand *out);

/* one table meld (cards are already organized by the engine) */
void view_meld(const GameState *g, uint8_t mi, const SessionState *s, ViewMeld *out);

/* stock, discard top card or face-up Jolly Card */
void view_pile(const GameState *g, uint8_t which, ViewPile *out);

/* action bar model for the current turn (refreshes the session's list) */
uint8_t view_actions(SessionState *s, const GameState *g, ViewActions *out);

/* status row: active message or the turn-dependent default */
void view_status(const GameState *g, const SessionState *s, ViewText *out);

/* turn banner text */
const char *view_banner(const GameState *g);

/* difficulty names and shared action labels, defined here so the C64
 * screens and the host harness read the same strings */
extern const char *const diff_names[3];
extern const char txt_jolly[];
extern const char txt_menu[];

/* action label, result message and difficulty name */
const char *view_act_label(uint8_t id);
const char *view_res_text(uint8_t r);
const char *view_diff_name(uint8_t difficulty);

/* top bar "ROUND n" and CPU info row contents */
void view_round_text(const GameState *g, TextBuf *out);
void view_cpu_open(const GameState *g, ViewText *out);
void view_cpu_cards(const GameState *g, TextBuf *out);

/* meld header ("N MELD(S)" plus "+" when any meld is longer than 13) */
void view_meld_header(const GameState *g, TextBuf *out);
/* empty-table message lines (both NULL when the table has melds) */
void view_meld_msgs(const GameState *g, ViewMeldMsgs *out);

#endif
