---
"zoliky64": patch
---

Speed up the VICE test loop. `tests/vice/run_scenarios.sh test` now accepts
scenario ids/globs and runs only matching scenarios (same via
`make vice-test VICE_FILTER=...`), with unknown filters failing loudly;
`SKIP_SLOW=1` skips the D64 boot and all scenarios above 50M emulated cycles
(`15_pause_resume`, `07_round_over`, `08_saved_game`, `18_music_toggle`).
`tests/vice/build_script.sh` caches each scripted PRG next to its output
(`<out.prg>.key`) using a SHA-256 hash of the game sources/headers,
`script_main.c`, step/freeze/seed and `SCRIPT_DEFS`, so unchanged re-runs skip
every rebuild and failed compiles remove stale output. Document `X64SC=x64` as
the faster non-cycle-exact iteration emulator (frame-exact freezes may shift;
screenshot checks only assert non-blank size) and keep True Drive Emulation
enabled for the IEC disk tests. Verified `make`, `make test` (42/42 host,
rules 1,500/0, AI 401/0), a cold single-scenario run (`02_human_turn`) in
~21 s, a cached single-scenario rerun in ~3 s, `SKIP_SLOW=1` skipping, the
full scripted VICE suite (28/28 checks, 0 failures), and a warm no-change full
rerun (~130 s, 28/28 checks, all scripted PRG mtimes unchanged).
