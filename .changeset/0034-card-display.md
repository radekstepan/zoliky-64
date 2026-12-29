---
"zoliky64": patch
---

Redraw the full-card centre suit pips and joker star as full-width 8px art
instead of horizontally halved 8×16 slivers. `tools/art/tiles.py` now defines
8px-wide, 11–12px-high heart/spade/diamond/club/star drawings centred in the
16px cell column with 2px top/bottom padding; they are generated into
`src/c64/assets_data.c` as `pip_tall`/`star_tall`. Card corner rank glyphs and
the joker star are cached left-aligned (`rank_cells`/`star_cell`), corner suit
pips reuse `pip_small` instead of a duplicate shifted 32 B table, and the
1px corner inset is removed on full and mini cards. This widens the centre
symbol and opens a clear white gap between the wide `10` glyph and the centre
pip. The 3x3 title-card face keeps its 1px corner inset via
`title_face_pat()`, and `tools/art/mock_title.py` passes `inset=True` to the
shared mock card painter. No game rules, save format or sound behavior
changed. Production map: code 37,114 B, data 1,956 B, BSS 0 B, 683 B stack
(318 B STACK `$A261–$A39F` / 316 B usable, 365 B static frames, empty
`sstack`), 323 B free before `$A261`; PRG 51,201 B. Tightest scripted build
(`30_wide_meld`, step 27) totals 37,389 B code + 1,956 B data ending `$A231`
(48 B free); `31_title_music` (step 28) ends `$A22E` with 51 B free
(37,370 B code + 1,972 B data); `27_cpu_ai_budget` (step 22) ends `$A205`
(92 B free, STACK 216 B / 214 B usable), frame-budget (step 25) at `$A1ED`
(116 B free) and key-edge (step 26) at `$A1C3` (158 B free). Verified `make`,
`make test` (50 engine + 4 UI text, rules 1,500/0, AI 401/0), `make d64` and
full `make vice-test` (40 checks, 0 failures; `28_frame_budget` worst
17,952 cycles <= 19,656, min 491; `27_cpu_ai_budget` 960,731 cycles,
~48.9 PAL frames).
