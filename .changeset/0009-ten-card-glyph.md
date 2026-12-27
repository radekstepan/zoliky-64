---
"zoliky64": patch
---

Fix the `10` card rank glyph so it reads clearly as `1` followed by `0`: the
compact `1` is now upright (centred stem with top-left flag and base) and the
glyph uses the full 7-row digit height like the other ranks. Full, title and
mini cards all use the updated `CH_TEN` glyph, regenerated from
`tools/art/fontdata.py` into `src/c64/assets_data.c`.
