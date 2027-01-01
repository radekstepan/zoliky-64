---
"zoliky64": patch
---

Jump table focus to the first meld that can take the highlighted card:

- With exactly one selected hand card in the action phase, pressing Up from
  the action bar now focuses the first table meld that could accept it
  (`game_find_add_meld()`), instead of always landing on the first meld. The
  helper scans melds in order, applies the opening gate for existing melds
  while keeping melds created this turn eligible unopened, validates the
  combined cards through `rules_validate()` without changing state, and falls
  back to the first meld when nothing fits.
- Remove the duplicate 104 B `rank_cells` and 8 B `star_cell` asset tables:
  cards now read the identical `font_glyphs` rows via `rank_glyph()` and
  `CH_STAR`, keeping the rendered pixels unchanged.
- Add host test `find_add_meld_focus_target` (59 engine tests) and VICE
  scenario `48_focus_add_jump`; `13_meld_swap` and `44_joker_add` now reach
  meld 1 without a Right press, proving the focus jump through their
  swap/add checks.
- Layout: production code 37,412 B (+99), data 1,894 B (−112), BSS 0 B,
  39,306 B code+data (−13), 87 B free before the 683 B soft stack (251 B
  STACK `$A261–$A35C` / 249 B usable, 423 B static frames, 9 B `sstack`);
  tightest scripted build `38_meld_focus_redraw` (step 33) ends `$A243` with
  30 B free (37,469 B code + 1,894 B data, STACK 286 B usable);
  `22_read_wedge` ends `$A23B` with 38 B free; `44_joker_add` ends `$A22A`
  with 55 B free; `48_focus_add_jump` ends `$A21D` with 68 B free;
  `47_select_toggle` ends `$A21C` with 69 B free; `45_sort_alt` ends `$A1A9`
  (184 B free), `46_ghost_suit` ends `$A18A` (215 B free), `30_wide_meld`
  ends `$A211` (80 B free), `31_title_music` ends `$A1FA` (103 B free),
  `27_cpu_ai_budget` ends `$A1C9` (152 B free), `19_cpu_ai_hard` ends
  `$A1AA` (183 B free); `ai_code`/`bss_ai` end `$B9FF`, `bss_high` ends
  `$C61F`, PRG 51,201 B. Verified `make`, `make check-map`,
  `make check-parity`, `make test` (59 engine + 4 ASan UI text tests, 1,500
  rules, 401 AI baseline, 200-game battle), `make d64` and full
  `make vice-test` (49 scenarios, 59/59 checks); `27_cpu_ai_budget` measured
  2,713,236 cycles <= 2,948,400, `28_frame_budget` 57 jobs worst 19,271
  cycles <= 19,656 (min 379).
