/*
 * ai.h - deterministic rule-based CPU opponent (zoliky-95 descendant + hard AI engine)
 */
#ifndef ZOLIKY_AI_H
#define ZOLIKY_AI_H

#include "engine.h"

#define AI_WORK_LIMIT 3200u /* per-turn AI work budget (DP/search units) */
#define AI_CAND_EASY  64u   /* difficulty-aware candidate caps */
#define AI_CAND_MEDIUM 160u
#define AI_CAND_HARD  392u

#define AI_DRAW_STOCK   0u
#define AI_DRAW_DISCARD 1u
#define AI_DRAW_JOLLY   2u

extern uint16_t ai_work_used;   /* work units spent by the last CPU move */
extern uint8_t  ai_budget_hits; /* budget trips during the last CPU move */
extern uint16_t ai_cand_limit;  /* candidate cap used by the last CPU move */

#define MAX_AI_MELDS 4      /* a 13-card hand holds at most 4 melds */
#define MAX_AI_MELD_LEN 5
#define MAX_AI_ADDS 13      /* every card in hand can in theory be laid off */
#define MAX_AI_SWAPS 4

typedef struct {
    Card melds[MAX_AI_MELDS][MAX_AI_MELD_LEN];
    uint8_t meldLen[MAX_AI_MELDS];
    uint8_t meldCount;
    uint8_t addCount;
    uint8_t addMeld[MAX_AI_ADDS];   /* target meld index (table + new melds) */
    uint8_t addCard[MAX_AI_ADDS];   /* hand card id */
    bool hasDiscard;
    Card discard;
    uint8_t swapCount;
    uint8_t swapMeld[MAX_AI_SWAPS]; /* table meld indices */
    uint8_t swapCard[MAX_AI_SWAPS]; /* hand card ids */
} AiMove;

/* Decide what the CPU draws at the start of its turn (does not mutate g).
 * Returns AI_DRAW_STOCK / AI_DRAW_DISCARD / AI_DRAW_JOLLY. */
uint8_t ai_cpu_draw_choice(const GameState *g);

/* calculateCpuMove()/hard engine: fills "out" from the CPU seat of the game
 * state, after the draw. Includes optional joker swaps, new melds, lay-offs
 * onto existing/new melds and the discard. Uses rng_next() for easy/medium
 * difficulty decisions like zoliky-95. */
void ai_cpu_move(const GameState *g, AiMove *out);

/* temporary scratch memory (>= sizeof(GameState)) available while AI is idle */
void *ai_scratch(void);

#endif
