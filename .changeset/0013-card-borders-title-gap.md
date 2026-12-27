---
"zoliky64": patch
---

Shorten the title-screen cards to 8×9 cells so there is a blank row gap above
the menu. Give full cards a 5×5-cell layout and mini meld cards a 4×4-cell
layout with dedicated frame columns/rows, so the coloured face cells no longer
erase the left/right outlines and cards stop poking out at the sides; move the
corner rank/suit index into its own interior column with a 1px inset so it
sits less far left. Update card backs, hand/pile/meld layout, cursor arrow,
mocks, screenshots and docs. Memory map: PRG 37,454 B, 156 B free in `main`.
