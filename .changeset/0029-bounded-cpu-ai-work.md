---
"zoliky64": patch
---

Bound the CPU AI's single-frame cost and always return a legal decision.
`src/game/ai.c` now generates set/run candidates directly from precomputed
rank/suit attributes (dropping duplicate joker-run masks) instead of calling
`rules_validate` per candidate, uses a direct-mapped packed 512-entry DP memo
with 16-byte padded iterative frames, caps candidates by difficulty
(Easy 64, Normal 160, Hard 392), and caches `fits_on_table()` per card code
during Hard discard scoring (without the unnecessary `rules_organize()` call).
A per-turn work budget (`AI_WORK_LIMIT = 3200` units: 4 per generated
candidate, 1 per DP state/scan step, 24 per table-fit validation) is exposed
through the reset per-turn diagnostics `ai_work_used`, `ai_budget_hits` and
`ai_cand_limit`; if it trips, DP aborts, pending melds/play are cleared and
the CPU still discards a legal card. The 401-case differential fixture stays
exact (maximum 2,089 units on case 285, 0 budget hits, 0 objective/discard/
swap mismatches), and so does the full 2,822-case development fixture (0
mismatches, 0 budget hits, maximum 2,890 units on case 2698). The new host
test `ai_work_budget_and_difficulty_pruning` covers budget fallback, that
highest-work fixture position, counter resets, normal Hard turns and
Easy/Medium candidate caps. `rules_organize()` and the UI result/diagnostic
string tables were compacted for headroom. Disjoint AI bitmasks are assembled with `+`
rather than chained `|` because Oscar64 v1.32.273 miscompiles a chain of
three or more `uint16_t` OR operands on C64 (host builds unaffected). New
VICE scenario `27_cpu_ai_budget` enforces a 50-PAL-frame (982,800-cycle)
ceiling around a Hard four-joker hand and measured 859,999 cycles (~43.8
frames). Host test Make targets now depend on the game headers (compiling only
`%.c` inputs). Production map: code 37,084 B, data 2,028 B, BSS 2 B, 704 B stack
(331 B `STACK` `$A24C–$A397` with 329 B usable, 365 B static frames
including the 224 B 14 × 16 B `dp_solve` frames, 8 B `sstack`), 258 B free
before the stack; `bss_ai` 5,347 B ending `$B9FE` (2 B free before `mus_r1`);
`bss_high` 1,538 B ending `$C61F`; PRG 51,201 B. Tightest scripted build
(`27_cpu_ai_budget`, step 22) is 37,319 B code, 2,041 B data, 2 B BSS ending
`$A242` with 10 B free before the stack (STACK 233 B / 231 B usable);
`11_meld_open`/`12_meld_add` end at `$A230` with 28 B free. Verified `make`,
`make test` (48 engine tests + 4 UI text tests, rules 1,500/0, AI 401/0),
`make d64` and full `make vice-test` (36 checks, 0 failures).
