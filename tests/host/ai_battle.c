/*
 * ai_battle.c - fast host-only AI battle test for Zoliky/64.
 *
 * Plays full games through the real rules/engine (CPU uses game_cpu_draw/
 * think/discard; the human seat uses ai_cpu_move through the human action
 * API) and checks full-state invariants, card conservation, save validation,
 * engine error returns, stalls and AI work-budget statistics.
 *
 * Build: make build/ai_battle
 * Run:   ./build/ai_battle --games 2000 --cpu hard --human hard
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../src/game/cards.h"
#include "../../src/game/rules.h"
#include "../../src/game/engine.h"
#include "../../src/game/ai.h"
#include "meld_invariants.h"

static uint32_t rng_state = 0x12345678u;
uint8_t rng_next(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return (uint8_t)(rng_state >> 24);
}
void rng_seed(uint16_t seed)
{
    rng_state = (uint32_t)seed * 2654435761u + 1u;
}

static const char *battle_err_msg;
static int battle_err_seed = -1;
static int battle_stall_seed = -1;
static int battle_err_round;
static int battle_err_turn;

typedef struct {
    long games, cpu_wins, human_wins, stalls, errors;
    long rounds, max_round;
    long cpu_turns, human_turns;
    long cpu_take_discard, cpu_jolly, cpu_swaps, cpu_budget_turns;
    long human_take_discard, human_jolly;
    long inv_errors, engine_errors;
    uint16_t max_work;
    uint32_t sum_work;
    long work_samples;
} BattleStats;

static int total_cards(const GameState *g)
{
    int t = g->deckLen + g->discardLen + g->pCount + g->cCount + (g->hasBottom ? 1 : 0);
    uint8_t i;
    for (i = 0; i < g->meldCount; i++) t += g->meldLen[i];
    return t;
}

static int check_invariants(const GameState *g)
{
    uint8_t seen[NUM_CARDS];
    uint8_t i, j;
    if (!g || total_cards(g) != NUM_CARDS) return 0;
    if (!game_state_valid(g)) return 0;
    if (g->deckLen > NUM_CARDS || g->discardLen > NUM_CARDS) return 0;
    if (g->pCount > MAX_HAND || g->cCount > MAX_HAND) return 0;
    if (g->meldCount > MAX_MELDS || g->turnMeldCount > MAX_MELDS) return 0;
    if (g->turnAddCount > MAX_ADDS || g->addCardCount > MAX_HAND) return 0;
    if (g->swappedJokerCount > MAX_SWAPS) return 0;
    if (g->turn > TURN_CPU || g->phase > PHASE_ACTION || g->difficulty > DIFF_HARD) return 0;
    memset(seen, 0, sizeof(seen));
    for (i = 0; i < g->deckLen; i++) seen[g->deck[i].id]++;
    for (i = 0; i < g->discardLen; i++) seen[g->discard[i].id]++;
    for (i = 0; i < g->pCount; i++) seen[g->pHand[i].id]++;
    for (i = 0; i < g->cCount; i++) seen[g->cHand[i].id]++;
    if (g->hasBottom) seen[g->bottom.id]++;
    for (i = 0; i < g->meldCount; i++) {
        if (g->meldLen[i] < 3 || g->meldLen[i] > MAX_MELD_CARDS) return 0;
        for (j = 0; j < g->meldLen[i]; j++) seen[g->melds[i][j].id]++;
        if (!meld_canonical(g->melds[i], g->meldLen[i])) return 0;
    }
    for (i = 0; i < NUM_CARDS; i++) {
        if (seen[i] != 1) return 0;
    }
    if (g->drawnFromDiscardId != NO_CARD && g->drawnFromDiscardId >= NUM_CARDS) return 0;
    return 1;
}

static uint8_t parse_diff(const char *s)
{
    if (strcmp(s, "easy") == 0) return DIFF_EASY;
    if (strcmp(s, "medium") == 0 || strcmp(s, "normal") == 0) return DIFF_MEDIUM;
    return DIFF_HARD;
}

static const char *diff_name(uint8_t d)
{
    return d == DIFF_EASY ? "easy" : (d == DIFF_MEDIUM ? "medium" : "hard");
}

static void human_proxy(const GameState *g, uint8_t diff, GameState *p)
{
    *p = *g;
    memcpy(p->cHand, g->pHand, (size_t)g->pCount * sizeof(Card));
    p->cCount = g->pCount;
    p->hasOpenedCpu = g->hasOpenedHuman;
    memcpy(p->pHand, g->cHand, (size_t)g->cCount * sizeof(Card));
    p->pCount = g->cCount;
    memset(p->observed, 0, sizeof(p->observed));
    p->difficulty = diff;
}

/* Play one human turn with the engine's planner.  Returns 0 for OK, 1 for
 * game over (winner set), -1 for an engine error. */
static int human_err(const char *msg)
{
    if (!battle_err_msg) battle_err_msg = msg;
    return -1;
}

static int human_turn(GameState *g, uint8_t diff, BattleStats *st)
{
    GameState proxy;
    AiMove mv;
    uint8_t i;

    if (g->turn != TURN_HUMAN) return human_err("not human turn");
    if (g->phase == PHASE_DRAW) {
        uint8_t choice;
        human_proxy(g, diff, &proxy);
        choice = ai_cpu_draw_choice(&proxy);
        if (choice == AI_DRAW_JOLLY) {
            if (game_attempt_jolly(g) != RES_OK) return human_err("human jolly");
            st->human_jolly++;
        } else if (choice == AI_DRAW_DISCARD) {
            if (game_draw_card(g, true) != RES_OK) return human_err("human draw discard");
            st->human_take_discard++;
        } else {
            if (game_draw_card(g, false) != RES_OK) return human_err("human draw stock");
        }
        if (g->pCount > 1) sort_hand(g->pHand, g->pCount);
        if (!check_invariants(g)) return -2;
    }
    if (g->phase == PHASE_ACTION) {
        human_proxy(g, diff, &proxy);
        ai_cpu_move(&proxy, &mv);
        if (g->round >= 3) {
            if (mv.swapCount > 0) {
                if (game_attempt_joker_swap(g, mv.swapMeld[0], mv.swapCard[0]) != RES_OK)
                    return human_err("human swap");
                if (g->pCount > 1) sort_hand(g->pHand, g->pCount);
                if (!check_invariants(g)) return -2;
            }
            for (i = 0; i < mv.meldCount; i++) {
                uint8_t ids[MAX_AI_MELD_LEN], k;
                for (k = 0; k < mv.meldLen[i]; k++) ids[k] = mv.melds[i][k].id;
                if (game_attempt_meld(g, ids, mv.meldLen[i]) != RES_OK) return human_err("human meld");
                if (g->lastWinner != WIN_NONE) return 1;
                if (!check_invariants(g)) return -2;
            }
            for (i = 0; i < mv.addCount; i++) {
                uint8_t id = mv.addCard[i];
                if (game_add_to_meld(g, mv.addMeld[i], &id, 1) != RES_OK) return human_err("human add");
                if (g->lastWinner != WIN_NONE) return 1;
                if (!check_invariants(g)) return -2;
            }
        }
        if (g->lastWinner != WIN_NONE) return 1;
        if (mv.hasDiscard) {
            if (game_attempt_discard(g, mv.discard.id) != RES_OK) return human_err("human discard");
        } else if (g->pCount != 0) {
            return human_err("human no discard");
        }
        if (g->lastWinner != WIN_NONE) return 1;
        if (!check_invariants(g)) return -2;
    }
    return 0;
}

static int cpu_err(const char *msg)
{
    if (!battle_err_msg) battle_err_msg = msg;
    return -1;
}

static int cpu_turn(GameState *g, BattleStats *st)
{
    uint8_t src, w;
    if (g->turn != TURN_CPU) return cpu_err("not cpu turn");
    src = game_cpu_draw(g);
    if (src == AI_DRAW_DISCARD) st->cpu_take_discard++;
    if (src == AI_DRAW_JOLLY) st->cpu_jolly++;
    if (!check_invariants(g)) return -2;
    game_cpu_think(g);
    if (ai_work_used > st->max_work) st->max_work = ai_work_used;
    st->sum_work += ai_work_used;
    st->work_samples++;
    if (ai_budget_hits) st->cpu_budget_turns++;
    if (g->cpuSwapped) st->cpu_swaps++;
    if (!check_invariants(g)) return -2;
    w = game_cpu_discard(g);
    if (w == WIN_CPU) return 1;
    if (!check_invariants(g)) return -2;
    return 0;
}

static int play_game(int seed, uint8_t cpu_diff, uint8_t human_diff, BattleStats *st)
{
    GameState g;
    int steps = 0, r;

    rng_seed((uint16_t)(seed & 0xFFFF));
    game_init(&g);
    g.difficulty = cpu_diff;
    while (steps++ < 20000) {
        if (!check_invariants(&g)) { st->inv_errors++; return -2; }
        if (g.lastWinner != WIN_NONE) break;
        if (g.round > 3000) { st->stalls++; if (battle_stall_seed < 0) battle_stall_seed = seed; return 0; }
        if (g.turn == TURN_HUMAN) {
            r = human_turn(&g, human_diff, st);
            st->human_turns++;
        } else {
            r = cpu_turn(&g, st);
            st->cpu_turns++;
        }
        if (r == -2) { st->inv_errors++; if (!battle_err_msg) battle_err_msg = "invariant"; if (battle_err_seed < 0) { battle_err_seed = seed; battle_err_round = g.round; battle_err_turn = g.turn; } return -2; }
        if (r < 0) { st->engine_errors++; if (battle_err_seed < 0) { battle_err_seed = seed; battle_err_round = g.round; battle_err_turn = g.turn; } return -1; }
        if (r == 1 || g.lastWinner != WIN_NONE) break;
    }
    if (g.lastWinner == WIN_CPU) st->cpu_wins++;
    else if (g.lastWinner == WIN_HUMAN) st->human_wins++;
    else { st->stalls++; if (battle_stall_seed < 0) battle_stall_seed = seed; }
    st->rounds += g.round;
    if (g.round > st->max_round) st->max_round = g.round;
    return 0;
}

int main(int argc, char **argv)
{
    int games = 500;
    uint8_t cpu_diff = DIFF_HARD, human_diff = DIFF_HARD;
    int seed = 1;
    BattleStats st;
    int i, bad = 0;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--games") == 0 && i + 1 < argc) games = atoi(argv[++i]);
        else if (strcmp(argv[i], "--cpu") == 0 && i + 1 < argc) cpu_diff = parse_diff(argv[++i]);
        else if (strcmp(argv[i], "--human") == 0 && i + 1 < argc) human_diff = parse_diff(argv[++i]);
        else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) seed = atoi(argv[++i]);
        else {
            fprintf(stderr, "usage: %s [--games N] [--cpu hard|medium|easy] "
                            "[--human hard|medium|easy] [--seed N]\n", argv[0]);
            return 2;
        }
    }
    memset(&st, 0, sizeof(st));
    st.games = games;
    for (i = 0; i < games; i++) {
        int r = play_game(seed + i, cpu_diff, human_diff, &st);
        if (r != 0) bad++;
    }
    printf("ai-battle: games=%ld cpu=%s human=%s cpu_wins=%ld human_wins=%ld "
           "stalls=%ld inv_errors=%ld engine_errors=%ld avg_round=%.1f max_round=%ld\n",
           st.games, diff_name(cpu_diff), diff_name(human_diff),
           st.cpu_wins, st.human_wins, st.stalls, st.inv_errors, st.engine_errors,
           games ? (double)st.rounds / games : 0.0, st.max_round);
    printf("ai-battle: turns cpu=%ld human=%ld cpu_take_discard=%ld cpu_jolly=%ld "
           "cpu_swaps=%ld human_take_discard=%ld human_jolly=%ld "
           "max_work=%u avg_work=%.0f budget_turns=%ld\n",
           st.cpu_turns, st.human_turns, st.cpu_take_discard, st.cpu_jolly,
           st.cpu_swaps, st.human_take_discard, st.human_jolly,
           (unsigned)st.max_work,
           st.work_samples ? (double)st.sum_work / st.work_samples : 0.0,
           st.cpu_budget_turns);
    if (st.inv_errors || st.engine_errors) {
        printf("ai-battle: first error seed=%d round=%d turn=%d: %s\n",
               battle_err_seed, battle_err_round, battle_err_turn,
               battle_err_msg ? battle_err_msg : "?");
    }
    if (st.stalls) printf("ai-battle: first stall seed=%d\n", battle_stall_seed);
    return (st.inv_errors || st.engine_errors || st.stalls || bad) ? 1 : 0;
}
