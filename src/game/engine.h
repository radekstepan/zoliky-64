/*
 * engine.h - game state and turn actions (port of zoliky-95 GameState + action modules)
 */
#ifndef ZOLIKY_ENGINE_H
#define ZOLIKY_ENGINE_H

#include "cards.h"
#include "rules.h"

#define MAX_HAND        16
#define MAX_MELDS       16
#define MAX_MELD_CARDS  16
#define MAX_ADDS        16
#define MAX_SWAPS       4

#define TURN_HUMAN      0
#define TURN_CPU        1
#define PHASE_DRAW      0
#define PHASE_ACTION    1

#define DIFF_EASY       0
#define DIFF_MEDIUM     1
#define DIFF_HARD       2

#define WIN_NONE        0
#define WIN_HUMAN       1
#define WIN_CPU         2

/* result codes (0 = success) */
#define RES_OK                          0
#define RES_ERR_PHASE                   1   /* action not allowed in this phase */
#define RES_ERR_ROUND                   2   /* melding/discard draw not allowed before round 3 */
#define RES_ERR_INVALID_MELD            3
#define RES_ERR_TABLE_FULL              4
#define RES_ERR_NEED_36                 5   /* opening needs 36+ points */
#define RES_ERR_NEED_PURE_RUN           6   /* opening needs a pure run */
#define RES_ERR_CANNOT_ADD              7
#define RES_ERR_MUST_OPEN_SWAP          8
#define RES_ERR_NO_JOKER                9
#define RES_ERR_JOKER_NO_POS           10
#define RES_ERR_CARD_NOT_IN_HAND       11
#define RES_ERR_SWAP_MISMATCH          12
#define RES_ERR_SET_NOT_FOUR           13
#define RES_ERR_DECK_EMPTY             14
#define RES_ERR_NO_DISCARD             15
#define RES_ERR_JOLLY_MUST_MELD        16
#define RES_ERR_MUST_MELD_DISCARD      17
#define RES_ERR_MUST_MELD_JOKER        18
#define RES_ERR_CANNOT_DISCARD_JOKER   19
#define RES_ERR_CANNOT_WIN_UNOPENED    20
#define RES_ERR_JOLLY_ROUND            21
#define RES_ERR_JOLLY_OPENED           22
#define RES_ERR_JOLLY_12CARDS          23
#define RES_ERR_JOLLY_NO_BOTTOM        24
#define RES_ERR_JOLLY_DRAW_ONLY        25
#define RES_ERR_MELD_INDEX             26
#define RES_ERR_CANNOT_UNDO            27
#define RES_ERR_JOLLY_UNDO             28

/* turn-undo classification (game_undo_kind/game_undo) */
#define GAME_UNDO_NONE                  0
#define GAME_UNDO_DRAW                  1
#define GAME_UNDO_JOLLY                 2
#define GAME_UNDO_MELDS                 3

typedef struct {
    uint8_t meldIndex;
    uint8_t start;
    uint8_t count;
} TurnAdd;

typedef struct {
    Card deck[NUM_CARDS];
    uint8_t deckLen;

    Card discard[NUM_CARDS];
    uint8_t discardLen;

    Card pHand[MAX_HAND];
    uint8_t pCount;

    Card cHand[MAX_HAND];
    uint8_t cCount;

    uint8_t meldCount;
    uint8_t meldLen[MAX_MELDS];
    Card melds[MAX_MELDS][MAX_MELD_CARDS];

    Card bottom;
    bool hasBottom;

    uint8_t turn;           /* TURN_HUMAN / TURN_CPU */
    uint8_t phase;          /* PHASE_DRAW / PHASE_ACTION */
    uint16_t round;         /* 1, 2 = no melding; 3+ = game */
    uint8_t difficulty;     /* DIFF_EASY / DIFF_MEDIUM / DIFF_HARD */

    bool hasOpenedHuman;
    bool hasOpenedCpu;
    bool hasPureHuman;
    bool hasPureCpu;

    uint8_t turnMelds[MAX_MELDS];
    uint8_t turnMeldCount;
    uint16_t turnPoints;

    TurnAdd turnAdds[MAX_ADDS];
    uint8_t turnAddCount;
    Card addCards[MAX_HAND];
    uint8_t addCardCount;

    uint8_t drawnFromDiscardId;     /* NO_CARD if none */
    bool discardCardUsed;
    uint8_t swappedJokerIds[MAX_SWAPS];
    uint8_t swappedJokerCount;
    bool isJollyTurn;

    uint8_t observed[14];           /* bitset over card ids (human took from discard) */

    /* bookkeeping for the split CPU turn and last action */
    uint8_t lastWinner;             /* WIN_* */
    int8_t lastScore;
    uint8_t drawnCardId;            /* last drawn card (human or cpu) */
    uint8_t lastDiscardId;          /* last discarded card */
    uint8_t cpuDrawnId;
    uint8_t cpuDiscardId;
    uint8_t cpuTookDiscard;
    uint8_t cpuMeldedBase;          /* first meld index added by CPU in think */
    uint8_t cpuSwapped;
} GameState;

/* ---------- lifecycle ---------- */
void game_init(GameState *g);
void game_reset_turn(GameState *g);

/* ---------- save validation ---------- */
bool game_state_valid(const GameState *s);
bool game_state_restore(GameState *dst, const GameState *src);

/* ---------- helpers ---------- */
uint8_t game_find_in_hand(const Card *hand, uint8_t n, uint8_t id);
bool game_is_opening_met(const GameState *g);
bool game_can_take_jolly(const GameState *g);
bool game_is_created_this_turn(const GameState *g, uint8_t meldIndex);
bool game_has_pure_run_this_turn(const GameState *g);

/* ---------- human actions ---------- */
uint8_t game_draw_card(GameState *g, bool fromDiscard);     /* sets drawnCardId; RES_* */
uint8_t game_undo_draw(GameState *g);
uint8_t game_attempt_meld(GameState *g, const uint8_t *ids, uint8_t n);
uint8_t game_add_to_meld(GameState *g, uint8_t meldIndex, const uint8_t *ids, uint8_t n);
uint8_t game_find_add_meld(const GameState *g, uint8_t cardId);
uint8_t game_attempt_joker_swap(GameState *g, uint8_t meldIndex, uint8_t handCardId);
uint8_t game_cancel_turn_melds(GameState *g);
uint8_t game_attempt_discard(GameState *g, uint8_t cardId);
uint8_t game_attempt_jolly(GameState *g);
uint8_t game_undo_jolly(GameState *g);

/* Undo eligibility and dispatch live in the engine: draws, Jolly takes and
 * meld/addition cancellations are explicit inverse operations; joker swaps
 * are not undone and are accounted for by the classification. */
uint8_t game_undo_kind(const GameState *g);
/* Returns 0 when nothing can be undone, the positive GAME_UNDO_* kind on
 * success, or the negated RES_ERR_* code on failure. */
int8_t game_undo(GameState *g);

/* ---------- CPU turn (split so the UI can pace it) ---------- */
uint8_t game_cpu_draw(GameState *g);            /* 0 = stock, 1 = discard, 0xFF = fail */
void game_cpu_think(GameState *g);              /* AI: joker swap + melds, prepares discard */
uint8_t game_cpu_discard(GameState *g);         /* WIN_* */
void game_cpu_turn(GameState *g);               /* full turn */

#endif
