---
"zoliky64": patch
---

Reduce needless UI redraws across navigation and the game screen:

- Menu/settings/over/help navigation repaint only the changed item rows,
  settings values or over-screen choice row, and help page turns redraw only
  the 12 body rows, page number and page dots instead of clearing the full
  40×25 box. Title focus moves avoid redrawing the selected item twice, and
  disk-failure messages on the title and pause menu repaint only their
  message/hint row.
- Action-bar focus and selection changes update only color-matrix bytes via
  `action_recolor()` (placed in `ai_code` to keep the main region headroom),
  while a full action-bar redraw is a single pass with no blank phase.
  The status row uses a direct optimized row clear, pointer-returning
  `status_default()` and faster bounded `text_app()` while staying inside one
  PAL frame.
- Clearing a hand selection repaints only the selected cards; joker swaps
  repaint only the hand tail; LEFT/RIGHT on a one-card hand is a no-op;
  sorting an already-sorted hand skips the full hand redraw. Stock `D2_STOCK`
  redraws on human/CPU draws and undo are removed, the Jolly Card refreshes
  the stock overlap synchronously, and the CPU info right status segment is
  cached. Leaving/entering a meld or crossing meld/non-meld focus uses the
  existing `D2_FLASH` card loop when the layout fits three bands, meld header
  redraws are deferred to the meld pass, and full-table felt redraws skip the
  redundant band clears.
- Remove duplicate CPU-turn and undo banner redraws, set the banner when the
  Jolly Hand phase begins, and split the input diagnostic into joystick,
  held-action and key-matrix updates (moving its static label out of the live
  redraw).

Tests: update settings/over/title traces for targeted redraws; add
`40_menu_redraw` and `41_help_redraw` VICE scenarios (52 scenarios total);
retune `27_cpu_ai_budget` to the Hard AI 150-frame work-budget ceiling
(measured 2,659,336 cycles; the old 50-frame limit was stale and failed on the
0.1.39 baseline too). Full `make test`, `make d64` and `make vice-test`
(52/52) pass.

Memory: production map code 37,280 B, data 2,039 B, BSS 0 B, 74 B free before
the stack; stack 683 B (273 B STACK / 271 B usable, 401 B static frames, 9 B
`sstack`, worst dynamic 0 B, margin 271 B); `bss_ai`/`ai_code` end `$B9FB`
(5 B before `mus_r1`); `bss_high` ends `$C61F`; PRG 51,201 B. Tightest
scripted builds `38_meld_focus_redraw` (step 33) and `22_read_wedge` (step 99)
end `$A244` / `$A243` with 29 B / 30 B free (37,325 B / 37,324 B code + 2,039 B
data; STACK 308 B / 269 B usable); `30_wide_meld` step 27 ends `$A218`
(73 B free), `31_title_music` step 28 ends `$A201` (96 B free).
