---
"zoliky64": patch
---

Make game-table navigation focus only melds:

- The table zone no longer includes the stock, discard pile or face-up Jolly
  Card. Up from the hand enters the action bar; the next Up enters the table
  only when at least one meld exists (otherwise it stays on the action bar)
  and focuses the first meld (or the first accepting meld for a single selected
  card in the action phase). Left/Right cycles only the melds, Fire
  adds/swaps on the focused meld and Down returns to the action bar. Stock,
  pile and Jolly remain available through the action bar (`DRAW`,
  `TAKE PILE`, `JOLLY`) and the `D`/`P`/`J` hotkeys.
- Removed `table_target_count()` / `table_target_kind()` /
  `table_focus_kind()` / `meld_base_target()`, the stock/pile/Jolly focus
  colours and status texts, `draw_table_target()` and the now-unused
  `already_drew_msg` string (`ro_gap_ai` shrinks 130 B -> 121 B). Table focus
  indices now equal meld indices and `sync_table_highlight()` only recolours
  the old/new meld borders. Undoing the last meld while focused on the table
  falls back to the action bar.
- The UI code shrink shifted the IEC code, so `wait_line_t()` is now 64-byte
  aligned and padded to a full 64-byte block (three NOPs on the timeout exit,
  `$3000–$3040`) to stay inside one 6502 page; `iec_writeb()` remains
  64-byte aligned (`$3040–$308A`). `tools/check_map.py` now enforces both IEC
  placements on every build that links the IEC layer.
- Added VICE scenario `50_meld_nav` (step 50), which uses a round-3
  draw-phase position with two table melds plus stock, discard and a face-up
  Jolly Card: real Up from the hand lands on the action bar, the next Up
  focuses meld 0 rather than stock/pile/Jolly, Right/Right wraps 0->1->0,
  Left wraps back to 1, Down returns to the action bar, and after the melds
  are removed Up stays on the action bar. The hook blanks the screen on
  failure. Full suite is now 51 scenarios / 61 checks;
  `27_cpu_ai_budget` measured 2,719,149 cycles <= 2,948,400 and
  `28_frame_budget` ran 57 jobs with worst 19,244 cycles <= 19,656 (min 396).
- Verified `make`, `make check-map`, `make check-parity`, `make core-test`,
  `make test` (62 engine + 6 ASan core + 4 ASan UI text tests, 1,500 rules,
  401 AI baseline, 200-game battle), `make d64` and full `make vice-test`
  (51 scenarios, 61/61 checks).
- Layout: code 36,769 B (-650), data 1,894 B (+0), BSS 0 B, 38,663 B
  code+data (-650), 730 B free before the 683 B soft stack at `$A261`
  (252 B STACK `$A261–$A35C` / 250 B usable, 422 B static frames, 9 B
  `sstack`, worst dynamic 0 B); `ro_gap_ai` 121 B, `bss_ai` 2,165 B,
  `ai_code` 3,009 B ending `$B9CA` (54 B before `mus_r1`), `bss_high` ends
  `$C61F`, PRG 51,201 B. Tightest scripted build `50_meld_nav` ends at
  `$9FF5` with 620 B free (36,871 B code + 1,902 B data, STACK 286 B usable);
  `38_meld_focus_redraw` ends `$9FC8` (665 B free), `22_read_wedge` ends
  `$9FAF` (690 B free), `44_joker_add` ends `$9FAB` (694 B free).
