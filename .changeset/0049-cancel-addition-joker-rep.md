---
"zoliky64": patch
---

Fix stale joker representations when undoing an addition to a table meld:

- Repro: a table run `4H-5H-6H-joker(7H)` extended with `AH+3H` during an
  unopened opening turn becomes `A-2(joker)-3-4-5-6`. Undoing the addition
  removes `AH` and `3H`, but the joker's stale `2H` representation survived
  and `rules_organize()` trusted it, producing `J(2H)-4H-5H-6H`. That renders
  as `2,4,5,6` with the 3 missing (the grey "2" is the ghost joker) and adding
  an Ace reports `DOES NOT FIT THAT MELD`, because the remaining naturals
  `4-5-6` plus one joker cannot form an Ace run. Clearing all remaining table
  card `rep` values before `rules_organize()` in `game_cancel_turn_melds()`
  rebuilds the meld from its naturals and restores `4H-5H-6H-joker(7H)`.
- Add host test `cancel_addition_restores_joker_rep` covering the full
  meld/open/add/undo sequence and the restored joker representation (58 engine
  tests).
- Layout: production code 37,313 B (−1), data 2,006 B, BSS 0 B, 74 B free
  before the 683 B soft stack (267 B STACK / 265 B usable); tightest scripted
  build `38_meld_focus_redraw` (step 33) ends `$A254` with 13 B free;
  `22_read_wedge` and `44_joker_add` end `$A249` with 24 B free;
  `47_select_toggle` ends `$A22D` with 52 B free; `ai_code`/`bss_ai` end
  `$B9FF`, `bss_high` ends `$C61F`, PRG 51,201 B. Verified `make`,
  `make check-map`, `make check-parity`, `make test` (58 engine + 4 ASan UI
  text tests, 1,500 rules, 401 AI baseline, 200-game battle), `make d64` and
  full `make vice-test` (48/48 scenarios, 58/58 checks); `27_cpu_ai_budget`
  2,667,837 cycles <= 2,948,400, `28_frame_budget` 57 jobs worst 19,266
  cycles <= 19,656 (min 379).
