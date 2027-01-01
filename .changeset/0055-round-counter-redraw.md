---
"zoliky64": patch
---

Repaint the top-right `ROUND N` counter when the round advances:

- `game_cpu_discard()` increments `game.round` each time the CPU returns the
  turn, but the game screen only marked CPU info, banner and status dirty;
  `DIRTY_TOP0` (which draws the top-bar `ROUND N` label) was set only by a
  full-screen schedule, so the corner stayed stuck at `ROUND 1`. `cpu_tick()`
  now also sets `DIRTY_TOP0` in its post-CPU-discard step so `draw_top0()`
  repaints the counter to `ROUND 2`, `ROUND 3`, ... on the next scheduler job.
- Added VICE scenario `49_round_counter` (step 49), which plays a new game
  with real inputs through two CPU discards and checks the rendered compact
  digit cell (row 0 col 38 bitmap and colour) for `1`, `2` and `3`, blanking
  the screen on failure. The scenario fails against the previous code.
- Production layout is unchanged (the dirty mask remains a single immediate
  `ORA`, so the PRG differs only by that immediate byte); the `wait_line_t` /
  `iec_writeb()` IEC page/alignment layout and all 0.1.53 production figures
  are preserved. Scripted step 49 ends at `$A20C` with 85 B free (37,414 B
  code + 1,894 B data, 285 B dynamic STACK usable). Full suite is now 50
  scenarios / 60 checks; `27_cpu_ai_budget` measured 2,718,408 cycles
  <= 2,948,400 and `28_frame_budget` ran 57 jobs with worst 19,297 cycles
  <= 19,656 (min 379). Verified `make`, `make check-map`, `make check-parity`,
  `make core-test`, `make test`, `make d64` and full `make vice-test`.
