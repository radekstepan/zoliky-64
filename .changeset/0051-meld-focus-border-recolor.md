---
"zoliky64": patch
---

Recolour table meld focus borders without repainting cards:

- Moving table focus onto, between or off melds now calls
  `meld_recolor_outline()` directly from `sync_table_highlight()` and
  rewrites only the old/new melds' visible frame cells in one scheduler job
  instead of repainting every whole card over several frames. Top/bottom
  borders update as one contiguous strip, middle rows update every other
  visible card column plus the last card's right edge, overlapping hidden
  right halves are skipped, the cell high nibble is preserved for white and
  light-grey ghost-joker faces, and card bitmaps/interior glyph cells are
  never touched. Layouts taller than `MELD_BANDS` still fall back to a full
  meld repaint so the visible band scrolls.
- `D2_FLASH` is now only the CPU green-flash cleanup path: it recolours one
  meld's borders per frame with the same multi-band fallback.
- Scenario `38_meld_focus_redraw` now requires exactly one highlight-sync
  job, the old/new top-left border colour bytes swapped (`0x13`→`0x10` and
  `0x10`→`0x13`) and a sentinel border-bitmap byte left untouched.
- Layout: production code 37,395 B (−17), data 1,894 B, BSS 0 B, 39,289 B
  code+data (−17), 104 B free before the 683 B soft stack (251 B STACK
  `$A261–$A35C` / 249 B usable, 423 B static frames, 9 B `sstack`); tightest
  scripted build `38_meld_focus_redraw` (step 33) ends `$A24B` with 22 B free
  (37,477 B code + 1,894 B data, STACK 286 B usable); `22_read_wedge` ends
  `$A227` with 58 B free (37,441 B code + 1,894 B data, STACK 247 B usable);
  `44_joker_add` ends `$A21F` with 66 B free (37,414 B code + 1,913 B data);
  `48_focus_add_jump` ends `$A20F` (82 B free), `47_select_toggle` ends
  `$A20E` (83 B free), `45_sort_alt` ends `$A19B` (198 B free),
  `46_ghost_suit` ends `$A176` (235 B free), `30_wide_meld` ends `$A206`
  (91 B free), `31_title_music` ends `$A1EC` (117 B free), `27_cpu_ai_budget`
  ends `$A1B8` (169 B free), `19_cpu_ai_hard` ends `$A199` (200 B free);
  `ai_code`/`bss_ai` end `$B9FF`, `bss_high` ends `$C61F`, PRG 51,201 B.
  Verified `make`, `make check-map`, `make check-parity`, `make test` (59
  engine + 4 ASan UI text tests, 1,500 rules, 401 AI baseline, 200-game
  battle), `make d64` and full `make vice-test` (49 scenarios, 59/59 checks);
  `27_cpu_ai_budget` measured 2,713,219 cycles <= 2,948,400,
  `28_frame_budget` 57 jobs worst 19,283 cycles <= 19,656 (min 379).
