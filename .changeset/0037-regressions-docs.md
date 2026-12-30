---
"zoliky64": patch
---

Add committed regression coverage for the fixed edges and finish syncing the
docs. Tests now cover every task-16 item: the discard-take + swap deadlock
(cancel-after-swap keeps `discardCardUsed`), transactional failed-discard
handling, meld-all wins and unopened rejections, Jolly sort + identity undo,
14-card run validity and clipped layout, the per-field invalid-save corpus,
bounded no-drive/timeout and DOS-status paths, automated stack/map headroom
checks, and production-vs-scripted layout parity via the new
`tools/check_parity.py` (run by `make test` and `make check-parity`), which
compares the `#pragma region` declarations, 683 B soft stack/zero heap, and
source lists/compiler flags in `src/main.c` / `tests/vice/script_main.c` and
the Makefile / `build_script.sh`. VICE scenarios added: `32_meld_all_win`
(real UI melding the whole hand enters round-over via `handle_game_over`),
`33_async_save` (background settings save does not block MENU/UI while
`!iec_data_ready()`, then finishes and writes the final CFG),
`34_hand_wrap_frames` (focus wrap redraws disjoint old/new 4-column ranges in
4 scheduler jobs), `35_settings_redraw` and `36_over_redraw` (monitor traces
prove status transitions call only the row redraw, not `settings_draw`/
`over_draw`), and `37_corrupt_save` (valid header/checksum with invalid
`GameState` rejected transactionally by `storage_load_game()`, live state
bit-identical, on-disk save verified 1,180 B). Docs are synced with the
implementation (save size 1,180 B = 7 B header + 1,173 B state, swaps are not
undone, joystick/help wording, bounded IEC waits, non-blocking background
saves, task-18 redraw behavior and new test coverage). Test-only hooks are
guarded by `VICE_HOOKS`/`SCRIPT_STEP` so the PRG is unchanged: production map
code 37,198 B, data 2,028 B, BSS 0 B, 683 B stack (318 B STACK `$A261–$A39F`
/ 316 B usable, 365 B static frames, empty `sstack`), 167 B free before
`$A261`; PRG 51,201 B (SHA-256
`971386868e1a8829a3f9dc86ac7ce074ffa0c28b568026cbdb839a3d4b67a8e5`).
Tightest scripted remains `22_read_wedge` step 99 (37,236 B code + 2,028 B
data ending `$A1E0`, 129 B free); new hook builds fit with 181 B
(`34_hand_wrap_frames`), 237 B (`32_meld_all_win`), 247 B (`33_async_save`),
252 B (`37_corrupt_save`), 339 B (`35_settings_redraw`) and 392 B
(`36_over_redraw`). Verified `make`, `make test` (layout parity, map check, 50
engine + 4 UI text tests, rules 1,500/0, AI 401/0), `make d64` and full
`make vice-test` (48 checks, 0 failures).
