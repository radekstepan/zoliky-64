---
"zoliky64": patch
---

Replace the Hard AI with a stronger host-tested engine and battle suite.
`src/game/ai.c` now generates complete 3–5-card sets/runs (1–4 natural sets
with 0–3 jokers, duplicate-rank choices, ace-low intervals, joker gaps/ends),
solves with a bounded 16-state beam instead of the old exact DP/512-entry
memo, and adds Hard-only useful top-discard and Jolly Hand pickup, joker-swap
trials that require the acquired joker to be melded, lay-offs onto table/new
melds with opening-pure/point protection, rank-presence/duplicate/dead-card
discard scoring and round 1–2 heuristic discards. CPU obligations for taken
discards/swapped jokers are enforced; `observed` clears on human meld/add/swap;
the stale swap-plan duplication bug is removed. `AiMove` gains lay-off
fields and shrinks to 4 melds/4 swaps; `AI_CAND_HARD` stays 392.

Add `tests/host/ai_battle.c` and `make ai-battle` (200-game smoke in
`make test`): full games through the real engine/human API with per-action
card conservation, `game_state_valid()`, meld and error-return checks. Battle
runs: 10,000 seeded Hard-vs-Hard games passed with 0 stalls, 0 invariant and
0 engine errors, average 9.9/max 40 rounds, 6,517 CPU discard pickups, 173
Jolly takes, 472 swaps, 77 budget turns (max work 3,203); Hard beat Normal
731–269 and Easy 950–50 (1,000 games each). Host tests grow from 50 to 55
with complete-generation, lay-off win, useful-discard, CPU Jolly and
swap/obligation regressions. The 401-case zoliky-95 fixture becomes a
legality/baseline-dominance regression (0 legal/card/opening regressions, 217
cases play more cards, 184 tied). Full VICE suite was intentionally not
rerun per request; `make test`, `make`, `make d64` and scripted build/map
checks for the tightest scenarios passed.

Memory: new `ai_code` section shares the `$A51B–$BA00` region after `bss_ai`;
`ai_ram` shrinks to 2,019 B. Production map: code 37,224 B, data 2,028 B,
BSS 0 B, 683 B soft stack (273 B STACK `$A261–$A372` / 271 B usable, 401 B
static frames, 9 B `sstack`, worst dynamic 0 B, margin 271 B), 141 B free
before `$A261`, `ai_code`/`bss_ai` end `$B90A` (246 B before `mus_r1`),
`bss_high` ends `$C61F` (3 B before `mus_r2`), PRG 51,201 B. `check_map.py`
includes `ai_code` in call/stack analysis; docs, `MEMORY.md` layout and
`TESTING.md` battle/coverage notes are synced.
