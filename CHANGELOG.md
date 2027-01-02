# Changelog

All notable changes to Žolíky/64 are recorded here. Every commit carries a
changeset in [`.changeset/`](.changeset/README.md) and adds its entry to this
file.

## 0.1.57 — 2027-01-02

### Patch changes

- Keep automated VICE test windows from popping over the desktop: the
  background launcher `tests/vice/x64sc_bg.sh` now passes `-windowwidth 32
  -windowheight 32 -windowxpos -4000 -windowypos -4000` by default (caller
  arguments follow and can override). GTK3/VICE 3.10 on macOS has only the
  quartz backend (no broadway), and a hidden or minimised window stops
  rendering (`-exitscreenshot` blank), while a 32x32 off-screen window
  renders the identical frame (02_human_turn: colours=11 ink=25.47% either
  way, 384x272 raw PNG unchanged). Docs updated; automated suites should be
  started detached in the background.

## 0.1.56 — 2027-01-02

### Minor changes

- Make the game session a platform-neutral, host-testable module. New
  `src/game/session.c/.h` (`SessionState`) owns the interactive state (focus
  zones, selection bitmap, status message/timer, action bar, CPU pacing/flash,
  result summary) and command handlers (`sess_key`, `sess_input`, `sess_tick`,
  `sess_cpu_tick`, `sess_new_game`, `sess_resume_game`, `sess_game_over`),
  reporting side effects as data (`sess.sfx`, `sess.req`, `sess.chg`/`chg2`,
  hand repaint hints). `IN_*` moved to `src/game/input_codes.h`, palette
  indices to `src/game/colors.h`; the session includes only `src/game/*`
  headers and compiles unchanged into the C64 PRG and the host tools. New
  `src/game/view.c/.h` produces every game-screen string and card face for
  both the renderer and the host harness (ghost rule applied only at
  `PLACE_MELD`). `src/c64/ui_game.c` is now a thin adapter around the session
  and `src/c64/ui_game_render.c` reads content through `view_*`.
- Fix the ghost-joker leak into hand cards / CPU hand, organize the top-row
  meld `4C 5C AC` as `4C 5C 6C` via `rules_organize()`, and repaint the
  round/score header on round advance (pinned by the new change-bit oracle).
- New host tools in `make test`: `tests/host/session_harness.c` (`--script`
  golden replay of 8 fixtures, `--check`, `--play` terminal mode / `make
  play`) and `tests/host/test_session.c` (12 ASan/UBSan tests, 7,460,513
  checks including a 5,000-frame seeded key fuzz). `make test` runs in 0.69 s.
- Move IEC timing functions into a fixed `iec_code` section at `$0880–$092D`
  enforced by `tools/check_map.py`; scripted VICE monitors derive `main` from
  the map. Layout: main `$092D–$A171`, 240 B free before the 683 B stack
  (730 B baseline: the fixed 173 B `iec_code` block took `$0880–$092D` and
  the session/view split plus tests grew `main` by 317 B), stack 236 B
  dynamic usable, PRG 51,201 B.
- Retire four scripted VICE scenarios whose assertions now run as host tests
  (`44_joker_add`, `45_sort_alt`, `48_focus_add_jump`, `50_meld_nav`); the
  suite keeps 47 scenarios and drops their hooks from `script_main.c` and
  `ui_game.c`. Screenshot checks decode every PNG (`tests/vice/check_shot.py`,
  >= 4 colours and >= 2 % ink) so blank frames fail above the size floor.
  Warm `SKIP_SLOW=1` VICE timing is unchanged at 2m16.9 s (2m16.99 s on
  2c284d0 vs 2m16.87 s now); the full suite passes 57/57 checks in 5m27.0 s.

## 0.1.55 — 2027-01-01

### Patch changes

- Make game-table navigation focus only melds: the table zone no longer
  includes the stock, discard pile or face-up Jolly Card. Up from the hand
  enters the action bar, the next Up enters the table only when at least one
  meld exists (otherwise it stays on the action bar) and focuses the first
  meld (or the first accepting meld for a single selected card in the action
  phase); Left/Right cycles only melds, Fire adds/swaps on the focused meld
  and Down returns to the action bar. Stock, pile and Jolly remain available
  through the action bar (`DRAW`, `TAKE PILE`, `JOLLY`) and `D`/`P`/`J`
  hotkeys.
- Removed `table_target_count()` / `table_target_kind()` /
  `table_focus_kind()` / `meld_base_target()`, the stock/pile/Jolly focus
  colours and status texts, `draw_table_target()` and the unused
  `already_drew_msg` string (`ro_gap_ai` 130 B -> 121 B). Table focus indices
  are meld indices and `sync_table_highlight()` only recolours old/new meld
  borders. Undoing the last meld from the table zone falls back to the action
  bar.
- Keep IEC timing layout safe after the code shrink: `wait_line_t()` is
  64-byte aligned and padded to a full 64-byte block (three NOPs on the
  timeout exit) at `$3000–$3040`, staying within one 6502 page, and
  `iec_writeb()` stays 64-byte aligned at `$3040–$308A`. `tools/check_map.py`
  now enforces both placements on every build linking the IEC layer (minimal
  diagnostic builds that dead-strip it are exempt).
- Tests: new VICE scenario `50_meld_nav` (step 50) uses a round-3 draw-phase
  position with two table melds plus stock, discard and a face-up Jolly Card;
  real Up from the hand lands on the action bar, the next Up focuses meld 0
  rather than stock/pile/Jolly, Right/Right wraps 0->1->0, Left wraps back to
  1, Down returns to the action bar and Up after removing the melds stays on
  the action bar; failure blanks the screen. The suite is now 51 scenarios /
  61 checks.
- Layout: production code 36,769 B (-650), data 1,894 B (+0), BSS 0 B,
  38,663 B code+data (-650), 730 B free before the 683 B soft stack at
  `$A261` (252 B STACK `$A261–$A35C` / 250 B usable, 422 B static frames,
  9 B `sstack`, worst dynamic 0 B); `ro_gap_ai` 121 B, `bss_ai` 2,165 B,
  `ai_code` 3,009 B (`$AE09–$B9CA`, 54 B before `mus_r1`), `bss_high` ends
  `$C61F`, PRG 51,201 B. Tightest scripted build `50_meld_nav` ends at
  `$9FF5` with 620 B free (36,871 B code + 1,902 B data, STACK 286 B usable);
  `38_meld_focus_redraw` ends `$9FC8` (665 B free), `22_read_wedge` ends
  `$9FAF` (690 B free), `44_joker_add` ends `$9FAB` (694 B free). Verified
  `make`, `make check-map`, `make check-parity`, `make core-test`, `make test`
  (62 engine + 6 ASan core + 4 ASan UI text tests, 1,500 rules, 401 AI
  baseline, 200-game battle), `make d64` and full `make vice-test` (51
  scenarios, 61/61 checks); `27_cpu_ai_budget` measured 2,719,149 cycles
  <= 2,948,400 and `28_frame_budget` ran 57 jobs with worst 19,244 cycles
  <= 19,656 (min 396). Changeset:
  [`0056-table-meld-navigation.md`](.changeset/0056-table-meld-navigation.md)

## 0.1.54 — 2027-01-01

### Patch changes

- Repaint the top-right `ROUND N` counter when the round advances:
  `game_cpu_discard()` increments `game.round` each time the CPU returns the
  turn, but the game screen only marked CPU info, banner and status dirty;
  `DIRTY_TOP0` (which draws the `ROUND N` label) was set only by a
  full-screen schedule, leaving the corner stuck at `ROUND 1`. `cpu_tick()`
  now also sets `DIRTY_TOP0` after the CPU discard that advances the round,
  so `draw_top0()` repaints the counter on the next scheduler job.
- Tests: new VICE scenario `49_round_counter` (step 49) plays a new game with
  real inputs through two CPU discards and checks the rendered compact digit
  cell (row 0 col 38 bitmap and colour) for `1`, `2` and `3`, blanking the
  screen on failure; it fails against the previous code.
- Layout: production is unchanged (dirty mask is still one immediate `ORA`,
  binary differs only by that immediate byte), preserving code 37,419 B (+0),
  data 1,894 B, BSS 0 B, 39,313 B code+data, 80 B free before the 683 B soft
  stack at `$A261`, `ai_code` 3,009 B ending `$B9D4` (44 B before `mus_r1`),
  `wait_line_t`/`iec_writeb()` IEC timing placement, PRG 51,201 B. New
  scripted step 49 ends at `$A20C` with 85 B free (37,414 B code + 1,894 B
  data, STACK 285 B usable). Verified `make`, `make check-map`,
  `make check-parity`, `make core-test`, `make test` (62 engine + 6 ASan core
  + 4 ASan UI text tests, 1,500 rules, 401 AI baseline, 200-game battle),
  `make d64` and full `make vice-test` (50 scenarios, 60/60 checks);
  `27_cpu_ai_budget` measured 2,718,408 cycles <= 2,948,400 and
  `28_frame_budget` ran 57 jobs with worst 19,297 cycles <= 19,656 (min 379).
  Changeset: [`0055-round-counter-redraw.md`](.changeset/0055-round-counter-redraw.md)

## 0.1.53 — 2027-01-01

### Patch changes

- Pin existing table joker representations when validating additions:
  adding `6` to `8,9,10,J` plus a ghost `Q` joker was accepted by wildcard
  validation and moved the ghost to `7` (`6,7(joker),8,9,10,J`), and the CPU
  set-to-run lay-off moved two table jokers. New `rules_validate_fixed()`
  treats jokers with a known `rep` as pinned represented cards (physical
  jokers still count for `pure` and the four-joker cap) and rejects additions
  that would move them: multi-joker melds, mixed pinned/unpinned jokers and
  combined runs of 12+ cards. Single matching cards still resolve as swaps,
  3-card sets still complete with the conflicting joker moving to the missing
  suit, and new jokers may still be added to pure melds.
  `game_add_to_meld()`, `game_find_add_meld()` (matching-joker swap fallback),
  AI `can_add_to_meld()` and the `diff_ai` lay-off validator use the pinned
  validation; `cpu_apply_addition()` relies on AI validation and organizes
  only. `rules_organize()` now returns invalid melds untouched (dropping the
  conflict-rep cleanup loop), and 5 invalid-meld fixture outputs were updated
  accordingly. To keep the IEC routines page-safe after the engine code
  changes, the matching-joker focus scan moved out-of-line into
  `rules_has_swap_target()`, `wait_line_t`'s delay/SEI paths were merged, and
  `iec_writeb()` remains 64-byte aligned (and branchless DATA) with its
  bit-loop inside a single 6502 page; `hand_attrs()` now calls the shared card
  helpers to keep `ai_code` inside its region.
- Tests: `run_joker_pin_blocks_shifted_add`, `cpu_layoff_keeps_set_jokers`
  (replacing the set-to-run repair expectation) and rewritten
  `cancel_addition_restores_joker_rep` (legal 3-card set completion + undo
  restoring the original joker claim) bring `tests/host/test_engine.c` to 62
  tests. `tests/host/test_core.c` adds `joker_pinned_additions` exhaustive
  addition checks (971 allowed / 219,210 rejected; 6 core tests, 224,441
  checks / 133,738 organiser calls, ASan/UBSan clean) and
  `meld_invariants.h` adds `meld_preserves_jokers()`. `diff_ai.c` organizes
  legacy fixture table melds on load and checks lay-offs with the pinned rule
  (401 cases: 0 legal/card/opening regressions, 213 more cards, 188 tied).
- Layout: production code 37,419 B (+74), data 1,894 B, BSS 0 B, 39,313 B
  code+data (+74), 80 B free before the 683 B soft stack at `$A261`
  (251 B STACK `$A261–$A35C` / 249 B usable, 423 B static frames, 9 B
  `sstack`); zero page 120 B `$0080–$00F7` (`r_fixed` at `$C2`). `ai_code`
  shrinks to 3,009 B ending `$B9D4` (44 B before `mus_r1`), `bss_high` ends
  `$C61F`, PRG 51,201 B. Tightest scripted build
  `38_meld_focus_redraw` (step 33, freeze 120) ends `$A25E` with 3 B free
  (37,496 B code + 1,894 B data, STACK 285 B usable); `22_read_wedge` ends
  `$A23C` (37 B free, 37,462 B code + 1,894 B data, STACK 247 B usable);
  `44_joker_add` ends `$A232` (47 B free, 37,433 B code + 1,913 B data,
  STACK 285 B usable); `48_focus_add_jump` ends `$A222` (63 B free),
  `47_select_toggle` ends `$A221` (64 B free), `30_wide_meld` ends `$A216`
  (75 B free), `31_title_music` ends `$A202` (95 B free), `27_cpu_ai_budget`
  ends `$A1CB` (150 B free, STACK 199 B usable), `45_sort_alt` ends `$A1AE`
  (179 B free), `19_cpu_ai_hard` ends `$A1AC` (181 B free), `17_sound_irq_io`
  ends `$A1A8` (185 B free), `46_ghost_suit` ends `$A188` (217 B free).
  Verified `make`, `make check-map`, `make check-parity`, `make core-test`,
  `make test` (62 engine + 6 ASan core + 4 ASan UI text tests, 1,500 rules,
  401 AI baseline, 200-game battle), `make d64` and full `make vice-test`
  (49 scenarios, 59/59 checks); `27_cpu_ai_budget` measured 2,718,408 cycles
  <= 2,948,400 and `28_frame_budget` ran 57 jobs with worst 19,297 cycles
  <= 19,656 (min 379).
  Changeset: [`0054-joker-pinned-additions.md`](.changeset/0054-joker-pinned-additions.md)

## 0.1.52 — 2027-01-01

### Patch changes

- Added fast C-only core property tests (`tests/host/test_core.c`, shared
  `tests/host/meld_invariants.h`, `make core-test`, also part of `make test`
  — a warm `make test` runs in ~0.4 s with no UI/VICE; core tests build
  and run under ASan/UBSan): 5 deterministic
  tests over 3,796 valid runs, 377 valid sets, every valid one-card
  transition, stale joker reps 0–51/NO_REP, 8,000-iteration meld fuzzing,
  the crafted CPU set-to-run lay-off and >4-joker rejection (217,531 checks
  / 133,738 organizer calls in ~0.3 s).
- `meld_canonical()` now enforces canonical order, exact joker suit/rank per
  displayed position, unique set suits, natural reps clear and displayed
  values equal to `rules_validate().points` in `ai_battle.c` and
  `full_random_games`.
- Fixed `rules_organize()` to validate set joker rank/suit claims instead of
  keeping stale wrong-rank ghost faces, place multi-joker run ends one per
  end matching validation (`3♣(joker),4♣,5♣,6♣(joker)` rather than
  `4,5,6,7`), and reject melds with more than four jokers in
  `rules_validate()` (fixing the `jstore` overflow found by ASan).
- Added engine test `cpu_layoff_repairs_set_to_run_jokers` (61 engine tests);
  corrected 20 exported `rules_cases.txt` organizer expectations to canonical
  output (1,500 cases, 0 mismatches).
- Layout: production code 37,345 B (+160), data 1,894 B, BSS 0 B, 39,239 B
  code+data (+160), 154 B free before the 683 B soft stack (251 B STACK
  `$A261–$A35C` / 249 B usable, 423 B static frames, 9 B `sstack`);
  `ai_code`/`bss_ai` end `$B9FF`, `bss_high` ends `$C61F`, PRG 51,201 B.
  Tightest scripted build `38_meld_focus_redraw` (step 33) ends `$A20E` with
  83 B free (37,416 B code + 1,894 B data, STACK 286 B usable);
  `22_read_wedge` ends `$A1ED` with 116 B free (37,383 B code + 1,894 B
  data, STACK 247 B usable); `44_joker_add` ends `$A1DF` with 130 B free
  (37,350 B code + 1,913 B data); `48_focus_add_jump` ends `$A1D5` (140 B
  free), `47_select_toggle` ends `$A1D1` (144 B free), `45_sort_alt` ends
  `$A161` (256 B free), `46_ghost_suit` ends `$A13C` (293 B free),
  `30_wide_meld` ends `$A1C6` (155 B free), `31_title_music` ends `$A1AF`
  (178 B free), `27_cpu_ai_budget` ends `$A17B` (230 B free, STACK 199 B
  usable), `19_cpu_ai_hard` ends `$A15F` (258 B free). Verified `make`,
  `make check-map`, `make check-parity`, `make core-test`, `make test` (61
  engine + 5 ASan core property + 4 ASan UI text tests, 1,500 rules, 401 AI
  baseline, 200-game battle), `make d64` and full `make vice-test` (49
  scenarios, 59/59 checks); `27_cpu_ai_budget` measured 2,712,977 cycles <=
  2,948,400 and `28_frame_budget` ran 57 jobs with worst 19,305 cycles <=
  19,656 (min 379). Changeset:
  [`0053-core-property-tests.md`](.changeset/0053-core-property-tests.md)

## 0.1.51 — 2027-01-01

### Patch changes

- Recompute run joker representations from the natural cards in
  `rules_organize()` instead of preserving stale `rep` values whenever the
  natural cards are contiguous. This fixes CPU melds where a table set with
  one natural card plus two jokers was reinterpreted as a run by a lay-off
  (adding `4♣` to `5♣` + two jokers previously kept both ghost jokers
  claiming the old set rank and displayed `4,5,5,5`; it now rebuilds the
  canonical same-suit run (multi-joker end placement refined in 0.1.52).
  Stale joker claims
  from old saves/undo or direct organiser calls are also corrected.
- Follow validation's high-first Ace orientation in `rules_organize()`: a
  valid high run `3..A` stays in `3,4,...,K,A` order instead of being
  reordered ace-low with the Ace first and a missing 2.
- Added host test `rules_organize_stale_jokers_and_high_ace` (60 engine
  tests); four stale-rep expected `OUT` lines in
  `tests/host/data/rules_cases.txt` (cases 667, 784, 879, 1409) were
  corrected to canonical organiser output (1,500 cases, 0 mismatches).
- Layout: production code 37,185 B (−210), data 1,894 B, BSS 0 B, 39,079 B
  code+data (−210), 314 B free before the 683 B soft stack (251 B STACK
  `$A261–$A35C` / 249 B usable, 423 B static frames, 9 B `sstack`);
  `r_ace_low` is promoted in the zero page (`$0080–$00F6`, 119 B used);
  `ai_code`/`bss_ai` end `$B9FF`, `bss_high` ends `$C61F`, PRG 51,201 B.
  Tightest scripted build `38_meld_focus_redraw` (step 33) ends `$A16E` with
  243 B free (37,256 B code + 1,894 B data, STACK 286 B usable);
  `22_read_wedge` ends `$A14C` with 277 B free (37,222 B code + 1,894 B
  data, STACK 247 B usable); `44_joker_add` ends `$A13F` with 290 B free
  (37,190 B code + 1,913 B data); `48_focus_add_jump` ends `$A135` (300 B
  free), `47_select_toggle` ends `$A131` (304 B free), `45_sort_alt` ends
  `$A0C1` (416 B free), `46_ghost_suit` ends `$A09C` (453 B free),
  `30_wide_meld` ends `$A126` (315 B free), `31_title_music` ends `$A10F`
  (338 B free), `27_cpu_ai_budget` ends `$A0DB` (390 B free, STACK 199 B
  usable), `19_cpu_ai_hard` ends `$A0BF` (418 B free). Verified `make`,
  `make check-map`, `make check-parity`, `make test` (60 engine + 4 ASan UI
  text tests, 1,500 rules, 401 AI baseline, 200-game battle), `make d64` and
  full `make vice-test` (49 scenarios, 59/59 checks); `27_cpu_ai_budget`
  measured 2,712,923 cycles <= 2,948,400 and `28_frame_budget` ran 57 jobs
  with worst 19,265 cycles <= 19,656 (min 379). Changeset:
  [`0052-stale-joker-reps-ace-order.md`](.changeset/0052-stale-joker-reps-ace-order.md)

## 0.1.50 — 2027-01-01

### Patch changes

- Recolour table meld focus borders without repainting cards: moving table
  focus onto, between or off melds now calls `meld_recolor_outline()`
  directly from `sync_table_highlight()` and rewrites only the old/new
  melds' visible frame cells in one highlight-sync job, instead of redrawing
  every whole card one per frame via `D2_FLASH`. Top/bottom borders update
  as one contiguous strip; middle rows update every other visible card
  column plus the last card's right edge; hidden overlapping right halves
  are skipped, the cell high nibble is preserved for white and light-grey
  ghost-joker faces, and card bitmaps/interior glyph cells are never
  touched. Layouts taller than `MELD_BANDS` still fall back to a full meld
  repaint so the visible band scrolls. `D2_FLASH` is now only the CPU
  green-flash cleanup path (one meld border per frame with the same
  multi-band fallback). Scenario `38_meld_focus_redraw` now requires exactly
  one highlight-sync job, the old/new top-left border colour bytes swapped
  (`0x13`→`0x10` and `0x10`→`0x13`) and a sentinel border-bitmap byte left
  untouched.
- Layout: production code 37,395 B (−17), data 1,894 B, BSS 0 B, 39,289 B
  code+data (−17), 104 B free before the 683 B soft stack (251 B STACK
  `$A261–$A35C` / 249 B usable, 423 B static frames, 9 B `sstack`);
  `ai_code`/`bss_ai` end `$B9FF`, `bss_high` ends `$C61F`, PRG 51,201 B.
  Tightest scripted build `38_meld_focus_redraw` (step 33) ends `$A24B` with
  22 B free (37,477 B code + 1,894 B data, STACK 286 B usable);
  `22_read_wedge` ends `$A227` with 58 B free (37,441 B code + 1,894 B data,
  STACK 247 B usable); `44_joker_add` ends `$A21F` with 66 B free (37,414 B
  code + 1,913 B data); `48_focus_add_jump` ends `$A20F` (82 B free),
  `47_select_toggle` ends `$A20E` (83 B free), `45_sort_alt` ends `$A19B`
  (198 B free), `46_ghost_suit` ends `$A176` (235 B free), `30_wide_meld`
  ends `$A206` (91 B free), `31_title_music` ends `$A1EC` (117 B free),
  `27_cpu_ai_budget` ends `$A1B8` (169 B free), `19_cpu_ai_hard` ends
  `$A199` (200 B free). Verified `make`, `make check-map`,
  `make check-parity`, `make test` (59 engine + 4 ASan UI text tests, 1,500
  rules, 401 AI baseline, 200-game battle), `make d64` and full
  `make vice-test` (49 scenarios, 59/59 checks); `27_cpu_ai_budget` measured
  2,713,219 cycles <= 2,948,400 and `28_frame_budget` ran 57 jobs with worst
  19,283 cycles <= 19,656 (min 379). Changeset:
  [`0051-meld-focus-border-recolor.md`](.changeset/0051-meld-focus-border-recolor.md)

## 0.1.49 — 2027-01-01

### Patch changes

- Jump table focus to the first meld that can take the highlighted card: with
  exactly one selected hand card in the action phase, pressing Up from the
  action bar now focuses the first table meld that could accept it
  (`game_find_add_meld()`), instead of always landing on the first meld. The
  helper scans melds in order, respects the opening gate (existing melds
  require `game_is_opening_met()`; melds created this turn remain eligible
  unopened), validates the combined cards through `rules_validate()` without
  mutating state, and returns `NO_CARD` when none fits so focus falls back to
  the first meld. Add host test `find_add_meld_focus_target` (59 engine
  tests) and VICE scenario `48_focus_add_jump`; `13_meld_swap` and
  `44_joker_add` now reach meld 1 without a Right press, proving the jump
  through their swap/add checks.
- Remove the duplicate 104 B `rank_cells` and 8 B `star_cell` asset tables:
  they were exact copies of `font_glyphs` rows; full/mini cards now read
  `font_glyphs[rank_glyph(rank)]` and `font_glyphs[63 + CH_STAR]` directly
  with identical pixels, and the asset generator no longer emits them.
- Layout: production code 37,412 B (+99), data 1,894 B (−112), BSS 0 B,
  39,306 B code+data (−13), 87 B free before the 683 B soft stack (251 B
  STACK `$A261–$A35C` / 249 B usable, 423 B static frames, 9 B `sstack`);
  `ai_code`/`bss_ai` end `$B9FF`, `bss_high` ends `$C61F`, PRG 51,201 B.
  Tightest scripted build `38_meld_focus_redraw` (step 33) ends `$A243` with
  30 B free (37,469 B code + 1,894 B data, STACK 286 B usable);
  `22_read_wedge` and `44_joker_add` end `$A23B` with 38 B free and `$A22A`
  with 55 B free (37,461 B code + 1,894 B data and 37,425 B code + 1,913 B
  data, STACK 247 B / 285 B usable); `48_focus_add_jump` ends `$A21D` with
  68 B free (37,420 B code + 1,905 B data, STACK 285 B usable);
  `47_select_toggle` ends `$A21C` with 69 B free (37,430 B code + 1,894 B
  data, STACK 285 B usable); `45_sort_alt` ends `$A1A9` (184 B free),
  `46_ghost_suit` ends `$A18A` (215 B free), `30_wide_meld` ends `$A211`
  (80 B free), `31_title_music` ends `$A1FA` (103 B free),
  `27_cpu_ai_budget` ends `$A1C9` (152 B free, STACK 199 B usable),
  `19_cpu_ai_hard` ends `$A1AA` (183 B free). Verified `make`,
  `make check-map`, `make check-parity`, `make test` (59 engine + 4 ASan UI
  text tests, 1,500 rules, 401 AI baseline, 200-game battle), `make d64`
  and full `make vice-test` (49 scenarios, 59/59 checks);
  `27_cpu_ai_budget` measured 2,713,236 cycles <= 2,948,400 and
  `28_frame_budget` ran 57 jobs with worst 19,271 cycles <= 19,656 (min 379).
  Changeset:
  [`0050-focus-add-meld-jump.md`](.changeset/0050-focus-add-meld-jump.md)

## 0.1.48 — 2027-01-01

### Patch changes

- Fix stale ghost-joker representations after undoing an addition to a table
  meld. Reproduced a meld shown as `2,4,5,6` with the 3 missing where adding
  an Ace returned "DOES NOT FIT THAT MELD": starting from a table run
  `4H-5H-6H-joker(7H)`, adding `AH` and `3H` together on an unopened opening
  turn produced `A-2(joker)-3-4-5-6`; undoing that addition removed `AH` and
  `3H` but left the joker's stale `2H` representation, so the remaining
  `4H-5H-6H` cards were organized as `J(2H)-4H-5H-6H` with a gap at 3 (the
  grey ghost "2" was actually the joker, not a real 2 or 3). The subsequent
  Ace add was rejected because the underlying natural cards `4-5-6 + joker`
  cannot form an Ace-high or Ace-low run; the real fix restores the original
  `4-5-6-joker(7H)` run. `game_cancel_turn_melds()` now clears the remaining
  table cards' `rep` before `rules_organize()` rebuilds each reverted meld
  from its remaining natural cards. New host test
  `cancel_addition_restores_joker_rep` pins the round-trip (58 engine tests).
- Layout: production code 37,313 B (−1), data 2,006 B, BSS 0 B, 74 B free
  before the 683 B soft stack (267 B STACK `$A261–$A36C` / 265 B usable,
  407 B static frames, 9 B `sstack`), `ai_code`/`bss_ai` end `$B9FF`,
  `bss_high` ends `$C61F`, PRG 51,201 B. Tightest scripted build
  `38_meld_focus_redraw` (step 33) ends `$A254` with 13 B free (37,374 B code
  + 2,006 B data, STACK 302 B usable); `22_read_wedge` and `44_joker_add`
  end `$A249` with 24 B free (37,363 B code + 2,006 B data and 37,344 B code
  + 2,025 B data, STACK 263 B / 301 B usable); `47_select_toggle` ends
  `$A22D` with 52 B free (37,335 B code + 2,006 B data, STACK 301 B usable);
  `45_sort_alt` ends `$A1BA` (167 B free), `46_ghost_suit` ends `$A19B`
  (198 B free), `30_wide_meld` ends `$A222` (63 B free), `31_title_music`
  ends `$A20E` (83 B free), `27_cpu_ai_budget` ends `$A1D6` (139 B free),
  `19_cpu_ai_hard` ends `$A1B8` (169 B free). Verified `make`, `make check-map`,
  `make check-parity`, `make test` (58 engine + 4 ASan UI text tests, 1,500
  rules, 401 AI baseline, 200-game battle), `make d64` and full
  `make vice-test` (48 scenarios, 58/58 checks); `27_cpu_ai_budget` measured
  2,667,837 cycles <= 2,948,400 and `28_frame_budget` ran 57 jobs with worst
  19,266 cycles <= 19,656 (min 379). Changeset:
  [`0049-cancel-addition-joker-rep.md`](.changeset/0049-cancel-addition-joker-rep.md)

## 0.1.47 — 2027-01-01

### Patch changes

- Fix the focused-card selection flash: selecting/deselecting the focused
  hand card previously scheduled a two-frame hand-band clear and full card
  redraw even though only the yellow outline and mark changed, so the card
  face disappeared/repainted while the VIC beam was scanning the hand row.
  `mark_hand_toggle()` now rewrites only the 14 outline colour-RAM bytes
  (`0x13` cyan ↔ `0x17` yellow) and the two mark cells (`0x00` ↔ `0x77`)
  directly, leaving the face bitmap untouched. `hand_x()` uses closed-form
  8-bit arithmetic (same positions) to fit the helper in the map.
- Harden the IEC EOI handshake: `iec_eoib()` now polls `data_check()`
  directly instead of waiting a fixed 40 delay units first, which could shift
  the sampling window with VIC badline/raster-IRQ phase and miss the 1541
  EOI ACK after code-layout shifts. The `37_corrupt_save` hook also compares
  a 16-bit rolling digest of the live `GameState` instead of copying a
  snapshot past `ai_ram` into `ai_code`.
- Add VICE scenario `47_select_toggle` (step 47, `-DVICE_HOOKS`): real FIRE
  input selects and deselects the focused card; the hook checks all 14
  outline cells, both yellow mark cells, the selection bit and a sentinel
  face-bitmap byte that must stay `0xFF` (a full card redraw would clear it).
  Full suite is now 48 scenarios / 58 checks; `27_cpu_ai_budget` measured
  2,667,816 cycles <= 2,948,400 and `28_frame_budget` ran 57 jobs with worst
  19,264 cycles <= 19,656 (min 379).
- Production map: code 37,314 B (+33), data 2,006 B, BSS 0 B, 73 B free
  before the 683 B soft stack (267 B STACK `$A261–$A36C` / 265 B usable,
  407 B static frames, 9 B `sstack`), `ai_code`/`bss_ai` end `$B9FF`,
  `bss_high` ends `$C61F`, PRG 51,201 B. Tightest scripted build
  `38_meld_focus_redraw` (step 33) ends `$A255` with 12 B free (37,375 B code
  + 2,006 B data, STACK 302 B usable); `22_read_wedge` ends `$A24A` with 23 B
  free (37,364 B code + 2,006 B data, STACK 263 B usable); new
  `47_select_toggle` ends `$A22E` with 51 B free (37,336 B code + 2,006 B
  data, STACK 301 B usable). Verified `make`, `make check-map`,
  `make check-parity`, `make test` (57 engine + 4 ASan UI text tests, 1,500
  rules, 401 AI baseline, 200-game battle), `make d64` and full
  `make vice-test` (58/58 passed). Changeset:
  [`0048-selection-toggle-recolor.md`](.changeset/0048-selection-toggle-recolor.md)

## 0.1.46 — 2026-12-31

### Patch changes

- Documentation audit: correct stale facts across the docs and source-map
  comments. `docs/RULES.md` and the `docs/ARCHITECTURE.md` source layout now
  list 57 engine tests (not 56), eight automated test layers (not seven), the
  current `cpu_tick()` / CPU-label source modules, the 82 B startup section at
  `$0801–$0852` (with the unused `$0853–$087F` gap), 119 B of used extended
  zero page at `$0080–$00F6`, and the current scripted STACK usable sizes
  (263 B / 215 B / 302 B for steps 99 / 22 / 33). `docs/TESTING.md` now records
  42 B / 106 B free in the tightest scripted / production builds, the actual
  `35_settings_redraw` traces (`settings_draw_item=12`,
  `settings_draw_status>=2`) and `36_over_redraw` traces (`over_draw_choice=3`,
  `hline=1`, `disk_status_row>=2`), clarifies that the suite defines 47
  scenarios emitting 57 pass/fail checks, adds `36_over_redraw` and
  `37_corrupt_save` to the `SKIP_SLOW=1` list, documents `46_ghost_suit` in
  the VICE coverage summary, and fixes stale wording. `docs/MEMORY.md` drops a
  duplicated layout item and corrects the zero-page/stack numbers; the source
  layout gains the missing `tools/check_map.py` entry; `src/main.c` header
  comments now match the map (`$0801–$0852` startup and the beam-planner stack
  note).
- Refresh the committed `docs/screenshots/*.png` captures from the current
  VICE scenarios so the README and round-over table show the ghost-joker
  represented suit pip (`11_meld_open`) and the centred round-over score row
  with falling confetti (`07_round_over`).
- No production code or memory layout change: code 37,281 B, data 2,006 B,
  BSS 0 B, 106 B free before the 683 B soft stack (267 B STACK / 265 B
  usable, 407 B static frames, 9 B `sstack`), `ai_code`/`bss_ai` ending
  `$B9FF`, `bss_high` ending `$C61F`, PRG 51,201 B. Verified `make`,
  `make check-map`, `make check-parity`, `make test` (57 engine + 4 ASan UI
  text tests, 1,500 rules, 401 AI baseline, 200-game battle) and `make d64`
  pass. Changeset:
  [`0047-documentation-audit.md`](.changeset/0047-documentation-audit.md)

## 0.1.45 — 2026-12-31

### Patch changes

- Ghost joker table cards: overlapped table mini cards only show their left
  half, and a ghost joker (`rep != NO_REP`) previously put its represented
  suit pip in the hidden right cell while the visible lower-left cell kept
  the star glyph, which read as a diamond suit: a joker representing Q♥
  beside Q♣ and Q♦ looked like Q♦, and a 10♥ joker added to J-Q-K-A♥ looked
  like 10♦. Ghost mini jokers now draw through the natural mini-card path in
  grey with the represented rank in the visible upper-left cell, the
  represented suit pip in the visible lower-left cell, and the matching
  second pip in the right cell when the joker is the final, fully visible
  card. Plain jokers keep the four-star mini face. This also removes the
  special rep branches and shrinks production code by 37 B.
- Round-over layout: the golden `SCORE` line moved from row 9 to row 10 and
  the lower blue `ROUNDS PLAYED … LEVEL` line moved from row 11 to row 12
  (with the high-score/result line at row 14), so the score sits centred
  between the two blue lines with an even two-row rhythm above the row-16
  buttons.
- Tests: new VICE scenario `46_ghost_suit` draws ghost Q♥/Q♠/Q♦/Q♣ mini
  cards and checks the visible left-half bitmap cell matches each represented
  suit's `pip_small` bytes; full `make vice-test` (57/57 scenarios),
  `make test` (57 engine + 4 ASan UI text tests, 1,500 rules, 401 AI
  baseline, 200-game battle), `make`, `make d64`, `make check-map` and
  `make check-parity` pass. `28_frame_budget` 57 jobs worst 19,267
  cycles (min 379); `27_cpu_ai_budget` 2,658,773 cycles;
  `38_meld_focus_redraw` 7 jobs; `46_ghost_suit` verified all four ghost
  suit pips.
- Memory/layout: production code 37,281 B (−37), data 2,006 B, BSS 0 B,
  106 B free before the stack at `$A261`; stack 683 B (267 B STACK
  `$A261–$A36C` / 265 B usable, 407 B static frames, 9 B `sstack`, worst
  dynamic 0 B, margin 265 B); `ro_gap_ai` 130 B + `bss_ai` 2,166 B +
  `ai_code` 3,052 B end `$B9FF` (1 B before `mus_r1`); `bss_high` ends
  `$C61F`; PRG 51,201 B. Tightest scripted build `38_meld_focus_redraw`
  (step 33) ends `$A237` (42 B free; 37,345 B code + 2,006 B data; STACK
  302 B usable), `22_read_wedge` ends `$A229` (56 B free; 37,331 B code +
  2,006 B data; STACK 263 B usable), new `46_ghost_suit` ends `$A17E`
  (227 B free; 37,156 B code + 2,010 B data; STACK 299 B usable),
  `44_joker_add` ends `$A22C` (53 B free; 37,315 B code + 2,025 B data;
  STACK 301 B usable), `45_sort_alt` ends `$A19D` (196 B free; 37,175 B code
  + 2,022 B data; STACK 301 B usable), `30_wide_meld` ends `$A205` (92 B
  free), `31_title_music` ends `$A1EE` (115 B free), `27_cpu_ai_budget` ends
  `$A1B6` (171 B free), `19_cpu_ai_hard` ends `$A19B` (198 B free).
  Changeset:
  [`0046-ghost-joker-suit-round-over.md`](.changeset/0046-ghost-joker-suit-round-over.md)

## 0.1.44 — 2026-12-31

### Patch changes

- Hand sorting: `sort_hand()` now orders present suits so red and black
  alternate where possible. With all four suits the order remains hearts,
  spades, diamonds, clubs (H-S-D-C); a hand without spades sorts H-C-D
  instead of H-D-C, and a hand without diamonds sorts S-H-C instead of H-S-C.
  Same-colour pairs keep canonical order; jokers stay first, ranks ascend
  within each suit, and equal cards keep their relative order (stable). A
  packed suit/rank key and compact pointer insertion sort save 8 B of code.
- IEC save reliability: `iec_writeb()` now updates DATA branchlessly so 0 and
  1 bits take identical cycles; the old if/else made 1-bits one cycle shorter
  and, once the sort change altered the corrupt-save test's checksum to
  `0x0464`, the 1541 failed the ACK after byte `0x64` and truncated
  `ZOLIKY.SAV` at 6 bytes. The branchless update costs 5 B, so production code
  is 3 B smaller than 0.1.43 overall (37,318 B).
- AI/tests: the shared sort order only changes deterministic tie-breaking for
  those three-suit hands; Hard AI logic is unchanged. `diff_ai` stays at 0
  legal/card/opening regressions (213 positions play more cards, 188 tie);
  10,000 Hard-vs-Hard battle games passed with 0 stalls, invariant or engine
  errors, average 10.0 rounds; Hard beat Normal 718–282 and Easy 943–57 over
  1,000 games each. New host test `hand_sort_alternates_suit_colors` (57 engine
  tests total) and VICE scenario `45_sort_alt` (real SORT input on a crafted
  hearts/clubs/diamonds hand checks the alternating H-C-D result; 56/56 VICE
  scenarios). `make`, `make test` (57 engine + 4 ASan UI text tests, 1,500
  rules, 401 AI baseline, 200-game battle), `make d64` and the full
  `make vice-test` pass. `28_frame_budget` 57 jobs worst 19,406 cycles
  (min 530); `27_cpu_ai_budget` 2,658,417 cycles;
  `38_meld_focus_redraw` 7 jobs; `42_intro_slide` 10 felt strips -> stock ->
  33 card draws; `43_confetti_fall` 141 increasing Y updates with X
  `$30`..`$3E` and `$D010 = $C0`; `44_joker_add` returns the joker with the
  must-meld obligation; `45_sort_alt` returns H-C-D with the joker first;
  `37_corrupt_save` wrote the full 1,180 B save.
- Memory/layout: production code 37,318 B, data 2,006 B, BSS 0 B, 69 B free
  before the stack at `$A261`; stack 683 B (267 B STACK `$A261–$A36C` / 265 B
  usable, 407 B static frames, 9 B `sstack`, worst dynamic 0 B, margin 265 B);
  `ro_gap_ai` 130 B + `bss_ai` 2,166 B + `ai_code` 3,052 B end `$B9FF` (1 B
  before `mus_r1`); `bss_high` ends `$C61F`; PRG 51,201 B. Tightest scripted
  build `38_meld_focus_redraw` (step 33) ends `$A256` (11 B free; 37,376 B
  code + 2,006 B data; STACK 302 B usable), `22_read_wedge` ends `$A248`
  (25 B free; 37,362 B code + 2,006 B data; STACK 263 B usable),
  `44_joker_add` ends `$A249` (24 B free; 37,344 B code + 2,025 B data;
  STACK 301 B usable), `45_sort_alt` ends `$A1BD` (164 B free; 37,207 B code +
  2,022 B data; STACK 301 B usable), `30_wide_meld` ends `$A225` (60 B free),
  `31_title_music` ends `$A20E` (83 B free), `27_cpu_ai_budget` ends `$A1D9`
  (136 B free), `19_cpu_ai_hard` ends `$A1BB` (166 B free). Changeset:
  [`0045-alternate-suit-sort.md`](.changeset/0045-alternate-suit-sort.md)

## 0.1.43 — 2026-12-30

### Patch changes

- Meld extension: adding a single natural card that takes a table joker's
  represented place now returns the joker to hand instead of leaving it on
  the table and re-ranking it to J. The card takes the joker's slot (runs
  and 4-card sets), `swappedJokerCount`/`swappedJokerIds` record the
  same-turn obligation, and `RES_ERR_MUST_MELD_JOKER` /
  `RES_ERR_CANNOT_DISCARD_JOKER` prevent discarding until the joker is
  melded. A full swap table propagates `RES_ERR_TABLE_FULL`; 3-card sets
  still need four cards to swap. The human swap gate now uses
  `game_is_opening_met()`, so it works during the opening turn once 36+
  points and a pure run are on the table.
- AI safety: planned new melds are organized so joker representations are
  known; `can_add_to_meld()` rejects a lay-off matching a joker's represented
  card and caps joker-containing melds at one planned lay-off, and marks
  planned joker lay-offs, preventing implicit joker swaps in CPU and
  human-proxy plans. `diff_ai` stays at 0 regressions (213 cases play more
  cards) and 10,000 Hard-vs-Hard battle games pass with 0 stalls/errors.
- UI messages use shared strings to stay within the memory budget:
  joker swaps show the shared `RES_ERR_MUST_MELD_JOKER` text "MELD THE
  SWAPPED JOKER FIRST"; add/draw messages are shortened to "CARD ADDED" and
  "YOU DREW".
- Tests: new host test `add_returns_replaced_joker` (56 engine tests total)
  and new VICE scenario `44_joker_add` (real UI input adds 6♥ to the table
  5-joker(6)-7♥ run during an unopened opening-met turn), total 55/55 VICE
  scenarios. `make`, `make test` (56 engine + 4 ASan UI text tests, 1,500
  rules, 401 AI baseline, 200-game battle), `make d64` and full
  `make vice-test` pass. `28_frame_budget` 57 jobs worst 19,406 cycles
  (min 530); `27_cpu_ai_budget` 2,658,780 cycles; `38_meld_focus_redraw`
  passed in 7 jobs; `42_intro_slide` 10 felt strips -> stock -> 33 card
  draws; `43_confetti_fall` 141 increasing Y updates with X `$30`..`$3E`
  and `$D010 = $C0`; `44_joker_add` returns the joker with the must-meld
  obligation; `37_corrupt_save` wrote the full 1,180 B save.
- Memory/layout: production code 37,321 B, data 2,006 B, BSS 0 B, 66 B free
  before the stack at `$A261`; stack 683 B (267 B STACK `$A261–$A36C` / 265 B
  usable, 407 B static frames, 9 B `sstack`, worst dynamic 0 B, margin
  265 B); `ro_gap_ai` 130 B + `bss_ai` 2,166 B + `ai_code` 3,050 B end
  `$B9FD` (3 B before `mus_r1`); `bss_high` ends `$C61F`; PRG 51,201 B.
  Tightest scripted build `38_meld_focus_redraw` (step 33) ends `$A259`
  (8 B free; 37,379 B code + 2,006 B data; STACK 302 B usable),
  `44_joker_add` ends `$A24F` (18 B free; 37,350 B code + 2,025 B data;
  STACK 301 B usable), `22_read_wedge` ends `$A24B` (22 B free; 37,365 B
  code + 2,006 B data; STACK 263 B usable), `30_wide_meld` ends `$A22B`
  (54 B free), `31_title_music` ends `$A211` (80 B free),
  `27_cpu_ai_budget` ends `$A1D9` (136 B free), `19_cpu_ai_hard` ends
  `$A1BE` (163 B free). Changeset:
  [`0044-joker-add-return.md`](.changeset/0044-joker-add-return.md)

## 0.1.42 — 2026-12-30

### Patch changes

- Win-screen confetti: place the seven falling hardware sprites at VIC X
  registers 48, 93, 138, 183, 228, 273 and 318 (screen pixels 24–294 after
  the VIC's 24 px X offset, `$D010 = $C0` for sprites 6–7) so the pieces span
  the full 320 px width instead of stopping about 20% short on the right.
- Disk status row: `disk_status_row()` clears only the 38-column box interior
  (columns 1–38) instead of all 40 columns, keeping the cyan left/right border
  intact while showing `SAVING TO DISK...`, `SAVE FAILED` or saved/settings
  status text.
- Tests: `43_confetti_fall` now also checks the sprite X registers (`$30` to
  `$3E`) and `$D010 = $C0`; full `make test`, `make d64` and 54/54
  `make vice-test` pass. `28_frame_budget` runs 57 jobs with worst 19,354
  cycles (min 573); `27_cpu_ai_budget` measured 2,663,632 cycles.
- Memory/layout: code 37,267 B, data 2,006 B, BSS 0 B, 120 B free before the
  stack at `$A261`; stack 683 B (273 B STACK / 271 B usable, 401 B static
  frames, 9 B `sstack`, worst dynamic 0 B, margin 271 B); `bss_ai`/`ai_code`
  end `$B9FB` (5 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51,201 B.
  Tightest scripted builds `38_meld_focus_redraw` (step 33) and
  `22_read_wedge` (step 99) end `$A220` / `$A215` with 65 B / 76 B free
  (37,322 B / 37,311 B code + 2,006 B data; STACK 308 B / 269 B usable);
  `30_wide_meld` step 27 `$A1EF` (114 B free), `31_title_music` step 28
  `$A1DB` (134 B free). Changeset:
  [`0043-confetti-spread-border.md`](.changeset/0043-confetti-spread-border.md)

## 0.1.41 — 2026-12-30

### Patch changes

- New-game intro: full-screen redraws now slide the felt pattern in
  left-to-right across the whole 40×25 UI in 4-column strips, then draw the
  stock/Jolly pile and reveal the hand cards before the remaining chrome,
  instead of the previous top-down table-band flicker. The hand-focus arrow
  stays hidden during the wipe and stock draw.
- Win-screen confetti: replace the static 16-cell bitmap pattern with seven
  animated hardware-sprite pieces (sprites 1–7, 4×4 block pattern in `$FF80`
  block `$FE`) that fall top-to-bottom at alternating speeds and wrap until
  the win screen exits; sprites are hidden on every other screen. `gfx_init`
  clears `$E000–$FFBF`, the redundant `gfx_sprite_setup` helper is gone, and
  `sprites_off()` clears `vic.spr_enable` directly.
- Align `iec_writeb()` to 64 bytes so its bit-loop branch never crosses a
  6502 page boundary; the previous code shift could add a cycle per taken
  iteration and truncate the last byte of `ZOLIKY.SAV` in some builds.
- Tests: add `42_intro_slide` (trace 10 felt strips → stock → card draws) and
  `43_confetti_fall` (sprites enabled + 141 increasing falling-Y updates);
  54/54 VICE scenarios pass. `28_frame_budget` runs 57 jobs with worst 19,351
  cycles (min 530); `27_cpu_ai_budget` measured 2,659,913 cycles.
- Memory/layout: code 37,293 B, data 2,006 B (−33 B; static confetti tables
  replaced by a 7 B colour table), BSS 0 B, 94 B free before the stack at
  `$A261`; stack 683 B (273 B STACK / 271 B usable, 401 B static frames, 9 B
  `sstack`, worst dynamic 0 B, margin 271 B); `bss_ai`/`ai_code` end `$B9FB`
  (5 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51,201 B. Tightest
  scripted builds `38_meld_focus_redraw` (step 33) and `22_read_wedge` (step
  99) end `$A232` / `$A22C` with 47 B / 53 B free (37,340 B / 37,334 B code +
  2,006 B data; STACK 308 B / 269 B usable); `30_wide_meld` step 27 `$A204`
  (93 B free), `31_title_music` step 28 `$A1F0` (113 B free). Changeset:
  [`0042-new-game-intro-confetti.md`](.changeset/0042-new-game-intro-confetti.md)

## 0.1.40 — 2026-12-30

### Patch changes

- Reduce needless UI redraws across navigation and the game screen.
  Menu, settings, round-over and help navigation now repaint only the changed
  item rows, values, choice strip or help body/page rows/dots instead of
  clearing the full 40×25 box; title focus moves skip the duplicate selected
  item draw, and disk-failure messages on the title/pause menu repaint only
  their message/hint row.
- Game renderer: action-bar focus/selection updates use color-only
  `action_recolor()` (in `ai_code`) while full action redraws are single-pass;
  status uses a fast direct row clear, pointer-returning `status_default()` and
  faster `text_app()` within one PAL frame; clearing a hand selection repaints
  only selected cards, joker swaps repaint only the hand tail, one-card
  LEFT/RIGHT is a no-op and sorting an already-sorted hand skips the hand
  redraw. Remove redundant `D2_STOCK` draws on draws/undo, update the stock
  overlap synchronously for Jolly, cache the CPU info right segment, use
  `D2_FLASH` for meld/non-meld and enter/leave table focus changes, and skip
  redundant felt band clears after a full-table redraw.
- Remove duplicate CPU-turn/undo banner redraws, set the banner on Jolly Hand
  entry, split input-diagnostic redraws into joy/held/hex updates, and move the
  diagnostic static label out of the live redraw.
- Tests: update the settings/over/title redraw traces, add
  `40_menu_redraw` (step 1, two focus moves) and `41_help_redraw` (step 2,
  three page changes), and retune `27_cpu_ai_budget` to the 0.1.37+ Hard AI
  work budget with a 150-frame/2,948,400-cycle ceiling (measured 2,659,336
  cycles; the old 50-frame ceiling failed on the 0.1.39 baseline too). Full
  `make test`, `make d64` and `make vice-test` (52/52) pass;
  `28_frame_budget` runs 54 jobs with worst 19,556 cycles.
- Memory/layout: data grows 11 B for action-bar length/colour tables while
  code size stays 37,280 B; production map has 74 B free before the stack
  (`$A217–$A260`), stack 683 B (273 B STACK / 271 B usable, 401 B static
  frames, 9 B `sstack`, worst dynamic 0 B, margin 271 B), `bss_ai`/`ai_code`
  ending `$B9FB` (5 B before `mus_r1`), `bss_high` ending `$C61F`, PRG
  51,201 B. Tightest scripted builds `38_meld_focus_redraw` (step 33) and
  `22_read_wedge` (step 99) end `$A244` / `$A243` with 29 B / 30 B free
  (37,325 B / 37,324 B code + 2,039 B data; STACK 308 B / 269 B usable);
  `30_wide_meld` step 27 ends `$A218` (73 B free), `31_title_music` step 28
  ends `$A201` (96 B free). Changeset:
  [`0041-targeted-redraws.md`](.changeset/0041-targeted-redraws.md)

## 0.1.39 — 2026-12-30

### Patch changes

- Redraw only the old/new title-menu items when focus moves between them.
  `title_draw_item()` factors per-item label/highlight/background drawing
  (one label table, dotted background restored with the backdrop column
  phase); `title_draw_menu()` no longer clears/repaints all menu rows, focus
  moves repaint only the old/new items and refresh the hint row only when
  clearing a message, and difficulty switches redraw just the selected item.
- Move `diag_cols` in `src/c64/ui_diag.c` from `bss_high` to `bss_ai` so the
  `31_title_music` step-28 scripted build fits `bss_high` when zero page is
  full; production layout is unchanged (`diag_cols` still in zero page,
  `bss_ai`/`ai_code` end `$B90A`), while step 28's ends `$B912` (238 B before
  `mus_r1`).
- Add VICE scenario `39_title_menu_redraw` (step 34) tracing
  `title_draw_menu=1`, `title_draw_hint=1`, `title_draw_item=13` across three
  title focus moves; failure blanks the screen.
- Memory/layout: code -16 B. Production map: code 37,280 B, data 2,028 B,
  BSS 0 B, 85 B free before `$A261`, 683 B stack (273 B STACK / 271 B usable,
  401 B static frames, 9 B `sstack`, worst dynamic 0 B, margin 271 B),
  `ai_code`/`bss_ai` end `$B90A`, `bss_high` ends `$C61F`, PRG 51,201 B.
  Tightest scripted builds (`22_read_wedge` step 99 and
  `38_meld_focus_redraw` step 33) end `$A24A` with 23 B free; `27_cpu_ai_budget`
  step 22 ends `$A1C7` (154 B free), `19_cpu_ai_hard` step 20 ends `$A1BF`
  (162 B free). `make`, `make test`, `make d64`, production title screenshot
  and targeted VICE scenarios (`39_title_menu_redraw`,
  `38_meld_focus_redraw`, `05_menu`, `31_title_music`) passed; full VICE
  suite not rerun. Docs and memory map comments synced. Changeset:
  [`0040-title-menu-redraw.md`](.changeset/0040-title-menu-redraw.md)

## 0.1.38 — 2026-12-30

### Patch changes

- Redraw only the old/new meld cards when table focus moves between melds.
  `sync_table_highlight()` routes meld-to-meld focus changes through the
  existing one-card-per-frame `D2_FLASH` loop when `layout_melds()` fits in
  `MELD_BANDS` instead of clearing/repainting the whole meld area; multi-band
  layouts still fall back to a full redraw. `g_cpuFlashBase` carries the
  queued second meld index during the pass (`0xFF` CPU flash continues to the
  last meld, `0xFE` stops after the current one); full-screen scheduling clears
  `D2_FLASH`, removing a redundant second meld pass (worst-case scheduler
  75 -> 62 jobs, worst job 17,880 cycles).
- Add VICE scenario `38_meld_focus_redraw` (step 33, `-DVICE_HOOKS`) requiring
  exactly 7 scheduler jobs (1 highlight sync + 6 old/new card draws) when focus
  moves across three 3-card melds; failure blanks the screen.
- Memory/layout: code +72 B. Production map: code 37,296 B, data 2,028 B,
  BSS 0 B, 69 B free before `$A261`, 683 B stack (273 B STACK / 271 B usable,
  401 B static frames, 9 B `sstack`, worst dynamic 0 B, margin 271 B),
  `ai_code`/`bss_ai` end `$B90A`, `bss_high` ends `$C61F`, PRG 51,201 B.
  Tightest scripted builds (`22_read_wedge` step 99 and
  `38_meld_focus_redraw` step 33) end `$A25A` with 7 B free; `27_cpu_ai_budget`
  step 22 ends `$A1D7` (138 B free), `19_cpu_ai_hard` step 20 ends `$A1CF`
  (146 B free). `make`, `make test`, `make d64` and targeted VICE scenarios
  (`38_meld_focus_redraw`, `11_meld_open`, `12_meld_add`, `13_meld_swap`,
  `19_cpu_ai_hard`, `28_frame_budget`, `29_key_edge_redraw`, `30_wide_meld`)
  passed; full VICE suite not rerun. Docs and memory map comments synced.
  Changeset: [`0039-meld-focus-redraw.md`](.changeset/0039-meld-focus-redraw.md)

## 0.1.37 — 2026-12-29

### Patch changes

- Replace the Hard CPU with a stronger AI engine and fast battle suite.
  `src/game/ai.c` now generates complete 3–5-card sets/runs (1–4 natural sets
  with 0–3 jokers, duplicate-rank choices, ace-low intervals, joker gaps/ends),
  uses a bounded 16-state beam planner instead of the exact DP/512-entry memo,
  and adds Hard-only useful top-discard/Jolly Hand pickup, joker-swap trials
  that require the acquired joker to be melded, lay-offs onto table/new melds
  with opening-pure/point protection, rank-presence/duplicate/dead-card
  discard scoring and round 1–2 heuristic discards. CPU discard-take/swapped-
  joker obligations are enforced; `observed` clears on human meld/add/swap;
  the stale swap-plan duplication bug is fixed. `AiMove` gains lay-off fields
  and shrinks to 4 melds/4 swaps (`AI_CAND_HARD` stays 392).
- Add `tests/host/ai_battle.c` (`make ai-battle`, 200-game smoke in `make
  test`): full seeded games through the real engine/human API with per-action
  card-conservation, `game_state_valid()`, meld and error-return checks. Runs:
  10,000 Hard-vs-Hard games passed with 0 stalls, 0 invariant/engine errors,
  average 9.9/max 40 rounds, 6,517 CPU discard pickups, 173 Jolly takes, 472
  swaps, 77 budget turns (max work 3,203); Hard beat Normal 731–269 and Easy
  950–50 over 1,000 games each. Host tests grow to 55 with complete-generation,
  lay-off win, useful-discard, CPU Jolly and swap-obligation regressions. The
  401-case zoliky-95 fixture becomes a legality/baseline-dominance regression
  (0 legal/card/opening regressions, 217 cases play more cards, 184 tied).
- Memory/layout: `ai_code` shares the `$A51B–$BA00` region after `bss_ai`;
  `ai_ram` shrinks to 2,019 B. Production map: code 37,224 B, data 2,028 B,
  BSS 0 B, 683 B soft stack (273 B STACK `$A261–$A372` / 271 B usable, 401 B
  static frames, 9 B `sstack`, worst dynamic 0 B, margin 271 B), 141 B free
  before `$A261`, `ai_code`/`bss_ai` end `$B90A` (246 B before `mus_r1`),
  `bss_high` ends `$C61F` (3 B before `mus_r2`), PRG 51,201 B. `make`,
  `make test`, `make d64` and scripted build/map checks for tightest scenarios
  passed; the full VICE suite was intentionally not rerun per request. Docs
  (`RULES`, `TESTING`, `ARCHITECTURE`, `MEMORY`, `README`) synced. Changeset:
  [`0038-hard-ai-engine.md`](.changeset/0038-hard-ai-engine.md)

## 0.1.36 — 2026-12-29

### Patch changes

- Add committed regression coverage for every fixed edge and sync the drifted
  documentation. New `tools/check_parity.py` (run by `make test` and
  `make check-parity`) compares the `#pragma region` declarations, 683 B soft
  stack/zero heap, and source lists/compiler flags of `src/main.c` /
  `tests/vice/script_main.c` and the Makefile / `tests/vice/build_script.sh`,
  so scripted builds cannot drift from production. VICE scenarios added:
  `32_meld_all_win` (real UI melding the whole hand enters round-over via
  `handle_game_over`), `33_async_save` (background settings save leaves the
  UI responsive while `!iec_data_ready()` and still writes the final CFG),
  `34_hand_wrap_frames` (focus wrap redraws disjoint old/new 4-column ranges
  in 4 scheduler jobs), `35_settings_redraw` / `36_over_redraw` (monitor
  traces prove status transitions redraw only the status row, not
  `settings_draw`/`over_draw`), and `37_corrupt_save` (valid header/checksum
  with invalid `GameState` rejected transactionally by `storage_load_game()`,
  live state bit-identical, on-disk save verified 1,180 B). Existing host
  tests cover the discard-take + swap deadlock, failed-discard preservation,
  meld-all wins, Jolly sort + undo, 14-card validity and the invalid-save
  corpus. Docs are synced (1,180 B = 7 B header + 1,173 B state, swaps are not
  undone, joystick/help wording, bounded IEC waits, background saves,
  task-18 redraw behavior and the new test coverage). Test-only hooks are
  guarded by `VICE_HOOKS`/`SCRIPT_STEP`; the PRG is unchanged (code 37,198 B,
  data 2,028 B, BSS 0 B, 683 B stack, 167 B free before `$A261`, PRG
  51,201 B). Tightest scripted remains `22_read_wedge` step 99 (129 B free);
  new hook builds fit with 181–392 B free. Verified `make`, `make test`, `make
  d64` and full `make vice-test` (48 checks, 0 failures). Changeset:
  [`0037-regressions-docs.md`](.changeset/0037-regressions-docs.md)

## 0.1.35 — 2026-12-29

### Patch changes

- Fix UI freezes, double flashes and the delayed hand-wrap lift. Settings and
  high-score writes are now coalesced behind the dirty flag and driven as a
  non-blocking IEC job by `storage_tick()` instead of a single synchronous
  write: `iec.c` splits the data-channel LISTEN and close-unlisten ATN
  handshakes around per-frame `iec_data_ready()` polling of the two long 1541
  busy waits (`iec_disk_atn_begin()`, `iec_disk_write_end()`,
  `iec_disk_close_begin()`, `iec_disk_unlisten_end()`), so the UI, input and
  50 Hz music keep running while settings save; synchronous save/load drains
  any pending job before using the bus. Storage-status changes now refresh
  only the status row (`disk_status_row()` clears and records
  `ui_status_seen`; `settings_draw_status()` / `over_draw_status()`),
  eliminating the second full-screen redraw when toggling SFX/music or
  entering the win screen. Hand focus wrap queues the old card in
  `g_handPendL` and redraws the old and new disjoint 4-column ranges in four
  frames instead of scanning all 40 columns for 20 frames. Scripted test
  boot skips the boot config/save probes except the read-wedge scenario.
  Production map: code 37,198 B, data 2,028 B, BSS 0 B, 683 B stack (318 B
  STACK `$A261–$A39F` / 316 B usable, 365 B static frames, empty `sstack`),
  167 B free before `$A261`; PRG 51,201 B. Tightest scripted build
  (`22_read_wedge`, step 99) totals 37,236 B code + 2,028 B data ending
  `$A1E0` (129 B free, STACK 316 B / 314 B usable); `30_wide_meld` (step 27)
  ends `$A1BE` (163 B free, STACK 354 B / 352 B usable); `31_title_music`
  (step 28) ends `$A1AA` (183 B free, 37,166 B code + 2,044 B data);
  `27_cpu_ai_budget` (step 22) ends `$A17B` (230 B free), frame-budget
  (step 25) ends `$A159` (264 B free) and key-edge (step 26) ends `$A12D`
  (308 B free). Verified `make`, `make test` (50 engine + 4 UI text, rules
  1,500/0, AI 401/0), `make d64` and full `make vice-test` (40 checks, 0
  failures; `28_frame_budget` worst 17,865 cycles <= 19,656, min 509;
  `27_cpu_ai_budget` 960,302 cycles, ~48.9 PAL frames; `29_key_edge_redraw`,
  `30_wide_meld` and `31_title_music` passed). Changeset:
  [`0036-freezes.md`](.changeset/0036-freezes.md)

## 0.1.34 — 2026-12-29

### Patch changes

- Polish the game table and round-over screen. `STOCK` is now a packed
  4-cell strip (`stock_hdr_cells`, 5px glyphs at 6px pitch in the compact
  6px-high row set) generated by `tools/art/gen_assets.py` so it fits above
  the 32px stock deck; the remaining deck count and `JOLLY` label are
  removed. The Jolly Card sits at row 8 peeking from under the stock pile:
  `D2_JOLLY` runs before `D2_STOCK` and `draw_jolly()` reschedules the stock
  redraw, whose bottom frame row covers the card's hidden top row. Table
  headers and the right-aligned `N MELDS` count draw on the active table
  background (`COL_BLACK` on green, `COL_BLUE` on blue) only under their
  glyph cells, with `gfx_felt()` clearing the dynamic right header first, so
  the dark header bars no longer extend across the table. The win screen
  draws static multicolour confetti (`conf_pat` six 2x2 pieces, 16 scattered
  `conf_pos` cells) before the text, and shared score/button formatting keeps
  the code compact. `tools/art/mock_game.py` mirrors the new layout. A small
  IEC timing hardening splits the fully-masked short ATN-ack poll into
  `wait_line_ack()` while preserving `wait_line_t()`'s long-wait loop timing
  so disk writes/loads stay deterministic after the code shift. No game
  rules, save format or sound behavior changed. Production map: code
  37,067 B, data 2,028 B, BSS 0 B, 683 B stack (318 B STACK `$A261–$A39F`
  / 316 B usable, 365 B static frames, empty `sstack`), 298 B free before
  `$A261`; PRG 51,201 B. Tightest scripted build (`30_wide_meld`, step 27)
  totals 37,344 B code + 2,028 B data ending `$A24C` (21 B free, STACK
  316 B / 314 B usable); `31_title_music` (step 28) ends `$A249` with 24 B
  free (37,325 B code + 2,044 B data); `27_cpu_ai_budget` (step 22) ends
  `$A220` (65 B free, STACK 216 B / 214 B usable), frame-budget (step 25)
  ends `$A204` (93 B free) and key-edge (step 26) ends `$A1DE` (131 B free).
  Verified `make`, `make test` (50 engine + 4 UI text, rules 1,500/0, AI
  401/0), `make d64` and full `make vice-test` (40 checks, 0 failures;
  `28_frame_budget` worst 17,890 cycles <= 19,656, min 478;
  `27_cpu_ai_budget` 961,200 cycles, ~48.9 PAL frames; `29_key_edge_redraw`,
  `30_wide_meld` and `31_title_music` passed). Changeset:
  [`0035-ui-tweaks.md`](.changeset/0035-ui-tweaks.md)

## 0.1.33 — 2026-12-29

### Patch changes

- Redraw the full-card centre suit pips and joker star as full-width 8px art
  instead of horizontally halved 8×16 slivers. `tools/art/tiles.py` now
  defines 8px-wide, 11–12px-high heart/spade/diamond/club/star drawings
  centred in the 16px centre column with 2px top/bottom padding; they are
  generated into `src/c64/assets_data.c` as `pip_tall`/`star_tall`. Card
  corner rank glyphs and the joker star are cached left-aligned
  (`rank_cells`/`star_cell`), corner suit pips reuse `pip_small` instead of a
  duplicate shifted 32 B table, and the 1px corner inset is removed on full
  and mini cards. This widens the centre symbol and opens a clear white gap
  between the wide `10` glyph and the centre pip. The 3x3 title-card face
  keeps its 1px corner inset via `title_face_pat()`, and
  `tools/art/mock_title.py` passes `inset=True` to the shared mock card
  painter. No game rules, save format or sound behavior changed. Production
  map: code 37,114 B, data 1,956 B, BSS 0 B, 683 B stack (318 B STACK
  `$A261–$A39F` / 316 B usable, 365 B static frames, empty `sstack`), 323 B
  free before `$A261`; PRG 51,201 B. Tightest scripted build (`30_wide_meld`,
  step 27) totals 37,389 B code + 1,956 B data ending `$A231` (48 B free);
  `31_title_music` (step 28) ends `$A22E` with 51 B free (37,370 B code +
  1,972 B data); `27_cpu_ai_budget` (step 22) ends `$A205` (92 B free, STACK
  216 B / 214 B usable), frame-budget (step 25) at `$A1ED` (116 B free) and
  key-edge (step 26) at `$A1C3` (158 B free). Verified `make`, `make test`
  (50 engine + 4 UI text, rules 1,500/0, AI 401/0), `make d64` and full
  `make vice-test` (40 checks, 0 failures; `28_frame_budget` worst 17,952
  cycles <= 19,656, min 491; `27_cpu_ai_budget` 960,731 cycles, ~48.9 PAL
  frames). Changeset:
  [`0034-card-display.md`](.changeset/0034-card-display.md)

## 0.1.32 — 2026-12-29

### Patch changes

- Split the UI into per-screen modules and centralize turn/undo rules in the
  engine. `src/c64/ui.c` is now a 165-line dispatcher/shared-state module; the
  title, game flow, game renderer, help, pause menu, settings, Hall of Fame,
  input diagnostic and round-over screens live in `ui_title.c`, `ui_game.c`
  + `ui_game_render.c` (largest module 866 lines), `ui_help.c`, `ui_menu.c`,
  `ui_settings.c`, `ui_hof.c`, `ui_diag.c` and `ui_over.c`, with shared art in
  `ui_art.c` and interfaces in `ui_internal.h`. All bounded string handling
  now lives in `src/game/text.c/.h`: `text_copy()`/`text_trunc()` were added
  and the UI `s_*` wrappers plus duplicate `t_set_msg`/`m_set_msg` copies were
  removed. Undo eligibility and dispatch are engine functions
  (`game_undo_kind()` classifies draw, Jolly, meld-cancel and swap-blocked
  turns; `game_undo()` invokes the explicit inverse operation and returns the
  kind or a negated `RES_ERR_*` code), replacing the UI `can_undo()` rule
  copy. Host test 50 `undo_dispatch_engine_rules` covers the classifications
  and dispatch, and `builder_bounds_and_truncation` covers the string helpers.
  No game rules or persistent format changed. Moving the UI code shifted
  instruction timing relative to the cycle-exact emulated 1541, so the
  `iec_writeb()` listener-release settle was raised from `delay(10)` to
  `delay(15)` to keep settings and 1,180-byte save writes deterministic. The
  C64 save validator's card-id range checks were also rewritten as wrap-safe
  range tests so `NO_CARD` (0xFF) is accepted as on the host and
  `CONTINUE`/`LOAD GAME` actually reloads a saved game (out-of-range
  108..254 still rejected). Production map: code 37,120 B, data 1,988 B, BSS
  0 B, 683 B stack (318 B STACK `$A261–$A39F` / 316 B usable, 365 B static
  frames, empty `sstack`), 285 B free before `$A261`; PRG 51,201 B. Tightest
  scripted build (`30_wide_meld`, step 27) totals 37,395 B code + 1,988 B data
  ending `$A257` (10 B free); `31_title_music` (step 28) ends `$A254` with
  13 B free (37,376 B code + 2,004 B data); `27_cpu_ai_budget` (step 22) ends
  at `$A22B` (54 B free, STACK 216 B / 214 B usable), frame-budget (step 25)
  at `$A213` (78 B free) and key-edge (step 26) at `$A1E9` (120 B free).
  Verified `make`, `make test` (50 engine + 4 UI text, rules 1,500/0, AI
  401/0), `make d64` and full `make vice-test` (40 checks, 0 failures;
  `28_frame_budget` worst 17,976 cycles <= 19,656, min 491;
  `27_cpu_ai_budget` 968,188 cycles). Changeset:
  [`0033-split-ui-turn-undo.md`](.changeset/0033-split-ui-turn-undo.md)

## 0.1.31 — 2026-12-29

### Patch changes

- Restart the BAL8TRO title music after a finished game. `ui_enter_over()`
  stops the music for the round-over screen, but returning to the title never
  restarted it because `ui_init()` only called `music_start()` once at boot.
  `ui_enter_title()` in `src/c64/ui.c` now calls `music_start()` (which
  resets the player and honors `snd_music_on`), and the duplicate startup call
  in `ui_init()` is removed. Returning to the title from a finished game or
  from the pause menu resumes the theme when MUSIC is ON and stays silent when
  MUSIC is OFF. VICE scenario `31_title_music` (step 28, `-DVICE_HOOKS`,
  `-drive8type 0`, freeze 210) uses step-gated test hooks for the music state
  and player tick counter: it plays a game to round over, cancels back to the
  title and requires the state on with at least 15 ticks over 24 frames, then
  toggles MUSIC OFF in Settings, plays another game to round over, returns to
  the title and requires the state off with no ticks over the OFF interval
  (failure blanks the screen). Moving the startup call shifted instruction
  timing by a few cycles and exposed a missing listener-release settle gap in
  `iec_writeb()`: the post-`wait_line(DATAIN,1)` delay is now `delay(10)`
  instead of `delay(5)`, so the cycle-exact 1541 handshake in settings writes
  (`06_settings`, `26_cfg_coalesce`) succeeds deterministically without
  changing code size. Production layout is unchanged: code 37,164 B,
  data 1,988 B, BSS 0 B, 683 B stack (318 B STACK `$A261–$A39F` / 316 B
  usable, 365 B static frames, empty `sstack`), 241 B free before the stack at
  `$A261`; PRG 51,201 B. Tightest scripted build (`27_cpu_ai_budget`, step 22)
  remains 37,382 B code + 2,001 B data ending `$A257` (10 B free); frame-budget
  and key-edge hooks end at `$A1E3`/`$A1B8` (126/169 B free), wide-meld step
  27 at `$A230` (49 B free), and the title-music step-28 hook at `$A223`
  (62 B free, 37,327 B code + 2,004 B data). Verified `make`, `make test`
  (49 engine + 4 UI text, rules 1,500/0, AI 401/0), `make d64` and full
  `make vice-test` (40 checks, 0 failures; `28_frame_budget` worst 17,947
  cycles <= 19,656, min 492; `27_cpu_ai_budget` 960,223 cycles). Changeset:
  [`0032-restart-title-music.md`](.changeset/0032-restart-title-music.md)

## 0.1.30 — 2026-12-29

### Patch changes

- Clamp wide-meld rendering for the legal 14-card run. A 13-card natural run
  plus a joker is accepted by `rules_validate()` / `rules_organize()` (86
  points, joker ordered at the end as a duplicate ace) and 15 cards are
  rejected; the longest meld is 14 cards, whose 2 × 13 + 4 = 30-cell width
  previously exceeded `MELD_AREA_W` (29). `layout_melds()` in
  `src/c64/ui.c` now clamps each meld's packed width to 29 cells while
  keeping compact uint8 remainder comparisons, `card_draw_front()` rejects
  columns beyond `clipR` (preventing out-of-range clip underflow), and
  `draw_meld_hdr()` appends `+` for a clipped meld. A 14-card meld clips its
  last card's right border inside columns 37–39 instead of wrapping column 40
  into column 0 of the next row. Host test 49 `rules_fourteen_card_run` pins
  legality, the duplicate-Ace joker representation, 15-card rejection and
  extension through `game_add_to_meld()`; VICE scenario `30_wide_meld` (step
  27, `-DVICE_HOOKS`) sets up the 14-card run, sentinels the stock-column
  screen/bitmap cells a wrap would hit during an isolated meld repaint,
  blanks the screen on spillover and repaints the full game screen for the
  non-blank screenshot. The layout rewrite also saves code overall: production
  map code 37,164 B (+14), data 1,988 B, BSS 0 B, 683 B stack (318 B STACK
  `$A261–$A39F` / 316 B usable, 365 B static frames, empty `sstack`), 241 B
  free before the stack at `$A261`; PRG 51,201 B. Tightest scripted build
  (`27_cpu_ai_budget`, step 22): 37,382 B code + 2,001 B data ending `$A257`,
  10 B free (STACK 216 B / 214 B usable); frame-budget/key-edge hooks end at
  `$A1E3`/`$A1B8` (126/169 B free) and the wide-meld step-27 hook at `$A230`
  (49 B free). Verified `make`, `make test` (49 engine + 4 UI text, rules
  1,500/0, AI 401/0), `make d64` and full `make vice-test` (39 checks,
  0 failures; `28_frame_budget` worst 17,947 cycles <= 19,656, min 492;
  `27_cpu_ai_budget` 960,234 cycles). Changeset:
  [`0031-clamp-wide-meld.md`](.changeset/0031-clamp-wide-meld.md)

## 0.1.29 — 2026-12-29

### Patch changes

- Bound rendering to one PAL frame per dirty job and latch input at a fixed
  50 Hz cadence. `src/c64/ui.c` drains 16 dirty flags through
  `game_render_next()` one bounded component per frame (2-row felt bands,
  two-half meld clears, one meld card per frame, 2-column hand bands, split
  action-bar/status background and labels, incremental meld flash and
  table-highlight redraw); `ui_busy()` pauses game input dispatch while the
  scheduler paints while the raster IRQ keeps sampling. `input.c` latches
  edges/repeats in `input_irq_sample()` from `music_irq_tick()` and
  `input_poll()` swaps pending events under `SEI`/`CLI`. The diag panel
  redraws only when the input matrix changes, navigation no longer calls
  `gfx_clear()` (removed from the code), repeated card cell patterns are
  pre-shifted (`rank_cells_r1`, `pip_small_r1`, `star_cell_r1`, shared
  `expand_nibble`), and full/mini cards share a direct `card_draw_front()`
  blitter. `rules_organize()` drops `o_final`/`o_avail` scratch and repeated
  tail work while staying exact on 1,500 fixtures and 200,000 random meld
  inputs; read-only tables moved to `ro_gap_ai`/`ro_gap_hi`, the soft stack
  was tightened to 683 B, and pre-shifted data/card rendering keep the
  build inside the map. New VICE scenarios `28_frame_budget` (75 scheduler
  jobs, worst 17,869 cycles <= 19,656) and `29_key_edge_redraw` (hardware
  joystick edge survives the 75-frame worst redraw) cover the frame bound
  and key-edge survival; `27_cpu_ai_budget` still passes at 959,914 cycles
  (~48.8 PAL frames, <= 982,800). Production map: code 37,150 B, data
  1,988 B, BSS 0 B, 683 B stack (318 B STACK `$A261–$A39F` / 316 B usable,
  365 B static frames, 224 B iterative `dp_solve` frames), 255 B free before
  the stack at `$A261`; `ro_gap_ai` 152 B + `bss_ai` 5,189 B ending `$B9F8`
  (8 B before `mus_r1`), `ro_gap_hi` 103 B + `bss_high` 1,427 B ending
  `$C617` (11 B before `mus_r2`); PRG 51,201 B. Tightest scripted build
  (`27_cpu_ai_budget`, step 22): 37,368 B code + 2,001 B data ending `$A249`,
  24 B free; frame-budget/key-edge hooks end at `$A1D1`/`$A1AA`
  (144/183 B free). Verified `make`, `make test` (48 engine + 4 UI text,
  rules 1,500/0, AI 401/0), `make d64` and full `make vice-test` (38 checks,
  0 failures). Changeset:
  [`0030-bounded-render-input-latch.md`](.changeset/0030-bounded-render-input-latch.md)

## 0.1.28 — 2026-12-29

### Patch changes

- Bound the CPU AI's single-frame cost and keep a legal fallback.
  `src/game/ai.c` generates set/run candidates directly from precomputed
  rank/suit attributes (dropping duplicate joker-run masks, no per-candidate
  `rules_validate` calls), uses a direct-mapped packed 512-entry DP memo with
  16-byte padded iterative frames, adds difficulty-aware candidate caps
  (Easy 64, Normal 160, Hard 392), skips DP when unopened with no pure-run
  candidate, and caches `fits_on_table()` per card code during Hard discard
  scoring (removing its unnecessary `rules_organize()` call). A per-turn work
  budget (`AI_WORK_LIMIT = 3200` units: 4 per generated candidate, 1 per DP
  state/scan step, 24 per table-fit validation) is exposed through reset
  per-turn diagnostics `ai_work_used`, `ai_budget_hits` and `ai_cand_limit`;
  if it trips, DP aborts, pending melds/play are cleared and the CPU still
  returns a legal discard. The 401-case differential fixture remains exact
  (maximum 2,089 units on case 285, 0 budget hits, 0 objective/discard/swap
  mismatches), and so does the full 2,822-case development fixture (0
  mismatches, 0 budget hits, maximum 2,890 units on case 2698).
  `rules_organize()` and the UI result/diagnostic string tables are compacted
  for headroom, and disjoint AI masks use `+` rather than chained `|` because
  Oscar64 v1.32.273 miscompiles three or more chained `uint16_t` OR operands
  on C64.
- Add host test `ai_work_budget_and_difficulty_pruning` covering Hard budget
  fallback, legal discard, the highest-work exact 2,822-case position (case
  2698), reset counters, normal Hard turns and Easy/Medium candidate caps,
  plus VICE scenario `27_cpu_ai_budget` (step 22, no drive):
  a Hard four-joker hand must trip the budget and discard legally, and the
  monitor marker-store delta must not exceed 50 PAL frames (982,800 cycles);
  measured 859,999 cycles (~43.8 frames). Host test targets in `Makefile` now
  track game headers as prerequisites (compiling only `%.c` inputs).
  Production map: code 37,084 B
  (−137), data 2,028 B (+114), BSS 2 B, 704 B stack (331 B `STACK`
  `$A24C–$A397` with 329 B usable, 365 B static frames including 224 B
  14 × 16 B iterative `dp_solve` frames, 8 B `sstack`), 258 B free before the
  stack; `ai_ram` `$A642–$B9DA`, `bss_ai` 5,347 B ending `$B9FE` (2 B free
  before `mus_r1`), `bss_high` 1,538 B ending `$C61F`; PRG 51,201 B. Tightest
  scripted build (`27_cpu_ai_budget`) 37,319 B code, 2,041 B data, 2 B BSS
  ending `$A242` with 10 B free before the stack (STACK 233 B / 231 B
  usable); `11_meld_open`/`12_meld_add` 37,255 B code, 2,087 B data, 2 B BSS
  ending `$A230`, 28 B free; `19_cpu_ai_hard` 37,413 B code, 1,926 B data,
  2 B BSS, 31 B free. Verified `make`, `make test` (48 engine tests + 4 UI
  text tests, rules 1,500/0, AI 401/0), `make d64` and full `make vice-test`
  (36 checks, 0 failures). Changeset:
  [`0029-bounded-cpu-ai-work.md`](.changeset/0029-bounded-cpu-ai-work.md)

## 0.1.27 — 2026-12-28

### Patch changes

- Fix Jolly Hand undo identity and the remaining draw/swap/cancel turn edges.
  `game_attempt_jolly()` keeps the Jolly Card id in `bottom` while
  `hasBottom` is false and `game_undo_jolly()` finds and removes that card by
  id instead of popping the last hand card, so an externally reordered hand
  still restores the real Joker; sorting is also disabled in the UI action
  bar and `do_sort()` during a Jolly turn as defense in depth.
  `game_draw_card()` checks the human/CPU `MAX_HAND` limit before popping the
  stock/discard or reshuffling the discard pile, leaving the full state
  unchanged on failure.
- Bound joker swaps with `MAX_SWAPS` (4): the fifth swap in a turn returns
  `RES_ERR_TABLE_FULL` without changing state while the fourth succeeds.
  `game_cancel_turn_melds()` now returns `uint8_t`, preflights restored hand
  size using `addCardCount` and the turn's new-meld lengths, refuses with
  `RES_ERR_TABLE_FULL` (unchanged state) instead of silently dropping cards at
  `MAX_HAND`, and keeps `discardCardUsed` when the discard-take card was
  swapped onto the table. Swaps are not undone; `docs/RULES.md` now documents
  the actual undo rules accurately. Add `jolly_sort_and_turn_edge_guards`
  covering Jolly take → sort → undo, max-hand draws, swap count 4, cancel
  at/under `MAX_HAND`, and cancel after a discard-take swap.
- Share repeated UI strings and compact the scripted AI hook and pause/resume
  input stream to recover code space. Production map: code 37,221 B (−109),
  data 1,914 B (+138), BSS 2 B, 704 B stack (289 B `STACK` `$A24C–$A36D`
  with 287 B usable, 407 B static frames, 8 B `sstack`), 235 B free before the
  stack; `ai_ram` `$A642–$B9DA`, `bss_ai` 5,344 B ending `$B9FB`, `bss_high`
  1,538 B ending `$C61F`; PRG 51,201 B. Tightest scripted build
  (`11_meld_open`/`12_meld_add`): 37,390 B code, 1,973 B data, 2 B BSS ending
  `$A245` with 7 B free before the stack (`19_cpu_ai_hard`: 37,413 B code,
  1,926 B data, 2 B BSS ending `$A22D`, 31 B free). Verified `make`,
  `make test` (47 engine tests + 4 UI text tests, rules 1,500/0, AI 401/0),
  `make d64` and full `make vice-test` (35 checks, 0 failures).
  Changeset:
  [`0028-jolly-draw-swap-cancel-edges.md`](.changeset/0028-jolly-draw-swap-cancel-edges.md)

## 0.1.26 — 2026-12-28

### Patch changes

- Make the memory map fail loudly and check it on every build. `src/main.c`
  and `tests/vice/script_main.c` now declare physically disjoint regions:
  `main` `$0880–$A50C`, `ro_gap_low` `$A50C–$A51B`, `bss_ai`
  `$A51B–$BA00` (actual end `$B9FB`, 5 B free), `mus_r1` `$BA00–$C000`,
  `ro_gap_mid` `$C000–$C01D`, `bss_high` `$C01D–$C622` (actual end `$C61F`,
  3 B free), `mus_r2` `$C622–$CC00` and `mus_boot` `$CC00–$D000`; `v_cont`
  moves to `$A50C–$A51B` and the small read-only tables to `$C000–$C01D` so
  no region overlaps a music or working region. Add
  `tools/check_map.py <map> <asm>`, run from the `Makefile` PRG recipe,
  `make check-map` (`make test` depends on it) and every scripted VICE build
  (`tests/vice/build_script.sh` removes the PRG/key on failure). It validates
  section/region bounds and overlaps, music bounds, the 704 B soft stack
  budget (minimum 683 B), and parses `SP` prologues and `JSR` edges from the
  generated assembly to reject recursive cycles and require the worst dynamic
  path (including the raster IRQ handler interrupting `main`) to fit the
  usable `STACK` section with a 16 B margin.
- Convert `dp_solve()` from recursion to an iterative DFS with a fixed
  14 × 11 B frame array in static stack (154 B in `dp_solve@stack`). The old
  recursive path used 24 B per dynamic frame (`main` 6 B + 14 × 24 B = 342 B),
  silently spilling 9 B past the 333 B usable `STACK` section into padding;
  the iterative solver has no dynamic frame growth (worst path 0 B, leaving
  287 B usable in production and 285 B in the largest scripted build), while
  memo behaviour and exact AI decisions stay identical. Add compile-time
  assertions for the 1,173 B C64 `GameState`, 7 B `SaveHeader`/1,180 B save,
  `sizeof(ai_ram) >= sizeof(GameState) + NUM_CARDS` (staged state plus 108 B
  seen array), `MAX_AI_HAND`/frame size/depth and the existing UI string
  buffers.
- Production map: code 37,330 B (+23 B), data 1,776 B, BSS 2 B, 704 B stack
  (289 B `STACK` `$A24C–$A36D` with 287 B usable, 407 B static frames
  `$A36D–$A504`, 8 B `sstack`), 264 B free before the stack; `ai_ram`
  `$A642–$B9DA`, `bss_ai` 5,344 B, `bss_high` 1,538 B; PRG 51,201 B. Largest
  scripted hook (`19_cpu_ai_hard`): 37,566 B code, 1,788 B data, 2 B BSS
  ending `$A23C`, 16 B free before the stack. Verified `make`, `make test`
  (46 engine tests + 4 UI text tests, rules 1,500/0, AI 401/0), `make d64`
  and full `make vice-test` (35 checks, 0 failures). Changeset:
  [`0027-memory-safety-iterative-dp.md`](.changeset/0027-memory-safety-iterative-dp.md)

## 0.1.25 — 2026-12-28

### Patch changes

- Bound every IEC wait and reset the bus on timeout. `wait_line_t()` in
  `src/c64/iec.c` uses a short `ATN_ACK_TRIES` timeout (~25 ms) for the
  initial OPEN command's ATN acknowledge so an absent drive (`-drive8type 0`)
  fails `storage_load_settings()` and `storage_probe_save()` in ~50 K cycles
  instead of multi-second waits; other ATN frames tolerate a busy drive, and
  normal line waits stay bounded and become interruptible after the first 256
  polls. `iec_read()` replaces its unbounded per-bit `while` loops with a
  250-iteration timeout that releases DATA and returns `IEC_TIMEOUT`; every
  error path calls `iec_init()` to reset ATN/CLK/DATA. The read path yields
  the music IRQ at the end of every received byte via `irq_window()`.
- Verify DOS status before reporting write success. `iec_disk_close()` now
  returns whether the close command was accepted, and `iec_disk_status_ok()`
  TALKs channel 15, reads the first two status bytes and requires `00`
  (UNTALKs, then resets the bus on failure). Settings and game saves check it
  after closing.
- Coalesce `ZOLIKY.CFG` writes behind a dirty flag. `storage_settings_touch()`
  marks the config dirty and sets `STOR_SAVING`; `storage_tick()` flushes once
  after 30 idle frames and `storage_flush_settings()` flushes on settings,
  title and round-over screen exit/game start. `handle_game_over()` marks the
  high score dirty after choosing the rank, so the round-over screen is drawn
  before the write; the settings/round-over status row shows `SAVING TO DISK...`
  and failures show `SAVE FAILED - CHECK DRIVE 8!` on settings/title/menu/game/
  round-over instead of being ignored.
- Compact AI memory so the bounded-IEC code fits: the 512-entry DP memo is
  packed to 5 bytes per entry (16-bit key, two 8-bit point bytes, high-nibble
  card-count byte) and `MAX_CAND` is 392. The `main`/`bss_ai` boundary moves
  from `$A250` to `$A50C` (and the stack region to `$A24C–$A50B`) so
  `bss_ai` still ends at `$B9EC`; production map: PRG 51,201 B, code 37,307 B,
  data 1,776 B, BSS 2 B, 704 B stack (335 B STACK section `$A24C–$A39B` with
  333 B usable, 361 B static frames `$A39B–$A504`, 8 B `sstack` `$A504–$A50C`;
  worst-case `dp_solve` 314 B dynamic leaves 19 B spare), 287 B free before
  the stack; `ai_ram` 5,016 B, `bss_ai` 5,344 B. Scripted builds use the same
  regions; largest hook build `19_cpu_ai_hard` totals 37,543 B code, 1,788 B
  data and 2 B BSS with 39 B free before the stack.
- Add VICE scenarios: `21_no_drive` (production PRG with `-drive8type 0`
  reaches the full title by 6.5 M cycles), `22_read_wedge` (a monitor
  `reset 8` triggered by a marker inside `iec_read()`'s bit loop must recover
  and boot to the title), `23_disk_fail` (no-drive settings toggle shows
  `SAVE FAILED - CHECK DRIVE 8!`), `24_disk_full` (0 free blocks rejected and
  no CFG written), `25_dos_status` (missing-file status `62` rejected by
  `iec_disk_status_ok()`), and `26_cfg_coalesce` (five quick toggles produce
  exactly one `iec_disk_write` with the final CFG bytes). Update settings
  idle-flush freezes (`06_settings` and `26_cfg_coalesce` 170, `07_round_over`
  180). Verified `make test` (46 engine tests + 4 UI text tests, rules
  1,500/0, AI 401/0), `make d64` and `make vice-test` (35 checks, 0 failures). Changeset:
  [`0026-bounded-iec-disk-writes.md`](.changeset/0026-bounded-iec-disk-writes.md)

## 0.1.24 — 2026-12-28

### Patch changes

- Fix joystick port-2 input on the real C64 hardware wiring. `raw_scan()` in
  `src/c64/input.c` now leaves the keyboard columns released (`PRA=$FF`) and
  switches CIA1 `PA0–PA4` to inputs (`DDRA=$E0`) before sampling joystick port
  2 active-low from `PRA` (`$DC00` bits 0–4); it restores `DDRA=$FF` for the
  8×8 keyboard scan and leaves the shared lines released/input between polls.
  Active-low row bits sampled on `PRB` (`$DC01`) while the columns are
  released (port-1 lines or keys coupled through an active port-2 column)
  are masked out of `input_key_cols[]` (`~PRB` row mask) so a joystick cannot
  ghost hotkeys such as D, J, M, F1, SPACE or CRSR. `input_init()` sets the
  same idle port state. Update the diagnostic label to
  `RAW JOY $DC00/01` and the host UI text fixture accordingly.
- Add the `20_joystick_port2` VICE scenario (step 21), which drives the real
  port-2 lines through VICE's joyport I/O simulation (`-controlport2device
  37`, monitor `jpdb 1`) and watchpoints on `$CFF0–$CFF5`: it steps up, down,
  left, right, fire, all pressed and release, verifies exact `input_joy_raw`
  values, held/edge logical actions, all 8 masked keyboard columns as `$FF`
  and no ghost hotkeys. A conditional load tracepoint
  (`trace load c:$dc00 if @io:$dc02 == $e0`) must hit all 7 reads, proving
  the port is sampled in input mode. Production map: PRG 51,201 B; code
  36,655 B (+5), data 1,776 B, BSS 3 B, 704 B stack unchanged (339 B STACK
  section `$9F90–$A0E3`, 337 B usable, 361 B static frames, 4 B `sstack`,
  23 B dynamic margin), 238 B free before the stack; scripted builds use the
  same regions, largest hook (`19_cpu_ai_hard`) 36,879 B code / 1,788 B data
  / 3 B BSS with 2 B free before the stack. Verified `make`, `make test`
  (46 engine + 4 UI text tests, rules 1,500/0, AI 401/0), `make d64` and
  `make vice-test` (29/29 checks, 0 failures). Changeset:
  [`0025-joystick-port2-input.md`](.changeset/0025-joystick-port2-input.md)

## 0.1.23 — 2026-12-28

### Patch changes

- Make save loading transactional and complete semantic validation. Move the
  validator into the shared engine (`game_state_valid()` and
  `game_state_restore()` in `src/game/engine.c/.h`) and delete the old
  UI-local `game_state_valid()`. `storage_load_game(GameState *)` now reads
  the 7-byte header and payload into `ai_scratch()`, verifies magic/version/
  length and the rotating checksum, runs `game_state_valid()` on the staged
  copy, and calls `game_state_restore()` so the live `game` is copied only
  after every check passes; header, checksum or semantic failures all leave
  the live game bit-identical. The validator checks raw-byte scalar limits
  for 23 fields (`v_limits`: counts, bool flags, enums, difficulty,
  lastWinner, cpuMeldedBase), optional card ids, observed padding bits,
  `turnPoints`/`lastWinner`/`lastScore` consistency, all physical and backup
  card ids, plain/joker reps, all 108 physical cards present exactly once
  (108-byte seen array in the free tail of `ai_scratch()` after the staged
  `GameState`), `meldLen` 3–16 + `rules_validate()`, turnMeld indices,
  turnAdd start/count bounds, addCards ids/reps, swappedJokerIds joker ids,
  and phase/turn/round consistency.
- Add `save_validation_accepts_valid_states` and
  `save_validation_corrupt_corpus_rejected` (46 engine tests total): the
  second mutates one field at a time across the full `GameState` (including
  a rich crafted state with melds, pending addition, discard-take, swapped
  joker, observed bits and face-up bottom card), asserts rejection by both
  the validator and `game_state_restore()`, and compares the live state
  byte-for-byte with its pre-load copy. `full_random_games` also calls
  `game_state_valid()` at every simulated step. Fix the ASan
  `ui_text_tests` link rule in `Makefile` to pass only `.c` sources to the
  compiler.
- Pack read-only tables into the previously unused RAM gaps: `v_cont` (15 B)
  in `ro_gap_low` at `$B9EC–$B9FB`, and `dot_pat` (8 B), `suit_chars` (4 B)
  and `hex_chars` (17 B) in `ro_gap_mid` at `$C604–$C621`; `v_limits` (69 B)
  lives in `data`. Production map: PRG 51,201 B; code 36,650 B (+425), data
  1,776 B (+40), BSS 3 B, 704 B stack unchanged (339 B STACK section
  `$9F90–$A0E3` with 337 B usable, 361 B static frames `$A0E3–$A24C`, 4 B
  `sstack`, 23 B dynamic stack margin), 243 B free before the stack;
  `bss_high` ends `$C603`, `ro_gap_mid` ends `$C621` (1 B before `mus_r2`),
  `bss_ai` ends `$B9EC`, `ro_gap_low` ends `$B9FB` (5 B before `mus_r1`).
  Test-only scripted harness changes keep all VICE builds in the same
  regions: step 4 and step 13 scripts use compact event tables, the meld UI
  hook uses `game_init()` and `ui_enter_game_loaded()`, and the CPU AI hook
  uses `ui_enter_game_loaded()`; the largest hook build
  (`19_cpu_ai_hard`) totals 36,876 B code / 1,788 B data / 3 B BSS with 5 B
  free before the stack. Verified `make`, `make test` (46 engine + 4 UI text
  tests, rules 1,500/0, AI 401/0), `make d64` and `make vice-test` (28/28
  checks, 0 failures). Changeset:
  [`0024-transactional-save-validation.md`](.changeset/0024-transactional-save-validation.md)

## 0.1.22 — 2026-12-28

### Patch changes

- Replace the unbounded `s_reset()`/`s_app()` string helpers with a shared
  bounded builder (`TextBuf` in `src/game/text.c/.h`): 48-byte capacity
  including NUL, explicit length, silent truncation for `text_app()`,
  `text_appu()`, `text_appi()` and `text_apphex()`. `card_name()` now takes an
  output capacity, has an 8-byte minimum contract for worst-case
  `"JK(10♥)"`+NUL, and treats corrupt ghost-joker `rep >= 52` as plain
  `JKR`; `text_app_card()` appends card labels straight into the builder, so
  all six duplicated `char cn[6]` locals are gone. Add compile-time size
  assertions for `sbuf.data`, `sbuf.len` and the 42-byte `g_msg`/`t_msg`/
  `m_msg` buffers. Move the 32-byte `meld_posX`/`meld_bandOf` layout scratch
  to `bss_ai` so `sbuf`'s extra length byte does not push `bss_high` into
  `mus_r2`.
- Add `tests/host/test_ui_text.c`, built with
  `-fsanitize=address,undefined` as `build/ui_text_tests` and run by
  `make test`: 4 tests cover builder limits/truncation, all 108 cards × 256
  joker rep bytes and capacity 1–8 truncation with exact-size buffers, all
  six card-name caller shapes, and max-length diagnostic strings including
  the old 52-character all-held action line that overflowed `sbufA[48]` into
  `game`.
- Memory map updated: PRG 51,201 B; code 36,225 B (−191), data 1,736 B
  (+4), BSS 3 B, 704 B stack (339 B STACK section `$9F90–$A0E3` with 337 B
  usable, 361 B static frames `$A0E3–$A24C`, 4 B `sstack`, 23 B dynamic
  stack margin over the 314 B worst recursive path), 708 B free before the
  stack in `main` (`$0880–$A250`); `bss_high` 1,539 B ends `$C603` (31 B
  before `mus_r2`), `bss_ai` 6,044 B ends `$B9EC` (20 B before `mus_r1`).
  Largest scripted hook build: 36,657 B code / 1,811 B data / 3 B BSS with
  201 B before the stack. Verified `make`, `make test` (44 engine + 4 UI text
  tests, rules 1,500/0, AI 401/0), `make d64` and `make vice-test` (28/28
  checks, 0 failures). Changeset:
  [`0023-bounded-ui-strings.md`](.changeset/0023-bounded-ui-strings.md)

## 0.1.21 — 2026-12-28

### Patch changes

- Make `game_attempt_discard()` transactional: check every precondition
  (phase, Jolly Hand, opening points/pure run, discard-take and swapped-joker
  obligations, card in hand, unopened go-out) before mutating anything, then
  commit the opening flag, cleared turn counters, hand move, winner score and
  CPU turn transition at once. Failed discards no longer mark the player
  opened with opening melds on the table or wipe undo bookkeeping, and the
  `RES_ERR_CANNOT_WIN_UNOPENED` path no longer takes back the discarded card.
- Add host test `failed_discard_is_transactional` (44 tests total) covering
  all nine failure codes with `same_game_state()` and asserting bit-identical
  opening flag, turn counters, table melds, hand contents and previous
  discard, plus refused `game_undo_draw()` after a failed discard.
- Keep interruptible `wait_line()` settings writes stable across code layout
  changes: IRQs enable only after the first 255 masked poll iterations (same
  overall timeout), so tight IEC handshakes cannot be stretched by the raster
  music IRQ while long drive-busy waits still tick music at 50 Hz.
- Memory map updated: PRG 51,201 B; code 36,416 B (+24), data 1,732 B, BSS
  3 B, 704 B stack (331 B STACK section `$9F90–$A0DB` with 329 B usable,
  369 B static frames `$A0DB–$A24C`, 4 B `sstack`, 15 B dynamic stack margin
  over the 314 B worst recursive path), 521 B free before the stack in
  `main` (`$0880–$A250`). Largest scripted hook build: 36,848 B code / 1,807 B
  data / 3 B BSS with 14 B before the stack. Verified `make`, `make test`
  (44/44 host, rules 1,500/0, AI 401/0), `make d64` and `make vice-test`
  (28/28 checks, 0 failures). Changeset:
  [`0022-discard-transactional.md`](.changeset/0022-discard-transactional.md)

## 0.1.20 — 2026-12-28

### Patch changes

- Fix the meld-all soft-lock and unify empty-hand wins: `game_attempt_meld()`
  and `game_add_to_meld()` now award `WIN_HUMAN` when they empty the hand only
  if the player has already opened or the action completes the opening (36+
  points with a pure run this turn). Otherwise the action is rejected with
  `RES_ERR_CANNOT_WIN_UNOPENED` before any state mutation, matching the discard
  rule; opening-completing empty-hand wins mark `hasOpenedHuman`, and
  `do_meld()` now routes wins through `handle_game_over()` like
  `do_add_to_meld()`. Remove the random simulation's special-case
  `pCount == 0` win and assert engine behaviour instead.
- Add host test `meld_all_and_empty_hand_wins` (43 tests total) covering an
  opened meld-all win, unopened meld/add-all rejections with bit-identical
  state (under 36 points and 40 points without a pure run), and unopened
  meld/add-all wins that complete a 40-point pure run.
- Memory map updated: PRG 51,201 B; code 36,392 B (+50), data 1,732 B, BSS
  3 B, 704 B stack (331 B STACK section `$9F90–$A0DB` with 329 B usable,
  369 B static frames `$A0DB–$A24C`, 4 B `sstack`, 15 B dynamic stack margin
  over the 314 B worst recursive path), 545 B free before the stack in
  `main` (`$0880–$A250`); production now uses the same region boundary as the
  scripted builds (`main` to `$A250`, `bss_ai` `$A250–$B9CC`, 52 B before
  `mus_r1`). Largest scripted hook build: 36,824 B code / 1,807 B data / 3 B
  BSS with 38 B before the stack. Verified `make`, `make test` (43/43 host,
  rules 1,500/0, AI 401/0), `make d64`, and `make vice-test` (28/28 checks,
  0 failures). Changeset:
  [`0021-meld-all-empty-hand-wins.md`](.changeset/0021-meld-all-empty-hand-wins.md)

## 0.1.19 — 2026-12-28

### Patch changes

- Speed up the scripted VICE test loop: `tests/vice/run_scenarios.sh test`
  accepts scenario name filters (substring or shell glob; unknown names fail;
  same via `make vice-test VICE_FILTER=...`), and `SKIP_SLOW=1` skips the
  600M-cycle D64 boot plus every scenario above 50M cycles
  (`15_pause_resume`, `07_round_over`, `08_saved_game`, `18_music_toggle`).
  `tests/vice/build_script.sh` caches each scripted PRG next to its output
  (`<out.prg>.key`) with a SHA-256 hash of the game sources/headers,
  `script_main.c`, step/freeze/seed and `SCRIPT_DEFS`; unchanged re-runs skip
  all 18 scripted rebuilds, and failed compiles remove stale output.
  Document `X64SC=x64` as the faster non-cycle-exact iteration emulator
  (frame-exact freezes may shift; screenshot checks only assert non-blank
  size) and keep True Drive Emulation enabled for the IEC disk tests.
- Verified `make`, `make test` (42/42 host, rules 1,500/0, AI 401/0), a cold
  single-scenario run (`02_human_turn`) in ~21 s, a cached single-scenario
  rerun in ~3 s, `SKIP_SLOW=1` skipping, the full scripted VICE suite (28/28
  checks, 0 failures), and a warm no-change full rerun (~130 s, 28/28 checks,
  all scripted PRG mtimes unchanged). Changeset:
  [`0020-vice-test-loop-speedup.md`](.changeset/0020-vice-test-loop-speedup.md)

## 0.1.18 — 2026-12-28

### Patch changes

- Fix the round-3 discard-pile take + joker-swap deadlock:
  `game_attempt_joker_swap()` now marks `discardCardUsed` when the swapped-in
  card is the card taken from the discard pile (`drawnFromDiscardId`), so the
  card counts as melded on the table and after melding the swapped joker the
  player can discard instead of being stuck on
  `RES_ERR_MUST_MELD_DISCARD`. Swaps with stock-drawn cards leave the flag
  untouched. Compact the `hasOpenedHuman`/`hasOpenedCpu` swap gate to free
  room for the fix in the 64 KB build. Add host test
  `discard_take_joker_swap` covering take-discard → swap → meld joker →
  discard and the unchanged stock-drawn swap path; update the rules/testing
  docs.
- Memory map updated: PRG 51,201 B, code 36,342 B (+2), data 1,732 B, BSS
  3 B, 704 B stack (333 B STACK section `$9D40–$9E8D` with 331 B usable,
  367 B static frames `$9E8D–$9FFC`, 4 B `sstack`), 3 B padding before the
  stack in `main` (`bss` ends `$9D3D`); `bss_high` 1,569 B, `bss_ai`
  6,012 B at `$A000–$B77C` and music regions unchanged; scripted builds keep
  704 B stack and `bss_ai` `$A250–$B9CC`, largest hook build 36,773 B code /
  1,807 B data / 3 B BSS with 89 B free before the stack. Verified `make`,
  `make test` (42/42 host, rules 1,500/0, AI 401/0) and `make vice-test`
  (28/28 checks, 0 failures). Changeset:
  [`0019-discard-take-joker-swap.md`](.changeset/0019-discard-take-joker-swap.md)

## 0.1.17 — 2026-12-27

### Patch changes

- Restore narrow 4×5-cell gameplay cards (32×40 px) with dedicated frame
  columns 0/3, rank/small suit in column 1 and tall 8×16 `pip_tall`/
  `star_tall` centre pips plus bottom pip in column 2; keep title cards
  unchanged (8×9 frame, 16×16 centre pips). Spread hand cards at pitch 3 for
  up to 13 cards (40-column hand, three visible columns including the centre
  suit pip; pitch 2 for 14–16 cards). Move the `PILE` header one column left
  (col 5) to align over the 4×5 discard pile and move the remaining-deck count
  to col 2.
- Fix the round-3 CPU-turn freeze (`JAM at $8CC0`): the recursive `dp_solve`
  needs up to 14 frames × 22 B + 6 B `main` = 314 B dynamic, but the previous
  432 B stack left only 59 B dynamic and overwrote `bss_ai`, UI and game state
  mid-turn. Raise the soft stack to 704 B (331 B usable dynamic, 17 B spare),
  relocate UI/sound/cfg/input/AI state and message buffers into `bss_ai`
  (leaving 3 B IEC state in startup-cleared `bss`), keep the initial raster
  ticks silent before sound init because `bss_ai` is not zeroed, and trim
  `MAX_CAND` to 424 entries (max observed 387; host AI differential
  unchanged). Add VICE scenario `19_cpu_ai_hard` (step 20) exercising a
  13-card round-3 hard CPU turn and checking the meld/discard result.
- Memory map updated: PRG 51,201 B, code 36,340 B, data 1,732 B, BSS 3 B,
  704 B stack (333 B STACK section `$9D40–$9E8D` with 331 B usable, 367 B
  static frames `$9E8D–$9FFC`, 4 B `sstack`), 5 B padding before the stack in
  `main`; `bss_ai` 6,012 B at `$A000–$B77C` (5,720 B `ai_ram` with 424
  candidate entries + 292 B relocated state), 644 B free before `mus_r1`;
  script builds use a 704 B stack and `bss_ai` `$A250–$B9CC` (52 B before
  `mus_r1`, largest hook build 36,771 B code / 1,807 B data / 3 B BSS with
  91 B before the stack). Refresh gameplay screenshots and link the BAL8TRO
  soundtrack source and Radek Stepan's zoliky-95 in the README credits.
  Changeset: [`0018-narrow-cards-ai-stack.md`](.changeset/0018-narrow-cards-ai-stack.md)

## 0.1.16 — 2026-12-27

### Patch changes

- Replace the D-minor background loop with the exact BAL8TRO soundtrack by
  Jammer (`bal8tro.prg $B000–$BF50`): the verbatim 25-register SID snapshot
  player, song/pattern tables, tempo and seamless 5,880-frame loop relocated
  unchanged into `$0400–$07FF`, `$BA00–$BFFF` and `$C622–$CBFF`. Keep
  `MUSIC: ON/OFF` clean (silence/restart, no stuck notes) and overlay all SFX
  on SID voice 3 with priority after every music tick.
- Replace stock blocking KERNAL file calls with a custom CBM IEC serial layer
  (`src/c64/iec.c`) so the 50 Hz raster music IRQ keeps ticking through
  `ZOLIKY.CFG`/`ZOLIKY.SAV` disk I/O: pulse-sensitive bit timing stays masked,
  byte-ready boundaries yield to the raster tick, and settings/high-score
  writes enable interruptible line/ACK waits for gapless `ZOLIKY.CFG` writes;
  game save/load transfers keep those waits masked for byte-exact reliability.
  Remove the redundant 1,024 B `ai_seen` bitmap and use a 432 B stack to fit
  the music regions. Strengthen the VICE disk-I/O sound check and add a MUSIC
  OFF/ON scenario.
- Memory map updated: PRG 51,201 B, code 36,163 B, data 1,652 B, BSS 520 B,
  432 B stack (59 B dynamic + 369 B static + 4 B `sstack`), 17 B padding before
  the stack in `main`; `bss_ai` 6,056 B (480 candidate entries); music runtime 4,062 B; scripted builds
  `bss_ai` `$A250–$B9F7` and 8 B before `mus_r1`. SID captures verified exact
  BAL8TRO writes (0 mismatches, 5,880-frame loop), SFX overlay, clean toggle
  restart and gapless 50 Hz ticks during `ZOLIKY.CFG` disk writes.
  Changeset: [`0017-bal8tro-soundtrack.md`](.changeset/0017-bal8tro-soundtrack.md)

## 0.1.15 — 2026-12-27

### Patch changes

- Shift the discard pile one column left (cols 5–9) so there is a one-column
  felt gap (col 10) between the pile and the meld area at col 11; keep the
  `STOCK PILE MELDS` headers separated and update the game mock.
- Raise the title-screen card fan one row (centre rows 7–15, outer rows 8–16),
  restoring row 17 as a clear gap above the menu on row 18.
- Memory map updated: PRG 37,532 B, code 35,687 B, data 1,716 B, BSS 535 B,
  768 B stack, 78 B free in `main`. Changeset:
  [`0016-pile-gap-title-up.md`](.changeset/0016-pile-gap-title-up.md)

## 0.1.14 — 2026-12-27

### Patch changes

- Show a gameplay screenshot (human turn at the card table) prominently at
  the top of the README alongside the title screen. Changeset:
  [`0015-readme-gameplay-screenshot.md`](.changeset/0015-readme-gameplay-screenshot.md)

## 0.1.13 — 2026-12-27

### Patch changes

- Move the title-screen card fan one row lower (centre rows 8–16, outer rows
  9–17) and give the cards noticeably rounder outer corners using dedicated
  white-on-blue title corner cells; update the title mock and docs.
- Keep selected hand cards yellow even while focused (selected cards lift
  with a yellow outline and tab; unselected focus remains cyan), and make `X`
  discard the single selected card — or the focused hand card immediately
  when nothing is selected.
- Fix Hall of Fame column alignment so the score is not overwritten by the
  level label.
- Persist high scores reliably in emulator runs: `make run` now creates and
  attaches `build/zoliky64.d64` on drive 8 (like `./zoliky64.sh`), and
  `make d64` preserves existing `ZOLIKY.CFG` / `ZOLIKY.SAV` files. Document
  that `ZOLIKY.CFG` (with the Hall of Fame) lives on the drive-8 D64 and is
  not written when the bare PRG is launched without a disk image.
- Memory map updated: PRG 37,535 B, code 35,690 B, data 1,716 B, BSS 535 B,
  768 B stack, 75 B free in `main`. Changeset:
  [`0014-title-rounding-discard-hof.md`](.changeset/0014-title-rounding-discard-hof.md)

## 0.1.12 — 2026-12-27

### Patch changes

- Shorten the title/landing-screen cards from 8×10 to 8×9 cells (centre rows
  7–15, outer rows 8–16) so row 17 is a clear gap above the menu on row 18.
- Fix gameplay cards poking out past their left and right outlines: full
  cards are now 5×5 cells (40×40 px) and mini meld cards 4×4 cells (32×32
  px) with dedicated frame columns and rows, so coloured rank/suit cells no
  longer overwrite the rounded 1px side borders. The corner index moves into
  its own interior column (and keeps a 1px inset), sitting a bit less far to
  the left. Card backs are 5×5, hand layout/pitch, pile labels, meld band
  packing (squeezes a gap before wrapping), cursor arrow and mocks updated.
- Memory map updated: PRG 37,454 B, code 35,641 B, data 1,684 B, BSS 535 B,
  768 B stack, 156 B free in `main`. Changeset:
  [`0013-card-borders-title-gap.md`](.changeset/0013-card-borders-title-gap.md)

## 0.1.11 — 2026-12-27

### Patch changes

- Fix the card frame art: the bottom-right frame cell had a 2px cut-out and
  the full-card renderer skipped the left/right frame cells on the middle
  rows, which left a curved notch at the bottom-right corner of hand, discard
  pile and Jolly cards (and broke side outlines on selected cards). Frame
  cells now form a symmetric rounded 1px border on all four sides, and full
  and mini cards draw every frame cell on the top, bottom and side edges.
- Rename the CPU opponent from `MILEK` to `CPU` in all screen labels, status
  messages, round-over text, docs and art mock-ups.
- Make the landing/title-screen cards taller card-shaped 8x10-cell cards
  (was 8x8 squares) with rounded 1px frames and the same pixel-doubled face;
  the fan sits on rows 7–16 with outer cards lowered one row to rows 8–17.
  Memory map updated: PRG 37,525 B, code 35,712 B, data 1,684 B, BSS 490 B,
  768 B stack, 126 B free in `main`. Scripted VICE test builds now borrow
  0x200 bytes (plain, was 0x100) and 0x380 bytes (hooks, was 0x300) of
  test-only headroom from the AI region.
  Changeset: [`0012-card-frames-cpu-title-cards.md`](.changeset/0012-card-frames-cpu-title-cards.md)

## 0.1.10 — 2026-12-27

### Patch changes

- Run automated VICE tests in the background so they do not pop a window in
  front of the desktop: add `tests/vice/x64sc_bg.sh`, which wraps `x64sc` in
  a background-only app bundle (`LSBackgroundOnly`) and launches it with
  `open -g -n -W` on macOS, and uses `xvfb-run` on Linux when available.
  `run_scenarios.sh`, `run_shot.sh`, `make vice-test` and `make shots` go
  through it; `run_shot.sh` also resolves relative PRG/screenshot paths
  because the background app starts outside the caller's working directory.
  `make run` and `./zoliky64.sh` still launch interactive VICE normally.
  Changeset: [`0011-background-vice-tests.md`](.changeset/0011-background-vice-tests.md)

## 0.1.9 — 2026-12-27

### Patch changes

- Add 1px top/bottom padding to the action-bar buttons (`DRAW`, `TAKE PILE`,
  `MELD`, `DISCARD`, etc.) and the status row (including `JOLLY HAND READY!`)
  by rendering their labels with the compact 6px-high `GFX_TEXT_C6` glyph.
  Normal and highlighted labels in the pause, settings, title and round-over
  menus use the same padded glyph so selected yellow bars get 1px top padding
  and baselines stay aligned.
- Fix the pause-menu resume bug: entering the pause menu now records
  `SCR_GAME` as its return target and returning from Settings/Help restores
  that target. Previously `return_scr` was overwritten with `SCR_MENU` by
  Settings, so `RESUME` redrew the pause menu instead of returning to the
  game (and direct pause/resume could fall through to the title).
- Drive sound and music from a VIC raster IRQ at line 250 instead of the main
  loop: `sound_frame()` now runs once per PAL frame even while menus redraw or
  the main loop blocks in KERNAL disk I/O (settings saves, game save/load),
  so the music no longer lags when changing table colour in the pause menu.
  The IRQ has a RAM-vector handler for `$35` mode and a KERNAL `$0314`
  handler for `$36` I/O mode; CIA1 timer IRQs are disabled and sound state
  mutations use short `SEI`/`CLI` critical sections. `kernal_leave()` now
  leaves interrupts enabled.
- Reduce the production soft stack reserve from 1,024 B to 768 B (static
  compiler frames 371 B, dynamic stack depth ~28 B) to fit the IRQ code.
  Memory map updated: PRG 37,489 B, code 35,676 B, data 1,684 B, BSS 490 B,
  768 B stack, 166 B free in `main`. Add VICE scenarios `15_pause_resume`,
  `16_pause_resume_direct` and `17_sound_irq_io` (24 checks).
  Changeset: [`0010-padding-resume-music-irq.md`](.changeset/0010-padding-resume-music-irq.md)

## 0.1.8 — 2026-12-27

### Patch changes

- Fix the `10` card rank glyph so it reads clearly as `1` followed by `0`:
  the compact `1` is now upright (centred stem with top-left flag and base)
  and the glyph uses the full 7-row digit height like the other ranks. Full,
  title and mini cards all use the updated `CH_TEN` glyph, regenerated from
  `tools/art/fontdata.py` into `src/c64/assets_data.c`.
  Changeset: [`0009-ten-card-glyph.md`](.changeset/0009-ten-card-glyph.md)

## 0.1.7 — 2026-12-26

### Patch changes

- Polish vertical spacing across the title and game screens. Title cards are
  now 8x8 cells (was 8x10) and the fan starts on row 8 with a shallower arc,
  leaving a blank row below the tagline, a blank row above the menu; the title
  menu moves up to rows 18–21 so row 22 is blank below `HIGH SCORES` before
  the hint line. In the game screen, row 0, the yellow `YOUR TURN…` banner and
  the `STOCK` `PILE` `MELDS` header labels use a compact 6px-high glyph with
  1px top/bottom padding: the top row gets a top margin, the yellow bar gets
  bottom padding, and the table headers clear the discard pile and melds.
  Memory-map docs updated (PRG 37,349 B, 50 B free in `main`).
  Changeset: [`0008-title-game-spacing.md`](.changeset/0008-title-game-spacing.md)

## 0.1.6 — 2026-12-26

### Patch changes

- Polish hand navigation and the title screen. Hand card focus now wraps in
  both directions (Left on the first card jumps to the last, Right on the last
  returns to the first; the table, action and menu zones already wrapped). The
  title logo moves down one row to get top padding and the tagline follows it.
  The five big title cards now use a dedicated 8x10-cell renderer instead of
  tiling 2x2 cells: each card gets a full 1px border and a single 2x
  pixel-doubled rank/pip face, so glyphs and frame lines are no longer
  duplicated and the big pips are no longer clipped by the next card. A new
  scripted VICE scenario (`14_hand_wrap`) covers the hand wrap; memory-map docs
  are updated for the new layout (PRG 37,328 B, 71 B free in `main`).
  Changeset: [`0007-hand-wrap-title-polish.md`](.changeset/0007-hand-wrap-title-polish.md)

## 0.1.5 — 2026-12-26

### Patch changes

- Give plain scripted VICE test builds 0x100 bytes of test-only headroom
  borrowed from the start of the AI region (hook builds keep 0x300 bytes), so
  the save/load scenario compiles again after the game-logic regression pass
  grew the production engine by 3 bytes. Test-only change; the shipped PRG and
  memory map are unchanged.
  Changeset: [`0006-vice-script-test-headroom.md`](.changeset/0006-vice-script-test-headroom.md)

## 0.1.4 — 2026-12-26

### Patch changes

- Audit the game logic against sibling zoliky-95 v1.4.9 and lock it down
  with regression tests. `game_init()` now defaults to Normal difficulty like
  a fresh zoliky-95 `GameState`; the discard-pickup rule and undo correctly
  handle card id 0 (zoliky-95's truthiness check misses it). Host tests grow
  from 24 to 41 (deterministic joker-hunt deal, rules edges, opening/addition
  gates, turn-point recalculation, joker-swap obligations, Jolly Hand, CPU
  split turn, AI difficulties/opponent tracking/dead cards, state-preserving
  error paths, and full-state invariants in the random simulation). Add a
  differential rules test (`diff_rules`, 1,500 exported validate/organise
  cases), fix `diff_ai`'s known-card duplication bug and add its regression
  case, correct the documentation's ace value (10, not 11), and update the
  memory-map sizes.
  Changeset: [`0005-game-logic-regression-tests.md`](.changeset/0005-game-logic-regression-tests.md)

## 0.1.3 — 2026-12-26

### Patch changes

- Remove the bundled `olky-c64-game-development.zip` visual-reference archive
  from the repository; the README now lists it only as the original brief's
  reference material.
  Changeset: [`0004-remove-reference-archive.md`](.changeset/0004-remove-reference-archive.md)

## 0.1.2 — 2026-12-26

### Patch changes

- Add `zoliky64.sh`, a simple launcher for macOS and Linux: it builds
  `build/zoliky64.prg` with `make` if missing, creates the D64 with `c1541`
  when available, locates VICE (`x64sc`) on `PATH` or in
  `/Applications/VICE*/bin` (overridable with `X64SC=`) and boots the game
  with the disk attached on drive 8 so settings, high scores and saved games
  persist.
  Changeset: [`0003-mac-linux-launcher.md`](.changeset/0003-mac-linux-launcher.md)

## 0.1.1 — 2026-12-26

### Patch changes

- Polish card pips and table padding: the full card's bottom suit pip sits
  1px lower on dedicated `pip_bottom` art so it no longer touches the 16×16
  centre pip; the corner rank/suit index (and joker corner stars) gets a 1px
  left inset on full and mini cards, fixing the clipped `10`; the `YOUR TURN`
  banner gets 1px top padding, the `STOCK` / `PILE` / `MELDS` headers and meld
  count get 1px top and left padding, and `JOLLY` 1px left padding.
  Changeset: [`0002-card-pip-table-padding.md`](.changeset/0002-card-pip-table-padding.md)

## 0.1.0 — 2026-12-26

### Minor changes

- Initial release: native Commodore 64 Czech Rummy (*Žolíky*) for PAL C64 and
  the Commodore 64 Ultimate — portable zoliky-95 rules engine and exact-DP AI
  (`src/game/`), VIC-II hires bitmap card table, SID sound effects and music,
  keyboard + joystick port 2 input, KERNAL disk settings/saves, host tests,
  scripted VICE integration tests and documentation.
  Changeset: [`0001-initial-release.md`](.changeset/0001-initial-release.md)
