---
"zoliky64": patch
---

Split the UI into per-screen modules and centralize turn/undo rules in the
engine. `src/c64/ui.c` is now a small dispatcher/shared-state module (165
lines): the title, game flow, game renderer, help, pause menu, settings, Hall
of Fame, input diagnostic and round-over screens live in `ui_title.c`,
`ui_game.c` + `ui_game_render.c`, `ui_help.c`, `ui_menu.c`, `ui_settings.c`,
`ui_hof.c`, `ui_diag.c` and `ui_over.c` (largest module 866 lines), with
shared art primitives in `ui_art.c` and cross-module interfaces in
`ui_internal.h`. All bounded string plumbing now lives in
`src/game/text.c/.h`; `text_copy()` and `text_trunc()` were added there and
the old UI `s_*` wrappers/two duplicate temporary-message setter copies were
removed. Undo eligibility and dispatch are engine functions:
`game_undo_kind()` classifies draw, Jolly, meld-cancel and swap-blocked turns,
and `game_undo()` invokes the explicit inverse operation and returns the kind
or a negated `RES_ERR_*` code. The UI no longer carries a `can_undo()` rule
copy. Host test 50 `undo_dispatch_engine_rules` covers the classifications
and dispatch, and `builder_bounds_and_truncation` covers the new string
helpers. No game rules or persistent format changed. Moving the UI code
shifted instruction timing relative to the cycle-exact emulated 1541, so the
`iec_writeb()` listener-release settle was raised from `delay(10)` to
`delay(15)` to keep both settings and 1,180-byte save writes deterministic.
The C64 save validator's card-id range checks were also rewritten as wrap-safe
range tests so `NO_CARD` (0xFF) is accepted as on the host and
`CONTINUE`/`LOAD GAME` really reloads a saved game (out-of-range 108..254
still rejected). Production map: code 37,120 B, data 1,988 B, BSS 0 B, 683 B
stack (318 B STACK `$A261–$A39F` / 316 B usable, 365 B static frames, empty
`sstack`), 285 B free before the stack at `$A261`; PRG 51,201 B. Tightest
scripted build is `30_wide_meld` (step 27): 37,395 B code + 1,988 B data
ending `$A257` (10 B free); `31_title_music` (step 28) totals 37,376 B code
+ 2,004 B data ending `$A254` (13 B free); `27_cpu_ai_budget` (step 22) ends
at `$A22B` (54 B free, STACK 216 B / 214 B usable), frame-budget (step 25)
at `$A213` (78 B free), and key-edge (step 26) at `$A1E9` (120 B free).
Verified `make`, `make test` (50 engine + 4 UI text, rules 1,500/0, AI
401/0), `make d64` and full `make vice-test` (40 checks, 0 failures;
`28_frame_budget` worst 17,976 cycles <= 19,656, min 491;
`27_cpu_ai_budget` 968,188 cycles).
