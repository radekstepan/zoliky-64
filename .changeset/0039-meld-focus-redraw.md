---
"zoliky64": patch
---

Redraw only the old and new meld cards when table focus moves between two
melds. `sync_table_highlight()` now routes meld-to-meld focus changes through
the existing one-card-per-frame `D2_FLASH` loop when `layout_melds()` fits in
`MELD_BANDS`, leaving the rest of the table untouched (multi-band layouts
still fall back to a full meld redraw). `g_cpuFlashBase` carries the queued
second meld index during the two-meld pass (`0xFF` keeps CPU flash running to
the last meld, `0xFE` stops after the current one); full-screen scheduling
clears `D2_FLASH`, removing a redundant second meld pass (worst-case scheduler
75 -> 62 jobs, worst job 17,880 cycles).

Add scripted VICE scenario `38_meld_focus_redraw` (step 33, `-DVICE_HOOKS`):
three 3-card melds, move focus meld 0 -> meld 1 and require exactly 7
scheduler jobs (1 highlight sync + 6 old/new card draws); failure blanks the
screen.

Memory: code +72 B. Production map: code 37,296 B, data 2,028 B, BSS 0 B,
69 B free before the stack at `$A261`, 683 B stack (273 B STACK
`$A261–$A372` / 271 B usable, 401 B static frames, 9 B `sstack`, worst dynamic
0 B, margin 271 B), `ai_code`/`bss_ai` end `$B90A` (246 B before `mus_r1`),
`bss_high` ends `$C61F` (3 B before `mus_r2`), PRG 51,201 B. Tightest scripted
builds `22_read_wedge` (step 99) and `38_meld_focus_redraw` (step 33) end
`$A25A` with 7 B free; `27_cpu_ai_budget` step 22 ends `$A1D7` (138 B free),
`19_cpu_ai_hard` step 20 ends `$A1CF` (146 B free). `make`, `make test` and
`make d64` passed; targeted VICE scenarios `38_meld_focus_redraw`,
`11_meld_open`, `12_meld_add`, `13_meld_swap`, `19_cpu_ai_hard`,
`28_frame_budget` (62 jobs, worst 17,880 cycles, min 514),
`29_key_edge_redraw`, `30_wide_meld` passed (full VICE suite not rerun). Docs
and memory map comments synced.
