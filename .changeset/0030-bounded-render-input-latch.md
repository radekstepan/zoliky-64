---
"zoliky64": patch
---

Bound rendering to one PAL frame per dirty job and latch input at a fixed 50 Hz cadence.
`src/c64/ui.c` now drains its 16 dirty flags (`g_dirty`/`g_dirty2`) through
`game_render_next()` one bounded component per frame: felt bands are two rows,
the meld region clears in two horizontal halves and draws one card per frame,
hand updates use two-column bands, and the action bar and status line split
their background fills and text labels across two frames. `ui_busy()` stops
game input dispatch while the scheduler drains while the raster IRQ keeps
sampling input. `src/c64/input.c` latches edges and repeats in
`input_irq_sample()` (called from `music_irq_tick()` after `sound_frame()`) and
`input_poll()` swaps the pending mask under `SEI`/`CLI`. The diagnostic panel
redraws its dynamic rows only when the sampled joystick/key matrix changes,
navigation no longer calls `gfx_clear()` (the function was removed), repeated
card cell patterns are pre-shifted (`rank_cells_r1`, `pip_small_r1`,
`star_cell_r1`, shared `expand_nibble`), and full/mini cards share a direct
`card_draw_front()` blitter. `rules_organize()` was compacted to remove the
`o_final`/`o_avail` scratch arrays and tail-loop recomputation while matching
the original on 1,500 fixtures and 200,000 random meld inputs; read-only strings
and tables moved into the `ro_gap_ai`/`ro_gap_hi` gaps, and the soft stack
budget was tightened to 683 B to reclaim 255 B before the stack. New VICE
scenarios `28_frame_budget` (75 scheduler jobs, worst 17,869 cycles <= 19,656)
and `29_key_edge_redraw` (hardware joystick edge survives the 75-frame worst
redraw) cover the frame bound and input latch; `27_cpu_ai_budget` still passes
at 959,914 cycles (~48.8 PAL frames, <= 982,800). Production map: code
37,150 B, data 1,988 B, BSS 0 B, 683 B stack (318 B STACK `$A261–$A39F` with
316 B usable, 365 B static frames, 224 B `dp_solve` frames), 255 B free before
the stack at `$A261`; `ro_gap_ai` 152 B + `bss_ai` 5,189 B ending `$B9F8`
(8 B before `mus_r1`), `ro_gap_hi` 103 B + `bss_high` 1,427 B ending `$C617`
(11 B before `mus_r2`); PRG 51,201 B. Tightest scripted build
(`27_cpu_ai_budget`, step 22): 37,368 B code + 2,001 B data ending `$A249`,
24 B free; frame-budget/key-edge hooks end at `$A1D1`/`$A1AA` (144/183 B free).
Verified `make`, `make test` (48 engine + 4 UI text, rules 1,500/0, AI 401/0),
`make d64` and full `make vice-test` (38 checks, 0 failures).
