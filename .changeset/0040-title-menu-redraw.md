---
"zoliky64": patch
---

Redraw only the old and new title-menu items when focus moves between them.
`title_draw_item()` now factors per-item label, highlight and background
drawing (single label table, absolute backdrop column phase); `title_draw_menu()`
no longer clears and repaints all menu rows, and focus moves repaint only the
old/new items and refresh the hint row only when clearing a message. Switching
difficulty redraws just the selected item.

Move `diag_cols` in `ui_diag.c` from `bss_high` to `bss_ai` so the
`31_title_music` step-28 scripted build fits when zero page is full; production
layout is unchanged (`diag_cols` stays in zero page, `bss_ai`/`ai_code` end
`$B90A`), while step 28's `bss_ai`/`ai_code` end `$B912` (238 B before
`mus_r1`).

Add scripted VICE scenario `39_title_menu_redraw` (step 34): down, down, right
title focus moves must trace `title_draw_menu=1`, `title_draw_hint=1` and
`title_draw_item=13` (boot 7 items + 3*2 old/new items), with no full menu or
hint redraw; failure blanks the screen.

Memory: code -16 B. Production map: code 37,280 B, data 2,028 B, BSS 0 B,
85 B free before the stack at `$A261`, 683 B stack (273 B STACK
`$A261–$A372` / 271 B usable, 401 B static frames, 9 B `sstack`, worst dynamic
0 B, margin 271 B), `ai_code`/`bss_ai` end `$B90A` (246 B before `mus_r1`),
`bss_high` ends `$C61F` (3 B before `mus_r2`), PRG 51,201 B. Tightest scripted
builds `22_read_wedge` (step 99) and `38_meld_focus_redraw` (step 33) end
`$A24A` with 23 B free; `27_cpu_ai_budget` step 22 ends `$A1C7` (154 B free),
`19_cpu_ai_hard` step 20 ends `$A1BF` (162 B free). `make`, `make test` and
`make d64` passed; production title screenshot and targeted VICE scenarios
`39_title_menu_redraw`, `38_meld_focus_redraw`, `05_menu`, `31_title_music`
passed (full VICE suite not rerun). Docs and memory map comments synced.
