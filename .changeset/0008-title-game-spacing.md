---
"zoliky64": patch
---

Polish vertical spacing across the title and game screens. Title cards are
now 8x8 cells (was 8x10) and the fan starts on row 8 with a shallower arc,
leaving a blank row below the tagline and a blank row above the menu; the
title menu moves up to rows 18–21 so row 22 is blank below `HIGH SCORES`
before the hint line. In the game screen, row 0, the yellow `YOUR TURN…`
banner and the `STOCK` `PILE` `MELDS` header labels use a compact 6px-high
glyph with 1px top/bottom padding: the top row gets a top margin, the yellow
bar gets bottom padding, and the table headers clear the discard pile and
melds. Memory-map docs updated (PRG 37,349 B, 50 B free in `main`).
