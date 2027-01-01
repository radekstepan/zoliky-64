---
"zoliky64": patch
---

Sync the documentation with the current 0.1.45 build and refresh screenshots:

- Correct stale documentation facts: 57 engine tests (was 56 in `docs/RULES.md`
  and the `docs/ARCHITECTURE.md` source layout), eight automated test layers
  (was seven), 42 B free in the tightest scripted build (was 48 B), 82 B
  startup section at `$0801–$0852` (was 83 B at `$0801–$0853`), 119 B of used
  extended zero page at `$0080–$00F6` (was 124 B at `$0080–$00FC`), current
  scripted STACK usable sizes (263/215/302 B at steps 99/22/33), and the
  actual `35_settings_redraw` / `36_over_redraw` monitor traces
  (`settings_draw_item=12`, `settings_draw_status>=2`, `over_draw_choice=3`,
  `hline=1`, `disk_status_row>=2`).
- Clarify the VICE suite has 47 named scenarios emitting 57 pass/fail checks,
  complete the `SKIP_SLOW=1` skip list (`36_over_redraw`, `37_corrupt_save`),
  document `46_ghost_suit` in the top-level VICE coverage summary, fix the
  `cpu_tick()` / CPU label source paths in `docs/RULES.md`, add the missing
  `tools/check_map.py` source-layout entry, remove a duplicated `docs/MEMORY.md`
  layout item, and fix the stale `src/main.c` header comments (`$0801–$0852`
  startup, beam-planner stack note).
- Refresh the committed `docs/screenshots/*.png` captures from the current
  VICE scenarios, including the ghost-joker table card in `11_meld_open` and
  the new round-over layout/confetti in `07_round_over`.
- No production code or memory layout changed: production map remains code
  37,281 B, data 2,006 B, BSS 0 B, 106 B free before the 683 B soft stack
  (267 B STACK / 265 B usable), `ai_code`/`bss_ai` ending `$B9FF`,
  `bss_high` ending `$C61F`, PRG 51,201 B. Verified `make`, `make check-map`,
  `make check-parity`, `make test` and `make d64` pass.
