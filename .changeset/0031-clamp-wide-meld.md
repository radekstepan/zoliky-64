---
"zoliky64": patch
---

Clamp wide-meld rendering for the 14-card run. A 13-card natural run plus a
joker is legal in zoliky-95 (86 points; `rules_organize()` places the joker at
the end as a duplicate ace) and 15 cards are rejected; the 14-card width
`2 × 13 + 4 = 30` cells exceeded `MELD_AREA_W = 29`. `layout_melds()` now
clamps each meld's packed width to 29 cells with compact uint8 remainder
comparisons, `card_draw_front()` returns early for columns past `clipR`
(avoiding the uint8 underflow in the clip calculation), and
`draw_meld_hdr()` appends `+` for a clipped meld. The 14-card run's last card
is clipped inside columns 37–39 instead of wrapping column 40 into column 0 of
the next row. Host test 49 `rules_fourteen_card_run` pins the legality and
joker representation, 15-card rejection and the `game_add_to_meld()` path;
VICE scenario `30_wide_meld` (step 27, `-DVICE_HOOKS`) renders the 14-card
meld, sentinel-checks the stock-column screen/bitmap cells a wrap would hit
during an isolated meld repaint (blanking on spillover) and repaints the full
game screen for the screenshot. Production map: code 37,164 B (+14), data
1,988 B, BSS 0 B, 683 B stack (318 B STACK `$A261–$A39F` / 316 B usable,
365 B static frames, empty `sstack`), 241 B free before the stack at `$A261`;
PRG 51,201 B. Tightest scripted build (`27_cpu_ai_budget`, step 22): 37,382 B
code + 2,001 B data ending `$A257`, 10 B free (STACK 216 B / 214 B usable);
frame-budget/key-edge hooks end at `$A1E3`/`$A1B8` (126/169 B free) and the
wide-meld step-27 hook at `$A230` (49 B free). Verified `make`, `make test`
(49 engine + 4 UI text, rules 1,500/0, AI 401/0), `make d64` and full
`make vice-test` (39 checks, 0 failures; `28_frame_budget` worst 17,947 cycles
<= 19,656, min 492; `27_cpu_ai_budget` 960,234 cycles).
