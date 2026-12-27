---
"zoliky64": patch
---

Fix the cut-off bottom-right corner on cards: regenerate `frame_cells` with a
symmetric rounded 1px border (the old `br` cell lost two columns and the
bottom row) and make `build_full()` draw the left/right frame cells on every
interior row, fixing hand, discard pile, Jolly, stock and meld cards as well
as selected-card outlines. Rename the opponent from `MILEK` to `CPU` across
screen text, documentation and mock-ups. Restore the landing/title cards as
taller 8x10-cell rounded cards instead of 8x8 squares and reposition the fan
to rows 7–17. Memory map: PRG 37,525 B, 130 B free in `main`; scripted VICE test builds now borrow 0x200 bytes plain (was 0x100) and 0x380 bytes with hooks (was 0x300) of test-only headroom from the AI region.
