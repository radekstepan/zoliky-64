---
"zoliky64": patch
---

Add fast C-only core property tests and canonical meld fixes:

- Added `tests/host/test_core.c`, shared `tests/host/meld_invariants.h` and
  the `make core-test` target (also part of `make test`, which runs the whole
  host suite in ~0.4 s warm with no UI/VICE). The suite checks 3,796 valid runs
  and 377 valid sets exhaustively, every valid one-card transition including
  set↔run reinterpretation, stale joker representations 0–51/NO_REP, random
  multi-step meld fuzzing, the crafted CPU lay-off set→run regression and
  >4-joker rejection: 5 tests, 217,531 checks / 133,738 organizer calls in
  ~0.3 s, built/run under ASan/UBSan by the Makefile.
- `meld_canonical()` enforces valid melds, canonical ordering, exact ghost
  joker suit/rank per displayed position, unique set suits, natural reps
  clear and displayed values equal to `rules_validate().points`; it now also
  runs on every table meld in `ai_battle.c` and `full_random_games`.
- `rules_organize()` validates set joker claims (rank must match, suit must
  be unique/unused) instead of keeping stale wrong-rank ghost faces; run
  multi-joker end extensions follow validation's one-joker-per-end placement
  so `3♣(joker),4♣,5♣,6♣(joker)` replaces the previous `4,5,6,7` display;
  and `rules_validate()` rejects melds with more than the deck's four jokers
  (fixing the `jstore` overflow uncovered by ASan on overfull input).
- Added engine test `cpu_layoff_repairs_set_to_run_jokers` (61 engine tests);
  20 exported `rules_cases.txt` expectations with stale set/run reps or
  non-canonical multi-joker placement were corrected to canonical organizer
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
  usable), `19_cpu_ai_hard` ends `$A15F` (258 B free); all scripted maps
  pass `check_map.py`.
  Verified `make`, `make check-map`, `make check-parity`, `make core-test`,
  `make test` (61 engine + 5 ASan core property + 4 ASan UI text tests, 1,500
  rules, 401 AI baseline, 200-game battle), `make d64` and full
  `make vice-test` (49 scenarios, 59/59 checks); `27_cpu_ai_budget`
  measured 2,712,977 cycles <= 2,948,400, `28_frame_budget` 57 jobs worst
  19,305 cycles <= 19,656 (min 379).
