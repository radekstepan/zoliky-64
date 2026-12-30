---
"zoliky64": patch
---

Smooth the new-game transition and animate the win confetti:

- Full-screen redraws slide the table felt pattern in left-to-right across
  the whole 40×25 UI in 4-column strips, then draw stock, Jolly and hand cards
  before the remaining chrome; the hand-focus arrow hides during the wipe and
  stock draw.
- Replace the static win-screen confetti with seven falling hardware sprites
  (sprites 1–7, shared 4×4 block pattern in `$FF80` block `$FE`) that descend
  top-to-bottom at alternating 1/2 px per frame and wrap until leaving the win
  screen; `gfx_init` clears `$E000–$FFBF`, the redundant `gfx_sprite_setup`
  helper is removed, and `sprites_off()` clears `vic.spr_enable`.
- Align `iec_writeb()` to 64 bytes so its bit-loop branch never crosses a
  6502 page boundary (avoiding a taken-branch cycle penalty that could lose
  the last byte of `ZOLIKY.SAV` on shifted builds).
- Add VICE scenarios `42_intro_slide` (10 felt strips → stock → card draws)
  and `43_confetti_fall` (sprites enabled + 141 increasing falling-Y writes);
  full `make test`, `make d64` and 54/54 `make vice-test` pass.

Memory: production map code 37,293 B, data 2,006 B, BSS 0 B, 94 B free before
the stack; stack 683 B (273 B STACK / 271 B usable, 401 B static frames, 9 B
`sstack`, worst dynamic 0 B, margin 271 B); `bss_ai`/`ai_code` end `$B9FB`
(5 B before `mus_r1`); `bss_high` ends `$C61F`; PRG 51,201 B. Tightest
scripted builds `38_meld_focus_redraw` (step 33) and `22_read_wedge` (step 99)
end `$A232` / `$A22C` with 47 B / 53 B free (37,340 B / 37,334 B code + 2,006 B
data; STACK 308 B / 269 B usable); `30_wide_meld` step 27 ends `$A204` (93 B
free), `31_title_music` step 28 ends `$A1F0` (113 B free).
