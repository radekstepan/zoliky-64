---
"zoliky64": patch
---

Add 1px top/bottom padding to the action-bar buttons and status row
(including `JOLLY HAND READY!`) and to normal/highlighted labels in the
pause, settings, title and round-over menus using the compact `GFX_TEXT_C6`
glyph. Fix pause-menu `RESUME`: entering the pause menu records `SCR_GAME`
and returning from Settings/Help restores that target instead of leaving
`return_scr = SCR_MENU`, which redrew the pause menu. Drive `sound_frame()`
from a VIC raster IRQ at line 250 so music keeps ticking during screen
redraws and blocking KERNAL disk I/O; add RAM-vector and KERNAL `$0314`
handlers, disable CIA1 timer IRQs, guard sound state with SEI/CLI, and leave
interrupts enabled in `kernal_leave()`. Reduce production stack reserve to
768 B (PRG 37,489 B, 166 B free in `main`). Add VICE checks for both resume
paths and for sound ticks during disk I/O.
