---
"zoliky64": patch
---

Lower the title-screen card fan one row and give title cards rounder outer
corners (white-on-blue corner cells), make selected cards keep their yellow
outline/tab when focused, allow `X` to discard either the selected card or
the focused hand card immediately, fix Hall of Fame score alignment, and make
high scores persist reliably: `make run` attaches `build/zoliky64.d64` on
drive 8 and `make d64` preserves existing `ZOLIKY.CFG`/`ZOLIKY.SAV` files.
Memory map: PRG 37,535 B, 75 B free in `main`.
