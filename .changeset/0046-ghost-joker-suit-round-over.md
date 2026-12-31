---
"zoliky64": patch
---

Fix ghost table-joker suit rendering and centre the round-over score row:

- Table meld mini cards overlap at a 2-column pitch, so each non-final card
  only shows its left half. Ghost jokers (`rep != NO_REP`) drew their
  represented rank there but placed the represented suit pip in the hidden
  right cell, leaving the star glyph under the rank where it read as a
  diamond suit (for example a joker representing Q♥ in a Q♣-Q♦ set looked
  like Q♦, and a 10♥ joker added to J-Q-K-A♥ looked like 10♦). Ghost mini
  jokers now use the natural mini-card path in grey: represented rank in the
  visible upper-left interior cell, represented suit pip in the visible
  lower-left cell and the matching right-half pip when the joker is the
  last, fully visible card. Plain jokers keep the four-star mini face.
- Round-over layout: move the golden `SCORE` row from row 9 to row 10 and
  move the lower blue `ROUNDS PLAYED … LEVEL` row from row 11 to row 12 (and
  the high-score/result line from row 13 to row 14), giving an even two-row
  rhythm with the score centred between the two blue lines.
- Tests: new VICE scenario `46_ghost_suit` renders ghost Q♥/Q♠/Q♦/Q♣ mini
  cards and checks that the visible left-half bitmap cell contains each
  represented suit's pip pattern (not the star glyph); 57/57 scripted VICE
  scenarios pass. `make`, `make test` (57 engine + 4 ASan UI text tests,
  1,500 rules, 401 AI baseline, 200-game battle), `make d64`,
  `make check-map` and `make check-parity` pass; `28_frame_budget` 57 jobs
  worst 19,267 cycles (min 379), `27_cpu_ai_budget` 2,658,773 cycles.
- Memory/layout: the ghost-card simplification removes the special rep
  branches and shrinks production code by 37 B to 37,281 B (data 2,006 B,
  BSS 0 B, 106 B free before the stack at `$A261`; stack 683 B with 267 B
  STACK / 265 B usable, 407 B static frames, 9 B `sstack`, worst dynamic 0 B,
  margin 265 B); `ro_gap_ai` 130 B + `bss_ai` 2,166 B + `ai_code` 3,052 B
  end `$B9FF` (1 B before `mus_r1`); `bss_high` ends `$C61F`; PRG 51,201 B.
  Tightest scripted build `38_meld_focus_redraw` (step 33) ends `$A237`
  with 42 B free (37,345 B code + 2,006 B data; STACK 302 B usable);
  `22_read_wedge` ends `$A229` with 56 B free (37,331 B code + 2,006 B data;
  STACK 263 B usable); new `46_ghost_suit` ends `$A17E` with 227 B free
  (37,156 B code + 2,010 B data; STACK 299 B usable); `44_joker_add` ends
  `$A22C` (53 B free), `45_sort_alt` ends `$A19D` (196 B free),
  `30_wide_meld` ends `$A205` (92 B free), `31_title_music` ends `$A1EE`
  (115 B free), `27_cpu_ai_budget` ends `$A1B6` (171 B free),
  `19_cpu_ai_hard` ends `$A19B` (198 B free).
