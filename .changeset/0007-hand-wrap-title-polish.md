---
"zoliky64": patch
---

Polish hand navigation and the title screen. Hand card focus now wraps in both
directions (Left on the first card jumps to the last, Right on the last returns
to the first; the table, action and menu zones already wrapped). The title logo
moves down one row to get top padding and the tagline follows it. The five big
title cards now use a dedicated 8x10-cell renderer instead of tiling 2x2 cells:
each card gets a full 1px border and a single 2x pixel-doubled rank/pip face,
so glyphs and frame lines are no longer duplicated and the big pips are no
longer clipped by the next card. A new scripted VICE scenario (`14_hand_wrap`)
covers the hand wrap; memory-map docs are updated for the new layout (PRG
37,328 B, 71 B free in `main`).
