---
"zoliky64": patch
---

Fix Jolly Hand undo identity and the remaining draw/swap/cancel turn edges.
`game_attempt_jolly()` keeps the Jolly Card id in `bottom` while `hasBottom`
is false and `game_undo_jolly()` now finds and removes that card by id instead
of popping the last hand card (so an externally reordered hand still restores
the real Joker); hand sorting is also disabled in the UI action bar and
`do_sort()` during a Jolly turn as defense in depth. `game_draw_card()` checks
the human/CPU `MAX_HAND` limit before popping the stock/discard or reshuffling
the discard pile, leaving the full state unchanged on failure. Joker swaps
are bounded by `MAX_SWAPS` (4): the fifth swap in a turn returns
`RES_ERR_TABLE_FULL` without changing state while the fourth succeeds.
`game_cancel_turn_melds()` now returns `uint8_t`, preflights the restored hand
size using `addCardCount` and the turn's new-meld lengths, refuses with
`RES_ERR_TABLE_FULL` (and unchanged state) instead of silently dropping cards
at `MAX_HAND`, and keeps `discardCardUsed` set when a discard-take card was
swapped onto the table (swaps are not undone; `docs/RULES.md` now documents
that accurately). Repeated UI strings are shared and the scripted AI hook and
pause/resume input stream are compacted to keep all scripted builds inside
the memory map. Add `jolly_sort_and_turn_edge_guards` covering Jolly take →
sort → undo, max-hand draws, swap count 4, cancel at/under `MAX_HAND`, and
cancel after a discard-take swap. Production map: code 37,221 B, data
1,914 B, BSS 2 B, 704 B stack (289 B `STACK` with 287 B usable, 407 B static
frames, 8 B `sstack`), 235 B free before the stack; tightest scripted build
(`11_meld_open`/`12_meld_add`): 37,390 B code, 1,973 B data, 2 B BSS ending
`$A245` with 7 B free before the stack (`19_cpu_ai_hard`: 37,413 B code,
1,926 B data, 2 B BSS ending `$A22D`, 31 B free); PRG 51,201 B. Verified
`make`, `make test` (47 engine tests + 4 UI text tests, rules 1,500/0, AI
401/0), `make d64` and the full `make vice-test` (35 checks, 0 failures).
