# Testing

Three layers of automated checks cover the rules, the AI and the actual C64
binary:

| Layer | Command | What it proves |
|---|---|---|
| Host unit/integration tests | `make test` (runs `build/host_tests`) | `src/game/` rules engine, game flow, scoring, AI sanity, 120 random full games |
| Differential AI test | `make test` (runs `build/diff_ai tests/host/data/ai_cases.txt`) | C AI decisions match the original zoliky-95 TypeScript AI on exported positions |
| Scripted VICE integration suite | `make vice-test` (`tests/vice/run_scenarios.sh test`) | the real C64 `.PRG` boots, renders, accepts input, melds, swaps jokers, saves settings, writes high scores and saves/loads games from a D64 |

`make shots` runs the same VICE scenarios and keeps named 640×400 screenshots
in `build/shots/`.

## 1. Host tests (`tests/host/test_engine.c`)

Compiled with the system C99 compiler against the exact `src/game/*.c` sources
used by the C64 build (C64 pragmas are ignored by clang). 24 tests:

* `rules_runs`, `rules_sets`, `rules_jokers` – run/set validation, ace high and
  low, joker representations, organisation of melds;
* `deck_and_init` – 108-card deck, deal sizes, Joker hunt, Jolly Card;
* `opening_under_36`, `opening_without_pure_run`, `opening_success_and_win`,
  `opening_then_add_same_turn` – the 36-point + pure-run opening rule;
* `meld_add_and_validation`, `joker_swaps`, `win_conditions`, `jolly_hand`,
  `draw_and_discard_pile`, `deck_reshuffle_when_empty`;
* `cpu_basic_turn`, `cpu_win_last_card`, `cpu_plays_melds_hard`,
  `cpu_picks_up_discard_joker`, `cpu_draw_phase_low_rounds`;
* `ai_finds_basic_melds`, `ai_discard_hard_rules`, `ai_opening_constraints`,
  `ai_easy_limits`;
* `full_random_games` – 120 simulated games with score/state invariant checks
  (no invalid states, no stuck turns, hand/meld limits respected).

Latest run: `24 tests, 0 failures`.

## 2. Differential AI test (`tests/host/diff_ai.c`)

The exporter `tools/export_ai_cases.ts` ran the original zoliky-95 TypeScript
AI on 2 822 positions (varied hands, opened/unopened, table melds with
jokers, opponent-known cards, all three difficulties) and recorded the
expected melds, discard and joker swaps. `diff_ai.c` replays each position
through the C port and compares:

* objective value and selected melds (ties in meld choice are tolerated only
  when the objective value matches),
* discarded card,
* presence and target of joker swaps.

Full development set (external export): `cases=2822 objective_mismatch=0
discard_ok=2722 discard_mismatch=0 tie_diff_melds=100 swap_cases=3
swap_mismatch=0`.

`make test` runs a 400-case subset shipped in `tests/host/data/ai_cases.txt`
(including all 3 swap cases and both common and rare paths):
`cases=400 objective_mismatch=0 discard_ok=388 discard_mismatch=0
tie_diff_melds=12 swap_cases=3 swap_mismatch=0`.

Regenerating the full set needs the sibling zoliky-95 project and its
dependencies (`npx tsx tools/export_ai_cases.ts` from a checkout with the
`core/`, `game/` and type files on the import path; see the header of
`tools/export_ai_cases.ts`).

## 3. Scripted VICE integration suite

### How it works

* `tests/vice/script_main.c` is a test-only `main()` around the real UI,
  engine and C64 layers (same sources, same memory layout and build flags,
  except `VICE_HOOKS` test builds which get 0x300 extra bytes of main region
  for the hook code).
* It injects logical input events at exact frame numbers via
  `input_inject()` (a test hook in `input.c`) and can freeze the main loop
  after a chosen frame (`-DSCRIPT_FREEZE=n`) so a screenshot taken when VICE
  exits is frame-exact regardless of host speed.
* `tests/vice/build_script.sh <prg> <step> [freeze] [seed]` builds a scenario;
  `tests/vice/run_shot.sh <prg> <cycles> <out.png>` runs one screenshot.
* `tests/vice/run_scenarios.sh test` (also `make vice-test`) builds and runs
  the scenarios, crops screenshots with `sips` when available, checks that
  every expected screen is non-blank, and checks the D64 images with `c1541`.

**Important VICE detail:** a blank D64 is always attached (`-8 boot.d64`).
Without drive 8 the KERNAL boot probe waits for an IEC device timeout
(~130 M cycles in emulation) before the title appears; with the virtual drive
attached the title is up within ~25 M cycles.

### Scenarios in `make vice-test`

| Scenario | Frames / hook | Checks |
|---|---|---|
| production PRG title | `build/zoliky64.prg`, 25 M cycles | boots to the title screen (non-blank) |
| D64 image boot | `build/zoliky64.d64` via real IEC LOAD (emulated 1541, 250 M cycles) | the disk delivers `ZOLIKY64.PRG` and the game reaches the title screen |
| `02_human_turn` | step 8, freeze 165 | new game → draw: hand, lifted focused card, action bar, status text |
| `03_cpu_turn` | step 9, freeze 174 | CPU turn: "MILEK DRAWS A CARD" status message, card counts |
| `04_help` | step 2, freeze 140 | pause → HOW TO PLAY page 1 |
| `05_menu` | step 1, freeze 140 | pause menu |
| `09_diag` | step 5, freeze 100 | INPUT TEST diagnostic screen (live port/keyboard state) |
| `10_hof` | step 5, freeze 240 | HALL OF FAME screen |
| `11_meld_open` | step 13, freeze 120 (`-DVICE_HOOKS`) | crafted round-3 hand: real inputs select 9-10-J-Q-K♣ and meld them – table shows the third meld, "MELDS PLACED - CHECK OPENING", hand shrinks to 8 |
| `12_meld_add` | step 13, freeze 168 | real inputs select 8♣ and add it to the table set of 8s – "CARD ADDED TO THE MELD", set now 4 cards |
| `13_meld_swap` | step 14, freeze 84 | opened position: real inputs select 6♥ and swap the joker out of the 5-joker-7♥ run – run becomes 5-6-7♥, joker enters hand, "JOKER SWAPPED - MELD IT THIS TURN!" |
| `06_settings` | step 3, freeze 140, own D64 | settings toggled in the UI; `ZOLIKY.CFG` exists on the D64 and its first 7 bytes are `5a 36 01 01 01 00 01` (magic, version, NORMAL, SFX on, music off, table blue, no HOF yet) |
| `07_round_over` | step 11, freeze 140 (`-DVICE_HOOKS`), own D64 | round-over win screen drawn, high score inserted, `ZOLIKY.CFG` written to the D64 |
| `08_saved_game` | step 4, freeze 600, own D64 | play, SAVE GAME, quit to title, CONTINUE: `ZOLIKY.SAV` exists on the D64 and the reloaded game screen is shown |

Latest run: 18 checks, 0 failures (the dump/screenshot outputs are in
`build/vice/`; `make shots` copies the curated screenshots to
`build/shots/`).

Step 13 also contains an invalid-meld attempt (selecting 2♦, 3♠, 4♠ and
pressing M, frozen at frame 80 in the `shots` output list below) that shows
the red `INVALID MELD - CHECK CARDS` message, and step 4 exercises the pause
menu, save, quit, continue and load paths.

### Additional manual/exploratory runs done during development

* Long autoplay runs (step 10: draw, discard, 200-frame cycle) reached round
  34 with `MILEK ... OPENED`, a 1-meld table and the CPU flashing its new
  meld, proving the exact-DP AI works on the real 6502 build (not just the
  host).
* Step 3 settings run, step 4 save/load, step 5 input test and HOF, step 11
  round over with a win and high-score save were visually inspected frame by
  frame.
* The frame-exact freeze mechanism (`SCRIPT_FREEZE`) replaced an earlier
  cycle-count screenshot approach after it exposed a serious memory-map bug:
  the original layout put the colour matrix at `$8400`, overlapping program
  code and string literals. Symptoms were corrupted status messages during
  CPU turns and occasional returns to BASIC. Moving the bitmap under the
  KERNAL (`$E000`), the matrix to `$CC00` and the game state to `$C000`
  eliminated the corruption; see [MEMORY.md](MEMORY.md).

## 4. What is not covered by automation

* Real Commodore 64 Ultimate hardware, a physical DB9 joystick/MouSTer and
  real-Xbox-dongle testing were not possible in this environment; the input
  path is verified in VICE and through the input diagnostic screen, and the
  controller findings are documented in
  [CONTROLLER_COMPATIBILITY.md](CONTROLLER_COMPATIBILITY.md).
* Audio quality is verified only by code review and register-level sanity
  (no listening test); SID output is not analysed automatically.
* Long multi-game stability beyond the 400 M-cycle autoplay runs and the
  120-game host simulation is not fuzzed.

## 5. Reproducing the results

```sh
make            # build/zoliky64.prg via tools/oscar64-src/bin/oscar64
make d64        # build/zoliky64.d64 (ZOLIKY64.PRG + room for ZOLIKY.CFG/.SAV)
make test       # host tests + 400-case differential AI test
make vice-test  # scripted VICE suite (needs x64sc + c1541, ~6 minutes)
make shots      # same scenarios, keeps screenshots in build/shots/
make run        # interactive VICE (x64sc) with the production PRG
```
