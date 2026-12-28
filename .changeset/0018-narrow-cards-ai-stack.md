---
"zoliky64": patch
---

Restore narrow 4×5-cell gameplay cards (32×40 px): dedicated frame columns
at cells 0/3, rank and small suit in column 1, tall 8×16 `pip_tall`/`star_tall`
centre pips and bottom pip in column 2 (title cards keep their 8×9 frame and
16×16 centre pips). Hand cards are spread at pitch 3 for up to 13 cards so a
full hand spans all 40 columns and each overlapped card shows three columns
(including the centre suit pip); 14–16-card hands fall back to pitch 2. The
`PILE` header moves one column left to col 5, aligned with the 4×5 discard
pile, and the remaining deck count moves to col 2. Refreshed card art mocks
and generated assets (`pip_tall`, `star_tall`).

Fix the round-3 CPU-turn freeze (`JAM at $8CC0`): the recursive `dp_solve`
needs up to 14 frames × 22 B plus `main`'s 6 B = 314 B of dynamic soft stack,
but the 432 B stack budget left only 59 B dynamic and overwrote `bss_ai`/UI
and game state mid-turn. Raise the soft stack to 704 B (333 B STACK section,
331 B usable below the initial SP, 17 B spare over the worst path), relocate
UI state/messages, sound state, `cfg`/`save_exists`, input state and AI globals
into `bss_ai` (leaving only 3 B IEC state in startup-cleared `bss`), keep
`sound_irq_init()` silent until initialization because `bss_ai` is not zeroed,
and trim `MAX_CAND` from 480 to 424 entries (max observed 387, host AI
differential still 401/401). Add VICE scenario `19_cpu_ai_hard` (script step
20): a 13-card round-3 hard CPU turn must meld the 9-10-J-Q-K♣ pure run,
discard, and return to the human at round 4 with 7 CPU cards; it fails blank
if the stack/state regression returns. Production map: code 36 340 B, data
1 732 B, BSS 3 B, stack 704 B, PRG 51 201 B; script builds use a 704 B stack
and `bss_ai` `$A250–$B9CC`. README credits link the BAL8TRO soundtrack source
and Radek Stepan's zoliky-95 GitHub project. Verified `make`, `make test`
(41/41 host, rules 1,500/0, AI 401/0) and the full `make vice-test` suite.
