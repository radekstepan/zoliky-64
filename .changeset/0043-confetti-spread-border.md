---
"zoliky64": patch
---

Fix the win-screen confetti spread and the status-row border gaps:

- Place the seven falling win-screen hardware sprites at VIC X registers 48,
  93, 138, 183, 228, 273 and 318 (screen pixels 24–294 after the VIC's 24 px
  X offset) with `$D010 = $C0` for sprites 6–7, so confetti spans the full
  320 px screen instead of leaving the right ~20% empty.
- `disk_status_row()` clears only columns 1–38 of its row, preserving the
  cyan left/right border while showing saving/failed/saved status text on the
  round-over and settings screens.
- Extend VICE scenario `43_confetti_fall` to assert the sprite X register
  range (`$30`..`$3E`) and `$D010 = $C0`; full `make test`, `make d64` and
  54/54 `make vice-test` pass.

Memory: production map code 37,267 B, data 2,006 B, BSS 0 B, 120 B free before
the stack; stack 683 B (273 B STACK / 271 B usable, 401 B static frames, 9 B
`sstack`, worst dynamic 0 B, margin 271 B); `bss_ai`/`ai_code` end `$B9FB`
(5 B before `mus_r1`); `bss_high` ends `$C61F`; PRG 51,201 B. Tightest
scripted builds `38_meld_focus_redraw` (step 33) and `22_read_wedge` (step 99)
end `$A220` / `$A215` with 65 B / 76 B free (37,322 B / 37,311 B code + 2,006 B
data; STACK 308 B / 269 B usable); `30_wide_meld` step 27 ends `$A1EF` (114 B
free), `31_title_music` step 28 ends `$A1DB` (134 B free).
