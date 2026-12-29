/*
 * ai.h - deterministic rule-based CPU opponent (port of zoliky-95 src/core/ai.ts)
 */
#ifndef ZOLIKY_AI_H
#define ZOLIKY_AI_H

#include "engine.h"

#define AI_WORK_LIMIT 3200u /* per-turn AI work budget (DP/search units) */
#define AI_CAND_EASY  64u   /* difficulty-aware candidate caps */
#define AI_CAND_MEDIUM 160u
#define AI_CAND_HARD  392u

extern uint16_t ai_work_used;   /* work units spent by the last CPU move */
extern uint8_t  ai_budget_hits; /* budget trips during the last CPU move */
extern uint16_t ai_cand_limit;  /* candidate cap used by the last CPU move */

#define MAX_AI_MELDS 5      /* a 13-card hand holds at most 4 melds */
#define MAX_AI_MELD_LEN 5
#define MAX_AI_SWAPS 8

typedef struct {
    Card melds[MAX_AI_MELDS][MAX_AI_MELD_LEN];
    uint8_t meldLen[MAX_AI_MELDS];
    uint8_t meldCount;
    bool hasDiscard;
    Card discard;
    uint8_t swapCount;
    uint8_t swapMeld[MAX_AI_SWAPS];   /* table meld indices */
    uint8_t swapCard[MAX_AI_SWAPS];   /* hand card ids */
} AiMove;

/* calculateCpuMove(): fills "out" from the CPU seat of the game state.
 * Uses rng_next() for the medium-difficulty swap skip and the easy/random
 * discard choices, exactly like zoliky-95 uses Math.random(). */
void ai_cpu_move(const GameState *g, AiMove *out);

/* temporary scratch memory (>= sizeof(GameState)) available while AI is idle */
void *ai_scratch(void);

#endif
