---
"zoliky64": patch
---

Recompute run joker representations and preserve high-ace ordering:

- `rules_organize()` now clears every run joker representation and rebuilds
  it from the natural cards on each call instead of preserving stale `rep`
  values whenever the natural cards happen to be contiguous. CPU lay-offs
  that reinterpret a table set with one natural card plus two jokers as a
  run (for example adding `4♣` to `5♣` + two jokers) can no longer leave
  both ghost jokers claiming the old set rank (`4,5,5,5`); they are rebuilt
  deterministically as a canonical same-suit run (multi-joker end placement refined in 0053).
  Stale joker claims from other paths (old saves/undo or direct organiser
  calls) are likewise corrected.
- `rules_validate()` records the chosen ace-low orientation in a zero-page
  flag and `rules_organize()` follows it, matching validation's high-first
  rule. A valid high run `3..A` stays in `3,4,...,K,A` order instead of being
  reordered as ace-low with the Ace first and a missing 2.
- Added host test `rules_organize_stale_jokers_and_high_ace` (60 engine
  tests) covering the set-to-run repair, stale Ace claim, engine
  `game_add_to_meld()` repair and `3..A` ordering; four stale-rep expected
  `OUT` lines in `tests/host/data/rules_cases.txt` (cases 667, 784, 879,
  1409) were intentionally corrected to the canonical organiser output
  (1,500 cases, 0 validation/organisation mismatches).
- Layout: production code 37,185 B (−210), data 1,894 B, BSS 0 B, 39,079 B
  code+data (−210), 314 B free before the 683 B soft stack (251 B STACK
  `$A261–$A35C` / 249 B usable, 423 B static frames, 9 B `sstack`);
  `r_ace_low` is promoted in the zero page (`$0080–$00F6`, 119 B used);
  tightest scripted build `38_meld_focus_redraw` (step 33) ends `$A16E` with
  243 B free (37,256 B code + 1,894 B data, STACK 286 B usable);
  `22_read_wedge` ends `$A14C` with 277 B free (37,222 B code + 1,894 B
  data, STACK 247 B usable); `44_joker_add` ends `$A13F` with 290 B free
  (37,190 B code + 1,913 B data); `48_focus_add_jump` ends `$A135` (300 B
  free), `47_select_toggle` ends `$A131` (304 B free), `45_sort_alt` ends
  `$A0C1` (416 B free), `46_ghost_suit` ends `$A09C` (453 B free),
  `30_wide_meld` ends `$A126` (315 B free), `31_title_music` ends `$A10F`
  (338 B free), `27_cpu_ai_budget` ends `$A0DB` (390 B free, STACK 199 B
  usable), `19_cpu_ai_hard` ends `$A0BF` (418 B free); `ai_code`/`bss_ai`
  end `$B9FF`, `bss_high` ends `$C61F`, PRG 51,201 B.
  Verified `make`, `make check-map`, `make check-parity`, `make test` (60
  engine + 4 ASan UI text tests, 1,500 rules, 401 AI baseline, 200-game
  battle), `make d64` and full `make vice-test` (49 scenarios, 59/59 checks);
  `27_cpu_ai_budget` measured 2,712,923 cycles <= 2,948,400,
  `28_frame_budget` 57 jobs worst 19,265 cycles <= 19,656 (min 379).
