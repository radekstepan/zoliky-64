---
"zoliky64": minor
---

Make the game session a platform-neutral, host-testable module and fix the
three screenshot defects it exposed:

- New `src/game/session.c/.h`: `SessionState` owns the interactive game state
  (focus zones, 14-byte selection bitmap, status message and timer, action
  bar list, CPU pacing/flash, result summary) and every command handler
  (`sess_key`, `sess_input`, `sess_tick`, `sess_cpu_tick`, `sess_new_game`,
  `sess_resume_game`, `sess_game_over`). Side effects are data: `sess.sfx`
  sound code, `sess.req` screen-request bits, `sess.chg`/`sess.chg2`
  semantic change bits and hand-repaint hints. `IN_*` codes moved to
  `src/game/input_codes.h`, palette indices to `src/game/colors.h`; the
  session includes only `src/game/*` headers and compiles unchanged into the
  C64 PRG and the host tools.
- New `src/game/view.c/.h`: pure content producers shared by the C64
  renderer and the host harness (card face with the ghost rule applied only
  at `PLACE_MELD`, hand/meld/pile views, banner, status text, action labels,
  result reasons, top-row text).
- `src/c64/ui_game.c` is now a thin adapter: polls input, feeds one logical
  action per frame into `sess_input`, plays `sess.sfx`, performs `sess.req`
  screen transitions, maps `chg`/`chg2` onto the renderer's `g_dirty`/
  `g_dirty2` and keeps `ui_hook_*` wrappers (now calling the moved
  functions). `src/c64/ui_game_render.c` keeps only layout/pixel work and
  reads all content through `view_*`.
- Ghost jokers no longer leak their represented card into the CPU hand or
  hand cards: `view_card_face()` draws a ghost only in melds and the session
  scrubs `rep` outside `melds[]`; the top-row meld `4C 5C AC` is organized as
  `4C 5C 6C` through `rules_organize()` instead of hand-written reps; the
  round/score header now repaints whenever the round advances (new
  change-bit oracle test pins every `CHG_*` bit to a renderer consumer).
- New host tools in `make test`: `tests/host/session_harness.c` (`--script`
  golden replay of 8 fixtures in `tests/host/data/session_*.in/.txt`,
  `--check`, and `--play` interactive terminal mode, also `make play`) and
  `tests/host/test_session.c` (12 ASan/UBSan tests: orphan-rep and
  `game_state_valid` invariants after every command, change-bit oracle,
  ghost-joker, top-row, round-advance, joker swap through real inputs, undo,
  opening-turn joker return, sort, focus jump, table meld-only navigation,
  meld-all win, 5,000-frame seeded key fuzz — 7,460,513 checks).
- IEC timing functions moved to a fixed `iec_code` section at `$0880–$092D`
  (`tools/check_map.py` enforces the placement) so the code shrink can no
  longer open a page-crossing gap in the BMW/RAMBO routine; scripted monitors
  derive `main` from the map instead of hardcoding `$0880`.
- Retire four VICE scenarios whose assertions moved to `test_session.c`
  (`44_joker_add`, `45_sort_alt`, `48_focus_add_jump`, `50_meld_nav`), so the
  scripted suite keeps 47 scenarios; docs updated to the new layout. Screenshot
  checks now decode every PNG through `tests/vice/check_shot.py` (>= 4
  colours, >= 2 % ink) so a flat/blank frame fails even above the 10 KB size
  floor.
- Verification: `make`, `make check-map` (main `$092D–$A171`, bss end
  `$A171`, 240 B free before the 683 B stack vs 730 B baseline; 236 B stack
  usable, 0 B worst path), `make check-parity`, `make test` (0.70 s warm),
  full `make vice-test` (57 passed, 0 failed, 5m27.0 s warm). Clean warm
  `SKIP_SLOW=1` timing on an idle machine: 2m16.99 s baseline `2c284d0` (47
  passed, 7 skipped) vs 2m16.87 s now (43 passed, 7 skipped); the earlier
  ~10m run was a cold rebuild alongside other builds.
