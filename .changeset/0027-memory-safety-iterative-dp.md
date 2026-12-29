---
"zoliky64": patch
---

Make the memory map fail loudly and remove the recursive DP's dependence on
the soft stack. `src/main.c` and `tests/vice/script_main.c` now declare
physically disjoint regions: `main` `$0880–$A50C`, `ro_gap_low`
`$A50C–$A51B`, `bss_ai` `$A51B–$BA00` (actual end `$B9FB`), `mus_r1`
`$BA00–$C000`, `ro_gap_mid` `$C000–$C01D`, `bss_high` `$C01D–$C622` (actual
end `$C61F`), `mus_r2` `$C622–$CC00` and `mus_boot` `$CC00–$D000`. The 15 B
`v_cont` table moves to `$A50C–$A51B` and the 29 B `ro_gap_mid` tables to
`$C000–$C01D`, keeping every music region separate. Add
`tools/check_map.py <map> <asm>`, run from the `Makefile` PRG recipe,
`make check-map` (`make test` depends on it) and every
`tests/vice/build_script.sh` compile (which deletes the PRG/key on failure):
it validates section/region bounds and overlaps, music bounds, the 704 B soft
stack budget (minimum 683 B), and parses the generated assembly for `SP`
prologues and `JSR` edges to reject recursive call cycles and require the
worst dynamic path (including the raster IRQ handler interrupting `main`) to
fit the usable `STACK` section with a 16 B margin.

Convert `dp_solve()` from recursion to an iterative DFS with a fixed
14 × 11 B frame array in static stack (154 B in `dp_solve@stack`). The old
recursive path actually used 24 B per dynamic frame (`main` 6 B + 14 × 24 B
= 342 B), silently spilling 9 B past the 333 B usable `STACK` section into
padding; the iterative solver has no dynamic frame growth (worst path 0 B,
287 B usable in production, 285 B in the largest scripted build). Memo
behaviour and all exact AI results are unchanged. Add static assertions for
the 1,173 B C64 `GameState`, 7 B `SaveHeader` and 1,180 B total save,
`sizeof(ai_ram) >= sizeof(GameState) + NUM_CARDS` (staged state plus 108 B
seen array), `MAX_AI_HAND`/frame size/depth, and existing UI string buffers.

Production map: code 37,330 B (+23 B), data 1,776 B, BSS 2 B, 704 B stack
(289 B `STACK` `$A24C–$A36D` with 287 B usable, 407 B static frames, 8 B
`sstack`), 264 B free before the stack; `ai_ram` `$A642–$B9DA`, `bss_ai`
5,344 B ending `$B9FB`, `bss_high` 1,538 B ending `$C61F`; PRG 51,201 B.
Largest scripted hook (`19_cpu_ai_hard`): 37,566 B code, 1,788 B data, 2 B BSS
ending `$A23C`, 16 B free before the stack. Verified `make`, `make test`
(46 engine + 4 UI text, rules 1,500/0, AI 401/0), `make d64` and full
`make vice-test` (35 checks, 0 failures).
