---
"zoliky64": patch
---

Make save loading transactional and run complete shared validation before the
live game is touched. `storage_load_game(GameState *)` stages the file in
`ai_scratch()`, checks the 7-byte header and rotating checksum, then calls
`game_state_restore()`: `game_state_valid()` validates scalar limits/flags
(raw bytes), optional card ids, observed padding, `turnPoints` and
`lastWinner`/`lastScore` consistency, all card ids/reps, all 108 physical cards
exactly once, meld lengths 3–16 and `rules_validate()`, turn-meld indices,
turn-add start/count bounds, addCards ids/reps, swapped-joker ids and
phase/turn/round consistency; only a fully valid staged `GameState` is copied
over `game`. The 108-byte seen scratch lives in the free tail of `ai_scratch()`
after the staged state. Delete the old UI-local validator. Add
`save_validation_accepts_valid_states` and
`save_validation_corrupt_corpus_rejected` (one invalid mutation per field,
live state compared byte-for-byte) for 46 engine tests, and validate every
step of the random simulation. Pack `v_cont` (15 B) into `ro_gap_low`
(`$B9EC–$B9FB`) and `dot_pat`/`suit_chars`/`hex_chars` (29 B) into
`ro_gap_mid` (`$C604–$C621`); `v_limits` (69 B) stays in `data`. Compact the
test-only step 4/13 scripts and hooks so all VICE builds fit: production code
36,650 B (+425), data 1,776 B (+40), BSS 3 B, 243 B free before the unchanged
704 B stack; largest scripted hook 36,876 B code / 1,788 B data / 3 B BSS
with 5 B before the stack; PRG 51,201 B. Fix the `ui_text_tests` Makefile
link rule to pass only `.c` files. Verified `make`, `make d64`, `make test`
(46 engine + 4 UI text, rules 1,500/0, AI 401/0) and `make vice-test`
(28/28 checks, 0 failures).
