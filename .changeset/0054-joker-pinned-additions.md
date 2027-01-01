---
"zoliky64": patch
---

Pin existing table joker representations during additions:

- Adding a card to a meld could previously move an existing table joker to
  another rank/suit: adding `6` to `8,9,10,J` plus a ghost `Q` joker was
  accepted by wildcard validation and produced `6,7(joker),8,9,10,J`; the CPU
  set-to-run lay-off likewise moved two jokers. `rules_validate_fixed()`
  validates combined additions with every table joker that has a known `rep`
  pinned to the represented card (physical jokers still count for `pure` and
  the four-joker cap). Additions are accepted only when pinned jokers stay in
  place: at most one pinned joker, no new joker alongside a pinned joker, and
  combined runs shorter than 12 cards (avoiding an ace-high/low flip). Single
  natural cards matching a table joker's `rep` still resolve as swaps, a
  3-card set still completes with the conflicting joker moving to the missing
  fourth suit, and adding a new joker to a pure meld remains allowed.
- `game_add_to_meld()`, `game_find_add_meld()`, AI `can_add_to_meld()` and the
  `diff_ai` lay-off validator use the pinned validation;
  `cpu_apply_addition()` relies on AI validation and organizes only.
  `game_find_add_meld()` keeps its explicit matching-joker swap target
  fallback through the out-of-line `rules_has_swap_target()` helper, and
  `wait_line_t`'s delay/SEI paths were merged so IEC timing code stays inside
  one 6502 page with `iec_writeb()` 64-byte aligned at a page offset;
  `hand_attrs()` uses the shared card helpers to fit `ai_code`.
  `rules_organize()` now leaves invalid melds untouched (removing the old
  conflict-rep cleanup loop to stay inside the memory budget); 5 exported
  invalid-meld fixture expectations were updated to the untouched output.
- Tests: `tests/host/test_engine.c` gains `run_joker_pin_blocks_shifted_add`
  (reported `8,9,10,J + ghost Q / add 6` rejected; `7` and `6+7` accepted with
  the ghost pinned), replaces the set-to-run CPU repair test with
  `cpu_layoff_keeps_set_jokers`, and rewrites
  `cancel_addition_restores_joker_rep` around a legal 3-card set completion
  and undo restoring the original joker claim (62 engine tests).
  `tests/host/test_core.c` adds `joker_pinned_additions` exhaustive run/set
  addition checks (971 allowed, 219,210 rejected; 6 core tests, 224,441
  checks / 133,738 organiser calls, ASan/UBSan clean), and
  `tests/host/meld_invariants.h` gains `meld_preserves_jokers()`.
  `tests/host/diff_ai.c` normalizes fixture table jokers with
  `rules_organize()` on load and validates lay-offs with the pinned rule
  (401 cases: 0 legal/card/opening regressions, 213 more cards, 188 tied).
  Measured production code 37 419 B (+74), data 1 894 B, BSS 0 B, 39 313 B
  code+data, 80 B free before the 683 B soft stack at `$A261`; scripted
  tightest `38_meld_focus_redraw` (step 33, freeze 120) ends `$A25E` with 3 B
  free (37 496 B code + 1 894 B data) after `ai_code` hand-attribute
  compaction; production `ai_code` 3 009 B ends `$B9D4` (44 B before
  `mus_r1`). Verified `make`, `make check-map`, `make check-parity`,
  `make core-test`, `make test`, `make d64` and full `make vice-test`
  (49 scenarios, 59/59 checks); `27_cpu_ai_budget` 2 718 408 cycles
  <= 2 948 400 and `28_frame_budget` 57 jobs worst 19 297 cycles <= 19 656
  (min 379).
