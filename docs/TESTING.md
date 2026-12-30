# Testing

Six layers of automated checks cover the rules, the AI, the memory layout,
production-vs-scripted build parity and the actual C64 binary:

| Layer | Command | What it proves |
|---|---|---|
| Map / stack layout check | every `make` and scripted build (`tools/check_map.py <map> <asm>`; also `make check-map`) | disjoint regions and exact music/bss bounds, packed `ro_gap_ai`/`ro_gap_hi` inside their regions, 167 B / 129 B free before the stack in production/tightest scripted build, 683 B soft stack (>= 683 B), worst dynamic stack path + 16 B margin fits the usable STACK section, no recursive call cycles, and all music sections stay inside `$BA00–$BFFF`, `$C622–$CBFF`, `$CC00–$CFFF` |
| Production/scripted parity check | `make test` (`tools/check_parity.py`; also `make check-parity`) | `src/main.c` and `tests/vice/script_main.c` declare identical 8 regions (bounds and section sets), the same 683 B soft stack and zero heap, matching the `tools/check_map.py` expectations; the scripted source list (25 shared sources plus script main) and `-tm=c64 -Os -Oo -Oz -xz` flags match the production Makefile |
| Host unit/integration tests | `make test` (runs `build/host_tests`) | `src/game/` rules engine, turn actions, Joker hunt, Jolly Hand, CPU split turn, AI sanity, work-budget fallback/difficulty caps, 120 random full games with full-state invariants, save-state validation/restore corpus |
| UI string tests (ASan/UBSan) | `make test` (runs `build/ui_text_tests`) | bounded 48-byte `TextBuf` truncation, `text_copy()`/`text_trunc()`, `card_name()` for all 108 cards × 256 joker rep bytes and capacities 1–8, all six card-name caller shapes, max-length diagnostic strings |
| Differential rules test | `make test` (runs `build/diff_rules tests/host/data/rules_cases.txt`) | C meld validation and organisation match the original zoliky-95 TypeScript engine on 1,500 exported melds |
| Differential AI test | `make test` (runs `build/diff_ai tests/host/data/ai_cases.txt`) | C AI decisions match the original zoliky-95 TypeScript AI on 401 exported positions |
| Scripted VICE integration suite | `make vice-test` (`tests/vice/run_scenarios.sh test`) | the real C64 `.PRG` boots, renders, accepts input, melds, swaps jokers, pauses/resumes, saves settings, writes high scores and saves/loads games from a D64, including 50 Hz sound IRQ ticks during disk I/O, a MUSIC OFF/ON round-trip, title music restarting after a finished game (and staying silent with MUSIC OFF), real port-2 joystick line levels through VICE joyport I/O simulation, absent-drive fast boot, mid-read wedge recovery, DOS status-channel and failed-write UI checks, settings-write coalescing, a worst-case CPU AI turn capped at 50 PAL frames by the work budget, a worst-case 75-job dirty-render pass under one 19,656-cycle PAL frame, a hardware joystick edge surviving that heaviest redraw, a 14-card run clipped inside the meld area with no spillover, real-input meld-all win over, background-save UI responsiveness, 4-job hand-wrap redraw, row-only status redraws and transactional invalid-save rejection with a 1,180 B save file |

`make shots` runs the same VICE scenarios and keeps named 640×400 screenshots
in `build/shots/`.

## 1. Host tests (`tests/host/test_engine.c`)

Compiled with the system C99 compiler against the exact `src/game/*.c` sources
used by the C64 build (C64 pragmas are ignored by clang; includes `text.c`).
**50 engine tests**:

* `rules_runs`, `rules_sets`, `rules_jokers` – run/set validation, ace high and
  low, joker representations, organisation of melds;
* `rules_fourteen_card_run` – pins zoliky-95 parity for the longest run: 13
  natural hearts (2..A) + joker is a valid 86-point run organized with the
  joker at the end as a duplicate ace (`rep` = ace of hearts); 13 naturals + 2
  jokers (15 cards) is rejected; `game_add_to_meld()` extends a 13-card table
  run with the joker to 14 cards;
* `deck_and_init` – 108-card deck, deal sizes, Joker hunt, Jolly Card;
* `opening_under_36`, `opening_without_pure_run`, `opening_success_and_win`,
  `opening_then_add_same_turn` – the 36-point + pure-run opening rule;
* `meld_add_and_validation`, `joker_swaps`, `win_conditions`, `jolly_hand`,
  `draw_and_discard_pile`, `deck_reshuffle_when_empty`;
* `cpu_basic_turn`, `cpu_win_last_card`, `cpu_plays_melds_hard`,
  `cpu_picks_up_discard_joker`, `cpu_draw_phase_low_rounds`;
* `ai_finds_basic_melds`, `ai_discard_hard_rules`, `ai_opening_constraints`,
  `ai_easy_limits`;
* `cards_model_and_sorting`, `init_defaults_and_joker_hunt`,
  `rules_edge_cases` – card ids/values/sorting, deterministic Joker hunt and
  the Normal default difficulty, long runs, multi-joker sets, stale joker
  representations;
* `opening_add_gate`, `opening_add_to_created_meld_points`,
  `turn_adds_points_and_cancel_mixed` – 36+pure gate before extending old
  melds, extending melds created this turn, turn-point recalculation
  (including added cards, and Ace = 10), cancelling mixed additions/new melds;
* `joker_swap_errors`, `discard_take_joker_swap`, `draw_and_undo_edge_cases`,
  `discard_draw_card_zero_requirement`, `failed_discard_is_transactional`,
  `jolly_rules_and_win`,
  `win_via_add_and_scores` – every joker-swap error and obligation, the
  take-discard → swap → meld-joker → discard regression (and unchanged
  stock-drawn swaps), undo rules, the card-id-0 discard-pickup requirement,
  failed discards leaving the full state bit-identical for every error code
  (including opening melds, turn counters, hand/table contents and the
  previous discard), Jolly Hand error paths and win, scoring via discard and
  via adding the last card to a meld;
* `jolly_sort_and_turn_edge_guards` – Jolly take → sort → undo restores the
  real Jolly Card by identity; draws at `MAX_HAND` fail before popping or
  reshuffling the stock/discard (human and CPU); a fifth joker swap is
  rejected with unchanged state while the fourth still succeeds; cancelling
  at `MAX_HAND` returns `RES_ERR_TABLE_FULL` without dropping cards and the
  exact-boundary restore succeeds; cancelling after a discard-take swap keeps
  the take requirement fulfilled;
* `undo_dispatch_engine_rules` – engine-side `game_undo_kind()`/`game_undo()`
  classification and dispatch for no-op/none, discard-take draw undo, Jolly
  take undo, unopened meld cancellation, and swap-blocked undo with unchanged
  state;
* `meld_all_and_empty_hand_wins` – an opened player winning by melding their
  whole hand; unopened meld-all/add-all rejection with bit-identical state
  when under 36 points or without a pure run; unopened meld-all/add-all wins
  when the action completes a 40-point pure run;
* `cpu_draw_source_rules`, `cpu_split_equals_full_turn` – stock vs joker
  discard draws, round 1–2 draw lock, empty-deck failure; split
  `game_cpu_draw`/`game_cpu_think`/`game_cpu_discard` produce the same state
  as `game_cpu_turn` in both deterministic and RNG-fallback rounds;
* `ai_medium_easy_and_rng`, `ai_pure_and_card_objective`,
  `ai_opponent_tracking_and_dead_cards` – Normal 50% joker-swap skip, Easy
  random discard and no swaps, cards-over-points objective, pure-run opening,
  observed opponent cards and the dead-card discard heuristic;
* `ai_work_budget_and_difficulty_pruning` – a 13-card four-joker Hard hand
  trips the 3,200-unit budget, clears melds and still produces a legal
  discard while `ai_budget_hits > 0`, `ai_work_used >= AI_WORK_LIMIT` and
  `ai_cand_limit == 392`; the highest-work exact position from the external
  full 2,822-case fixture (case 2698) stays under budget with 0 hits, all 4
  melds and a legal discard; a normal Hard hand resets the counters and stays
  under budget with 0 hits, and Easy/Medium use the 64/160 candidate caps
  with legal discards;
* `error_paths_leave_state_unchanged` – phase, round, meld index, card not in
  hand, invalid add and table-full errors compared with `same_game_state()`;
* `save_validation_accepts_valid_states` – fresh dealt states and a rich
  crafted mid-game state (two melds with a joker, pending addition, discard
  take, swapped joker, observed bits, face-up bottom card and all 108 cards)
  pass `game_state_valid()` and copy cleanly through `game_state_restore()`;
* `save_validation_corrupt_corpus_rejected` – one invalid mutation per
  `GameState` field (scalar bounds/flags/enums, card ids and reps in every
  zone, uniqueness/conservation, invalid meld, turn additions/melds/swapped
  jokers, observed padding, phase/turn/round/winner consistency) is rejected
  by both `game_state_valid()` and `game_state_restore()`, and the live
  `GameState` remains bit-identical to its pre-load copy;
* `full_random_games` – 120 simulated games checking all 108 cards appear
  exactly once in every step, zone/card limits, every table meld validates,
  no invalid states, and the final score equals minus the loser's hand size;
  it also calls `game_state_valid()` at every step so the shared save
  validator cannot drift from reachable game states.

Latest run: `50 tests, 0 failures` (`sim: H=60 C=54 stalls=6 errors=0
max_melds=7 max_meld_len=5 max_round=3001`).

Task 16 regression map (each fixed edge has a committed test): discard-take +
swap deadlock → `discard_take_joker_swap` and the cancel-after-swap case in
`jolly_sort_and_turn_edge_guards`; failed-discard preservation →
`failed_discard_is_transactional`; meld-all win/stuck →
`meld_all_and_empty_hand_wins` plus VICE `32_meld_all_win`; Jolly sort + undo →
`jolly_sort_and_turn_edge_guards`; 14-card layout/validity →
`rules_fourteen_card_run` + VICE `30_wide_meld`; invalid-save corpus →
`save_validation_corrupt_corpus_rejected` + VICE `37_corrupt_save`;
no-drive/settings timeouts → VICE `21_no_drive`, `22_read_wedge`,
`23_disk_fail`, `24_disk_full`, `25_dos_status`, `26_cfg_coalesce` and
`33_async_save`; stack/map headroom + production-vs-scripted parity →
`tools/check_map.py` and `tools/check_parity.py`; task 18 responsiveness,
row-only status redraw and 4-frame hand-wrap redraw → VICE `33_async_save`,
`35_settings_redraw`, `36_over_redraw` and `34_hand_wrap_frames`.

### UI text tests (`tests/host/test_ui_text.c`, ASan/UBSan)

`make test` also builds and runs `build/ui_text_tests` with
`-fsanitize=address,undefined -fno-omit-frame-pointer`. It links the shared
bounded string module `src/game/text.c` and checks:

* builder capacity/truncation for oversized strings, boundary appends,
  `text_appu()`/`text_appi()`/`text_apphex()` at the 47-character limit,
  bounded `text_copy()`/`text_trunc()` helpers, and untouched guard bytes
  around a heap-allocated `TextBuf`;
* `card_name()` over every physical card × all 256 joker `rep` bytes
  (including corrupt `rep >= 52` ghost jokers), with explicit worst-case
  labels such as `JK(10♥)` = 7 chars + NUL and every output capacity 1–8
  using exact-size heap allocations so ASan catches any overrun;
* all six card-name call sites (pile, Jolly Card, took-from-pile status,
  took/drew draw messages, discard message, CPU discard message) with every
  joker rep and near-capacity prefixes that force silent truncation;
* max-length diagnostic strings including the 52-character all-held action
  line that previously overflowed `sbufA[48]` into `game` (`$C030`).

Static assertions in `ui.c`/`ui_game.c` pin `sbuf.data` to `TEXT_CAP` (48),
`sbuf.len` to one byte, and the two 42-byte message buffers (`g_msg`/`tm_msg`)
to 42 bytes.

Latest run: `4 UI text tests, 0 failures`.

## 2. Differential rules test (`tests/host/diff_rules.c`)

`tests/host/data/rules_cases.txt` holds **1,500** meld cases exported from
zoliky-95 (`rules_validate` + `rules_organize`) with a deterministic LCG:
fully random hands, set-like and run-like hands, valid runs/sets with jokers,
two-deck duplicates and stale joker representations. `diff_rules.c` replays
each case through the C port and compares:

* `valid`, `points`, `type` (set/run) and `pure` from `rules_validate()`;
* the complete organised card order and every joker's represented card code
  from `rules_organize()`.

Result: `cases=1500 val_mismatch=0 org_mismatch=0`.

Regenerate the fixture with the sibling checkout (`npx`/`tsx` required):

```sh
ZOLIKY95_DIR=../zoliky-95 npx tsx tools/export_rules_cases.ts tests/host/data/rules_cases.txt
```

## 3. Differential AI test (`tests/host/diff_ai.c`)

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

`make test` runs a 401-case subset shipped in `tests/host/data/ai_cases.txt`
(all 400 original cases plus one clean known-card regression case):
`cases=401 objective_mismatch=0 discard_ok=389 discard_mismatch=0
tie_diff_melds=12 swap_cases=3 swap_mismatch=0`. Every fixture case stays
under the per-turn work budget (maximum 2,089 units on case 285, 0 budget
hits), and the full exported 2,822-case development fixture also gives
`cases=2822 objective_mismatch=0 discard_ok=2722 discard_mismatch=0
tie_diff_melds=100 swap_cases=3 swap_mismatch=0` with 0 budget hits and a
maximum of 2,890 units on case 2698, so the optimized Hard solver's decisions
remain exact.

Fixture-setup fix: `diff_ai.c` used to append the KNOWN opponent cards to
`g.pHand` without marking their ids as used, so the non-observed filler loop
could insert the same card id a second time. That double-counted observed
cards in Hard opponent modeling. The harness now marks known ids used (the
added 401st case `KNOWN 90 11 9` fails with the old setup and passes with the
fix).

Regenerating the full set needs the sibling zoliky-95 project and its
dependencies (`npx tsx tools/export_ai_cases.ts` from a checkout with the
`core/`, `game/` and type files on the import path; see the header of
`tools/export_ai_cases.ts`).

### Regression audit against current zoliky-95

The C port was compared against sibling zoliky-95 HEAD `eea515f` (v1.4.9)
before the tests above were added:

* 30,000 random meld validation/organisation cases: 0 validation or
  organisation mismatches (the 1,500-case `rules_cases.txt` fixture is the
  durable subset).
* 2,504 generated Hard AI positions (joker-rich hands, table melds with
  jokers, known opponent cards, card-fit and dead-card discard situations):
  0 objective mismatches, 0 discard mismatches when the remaining cards were
  identical, 0 swap mismatches after fixing the harness bug above.
* More than 213,000 scripted engine actions replayed from TypeScript random
  games (draws, melds, adds, joker swaps, undo/cancel, Jolly Hand, invalid
  attempts, CPU turns): every non-CPU action matched the full resulting
  state (apart from the deliberate card-id-0 difference below), and the
  CPU's deterministic meld objective/discard/swap choices matched. CPU turns
  differed only in (a) which equally optimal meld set is chosen on objective
  ties and (b) random fallback discards, where the TypeScript
  `Math.random()` and the C `rng_next()` streams are unrelated. Newly created
  melds can therefore appear in a different order than the web game when
  objectives tie.
* Deliberate difference: card id 0 discard-pickup handling (see
  [RULES.md](RULES.md)) — the C port enforces the rule and undo correctly
  where zoliky-95's truthiness check misses id 0.
* Port fix from the audit: `game_init()` reset `difficulty` to Easy (0),
  while a fresh zoliky-95 `GameState` defaults to Normal (`medium`). It now
  sets `DIFF_MEDIUM` (the C64 UI still overrides it from settings). The docs
  also listed aces as 11 points; zoliky-95 and the C engine both use 10
  (1 when ace-low).

## 4. Scripted VICE integration suite

### How it works

* `tests/vice/script_main.c` is a test-only `main()` around the real UI,
  engine and C64 layers (same sources, same memory layout and build flags as
  the production build: `-Os -Oo -Oz -xz`; both use the disjoint region
  declarations: `main` `$0880–$A50C`, `ro_gap_low` `$A50C–$A51B`,
  `ro_gap_ai`/`bss_ai` `$A51B–$BA00` with actual `bss_ai` section ending
  `$B9F8`, `mus_r1` `$BA00–$C000`, `ro_gap_mid` `$C000–$C01D`,
  `ro_gap_hi`/`bss_high` `$C01D–$C622` with actual `bss_high` ending `$C617`,
  `mus_r2` `$C622–$CC00`, `mus_boot` `$CC00–$D000`). `make test` also runs
  `tools/check_parity.py`, which parses the `#pragma` region/stack/heap
  declarations from both `main.c` files and the source lists/flags from the
  Makefile and `build_script.sh` to enforce that these declarations cannot
  drift apart. Production code is
  37 198 B, data 2 028 B, empty `bss` and 167 B free before the stack; the
  production build uses a 683 B soft stack (318 B STACK section
  `$A261–$A39F` with 316 B usable below the initial SP, 365 B compiler static
  frames `$A39F–$A50C` including the 224 B iterative `dp_solve` 14 × 16 B
  frame array, and an empty `sstack` marker at `$A50C`); `dp_solve` has no
  dynamic frames (worst dynamic path 0 B, margin 316 B). Scripted builds use
  the same 683 B soft stack (`$A261–$A50B`) and compact test-only hook/script
  tables; non-wedge scripted builds start with default settings and no save
  (skipping the boot disk probes), while `22_read_wedge` (step 99) keeps the
  full boot probes. The tightest scripted build by bytes free is
  `22_read_wedge`, totaling 37 236 B code, 2 028 B data and 0 B BSS ending at
  `$A1E0` with 129 B free (STACK 316 B / 314 B usable); `30_wide_meld`
  (step 27) totals 37 202 B code, 2 028 B data ending at `$A1BE` with 163 B
  free (STACK 354 B / 352 B usable); `31_title_music` (step 28) totals
  37 166 B code, 2 044 B data ending at `$A1AA` with 183 B free; frame-budget
  (step 25) ends at `$A159` (264 B free) and key-edge (step 26) at `$A12D`
  (308 B free); `27_cpu_ai_budget` (step 22) totals 37 122 B code, 2 041 B
  data ending at `$A17B` with 230 B free (STACK 253 B / 251 B usable).
  `tests/vice/build_script.sh` runs `tools/check_map.py <prg>.map <prg>.asm`
  after every compile and deletes the PRG/key on failure; `tools/check_map.py`
  validates the packed `ro_gap_ai`/`ro_gap_hi` sections inside their regions,
  parses `SP` allocations and `JSR` edges from the assembly, rejects
  recursion, adds the raster IRQ handler path to `main`, and requires the
  worst dynamic stack plus a 16 B margin to fit the usable STACK section.
  Static assertions in `src/game/ai.c`, `src/game/engine.c`,
  `src/c64/storage.c`, `src/c64/ui.c` and `src/c64/ui_game.c` pin
  `ai_ram >= sizeof(GameState) + 108`, `sizeof(GameState) == 1173` on C64,
  `sizeof(SaveHeader) == 7`, save size 1 180 B, `sizeof(DpFrame) == 16`,
  `sbuf.data == TEXT_CAP` and the 42 B message buffers.
  The VICE wrapper
  (`tests/vice/x64sc_bg.sh`) disables VICE's random autostart delay and RAM
  init by default so the 50 Hz raster/DOS timing is repeatable like real
  hardware; callers can override the options.
* It injects logical input events at exact frame numbers via
  `input_inject()` (a test hook in `input.c`) and can freeze the main loop
  after a chosen frame (`-DSCRIPT_FREEZE=n`) so a screenshot taken when VICE
  exits is frame-exact regardless of host speed.
* `20_joystick_port2` (step 21) uses VICE's joyport I/O simulation instead of
  logical injection: `-controlport2device 37` exposes the real active-low
  port-2 lines on CIA1 PRA (`$DC00`), monitor `jpdb 1` sets them, watchpoints
  on `$CFF0–$CFF5` step through up/down/left/right/fire/all/release, and the
  test program checks `input_joy_raw`, decoded actions, edge events and masked
  keyboard columns (`input_key_cols` all `$FF`). A conditional load tracepoint
  `trace load c:$dc00 if @io:$dc02 == $e0` must hit all 7 reads, proving the
  sample happens with PA0–PA4 switched to input; failure blanks the screen or
  leaves fewer than 7 monitor hits.
* `21_no_drive` boots the production PRG with `-drive8type 0` (no drive 8
  device) at 6.5 M cycles and requires the full title screenshot; the short
  OPEN ATN-acknowledge timeout fails `storage_load_settings()` and
  `storage_probe_save()` in ~50 K cycles instead of hitting multi-second bus
  timeouts. `22_read_wedge` adds `-DVICE_IEC_HOOK`, which writes a one-time
  marker (`$CFF0`) inside `iec_read()`'s bit loop; a monitor `trace store`
  executes `reset 8` at that point, stalling the emulated 1541 mid-byte. The
  bounded 250-iteration per-bit timeout resets the bus with `iec_init()` and
  the test still boots to the title (the monitor log must record the reset).
  `23_disk_fail` toggles a setting with no drive and requires the background
  save job (started after the 30-frame idle delay) to reach status
  `STOR_FAILED` by frame 420, showing the red `SAVE FAILED - CHECK DRIVE 8!`
  line.
  `24_disk_full` fills a D64 to 0 free blocks and requires the write to be
  rejected via the DOS status/error path (no `ZOLIKY.CFG` on disk).
  `25_dos_status` explicitly OPENs a missing file and calls
  `iec_disk_status_ok()`; the resulting `62, FILE NOT FOUND` status must be
  rejected (failure blanks the screen). `26_cfg_coalesce` toggles five
  settings quickly and uses a monitor `trace exec` on `iec_disk_write_end`
  (the background writer's data transfer) to require exactly one
  `ZOLIKY.CFG` write with the final bytes.
  `27_cpu_ai_budget` (step 22, `-DVICE_HOOKS`, `-drive8type 0`) runs
  `ui_hook_cpu_budget_test()` around a Hard 13-card four-joker hand and
  requires `ai_budget_hits > 0` plus a legal discard (failure blanks the
  screen); monitor `trace store cff0` records the `$11`/`$22` marker stores
  and enforces `$22-$11 <= 50 × 19,656 = 982,800` cycles (measured 960,302
  cycles, ~48.9 PAL frames), with no drive attached so disk boot timing does
  not affect the marker window.
  `28_frame_budget` (step 25, `-DVICE_HOOKS`, `-drive8type 0`) sets up the
  worst-case game state (13 overlapping hand cards plus a 13-card table run),
  runs all 75 dirty-scheduler jobs between `$CFF0`/`$CFF1` marker stores and
  enforces every component delta at most 19,656 cycles (measured worst 17,865
  cycles, min 509). `29_key_edge_redraw` (step 26, `-DVICE_HOOKS`,
  `-drive8type 0`, VICE joyport I/O) releases port 2 at boot, sets up the same
  heavy state, injects a hardware joystick FIRE edge on the `$CFF0` marker
  store and verifies the raster IRQ-latched edge selects the focused card
  after the 75-frame busy scheduler finishes (failure blanks the screen; the
  monitor log must show the injection). `30_wide_meld` (step 27,
  `-DVICE_HOOKS`, `-drive8type 0`, freeze 120) puts a legal 14-card hearts run
  (13 natural + joker) on the table, sentinels the stock-column screen/bitmap
  cells a column-40 wrap would hit during an isolated meld repaint, blanks the
  screen on any spillover, then schedules the full screen for the screenshot
  (header shows the `+` clip marker). `31_title_music` (step 28,
  `-DVICE_HOOKS`, `-drive8type 0`, freeze 210) plays a game to the round-over
  screen, cancels back to the title and requires `music_playing` on with the
  music tick counter advancing (the hook blanks the screen on failure); it
  then toggles MUSIC OFF in Settings, plays another game to round over,
  returns to the title and requires `music_playing` false and no music ticks
  across the OFF interval.
  `32_meld_all_win` (step 29, `-DVICE_HOOKS`, `-drive8type 0`, freeze 130)
  crafts an opened 3-card J-Q-K hearts hand, selects all three via real FIRE/
  RIGHT inputs and presses MELD (hotkey); `do_meld()` must call
  `handle_game_over()` and enter `SCR_OVER` with `over_won`, score −5, empty
  hand and one meld (the old path left `PHASE_ACTION` with no card to
  discard). `33_async_save` (step 31, `-DVICE_HOOKS`, own D64, freeze 500)
  enters Settings, toggles SFX to start the dirty flag and waits until the
  background job is in a drive-busy wait (`!iec_data_ready()`); it injects
  MENU and the next script frame requires `SCR_TITLE` while the status is
  still `STOR_SAVING`, then waits for `STOR_SAVED` by frame 480 and checks the
  final `ZOLIKY.CFG` bytes `5a360101000100` — proving the main loop, input and
  rendering keep running during the long 1541 waits. `34_hand_wrap_frames`
  (step 30, `-DVICE_HOOKS`, `-drive8type 0`, freeze 120) sets a 13-card hand
  in `ZONE_HAND` and calls `mark_hand_focus(0, 12)`; it requires the queued
  pending old range (0–3) to become active after two jobs and the whole
  dirty-hand job to finish in exactly four `game_render_next()` calls (old
  code scanned all 40 columns over 20 frames), then schedules the full screen
  for the screenshot. `35_settings_redraw` (step 3, own D64, freeze 400,
  monitor `trace exec settings_draw/settings_draw_status`) requires exactly 7
  full `settings_draw` calls (enter + two toggles + two DOWN selection changes
  + two more toggles) and at least 8 `settings_draw_status` calls, proving the
  `STOR_SAVED` transition redraws only the status row.
  `36_over_redraw` (step 11, `-DVICE_HOOKS`, own D64, freeze 400, monitor
  `trace exec over_draw/disk_status_row`) requires `over_draw` exactly once
  and `disk_status_row` at least twice (initial row + background high-score
  save completion), with `ZOLIKY.CFG` written — no second full win-screen
  flash. `37_corrupt_save` (step 32, `-DVICE_HOOKS`, own D64, freeze 140)
  saves a semantically invalid `GameState` (`pCount = 17`) with a valid
  header and checksum through `storage_save_game()`, then loads it back into
  the live `game` through `storage_load_game()`; the staged validator must
  reject it and leave the live struct bit-identical, and the `ZOLIKY.SAV` on
  disk must be exactly 1,180 B.
* `tests/vice/build_script.sh <prg> <step> [freeze] [seed]` builds a scenario
  and caches it next to the output: `<prg>.key` stores a hash of the game
  sources/headers, `script_main.c`, step/freeze/seed and `SCRIPT_DEFS`, so
  unchanged re-runs skip the compiler entirely. A failed compile or map check
  removes the output and key so stale bytes are never run in VICE. A cold single-scenario
  run takes ~21 s (~17.5 s compiler + VICE); cached re-runs skip all scripted
  compiles, and the warm full suite drops from ~8 min to ~160 s.
  `tests/vice/run_shot.sh <prg> <cycles> <out.png>` runs one screenshot.
* `tests/vice/run_scenarios.sh test [name...]` (also `make vice-test`, with
  optional `VICE_FILTER=name...`) builds and runs the scenarios, crops
  screenshots with `sips` when available, checks that every expected screen
  is non-blank, and checks the D64 images with `c1541`. Name arguments filter
  scenarios by id substring or shell glob (`02_human_turn`, `meld`,
  `'1*_meld*'`); scenario ids are `title`, `d64boot`, and the backticked names
  in the table below. `SKIP_SLOW=1` skips `d64boot` and every scenario above
  50M emulated cycles (`15_pause_resume`, `07_round_over`, `08_saved_game`,
  `18_music_toggle`). `X64SC=x64` selects the faster non-cycle-exact emulator
  for iteration; frame-exact freezes may shift, and the screenshot checks only
  assert non-blank size. True Drive Emulation must stay enabled: the game
  bit-bangs IEC with its own routines, so virtual-device mode breaks the
  save/settings tests.
  When VICE's occasional blank `-exitscreenshot` forces `run_shot()` to retry,
  the attached D64 image is restored from a pre-run backup so stateful
  scenarios (settings/save/music toggles) always restart from a pristine disk
  instead of toggling a file written by the failed attempt.
* Automated VICE runs go through `tests/vice/x64sc_bg.sh` so the emulator
  never steals focus. On macOS it wraps `x64sc` in a background-only app
  bundle (`LSBackgroundOnly`) and launches it with `open -g -n -W`; on Linux
  it runs `x64sc` under `xvfb-run` when available. (`-minimized` is not used:
  a minimised VICE window stops rendering and `-exitscreenshot` is blank.)
  `make run` / `./zoliky64.sh` still opens interactive VICE normally.

**Important VICE detail:** most scenarios attach a blank D64 (`-8 boot.d64`)
so the emulated 1541 is present; `21_no_drive` explicitly uses
`-drive8type 0` to model a machine with no drive 8. With a drive device but
no matching file, missing-file reads still wait on bounded IEC timeouts; with
no drive device the short ATN timeout makes the boot config/save probes fail
in ~50 K cycles and the title is complete by 6 M cycles. VICE's
`-exitscreenshot` occasionally captures a blank frame (`~6 KB` PNG);
`run_shot()` retries the same run up to three times, and the D64 boot test
rebuilds `build/zoliky64.d64` from the current PRG first so it never tests
stale bytes.

### Scenarios in `make vice-test`

| Scenario | Frames / hook | Checks |
|---|---|---|
| `title` (production PRG) | `build/zoliky64.prg`, 25 M cycles | boots to the title screen (non-blank) |
| `d64boot` (D64 image boot) | `build/zoliky64.d64` via real IEC LOAD (emulated 1541, 600 M cycles) | the disk delivers `ZOLIKY64.PRG` and the game reaches the title screen (screenshot must be the full ~29 KB title, not the 13 KB BASIC screen) |
| `02_human_turn` | step 8, freeze 165 | new game → draw: packed 4-cell `STOCK` header, no remaining deck count, Jolly Card peeking under the stock pile (no `JOLLY` label), hand, lifted focused card, action bar, status text |
| `03_cpu_turn` | step 9, freeze 174 | CPU turn: "CPU DRAWS A CARD" status message, card counts |
| `04_help` | step 2, freeze 140 | pause → HOW TO PLAY page 1 |
| `05_menu` | step 1, freeze 140 | pause menu |
| `09_diag` | step 5, freeze 100 | INPUT TEST diagnostic screen (live port/keyboard state) |
| `10_hof` | step 5, freeze 240 | HALL OF FAME screen |
| `11_meld_open` | step 13, freeze 120 (`-DVICE_HOOKS`) | crafted round-3 hand: real inputs select 9-10-J-Q-K♣ and meld them – table shows the third meld, "MELDS PLACED - CHECK OPENING", hand shrinks to 8 |
| `12_meld_add` | step 13, freeze 168 | real inputs select 8♣ and add it to the table set of 8s – "CARD ADDED TO THE MELD", set now 4 cards |
| `13_meld_swap` | step 14, freeze 84 | opened position: real inputs select 6♥ and swap the joker out of the 5-joker-7♥ run – run becomes 5-6-7♥, joker enters hand, "JOKER SWAPPED - MELD IT THIS TURN!" |
| `14_hand_wrap` | step 15, freeze 130 | new game starts on card 0; Left wraps the hand focus to the last card (arrow over the rightmost card) |
| `15_pause_resume` | step 16, freeze 450 (`-DVICE_HOOKS`), own D64 | pause → SETTINGS → toggle TABLE → BACK → RESUME returns to the game (hook checks `SCR_GAME`) with the blue felt; `ZOLIKY.CFG` exists and its first 7 bytes are `5a 36 01 01 01 01 01` (magic, version, NORMAL, SFX on, music on, table blue) |
| `16_pause_resume_direct` | step 17, freeze 160 (`-DVICE_HOOKS`) | direct pause → RESUME returns to the game screen (not the title); hook checks `SCR_GAME` |
| `17_sound_irq_io` | step 18, freeze 60 (`-DVICE_HOOKS`), own D64 | `storage_save_settings()` writes `ZOLIKY.CFG` through the interrupt-friendly IEC layer while the raster sound IRQ increments a tick counter; the check requires at least 64 ticks during the ~180-frame disk write and fails (blank screen) if music stalls during I/O |
| `06_settings` | step 3, freeze 400, own D64 | settings toggled in the UI; the dirty flag coalesces five toggles into one background idle save job; `ZOLIKY.CFG` exists on the D64 and its first 7 bytes are `5a 36 01 01 01 00 01` (magic, version, NORMAL, SFX on, music off, table blue, no HOF yet) |
| `07_round_over` | step 11, freeze 400 (`-DVICE_HOOKS`), own D64 | round-over win screen with multicolour confetti drawn, high score inserted and dirty-flagged after drawing; the background idle save job writes `ZOLIKY.CFG` to the D64 |
| `08_saved_game` | step 4, freeze 600, own D64 | play, SAVE GAME, quit to title, CONTINUE: `ZOLIKY.SAV` exists on the D64 and the reloaded game screen is shown |
| `18_music_toggle` | step 19, freeze 650, own D64 | Settings MUSIC OFF → wait → ON (the coalesced background save keeps the latest setting), then BACK to the title; `ZOLIKY.CFG` exists with first 7 bytes `5a 36 01 01 01 01 00` (music back on) |
| `19_cpu_ai_hard` | step 20, freeze 620 (`-DVICE_HOOKS`) | round-3 hard CPU turn with a 13-card hand: the real AI loop must find the 9-10-J-Q-K♣ pure run, meld it, discard and return to the human at round 4 with 7 CPU cards (`hasOpenedCpu`, `meldCount == 1`); failure blanks the screen. Regression for deep DP stack use (the solver is now iterative with fixed static frames; the earlier recursive `dp_solve` overflowed the soft stack into `bss`/game state, the `JAM at $8CC0` freeze) |
| `20_joystick_port2` | step 21, 25 M cycles, VICE joyport I/O simulation (`-controlport2device 37`) | actual port-2 lines are stepped through `$1E/$1D/$1B/$17/$0F/$00/$1F` (up, down, left, right, fire, all, release); the test program requires exact raw PRA values, correct held/edge actions, no hotkey ghosts and all 8 masked keyboard columns `$FF`; the monitor log must contain 7 conditional `@io:$dc02 == $e0` `$DC00` reads |
| `21_no_drive` | production PRG, `-drive8type 0`, 6.5 M cycles | absent drive fails the boot config/save probes quickly; the full title screenshot must be present |
| `22_read_wedge` | step 99, freeze 20, `-DVICE_IEC_HOOK`, own D64, reset monitor command | a marker write inside `iec_read()`'s bit loop triggers monitor `reset 8`, wedging the drive mid-byte; the bounded per-bit timeout must reset the bus and recover to the title (monitor log records the reset) |
| `23_disk_fail` | step 23, freeze 450, `-drive8type 0` | settings toggle with no drive; the background save job must end in `STOR_FAILED` by frame 420 (the test blanks the screen otherwise) and show `SAVE FAILED - CHECK DRIVE 8!` |
| `24_disk_full` | step 23, freeze 450, own full D64 (0 blocks free) | full-disk write must be rejected (non-00 DOS status/error path) and no `ZOLIKY.CFG` appears on disk |
| `25_dos_status` | step 24, freeze 60, own D64 with CFG/SAV | missing-file OPEN leaves DOS status `62`; `iec_disk_status_ok()` must reject it (failure blanks the screen) |
| `26_cfg_coalesce` | step 3, freeze 430, own D64, monitor `trace exec iec_disk_write_end` | five quick settings toggles produce exactly one `ZOLIKY.CFG` write with the final bytes `5a360101010001` |
| `27_cpu_ai_budget` | step 22, no drive, monitor `trace store cff0` | Hard four-joker hand trips the AI work budget and still discards a legal card (hook otherwise blanks the screen); `$22-$11` marker-store delta must be at most 50 PAL frames = 982,800 cycles (measured 960,302 cycles, ~48.9 frames) |
| `28_frame_budget` | step 25, `-DVICE_HOOKS`, no drive, monitor `trace store cff0/cff1` | worst-case 13-card hand + 13-card table run runs all 75 dirty-scheduler jobs; every single job delta must be at most one PAL frame (19,656 cycles; measured worst 17,865, min 509) and the screenshot must be non-blank |
| `29_key_edge_redraw` | step 26, `-DVICE_HOOKS`, no drive, VICE joyport `jpdb` | joystick released at boot then FIRE injected during the 75-frame heavy redraw; the raster IRQ input latch must preserve the edge and select the focused hand card after the busy scheduler finishes (hook blanks on failure; monitor log must record the injection) |
| `30_wide_meld` | step 27, `-DVICE_HOOKS`, freeze 120, no drive | legal 14-card run (13 natural hearts + joker) draws inside the 29-column meld area (last card clipped at col 39, header `+` marker); stock-column cells a column-40 wrap would overwrite are sentinel-checked during an isolated meld repaint (hook blanks on spillover), then the full game screen is repainted for a non-blank screenshot |
| `31_title_music` | step 28, `-DVICE_HOOKS`, freeze 210, no drive | after round over the title music must restart when enabled (music tick counter advances and state is on), and after toggling MUSIC OFF in Settings the title stays silent across a second finished game (state off, no ticks); failure blanks the screen |
| `32_meld_all_win` | step 29, `-DVICE_HOOKS`, freeze 130, no drive | crafted opened 3-card J-Q-K♥ hand selected with real inputs and melded: UI enters round-over (`SCR_OVER`, human win, score −5, empty hand, one meld) instead of leaving an empty-hand action phase; failure blanks the screen |
| `33_async_save` | step 31, `-DVICE_HOOKS`, freeze 500, own D64 | SFX toggle starts a background save; MENU while the job is in its drive-busy wait (`!iec_data_ready()`) switches to the title while status is still `STOR_SAVING`, then the job finishes `STOR_SAVED` and writes `ZOLIKY.CFG` `5a360101000100`; 2 checks |
| `34_hand_wrap_frames` | step 30, `-DVICE_HOOKS`, freeze 120, no drive | 13-card hand wrap `mark_hand_focus(0, 12)`: new range 36–39 drawn in two jobs, pending old range 0–3 active after job 2 and drawn in jobs 3–4; dirty hand clears in exactly 4 scheduler jobs, then full screen repainted for the screenshot |
| `35_settings_redraw` | step 3, freeze 400, own D64, monitor `trace exec settings_draw/settings_draw_status` | exactly 7 full `settings_draw` calls for enter + toggles + selection moves and >=8 `settings_draw_status` calls: the `STOR_SAVED` transition refreshes only the status row (no extra full settings redraw) |
| `36_over_redraw` | step 11, `-DVICE_HOOKS`, freeze 400, own D64, monitor `trace exec over_draw/disk_status_row` | `over_draw` runs exactly once entering round-over; the background high-score save transition calls only `disk_status_row` (>=2 calls total) and writes `ZOLIKY.CFG`, avoiding a second full-screen flash |
| `37_corrupt_save` | step 32, `-DVICE_HOOKS`, freeze 140, own D64 | valid header/checksum plus semantic-invalid `pCount=17` save rejected by `storage_load_game()` with the live game bit-identical; on-disk `ZOLIKY.SAV` is exactly 1,180 B (7-byte header + 1,173-byte state); 2 checks |

Latest full run: **48 checks, 0 failures** (0.1.36; the dump/screenshot
outputs are in `build/vice/` and `make shots` copies curated screenshots to
`build/shots/`). 0.1.36 adds the `tools/check_parity.py` production-vs-
scripted layout/source/flag check to `make test` and six VICE scenarios:
`32_meld_all_win` (real UI meld-all win enters round-over), `33_async_save`
(background settings save leaves MENU/UI responsive while status is
`STOR_SAVING`, then writes the final `ZOLIKY.CFG`), `34_hand_wrap_frames`
(disjoint old/new 4-column ranges redraw in exactly 4 scheduler jobs),
`35_settings_redraw`/`36_over_redraw` (monitor traces show status transitions
call only the row redraw: `settings_draw=7`/`settings_draw_status=8` and
`over_draw=1`/`disk_status_row=2`), and `37_corrupt_save` (semantic-invalid
save with valid header/checksum rejected transactionally by
`storage_load_game()`, live state bit-identical, on-disk `ZOLIKY.SAV` 1,180
B). The production map is unchanged: code 37 198 B, data 2 028 B, BSS 0 B,
683 B stack (318 B STACK `$A261–$A39F` / 316 B usable, 365 B static frames,
empty `sstack`), 167 B free before `$A261`, PRG 51 201 B. Tightest scripted
build remains `22_read_wedge` step 99 (37 236 B code + 2 028 B data ending
`$A1E0`, 129 B free, STACK 316 B / 314 B usable); new hook builds fit with
181 B (`34_hand_wrap_frames`, 37 184 B code + 2 028 B data ending `$A1AC`),
237 B (`32_meld_all_win`), 247 B (`33_async_save`), 252 B
(`37_corrupt_save`), 339 B (`35_settings_redraw`) and 392 B
(`36_over_redraw`). The same run executed 50 engine tests + 4 UI text tests +
the 1,500-case rules and 401-case AI differentials; `28_frame_budget`
measured worst 17,865 cycles (min 509), `29_key_edge_redraw` passed,
`27_cpu_ai_budget` measured 960,302 cycles (~48.9 PAL frames, <= 982,800), and
`30_wide_meld`/`31_title_music`/`32`–`37` passed.

0.1.35 removed UI freezes and double flashes around
background settings/high-score writes: `storage_settings_touch()` still
raises the coalesced dirty flag, but `storage_tick()` drives a non-blocking
IEC job (`iec_disk_atn_begin()`, `iec_disk_write_end()`,
`iec_disk_close_begin()`, `iec_disk_unlisten_end()`) that polls the two long
1541 busy waits (data-channel LISTEN and close unlisten) once per main-loop
frame via `iec_data_ready()`, while the short open, data-byte and status
chunks run synchronously; save/load drain any pending job before touching the
bus. `disk_status_row()` clears and records `ui_status_seen`, and `ui_frame()`
updates only the status row through `settings_draw_status()` /
`over_draw_status()`, removing the second full-screen draw after settings
toggles and win-screen saves. Hand focus wrap (`mark_hand_focus()`) queues
the old card in `g_handPendL` and redraws disjoint old/new 4-column ranges
over four frames instead of scanning all 40 columns. Scripted test boot skips
the boot config/save probes except the read-wedge step.
Production map: code 37 198 B, data 2 028 B, BSS 0 B, 683 B stack (318 B
STACK `$A261–$A39F` / 316 B usable, 365 B static frames including 224 B
`dp_solve` 14 × 16 B frames, empty `sstack` marker), 167 B free before the
stack at `$A261`; PRG 51 201 B. Tightest scripted build (`22_read_wedge`,
step 99) totals 37 236 B code + 2 028 B data + 0 B BSS ending `$A1E0` (129 B
free, STACK 316 B / 314 B usable); `30_wide_meld` (step 27) totals 37 202 B
code + 2 028 B data ending `$A1BE` (163 B free, STACK 354 B / 352 B usable);
`31_title_music` (step 28) totals 37 166 B code + 2 044 B data ending `$A1AA`
(183 B free); `27_cpu_ai_budget` (step 22) ends `$A17B` (230 B free, STACK
253 B / 251 B usable), frame-budget (step 25) at `$A159` (264 B free), and
key-edge (step 26) at `$A12D` (308 B free). The same run executed 50 engine
tests + 4 UI text tests + the 1,500-case rules and 401-case AI
differentials; `28_frame_budget` measured worst 17,865 cycles (min 509),
`29_key_edge_redraw` passed, `27_cpu_ai_budget` measured 960,302 cycles
(~48.9 PAL frames, <= 982,800), and `30_wide_meld`/`31_title_music` passed.

0.1.34 polishes the game table and round-over screen: the
`STOCK` header is a packed 4-cell strip (`stock_hdr_cells`, 6px glyph pitch)
above the stock deck, the remaining deck count and `JOLLY` label are gone,
the Jolly Card sits at row 8 peeking out from under the stock pile
(`D2_JOLLY` runs before `D2_STOCK` and reschedules the stock redraw), table
headers and the dynamic `N MELDS` count use the active table background only
under their glyphs with `gfx_felt()` clearing the right header, and win
screens draw static multicolour confetti (16 cells with a 6-piece 2x2
pattern). The over-screen score/button paths were folded to keep code size
down, and `iec.c` splits the fully-masked short ATN-ack poll into
`wait_line_ack()` while leaving `wait_line_t()`'s long-wait timing
unchanged so disk handshakes stay deterministic after the code shift.
Production map: code 37 067 B, data 2 028 B, BSS 0 B, 683 B stack (318 B
STACK `$A261–$A39F` / 316 B usable, 365 B static frames including 224 B
`dp_solve` 14 × 16 B frames, empty `sstack` marker), 298 B free before the
stack at `$A261`; PRG 51 201 B. Tightest scripted build (`30_wide_meld`,
step 27) totals 37 344 B code + 2 028 B data + 0 B BSS ending `$A24C` (21 B
free, STACK 316 B / 314 B usable); `31_title_music` (step 28) totals 37 325
B code + 2 044 B data ending `$A249` (24 B free); `27_cpu_ai_budget`
(step 22) ends at `$A220` (65 B free, STACK 216 B / 214 B usable),
frame-budget (step 25) at `$A204` (93 B free), and key-edge (step 26) at
`$A1DE` (131 B free). The same run executed 50 engine tests + 4 UI text
tests + the 1,500-case rules and 401-case AI differentials;
`28_frame_budget` measured worst 17,890 cycles (min 478),
`29_key_edge_redraw` passed, `27_cpu_ai_budget` measured 961,200 cycles
(~48.9 PAL frames, <= 982,800), and `30_wide_meld`/`31_title_music` passed.

0.1.33 redraws the full-card centre suit pips and joker star
as full-width 8px × 11–12px art centred in the 16px cell column with 2px
padding instead of horizontally halved 8×16 slivers; corner rank/star cells
are left-aligned (`rank_cells`/`star_cell`), corner suit pips reuse
`pip_small`, and the `10` glyph now has a clear white gap before the centre
pip. The redundant 32 B shifted corner table is gone (`code` −6 B, `data`
−32 B); the title-card 3x3 face keeps its 1px inset. Production map: code
37 114 B, data 1 956 B, BSS 0 B, 683 B stack (318 B STACK `$A261–$A39F` /
316 B usable, 365 B static frames including 224 B `dp_solve` 14 × 16 B
frames, empty `sstack` marker), 323 B free before the stack at `$A261`; PRG
51 201 B. Tightest scripted build (`30_wide_meld`, step 27) totals 37 389 B
code + 1 956 B data + 0 B BSS ending `$A231` (48 B free, STACK 316 B / 314 B
usable); `31_title_music` (step 28) totals 37 370 B code + 1 972 B data
ending `$A22E` (51 B free); `27_cpu_ai_budget` (step 22) ends at `$A205`
(92 B free, STACK 216 B / 214 B usable), frame-budget (step 25) at `$A1ED`
(116 B free), and key-edge (step 26) at `$A1C3` (158 B free). The same run
executed 50 engine tests + 4 UI text tests + the 1,500-case rules and
401-case AI differentials; `28_frame_budget` measured worst 17,952 cycles
(min 491), `29_key_edge_redraw` passed, `27_cpu_ai_budget` measured 960,731
cycles (~48.9 PAL frames, <= 982,800), and `30_wide_meld`/`31_title_music`
passed.

0.1.32 splits the UI into per-screen modules (small `ui.c`
dispatcher/shared state, `ui_art.c`, `ui_title.c`, `ui_game.c` +
`ui_game_render.c`, `ui_help.c`, `ui_menu.c`, `ui_settings.c`, `ui_hof.c`,
`ui_diag.c`, `ui_over.c`, interfaces in `ui_internal.h`) and moves bounded
string copy/truncation into `src/game/text.c`; undo eligibility/dispatch are
engine functions (`game_undo_kind()`, `game_undo()`). Host tests include the
new `undo_dispatch_engine_rules` (50 engine + 4 UI text, rules 1,500/0, AI
401/0). Moving code shifted IEC phase, so `iec_writeb()` now uses `delay(15)`
after `wait_line(DATAIN,1)`; the save-validator card-id range checks were
made wrap-safe so `NO_CARD` is accepted and `08_saved_game` actually reloads
the saved game (screenshot changes from the old error title to the loaded
game screen). Production map: code 37 120 B, data 1 988 B, BSS 0 B, 683 B
stack (318 B STACK `$A261–$A39F` / 316 B usable, 365 B static frames
including 224 B `dp_solve` 14 × 16 B frames, empty `sstack` marker), 285 B
free before the stack at `$A261`; PRG 51 201 B. Tightest scripted build
(`30_wide_meld`, step 27) totals 37 395 B code + 1 988 B data + 0 B BSS
ending `$A257` (10 B free, STACK 316 B / 314 B usable); `31_title_music`
(step 28) totals 37 376 B code + 2 004 B data ending `$A254` (13 B free);
`27_cpu_ai_budget` (step 22) ends at `$A22B` (54 B free, STACK 216 B / 214 B
usable), frame-budget (step 25) at `$A213` (78 B free), and key-edge (step
26) at `$A1E9` (120 B free). The same run executed 50 engine tests + 4 UI
text tests + the 1,500-case rules and 401-case AI differentials;
`28_frame_budget` measured worst 17,976 cycles (min 491),
`29_key_edge_redraw` passed, `27_cpu_ai_budget` measured 968,188 cycles
(~49.3 PAL frames, <= 982,800), and `30_wide_meld`/`31_title_music` passed.
0.1.31 restarts the BAL8TRO title music: `ui_init()` no
longer starts music before `ui_enter_title()`; `ui_enter_title()` itself
calls `music_start()`, which resets the player and honours `snd_music_on`.
Returning to the title after a finished game (where `ui_enter_over()` calls
`music_stop()`) or from the pause menu now resumes the theme when MUSIC is ON
and stays silent when MUSIC is OFF. VICE scenario `31_title_music` (step 28)
covers both paths. The startup-call move shifted instruction timing enough to
expose a missing listener-release settle gap in `iec_writeb()` (the 1541
handshake in `06_settings`/`26_cfg_coalesce` failed intermittently by phase);
`delay(10)` after `wait_line(DATAIN,1)` replaces `delay(5)` and makes both
deterministic with unchanged code size. The production map is unchanged (code
37 164 B, data 1 988 B, BSS 0 B, 683 B stack, 241 B free before `$A261`; PRG
51 201 B) and the step-28 scripted build ends at `$A223` with 62 B free.
0.1.30 clamps
wide-meld rendering: `layout_melds()` caps each
meld's packed width at `MELD_AREA_W` (29 cells), `card_draw_front()` rejects
columns past `clipR`, and `draw_meld_hdr()` appends `+` when a meld is
clipped. A legal 14-card run (13 natural + joker, the maximum accepted run)
keeps its last card inside columns 37–39 instead of wrapping column 40 into
column 0 of the next row. VICE scenario `30_wide_meld` (step 27) sentinels the
stock-column screen/bitmap cells a wrap would hit during an isolated meld
repaint, blanks on spillover, then repaints the full screen for a non-blank
screenshot; host test `rules_fourteen_card_run` pins legality, the
duplicate-Ace joker rep, 15-card rejection and reachability through
`game_add_to_meld()`. Production map: code 37 164 B, data 1 988 B, BSS 0 B,
683 B stack (318 B STACK / 316 B usable, 365 B static frames including 224 B
`dp_solve` 14 × 16 B frames, empty `sstack` marker), 241 B free before the
stack at `$A261`; `bss_ai` 5 189 B (`ro_gap_ai` 152 B + `bss_ai` section to
`$B9F8`, 8 B before `mus_r1`), `bss_high` 1 427 B (`ro_gap_hi` 103 B +
`bss_high` to `$C617`, 11 B before `mus_r2`), `ro_gap_low` 15 B,
`ro_gap_mid` 29 B; PRG 51 201 B. Tightest scripted build
(`27_cpu_ai_budget`, step 22) totals 37 382 B code, 2 001 B data, 0 B BSS
ending `$A257`, 10 B free (STACK 216 B / 214 B usable); frame-budget/key-edge
hooks end at `$A1E3`/`$A1B8` with 126/169 B free (STACK 316 B / 314 B usable),
and the wide-meld step-27 hook ends at `$A230` with 49 B free. The same run
executed 49 engine tests + 4 UI text tests + the 1,500-case rules and
401-case AI differentials; `28_frame_budget` measured worst 17,947 cycles
(min 492), `29_key_edge_redraw` passed, and `27_cpu_ai_budget` measured
960,234 cycles (~48.9 PAL frames, <= 982,800). 0.1.29 bounded rendering and
decoupled input: gameplay uses
the 16-flag `g_dirty`/`g_dirty2` scheduler painting one bounded component per
PAL frame (2-row felt bands, split meld clear, one meld card per frame,
2-column hand bands, split action/status bars, incremental meld flash, split
table-highlight redraw), pre-shifted card cell tables + shared `expand_nibble`,
a diag input-matrix cache, and removal of `gfx_clear()` from shipped
navigation/code. The raster IRQ latches input each 50 Hz tick into
`input_irq_events`; `input_poll()` drains it under `SEI`/`CLI` and the main
loop skips polling while `ui_busy()`. VICE scenarios `28_frame_budget`
(worst single scheduler job 17,869 cycles <= 19,656 over 75 jobs) and
`29_key_edge_redraw` (hardware joystick edge during the 75-job heavy redraw)
cover the frame bound and key-edge survival; `27_cpu_ai_budget` still passes
at 959,914 cycles (~48.8 PAL frames, <= 982,800). The rules differential
remains 1,500/0 after the compact set/run organiser rewrite, the AI fixture
401/0, host tests 48 engine + 4 UI text, and all scripted builds compile and
pass `check_map.py`. Production map: code 37 150 B, data 1 988 B, BSS 0 B,
683 B stack (318 B STACK / 316 B usable, 365 B static frames including 224 B
`dp_solve` 14 × 16 B frames, empty `sstack` marker), 255 B free before the
stack at `$A261`; `bss_ai` 5 189 B (`ro_gap_ai` 152 B + `bss_ai` section to
`$B9F8`, 8 B before `mus_r1`), `bss_high` 1 427 B (`ro_gap_hi` 103 B +
`bss_high` to `$C617`, 11 B before `mus_r2`), `ro_gap_low` 15 B,
`ro_gap_mid` 29 B; PRG 51 201 B. Tightest scripted build
(`27_cpu_ai_budget`, step 22) totals 37 368 B code, 2 001 B data, 0 B BSS
ending `$A249`, 24 B free (STACK 216 B / 214 B usable); frame-budget/key-edge
hooks end at `$A1D1`/`$A1AA` with 144/183 B free (STACK 316 B / 314 B usable).
The same run executed 48 engine tests + 4 UI text tests + the 1,500-case
rules and 401-case AI differentials. 0.1.28 bounds the CPU AI's single-frame
cost: direct rank/suit candidate generation without duplicate joker-run masks,
difficulty-aware candidate caps (Easy 64, Normal 160, Hard 392), a
direct-mapped packed 512-entry DP memo, 16 B padded iterative DP frames, a
3,200-unit per-turn work budget with `ai_work_used`/`ai_budget_hits`/
`ai_cand_limit` diagnostics and a legal-discard fallback, and a per-turn Hard
`fits_on_table` cache in `pick_best_discard()`. `rules_organize()` and the UI
diagnostic/result strings were compacted for headroom; host test binaries now
depend on `src/**/*.h` as well as `.c` files. The 48th engine test
(`ai_work_budget_and_difficulty_pruning`, including the highest-work external
2,822-case position) and VICE scenario `27_cpu_ai_budget` cover the fallback,
diagnostics and 50-frame (982,800-cycle) ceiling; the measured worst-case hook
took 859,999 cycles in 0.1.28 (~43.8 PAL frames). Production map (0.1.28):
code 37 084 B, data 2 028 B, BSS 2 B,
704 B stack (331 B STACK / 329 B usable, 365 B static frames including 224 B
`dp_solve` 14 × 16 B frames, 8 B `sstack`), 258 B free before the stack;
`bss_ai` 5 347 B ending `$B9FE` (2 B free before `mus_r1`), `bss_high`
1 538 B ending `$C61F`; PRG 51 201 B. Tightest scripted build (0.1.28)
(`27_cpu_ai_budget`, step 22) totals 37 319 B code, 2 041 B data, 2 B BSS
ending `$A242`, 10 B free before the stack (STACK 233 B / 231 B usable);
`11_meld_open`/`12_meld_add` total 37 255 B code, 2 087 B data, 2 B BSS
ending `$A230` with 28 B free; `19_cpu_ai_hard` is 37 413 B code, 1 926 B
data, 2 B BSS with 31 B free. 0.1.27 stores the Jolly Card identity
in `bottom` and undoes it by id (with sorting disabled during the Jolly turn), checks hand
capacity before drawing, bounds joker swaps with `MAX_SWAPS` (4), makes
`game_cancel_turn_melds()` preflight hand capacity and return
`RES_ERR_TABLE_FULL` instead of dropping cards, keeps the discard-take
requirement across a non-undone swap/cancel, deduplicates repeated UI strings
and compacts scripted hooks/streams to stay within the memory map. Production
map: code 37 221 B, data 1 914 B, BSS 2 B, 704 B stack (289 B STACK / 287 B
usable, 407 B static frames, 8 B `sstack`), 235 B free before the stack;
tightest scripted build (`11_meld_open`/`12_meld_add`) 37 390 B code, 1 973 B
data, 2 B BSS with 7 B before the stack (`19_cpu_ai_hard`: 37 413 B code,
1 926 B data, 2 B BSS, 31 B free). The same run executed 47 engine tests + 4
UI text tests + the 1,500-case rules and 401-case AI differentials. 0.1.26
made the memory regions physically disjoint
(`ro_gap_low` at `$A50C–$A51B`, `bss_ai` region `$A51B–$BA00`, `ro_gap_mid`
at `$C000–$C01D`, `bss_high` region `$C01D–$C622`, separate music regions),
added `tools/check_map.py` to every production and scripted build (layout
bounds/overlaps, music bounds, assembly-parsed dynamic stack worst path plus
IRQ path, rejection of recursive call cycles, 16 B minimum dynamic margin),
converted `dp_solve()` to an iterative DFS with a fixed 154 B static frame
array (no dynamic stack growth; old recursive path 342 B vs 333 B usable
STACK) and added C64 `GameState`/`SaveHeader`/save/`ai_ram` static
assertions. Production map: code 37 330 B, data 1 776 B, BSS 2 B, 704 B stack
(289 B STACK / 287 B usable, 407 B static frames, 8 B `sstack`), 264 B free
before the stack; largest scripted hook 37 566 B code, 1 788 B data, 2 B BSS
with 16 B before the stack. The same run executed 46 engine tests + 4 UI text
tests + the 1,500-case rules and 401-case AI differentials. 0.1.25 bounded
every IEC wait with short ATN-acknowledge
and per-bit timeouts plus `iec_init()` bus resets, added music IRQ windows on
the read path and DOS error-channel verification (`iec_disk_status_ok()`),
coalesced settings writes behind a dirty flag flushed on idle/screen exit
with visible saving/failure status, compacted the AI memo/candidate memory to
move the `main`/`bss_ai` boundary to `$A50C`, and added the no-drive,
read-wedge, disk-fail/full, DOS-status and write-coalescing VICE scenarios
(35 checks). The same run executed 46 engine tests + 4 UI text
tests + the 1,500-case rules and 401-case AI differentials. 0.1.24 fixed
`raw_scan()` to read joystick port 2 from
CIA1 PRA (`$DC00`) with PA0–PA4 in input mode (`DDRA=$E0`), masked active
`$DC01` row lines out of the keyboard columns to prevent ghost hotkeys, added
the `20_joystick_port2` real-line-level VICE scenario (29/29 checks) and
updated the diagnostic label; `make test` ran 46 engine tests + 4 UI text
tests + the 1,500-case rules and 401-case AI differentials. 0.1.23 moved full save validation into the shared engine
(`game_state_valid`/`game_state_restore`), made `storage_load_game()` stage,
validate and copy transactionally, added the 46th-engine-test save corpus,
packed small read-only tables into the `ro_gap_low`/`ro_gap_mid` gaps and
compacted test-only scripted sequences so all VICE builds fit; `make test`
ran 46 engine tests + 4 UI text tests + the 1,500-case rules and 401-case AI
differentials and the full background-VICE suite passed 28/28. 0.1.22 replaced the unbounded UI string helper with the
48-byte `TextBuf` builder, bounded `card_name()` calls, removed all `cn[6]`
locals and added the ASan/UBSan `ui_text_tests`; `make test` ran 44 engine
tests + 4 UI text tests + the 1,500-case rules and 401-case AI differentials
and the full background-VICE suite passed 28/28. 0.1.21 made
`game_attempt_discard()` transactional and added
`failed_discard_is_transactional`, then ran the 44 host tests, the
1,500-case rules differential and 401-case AI differential suites (0
failures) and the full background-VICE scripted suite (28/28 checks, 0
failures). 0.1.20 fixed meld-all/add-all empty-hand wins and added
`meld_all_and_empty_hand_wins`, then ran the 43 host tests, the 1,500-case
rules differential and 401-case AI differential suites (0 failures) and the
full background-VICE scripted suite (28/28 checks, 0 failures). 0.1.19 added
scenario filtering, `SKIP_SLOW=1` and hash-keyed scripted PRG caching, then
re-ran the 42 host tests and the full scripted suite (28/28) plus a warm
no-change full rerun (~130 s, all 18 scripted PRG mtimes unchanged). 0.1.18
re-ran the full suite after the discard-take + joker-swap fix. 0.1.17 added
the 13-card round-3 CPU AI regression (`19_cpu_ai_hard`) and refreshed the
gameplay screenshots in `docs/screenshots/`. 0.1.16 captured SID write
streams and verified the exact BAL8TRO soundtrack (see below); earlier runs
also checked title, selection, `X` discard, persisted high scores and
`make d64` preservation.

### SID write-stream verification (BAL8TRO, SFX overlay, toggles, disk I/O)

VICE's SID write dump (`-sounddev dump -soundarg <logfile> -soundwarpmode 1
-soundrate 44100`, **without** `-soundchannels`, which is rejected by VICE)
records every SID register write with its cycle delta. The resulting 25-write
snapshot bursts (registers 0–24 in order within one handler) were parsed with
a small Python script for these checks:

* **Exact music data/player vs `bal8tro.prg`**: the 3,921-byte `$B000–$BF50`
  block was extracted to `tools/music/bal8tro_music.bin`. Long captures of
  `bal8tro.prg` and `build/zoliky64.prg` produced 12,558 matching 50 Hz
  25-register snapshot bursts — **byte-for-byte identical, 0 mismatches**.
  Average cadence is 19,656 cycles/frame (PAL 50 Hz); the song loops every
  **5,880 frames (~117.31 s)** after a 205-frame lead-in, with an exact
  periodic repeat in both captures.
* **SFX overlay**: a gameplay capture (step 8: new game → draw → select →
  discard → CPU turn) has 1,277 music bursts at cadence min 17,791 / max
  21,519 / average 19,655.995 cycles (no large gaps) plus 125 extra writes
  to voice-3 registers 14–20 from SFX; the music snapshot continues and voice
  3 returns to the music state without stuck gates.
* **MUSIC OFF/ON**: step 19 capture shows music snapshot bursts stop
  (music voices gated/frequency zeroed, filter zeroed, volume `$0F`, SFX
  still audible on voice 3), stay silent through the OFF period, then restart
  from `music_reset_player()`’s initial state and match the reference prefix
  for 2,525 consecutive frames; the final SID registers equal the last
  snapshot.
* **Disk I/O continuity**: step 18 (`storage_save_settings()` writing
  `ZOLIKY.CFG`) with the interrupt-friendly IEC layer has **no snapshot gap
  > 25,000 cycles**, cadence min 18,103 / max 21,227 / average 19,656.00
  cycles over 928 frames (0 missed frames). Stock KERNAL file calls, by
  contrast, showed multi-frame SID-write gaps (tens to hundreds of frames)
  because their long drive waits hold `SEI`. The scripted `17_sound_irq_io`
  test asserts at least 64 ticks during that disk write so this cannot regress
  silently.

Step 13 also contains an invalid-meld attempt (selecting 2♦, 3♠, 4♠ and
pressing M, frozen at frame 80 in the `shots` output list below) that shows
the red `INVALID MELD - CHECK CARDS` message, and step 4 exercises the pause
menu, save, quit, continue and load paths.

### Additional manual/exploratory runs done during development

* Long autoplay runs (step 10: draw, discard, 200-frame cycle) reached round
  34 with `CPU ... OPENED`, a 1-meld table and the CPU flashing its new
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

## 5. What is not covered by automation

* Real Commodore 64 Ultimate hardware, a physical DB9 joystick/MouSTer and
  real-Xbox-dongle testing were not possible in this environment; the input
  path is verified in VICE through the joyport I/O simulation scenario
  `20_joystick_port2` and the input diagnostic screen, and the controller
  findings are documented in
  [CONTROLLER_COMPATIBILITY.md](CONTROLLER_COMPATIBILITY.md).
* Audio quality is not judged by listening or spectral/audio-file analysis;
  verification is register-level: the BAL8TRO SID write stream is compared
  against the reference capture, the SFX overlay/toggles are inspected in SID
  write logs, and the scripted `17_sound_irq_io` check asserts continuous
  ticks during disk I/O. The long SID-dump captures are offline verification,
  not part of the regular `make vice-test` run (which uses `-sounddev dummy`).
* Long multi-game stability beyond the 400 M-cycle autoplay runs, the
  120-game host simulation and the one-off differential audit above is not
  fuzzed in `make test`.

## 6. Reproducing the results

```sh
make            # build/zoliky64.prg via tools/oscar64-src/bin/oscar64
make d64        # build/zoliky64.d64 (ZOLIKY64.PRG + room for ZOLIKY.CFG/.SAV)
make test       # map/parity checks + 50 engine + 4 ASan UI text + 1,500 rules + 401 AI cases
make vice-test  # 48 scripted VICE checks (needs x64sc + c1541)
make vice-test VICE_FILTER=02_human_turn   # one matching scripted scenario
SKIP_SLOW=1 make vice-test                 # skip >50M-cycle scenarios
make shots      # same scenarios, keeps screenshots in build/shots/
make run        # interactive VICE (x64sc) with the production PRG
```

Scripted PRGs are cached under `build/vice/` keyed by a hash of the game
sources/headers, `script_main.c` and the scenario flags, so unchanged re-runs
skip all rebuilds. `X64SC=x64` uses VICE's faster non-cycle-exact emulator for
iteration (frame-exact freezes may shift; screenshot checks only assert
non-blank size). Keep True Drive Emulation enabled for the IEC disk tests.
