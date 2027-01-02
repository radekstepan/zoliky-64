# Testing

Nine layers of automated checks cover the rules, the AI, the memory layout,
production-vs-scripted build parity, fast C property testing, fast full-game
battle testing and the actual C64 binary:

| Layer | Command | What it proves |
|---|---|---|
| Map / stack layout check | every `make` and scripted build (`tools/check_map.py <map> <asm>`; also `make check-map`) | disjoint regions and exact music/bss bounds, packed `ro_gap_ai`/`ro_gap_hi` and the `ai_code` section inside their regions, 240 B / 163 B free before the stack in production/tightest scripted build, 683 B soft stack (>= 683 B), worst dynamic stack path + 16 B margin fits the usable STACK section (production 236 B usable, 0 B worst), no recursive call cycles, all music sections stay inside `$BA00–$BFFF`, `$C622–$CBFF`, `$CC00–$CFFF`, and the IEC timing placement (`wait_line_t` on one 6502 page, `iec_writeb` 64-byte aligned) when the IEC layer is linked |
| Production/scripted parity check | `make test` (`tools/check_parity.py`; also `make check-parity`) | `src/main.c` and `tests/vice/script_main.c` declare identical 8 regions (bounds and section sets), the same 683 B soft stack and zero heap, matching the `tools/check_map.py` expectations; the scripted source list (25 shared sources plus script main) and `-tm=c64 -Os -Oo -Oz -xz` flags match the production Makefile |
| Host unit/integration tests | `make test` (runs `build/host_tests`) | 62 tests: rules engine (including stale joker recomputation, high-ace run ordering, pinned-joker addition rejection and the CPU lay-off keeping a two-joker set unchanged), turn actions, Joker hunt, Jolly Hand, CPU split turn, complete meld generation, Hard lay-offs/discard pickup/Jolly/swap obligations, work-budget fallback/difficulty caps, 120 random full games with full-state and canonical-meld invariants, save-state validation/restore corpus |
| Core logic property tests (fast C, ASan/UBSan) | `make core-test`; also in `make test` (`build/core_tests`) | 6 deterministic exhaustive/fuzz C tests in <1 s: 3,796 valid runs, 377 valid sets, every valid one-card transition (including set↔run reinterpretation), stale joker rep injection, random multi-step meld fuzzing, crafted CPU lay-off keeping pinned jokers, exhaustive pinned-joker addition checks (971 allowed / 219,210 rejected), the reported `8,9,10,J + ghost Q` / add `6` regression and >4-joker rejection — 224,441 checks / 133,738 organiser calls, no UI or VICE |
| Fast AI battle suite | `make ai-battle`; 200-game smoke in `make test` (`build/ai_battle`) | full games through the real engine/CPU pacing, checking card conservation, `game_state_valid()`, canonical joker representations/displayed points on every table meld and every action return code; reports wins, stalls, invariant/engine errors, pickups, Jollys, swaps, average/max rounds and work-budget usage; supports `--games`, `--cpu`/`--human hard|medium|easy`, `--seed` |
| UI string tests (ASan/UBSan) | `make test` (runs `build/ui_text_tests`) | bounded 48-byte `TextBuf` truncation, `text_copy()`/`text_trunc()`, `card_name()` for all 108 cards × 256 joker rep bytes and capacities 1–8, all six card-name caller shapes, max-length diagnostic strings |
| Differential rules test | `make test` (runs `build/diff_rules tests/host/data/rules_cases.txt`) | C meld validation and organisation match the original zoliky-95 TypeScript engine on 1,500 exported melds (25 organiser expectations intentionally corrected: 20 stale-rep/multi-joker placement to canonical C output and 5 invalid-meld conflict-clearing cases to the untouched C output) |
| AI baseline regression | `make test` (runs `build/diff_ai tests/host/data/ai_cases.txt`) | on 401 exported zoliky-95 positions (table melds normalized with `rules_organize()` first because the legacy fixtures often omit joker reps) the Hard engine produces legal unique melds/lay-offs/swaps/discards, opens whenever the old AI opened and removes at least as many cards (0 legal/card/opening regressions; 213 positions play more cards) |
| Scripted VICE integration suite | `make vice-test` (`tests/vice/run_scenarios.sh test`) | the real C64 `.PRG` boots, renders, accepts input, melds, swaps jokers, pauses/resumes, saves settings, writes high scores and saves/loads games from a D64, including 50 Hz sound IRQ ticks during disk I/O, a MUSIC OFF/ON round-trip, title music restarting after a finished game (and staying silent with MUSIC OFF), real port-2 joystick line levels through VICE joyport I/O simulation, absent-drive fast boot, mid-read wedge recovery, DOS status-channel and failed-write UI checks, settings-write coalescing, a worst-case Hard CPU AI turn capped at 150 PAL frames by the work budget, a worst-case 57-job dirty-render pass under one 19,656-cycle PAL frame, a hardware joystick edge surviving that heaviest redraw, a 14-card run clipped inside the meld area with no spillover, real-input meld-all win over, background-save UI responsiveness, 4-job hand-wrap redraw, meld-focus one-job border-only recolour without card-face repaint, title-menu/menu/help/settings/over old/new-only redraw traces, the new-game slide/stock/card intro trace, full-width animated falling win-confetti sprite updates (X/MSB checks), adding a card that takes a table joker's represented place during the unopened opening turn returning the joker with its must-meld obligation, real-input colour-alternating hand sorting, ghost table-joker suit-pip rendering for all four represented suits, focus-card selection toggles that recolour only the outline/mark without repainting the card face, selecting a fitting card and pressing Up from the action bar jumps table focus to the first accepting meld (skipping a non-matching set), the top-right `ROUND` counter repainting 1→2→3 across real CPU discards, hand → action bar → table meld-only navigation that never focuses stock, pile or Jolly Card and stays on the action bar when no melds exist, and transactional invalid-save rejection with a 1,180 B save file |

`make shots` runs the same VICE scenarios and keeps named 640×400 screenshots
in `build/shots/`.

## 1. Host tests (`tests/host/test_engine.c`)

Compiled with the system C99 compiler against the exact `src/game/*.c` sources
used by the C64 build (C64 pragmas are ignored by clang; includes `text.c`).
**62 engine tests**:

* `rules_runs`, `rules_sets`, `rules_jokers` – run/set validation, ace high and
  low, joker representations, organisation of melds;
* `hand_sort_alternates_suit_colors` – joker-first ordering, alternating
  red/black suit blocks
  (H-S-D-C with all suits, H-C-D without spades, S-H-C without diamonds),
  canonical order for same-colour pairs and stability for duplicate/joker
  cards;
* `rules_organize_stale_jokers_and_high_ace` – direct `rules_organize()` on
  `4♣ 5♣` plus two jokers that still claim `5♥`/`5♦` reinterprets the meld as
  a clubs run and recomputes the joker reps (`3♣(joker),4♣,5♣,6♣(joker)`);
  a stale ace claim on `3♥ 4♥ + joker` is recomputed to `5♥`; the engine
  rejection path for adding `4♣` to a table set of `5♣` plus two pinned
  jokers leaves the canonical set untouched; and a high run `3..A` stays in
  `3,4,...,K,A` order rather than being reordered ace-low with the Ace first;
* `run_joker_pin_blocks_shifted_add` – canonical run `8,9,10,J` + ghost `Q`
  rejects adding `6` (which would only fit by moving the ghost to `7`), while
  `game_find_add_meld()`/`game_add_to_meld()` accept `7` or `6+7` and keep the
  ghost `Q` pinned;
* `cpu_layoff_keeps_set_jokers` – crafted opened CPU turn with a table set
  `5♣ + 2 jokers` and `4♣` in hand: the Hard lay-off cannot reinterpret the
  set because both table jokers are pinned, so the set stays untouched and
  the CPU plans to discard `4♣`;
* `rules_fourteen_card_run` – pins zoliky-95 parity for the longest run: 13
  natural hearts (2..A) + joker is a valid 86-point run organized with the
  joker at the end as a duplicate ace (`rep` = ace of hearts); 13 naturals + 2
  jokers (15 cards) is rejected; `game_add_to_meld()` extends a 13-card table
  run with the joker to 14 cards;
* `deck_and_init` – 108-card deck, deal sizes, Joker hunt, Jolly Card;
* `opening_under_36`, `opening_without_pure_run`, `opening_success_and_win`,
  `opening_then_add_same_turn` – the 36-point + pure-run opening rule;
* `meld_add_and_validation`, `find_add_meld_focus_target`, `joker_swaps`,
  `add_returns_replaced_joker`, `win_conditions`, `jolly_hand`,
  `draw_and_discard_pile`, `deck_reshuffle_when_empty`;
* `add_returns_replaced_joker` – adding the natural card represented by a
  table joker (8♥-9♥-joker(10♥) during an unopened opening-met turn, and an
  opened single-card add) returns the joker to hand with the same-turn
  obligation, replacing the table slot rather than shifting the joker to J;
  discarding another card is rejected with `RES_ERR_MUST_MELD_JOKER`, discarding
  the joker is rejected with `RES_ERR_CANNOT_DISCARD_JOKER`, melding the joker
  clears the obligation, and a 3-card set still keeps its joker as the fourth
  suit when the matching card is added;
* `find_add_meld_focus_target` – `game_find_add_meld()` returns the first
  table meld that can accept the card (7♥ fits both a 4-5-6♥ run and an
  8-9-10♥ run, so meld 1 wins; 2♥ completes a 2♠-2♦-2♣ set; 7♠ fits none),
  accepts a completing card into a joker-filled run, skips old melds for an
  unopened player while honouring created-this-turn melds (and finds the old
  meld again once opened), skips a full 16-card meld without reading/writing
  past its cards, and leaves the `GameState` bit-identical;
* `cancel_addition_restores_joker_rep` – during an unopened opening turn (with
  a pure `9C-10C-JC-QC-KC` opening run on the table), adding the matching `4C`
  to a table set `4H 4D joker(4C)` completes the 3-card set and moves the
  joker to the missing `4S`; `game_undo()` / `game_cancel_turn_melds()` must
  rebuild the remaining `4H 4D + joker` from natural cards and restore the
  original `4C` claim (not keep the stale `4S` or drop the returned cards);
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
* `ai_complete_meld_generation`, `ai_hard_layoffs_win`,
  `ai_hard_takes_useful_discard`, `ai_hard_takes_jolly_win`,
  `ai_swap_planning_and_obligations` – complete generation (duplicate-rank
  runs, ace-low with other suit cards, two-joker sets, joker-extended runs),
  Hard lay-offs winning via engine application, useful top-discard pickup and
  unusable-discard refusal, CPU Jolly win and refusal without a pure run,
  useful swap with no duplicate cards/joker-use obligation and no useless
  swap;
* `ai_work_budget_and_difficulty_pruning` – a 13-card four-joker Hard hand
  trips the 3,200-unit budget and still produces a legal discard while
  `ai_budget_hits > 0`, `ai_work_used >= AI_WORK_LIMIT` and
  `ai_cand_limit == 392`; the old hardest external fixture position (case
  2698) now solves 4 melds within budget with 0 hits and a legal discard; a
  normal Hard hand resets the counters and stays under budget with 0 hits,
  and Easy/Medium use the 64/160 candidate caps with legal discards;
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

Latest run: `62 tests, 0 failures` (`sim: H=44 C=76 stalls=0 errors=0
max_melds=7 max_meld_len=7 max_round=178`).

### 1b. Core logic property tests (`tests/host/test_core.c`)

Run directly with `make core-test` (under 1 s, no UI or VICE; also part of
`make test`):

* `exhaustive_runs` – all 3,796 valid single-suit runs over every rank mask
  and 0–4 jokers: canonical order/reps, reversed input, re-organizing,
  stale-rep injection and every valid natural-card/joker transition;
* `exhaustive_sets` – all 377 valid sets: canonical suits/reps, reversed
  input, every possible stale joker `rep` byte 0–51/NO_REP and every valid
  one-card transition (including set→run reinterpretation);
* `random_meld_fuzz` – deterministic ordered/stale-rep fuzz over valid runs
  and sets with random valid additions;
* `cpu_layoff_keeps_jokers` – crafted CPU table set with two pinned jokers:
  `4C` in hand is not laid off, the set stays canonical and the CPU plans to
  discard `4C`;
* `joker_pinned_additions` – every canonical run and set with every natural or
  joker addition checked against `rules_validate_fixed()`: 971 allowed
  additions all stay canonical and preserve pinned joker reps; 219,210
  rejected additions include multi-joker melds, mixed pinned/unpinned jokers,
  long ambiguous ace runs and the reported `8,9,10,J + ghost Q / add 6` case;
* `overfull_jokers_rejected` – more than the deck's four jokers is rejected
  without overflowing the organiser;
* all checked through `tests/host/meld_invariants.h` (`meld_canonical` and
  `meld_preserves_jokers`): valid meld, canonical order, exact joker
  suit/rank at each displayed position, natural reps clear, set suit
  uniqueness/order, displayed card value sum equal to
  `rules_validate().points`, and no existing table joker rep moved by an
  accepted addition. Built/run under ASan/UBSan
  by the Makefile; the same invariant now runs on every table
  meld in `ai_battle.c` and `full_random_games` (`full_state_invariants`).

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
`35_settings_redraw`, `36_over_redraw` and `34_hand_wrap_frames`; top-bar
round counter stuck at `ROUND 1` → VICE `49_round_counter`; table focus
navigating through stock/pile/Jolly → host `table_nav_visits_melds_only`
(the 0.1.56 retirement of VICE `50_meld_nav`).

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

Twenty-five exported cases have intentionally corrected `OUT` lines: 20
stale joker representations or non-canonical multi-joker end placements
corrected to the canonical C organiser result (11 set-joker rank/suit, 4
run-joker stale-rep and 5 multi-joker end-placement cases), plus 5 invalid
melds whose legacy output cleared conflicting joker reps (the C organiser now
returns invalid melds untouched); the other 1,475 cases retain the zoliky-95
expected bytes.

Result: `cases=1500 val_mismatch=0 org_mismatch=0`.

Regenerate the fixture with the sibling checkout (`npx`/`tsx` required):

```sh
ZOLIKY95_DIR=../zoliky-95 npx tsx tools/export_rules_cases.ts tests/host/data/rules_cases.txt
```

## 3. AI baseline regression and battle testing

The Hard AI engine intentionally goes beyond the original zoliky-95 AI:
complete set/run generation, a bounded beam planner, useful discard pickups,
Jolly Hand planning, safe joker swaps, lay-offs and an improved discard
heuristic. The 401-case exported zoliky-95 fixture (`tests/host/data/ai_cases.txt`,
produced by `tools/export_ai_cases.ts`) is therefore retained as a **legality
and baseline-dominance** regression in `diff_ai.c`, not as an exact-output
comparison. Because most legacy fixture table jokers omit their `rep`, the
harness normalizes each table meld with `rules_organize()` when loading (as
the real game does) and validates lay-offs through `rules_validate_fixed()`
before organizing, matching the engine's pinned-joker rule. For every
position the harness validates:

* every new meld is a valid, disjoint hand selection;
* every lay-off targets a valid table/new meld and leaves the meld valid with
  unique cards;
* a chosen joker swap is legal, and the acquired joker is actually used by the
  plan (never left in hand or discarded);
* the discard is a legal remaining hand card (or the hand is empty);
* an unopened plan that plays melds satisfies 36+ points and a pure run; and
* the plan removes at least as many cards as the old TypeScript melds and
  opens whenever the old plan opened.

Current `make test` output:

`cases=401 legal_failures=0 card_regressions=0 open_regressions=0
more_cards=213 same_cards=188 lower_points=1`

The one tied-card-count position has lower points, which does not affect
rounds or opening. Regenerating the fixture needs the sibling zoliky-95
project (`npx tsx tools/export_ai_cases.ts`).

### Fast full-game battle suite (`tests/host/ai_battle.c`)

`make ai-battle` (or `BATTLE_GAMES=10000 make ai-battle`, and a 200-game
smoke run in `make test`) plays complete seeded games through the real engine:

* the CPU seat uses `game_cpu_draw`/`game_cpu_think`/`game_cpu_discard`;
* the human seat uses `ai_cpu_draw_choice`/`ai_cpu_move` through the public
  human `game_attempt_*`/`game_add_to_meld` API and sorts the human hand like
  the UI permits;
* after every action it checks all 108 cards appear exactly once, every
  `GameState` scalar/zone limit and every table meld, and calls
  `game_state_valid()` (the save validator) to catch corruption;
* it reports wins, stalls, invariant/engine errors, average/max rounds,
  discard pickups, Jolly takes, swaps, max/avg AI work and budget trips.

Options: `--games N`, `--cpu hard|medium|easy`, `--human hard|medium|easy`,
`--seed N`. Verified externally with **10,000 Hard-vs-Hard games** (seed 1):
0 stalls, 0 invariant errors, 0 engine errors, 94,352 CPU turns, 6,636 CPU
discard pickups, 165 CPU Jolly takes, 687 CPU swaps, average 10.0 rounds, max
40 rounds, max 3,201 work units, 74 budget turns (0.08% of CPU turns).
Difficulty matchups over 1,000 games each: Hard CPU vs Normal human
718–282, Normal CPU vs Hard human 214–786, Hard CPU vs Easy human 943–57,
Easy CPU vs Hard human 33–967. The harness also exposed and led to fixing two
real weaknesses before integration: unopened hands could loop forever
hoarding duplicate cards (now duplicate-penalised/rank-presence scoring), and
unopened lay-offs could reduce a new meld's points or destroy its pure run
(now rejected by `can_add_to_meld()`).

## 4. Scripted VICE integration suite

### How it works

* `tests/vice/script_main.c` is a test-only `main()` around the real UI,
  engine and C64 layers (same sources, same memory layout and build flags as
  the production build: `-Os -Oo -Oz -xz`; both use the disjoint region
  declarations: `main` `$0880–$A50C`, `ro_gap_low` `$A50C–$A51B`,
  `ro_gap_ai`/`bss_ai`/`ai_code` `$A51B–$BA00` with `ai_code` ending `$B9CA`
  in production and most scripted builds (`$B9D2` in `17_sound_irq_io` /
  `31_title_music`), `mus_r1`
  `$BA00–$C000`, `ro_gap_mid` `$C000–$C01D`,
  `ro_gap_hi`/`bss_high` `$C01D–$C622` with actual `bss_high` ending `$C61F`,
  `mus_r2` `$C622–$CC00`, `mus_boot` `$CC00–$D000`). `make test` also runs
  `tools/check_parity.py`, which parses the `#pragma` region/stack/heap
  declarations from both `main.c` files and the source lists/flags from the
  Makefile and `build_script.sh` to enforce that these declarations cannot
  drift apart. Production `main` is
  37 086 B code, 1 894 B data, empty `bss` ending at `$A171` with 240 B free
  before the stack, after the fixed 173 B `iec_code` block at `$0880–$092D`;
  the production build uses a 683 B soft stack (238 B STACK section
  `$A261–$A34E` with 236 B usable below the initial SP, 436 B compiler static
  frames `$A34F–$A502` and 9 B `sstack` at `$A503–$A50C`); the beam planner has
  no dynamic stack frames (worst dynamic path 0 B, margin 236 B). Scripted
  builds use the same 683 B soft stack (`$A261–$A50C`) and compact test-only
  hook/script tables; non-wedge scripted builds start with default settings
  and no save (skipping the boot disk probes), while `22_read_wedge` (step 99)
  keeps the full boot probes. The tightest scripted builds by bytes free are
  `38_meld_focus_redraw` (step 33), `22_read_wedge` (step 99) and
  `47_select_toggle` (step 47), totaling 37 163 B / 37 146 B / 37 126 B code,
  1 894 B data and 0 B BSS ending at `$A1BE` / `$A1AD` / `$A199` with 163 B /
  180 B / 200 B free (STACK 286 B / 234 B / 272 B usable);
  `30_wide_meld` (step 27) totals 37 115 B code, 1 894 B data ending at
  `$A18E` with 211 B free (STACK 272 B usable); `49_round_counter` (step 49)
  totals 37 105 B code, 1 894 B data ending at `$A184` with 221 B free
  (STACK 272 B usable); `31_title_music` (step 28) totals 37 075 B code,
  1 910 B data ending at `$A176` with 235 B free (STACK 272 B usable);
  `27_cpu_ai_budget` (step 22) totals 37 005 B code, 1 907 B data ending at
  `$A12D` with 308 B free (STACK 186 B usable); `19_cpu_ai_hard` (step 20)
  totals 37 009 B code, 1 906 B data ending at `$A130` with 305 B free
  (STACK 272 B usable); `17_sound_irq_io` (step 18) totals 36 999 B code,
  1 894 B data ending at `$A11A` with 327 B free (STACK 272 B usable);
  `46_ghost_suit` (step 46) totals 36 968 B code, 1 898 B data ending at
  `$A0FF` with 354 B free (STACK 270 B usable).
  `ai_code` ends at `$B9C9` in production and every scripted build (55 B
  before `mus_r1` at `$BA00`), while `bss_high` ends at `$C61F` (3 B before
  `mus_r2`).
  `tests/vice/build_script.sh` runs `tools/check_map.py <prg>.map <prg>.asm`
  after every compile and deletes the PRG/key on failure; `tools/check_map.py`
  validates the packed `ro_gap_ai`/`ro_gap_hi` sections inside their regions,
  parses `SP` allocations and `JSR` edges from the assembly, rejects
  recursion, adds the raster IRQ handler path to `main`, and requires the
  worst dynamic stack plus a 16 B margin to fit the usable STACK section.
  Static assertions in `src/game/ai.c`, `src/game/engine.c`,
  `src/c64/storage.c`, `src/c64/ui.c` and `src/c64/ui_game.c` pin
  `ai_ram >= sizeof(GameState) + 108`, `sizeof(GameState) == 1173` on C64,
  `sizeof(SaveHeader) == 7`, save size 1 180 B, `sizeof(ai_ram)` scratch
  requirements, `sbuf.data == TEXT_CAP` and the 42 B message buffers.
  The VICE wrapper
  (`tests/vice/x64sc_bg.sh`) disables VICE's random autostart delay and RAM
  init by default so the 50 Hz raster/DOS timing is repeatable like real
  hardware, and shrinks the emulator window to 32x32 off-screen so automated
  runs stay out of the way; callers can override the options.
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
  and enforces `$22-$11 <= 150 × 19,656 = 2,948,400` cycles (measured
  2,718,408 cycles, ~138.3 PAL frames for the 0.1.37+ Hard AI work budget),
  with no drive attached so disk boot timing does not affect the marker
  window.
  `28_frame_budget` (step 25, `-DVICE_HOOKS`, `-drive8type 0`) sets up the
  worst-case game state (13 overlapping hand cards plus a 13-card table run),
  runs all 57 dirty-scheduler jobs between `$CFF0`/`$CFF1` marker stores and
  enforces every component delta at most 19,656 cycles (measured worst 19,297
  cycles, min 379). `29_key_edge_redraw` (step 26, `-DVICE_HOOKS`,
  `-drive8type 0`, VICE joyport I/O) releases port 2 at boot, sets up the same
  heavy state, injects a hardware joystick FIRE edge on the `$CFF0` marker
  store and verifies the raster IRQ-latched edge selects the focused card
  after the 57-frame busy scheduler finishes (failure blanks the screen; the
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
  monitor `trace exec settings_draw_item/settings_draw_status`) requires
  exactly 12 `settings_draw_item` calls and at least 2 `settings_draw_status`
  calls, proving toggles/selection moves repaint only item strips and the
  `STOR_SAVED` transition redraws only the status row.
  `36_over_redraw` (step 11, `-DVICE_HOOKS`, own D64, freeze 400, monitor
  `trace exec over_draw_choice/hline/disk_status_row`) requires
  `over_draw_choice` exactly 3 times (enter + two choice moves), `hline` once
  (one full frame), and `disk_status_row` at least twice (initial row +
  background high-score save completion), with `ZOLIKY.CFG` written — no
  second full win-screen flash. `37_corrupt_save` (step 32, `-DVICE_HOOKS`, own D64, freeze 140)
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
  `18_music_toggle`, `36_over_redraw`, `37_corrupt_save`). `X64SC=x64`
  selects the faster non-cycle-exact emulator
  for iteration; frame-exact freezes may shift, and the screenshot checks only
  assert the screen is rendered (size and colour/ink thresholds, not pixels).
  Every screenshot check goes through `tests/vice/check_shot.py`, which
  decodes the PNG without external modules and rejects a blank/flat frame:
  it requires at least 10,000 bytes, 4 distinct colours and 2 % of pixels
  differing from the dominant colour (VICE still writes a ~6 KB flat PNG for
  a blank or crashed frame). `run_shot()` also retries a blank capture.
  True Drive Emulation must stay enabled: the game
  bit-bangs IEC with its own routines, so virtual-device mode breaks the
  save/settings tests.
  When VICE's occasional blank `-exitscreenshot` forces `run_shot()` to retry,
  the attached D64 image is restored from a pre-run backup so stateful
  scenarios (settings/save/music toggles) always restart from a pristine disk
  instead of toggling a file written by the failed attempt.
* Automated VICE runs go through `tests/vice/x64sc_bg.sh` so the emulator
  never steals focus or pops a window over the desktop. On macOS it wraps
  `x64sc` in a background-only app bundle (`LSBackgroundOnly`) and launches
  it with `open -g -n -W`; on Linux it runs `x64sc` under `xvfb-run` when
  available. The wrapper also passes `-windowwidth 32 -windowheight 32
  -windowxpos -4000 -windowypos -4000` by default: GTK3/VICE 3.10 on macOS
  has only the quartz backend (no broadway), and a hidden or minimised
  window (`open -g -j`, `-minimized`) stops rendering so `-exitscreenshot`
  captures a blank frame, while a tiny off-screen window still renders the
  identical full frame. Caller arguments follow and can override the four
  flags. `make run` / `./zoliky64.sh` still opens interactive VICE normally.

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

The suite defines **47 scenarios** (`title`, `d64boot` and 45 numbered
scenarios) that emit **57 pass/fail checks** on a full run.

### Scenarios in `make vice-test`

| Scenario | Frames / hook | Checks |
|---|---|---|
| `title` (production PRG) | `build/zoliky64.prg`, 25 M cycles | boots to the title screen (non-blank) |
| `d64boot` (D64 image boot) | `build/zoliky64.d64` via real IEC LOAD (emulated 1541, 600 M cycles) | the disk delivers `ZOLIKY64.PRG` and the game reaches the title screen (screenshot must be the full ~29 KB title, not the 13 KB BASIC screen) |
| `02_human_turn` | step 8, freeze 165 | new game → draw: packed 4-cell `STOCK` header, no remaining deck count, Jolly Card peeking under the stock pile (no `JOLLY` label), hand, lifted focused card, action bar, status text |
| `03_cpu_turn` | step 9, freeze 174 | CPU turn: "CPU DRAWS A CARD" status message, card counts |
| `04_help` | step 2, freeze 140 | pause → HOW TO PLAY with three page changes before the screenshot |
| `05_menu` | step 1, freeze 140 | pause menu with two focus moves before the screenshot |
| `09_diag` | step 5, freeze 100 | INPUT TEST diagnostic screen (live port/keyboard state) |
| `10_hof` | step 5, freeze 240 | HALL OF FAME screen |
| `11_meld_open` | step 13, freeze 120 (`-DVICE_HOOKS`) | crafted round-3 hand: real inputs select 9-10-J-Q-K♣ and meld them – table shows the third meld, "MELDS PLACED - CHECK OPENING", hand shrinks to 8 |
| `12_meld_add` | step 13, freeze 168 | real inputs select 8♣ and add it to the table set of 8s – "CARD ADDED", set now 4 cards |
| `13_meld_swap` | step 14, freeze 84 | opened position: real inputs select 6♥ and press Up twice; table focus jumps past the 8-set to meld 1 (the 5-joker-7♥ run) and Fire swaps the joker out – run becomes 5-6-7♥, joker enters hand, "MELD THE SWAPPED JOKER FIRST" |
| `14_hand_wrap` | step 15, freeze 130 | new game starts on card 0; Left wraps the hand focus to the last card (arrow over the rightmost card) |
| `15_pause_resume` | step 16, freeze 450 (`-DVICE_HOOKS`), own D64 | pause → SETTINGS → toggle TABLE → BACK → RESUME returns to the game (hook checks `SCR_GAME`) with the blue felt; `ZOLIKY.CFG` exists and its first 7 bytes are `5a 36 01 01 01 01 01` (magic, version, NORMAL, SFX on, music on, table blue) |
| `16_pause_resume_direct` | step 17, freeze 160 (`-DVICE_HOOKS`) | direct pause → RESUME returns to the game screen (not the title); hook checks `SCR_GAME` |
| `17_sound_irq_io` | step 18, freeze 60 (`-DVICE_HOOKS`), own D64 | `storage_save_settings()` writes `ZOLIKY.CFG` through the interrupt-friendly IEC layer while the raster sound IRQ increments a tick counter; the check requires at least 64 ticks during the ~180-frame disk write and fails (blank screen) if music stalls during I/O |
| `06_settings` | step 3, freeze 400, own D64 | settings toggled in the UI; the dirty flag coalesces five toggles into one background idle save job; `ZOLIKY.CFG` exists on the D64 and its first 7 bytes are `5a 36 01 01 01 00 01` (magic, version, NORMAL, SFX on, music off, table blue, no HOF yet) |
| `07_round_over` | step 11, freeze 400 (`-DVICE_HOOKS`), own D64 | round-over win screen with animated falling hardware-sprite confetti, high score inserted and dirty-flagged after drawing; the background idle save job writes `ZOLIKY.CFG` to the D64 |
| `08_saved_game` | step 4, freeze 600, own D64 | play, SAVE GAME, quit to title, CONTINUE: `ZOLIKY.SAV` exists on the D64 and the reloaded game screen is shown |
| `18_music_toggle` | step 19, freeze 650, own D64 | Settings MUSIC OFF → wait → ON (the coalesced background save keeps the latest setting), then BACK to the title; `ZOLIKY.CFG` exists with first 7 bytes `5a 36 01 01 01 01 00` (music back on) |
| `19_cpu_ai_hard` | step 20, freeze 620 (`-DVICE_HOOKS`) | round-3 hard CPU turn with a 13-card hand: the real AI loop must find the 9-10-J-Q-K♣ pure run, meld it, discard and return to the human at round 4 with 7 CPU cards (`hasOpenedCpu`, `meldCount == 1`); failure blanks the screen. The 0.1.37 beam engine reproduces this state on the host (step build/map-checked); the older deep-DP stack regression is kept as a layout/plan regression |
| `20_joystick_port2` | step 21, 25 M cycles, VICE joyport I/O simulation (`-controlport2device 37`) | actual port-2 lines are stepped through `$1E/$1D/$1B/$17/$0F/$00/$1F` (up, down, left, right, fire, all, release); the test program requires exact raw PRA values, correct held/edge actions, no hotkey ghosts and all 8 masked keyboard columns `$FF`; the monitor log must contain 7 conditional `@io:$dc02 == $e0` `$DC00` reads |
| `21_no_drive` | production PRG, `-drive8type 0`, 6.5 M cycles | absent drive fails the boot config/save probes quickly; the full title screenshot must be present |
| `22_read_wedge` | step 99, freeze 20, `-DVICE_IEC_HOOK`, own D64, reset monitor command | a marker write inside `iec_read()`'s bit loop triggers monitor `reset 8`, wedging the drive mid-byte; the bounded per-bit timeout must reset the bus and recover to the title (monitor log records the reset) |
| `23_disk_fail` | step 23, freeze 450, `-drive8type 0` | settings toggle with no drive; the background save job must end in `STOR_FAILED` by frame 420 (the test blanks the screen otherwise) and show `SAVE FAILED - CHECK DRIVE 8!` |
| `24_disk_full` | step 23, freeze 450, own full D64 (0 blocks free) | full-disk write must be rejected (non-00 DOS status/error path) and no `ZOLIKY.CFG` appears on disk |
| `25_dos_status` | step 24, freeze 60, own D64 with CFG/SAV | missing-file OPEN leaves DOS status `62`; `iec_disk_status_ok()` must reject it (failure blanks the screen) |
| `26_cfg_coalesce` | step 3, freeze 430, own D64, monitor `trace exec iec_disk_write_end` | five quick settings toggles produce exactly one `ZOLIKY.CFG` write with the final bytes `5a360101010001` |
| `27_cpu_ai_budget` | step 22, no drive, monitor `trace store cff0` | Hard four-joker hand trips the AI work budget and still discards a legal card (hook otherwise blanks the screen); `$22-$11` marker-store delta must be at most 150 PAL frames = 2,948,400 cycles (measured 2,718,408 cycles, ~138.3 frames, matching the stronger 0.1.37 Hard AI work budget) |
| `28_frame_budget` | step 25, `-DVICE_HOOKS`, no drive, monitor `trace store cff0/cff1` | worst-case 13-card hand + 13-card table run runs all 57 dirty-scheduler jobs; every single job delta must be at most one PAL frame (19,656 cycles; measured worst 19,297, min 379) and the screenshot must be non-blank |
| `29_key_edge_redraw` | step 26, `-DVICE_HOOKS`, no drive, VICE joyport `jpdb` | joystick released at boot then FIRE injected during the 57-frame heavy redraw; the raster IRQ input latch must preserve the edge and select the focused hand card after the busy scheduler finishes (hook blanks on failure; monitor log must record the injection) |
| `30_wide_meld` | step 27, `-DVICE_HOOKS`, freeze 120, no drive | legal 14-card run (13 natural hearts + joker) draws inside the 29-column meld area (last card clipped at col 39, header `+` marker); stock-column cells a column-40 wrap would overwrite are sentinel-checked during an isolated meld repaint (hook blanks on spillover), then the full game screen is repainted for a non-blank screenshot |
| `31_title_music` | step 28, `-DVICE_HOOKS`, freeze 210, no drive | after round over the title music must restart when enabled (music tick counter advances and state is on), and after toggling MUSIC OFF in Settings the title stays silent across a second finished game (state off, no ticks); failure blanks the screen |
| `32_meld_all_win` | step 29, `-DVICE_HOOKS`, freeze 130, no drive | crafted opened 3-card J-Q-K♥ hand selected with real inputs and melded: UI enters round-over (`SCR_OVER`, human win, score −5, empty hand, one meld) instead of leaving an empty-hand action phase; failure blanks the screen |
| `33_async_save` | step 31, `-DVICE_HOOKS`, freeze 500, own D64 | SFX toggle starts a background save; MENU while the job is in its drive-busy wait (`!iec_data_ready()`) switches to the title while status is still `STOR_SAVING`, then the job finishes `STOR_SAVED` and writes `ZOLIKY.CFG` `5a360101000100`; 2 checks |
| `34_hand_wrap_frames` | step 30, `-DVICE_HOOKS`, freeze 120, no drive | 13-card hand wrap `mark_hand_focus(0, 12)`: new range 36–39 drawn in two jobs, pending old range 0–3 active after job 2 and drawn in jobs 3–4; dirty hand clears in exactly 4 scheduler jobs, then full screen repainted for the screenshot |
| `35_settings_redraw` | step 3, freeze 400, own D64, monitor `trace exec settings_draw_item/settings_draw_status` | enter + toggles + selection moves repaint exactly 12 item strips (4 initial items + 8 old/new or toggle repaints) and >=2 status-row updates, proving no navigation/toggle clears the full settings screen |
| `36_over_redraw` | step 11, `-DVICE_HOOKS`, freeze 400, own D64, monitor `trace exec over_draw_choice/hline/disk_status_row` | round-over enters once (full frame `hline=1`), two choice moves repaint only the choice row (`over_draw_choice=3`), the background high-score save transition calls only `disk_status_row` (>=2 calls total) and writes `ZOLIKY.CFG` |
| `37_corrupt_save` | step 32, `-DVICE_HOOKS`, freeze 140, own D64 | valid header/checksum plus semantic-invalid `pCount=17` save rejected by `storage_load_game()` with the live game bit-identical; on-disk `ZOLIKY.SAV` is exactly 1,180 B (7-byte header + 1,173-byte state); 2 checks |
| `38_meld_focus_redraw` | step 33, `-DVICE_HOOKS`, freeze 120, no drive | three 3-card melds on the table; moving focus from meld 0 to meld 1 must take exactly 1 highlight-sync job, swapping the old/new top-left border colour bytes `0x13`→`0x10` and `0x10`→`0x13` while leaving a sentinel border-bitmap byte at `0x5A` untouched (no whole-card repaint); failure blanks the screen |
| `39_title_menu_redraw` | step 34, freeze 70, no drive, monitor `trace exec title_draw_hint/title_draw_item` | three title-menu focus moves (down, down, right): boot draws 7 items and one hint; each move repaints only the old/new items, so the trace must show `title_draw_hint=1`, `title_draw_item=13`; screenshot must be non-blank |
| `40_menu_redraw` | step 1, freeze 150, no drive, monitor `trace exec menu_draw/menu_draw_item/menu_draw_message` | pause menu opens once and two focus moves repaint only old/new item strips: `menu_draw=1`, `menu_draw_item=10` (6 boot + 2×2) and `menu_draw_message=1` |
| `41_help_redraw` | step 2, freeze 150, no drive, monitor `trace exec help_draw_page/hline` | help opens once (`hline=1` full frame) and three page changes call only the page body/page-number/dot helper: `help_draw_page=4` |
| `42_intro_slide` | step 8, freeze 50, no drive, monitor `trace exec gfx_felt/draw_stock/card_draw_front` | starting a new game traces 10 full-height `gfx_felt` strips first, then `draw_stock`, then hand card draws; verifies the felt-slide → stock → cards intro order and non-blank final screen |
| `43_confetti_fall` | step 11, freeze 260 (`-DVICE_HOOKS`), no drive, monitor `trace store d015/d003/d010/d002/d00e` | win-screen confetti enables sprites 1–7 (`$D015 = $FE`), advances sprite 1's Y register by +1 on every over-screen frame (141 increasing writes, falling top-to-bottom), sets X registers from `$30` (sprite 1, X=0) to `$3E` (sprite 7, X=12) with `$D010 = $C0` MSB so the pieces span the full width; non-blank over screen |
| `46_ghost_suit` | step 46, freeze 115 (`-DVICE_HOOKS`) | ghost table jokers with represented Q♥/Q♠/Q♦/Q♣: drawing each mini card must place the represented suit pip in the visible left-half cell (`row 2, col 1` of the card bitmap, not the star glyph) for all four suits; the hook blanks the screen on failure |
| `47_select_toggle` | step 47, freeze 100 (`-DVICE_HOOKS`) | new 13-card game: after the initial render a sentinel face-bitmap byte is set at the focused card's blank interior cell; real FIRE input selects the focused card then FIRE deselects it. The hook requires all 14 border colour-RAM bytes to change `0x13`→`0x17`→`0x13`, both marks at row `HAND_ROW-2` to change `0x00`→`0x77`→`0x00`, `sel_get()` to track the selection, and the sentinel bitmap byte to remain `0xFF` (a full card redraw would clear it); failure blanks the screen |
| `49_round_counter` | step 49, freeze 900 | real new game, discard card 0, let the CPU discard advance to round 2, draw/select/discard, let the next CPU discard advance to round 3; at frames 100/260/440 the script checks the top-right compact digit cell (row 0 col 38 colour `0x76` and bitmap bytes against `font_glyphs`) shows `1`, `2` and `3` after the scheduler jobs, blanking the screen if the counter stays stuck |

0.1.56 VICE retirement: the session core now runs on the host, so four
scripted VICE scenarios whose assertions moved to `tests/host/test_session.c`
were retired from `tests/vice/run_scenarios.sh` (and their `SCRIPT_STEP`
hooks removed from `script_main.c`/`ui_game.c`): `44_joker_add` (the joker
swap/replacement through real inputs is `swap_joker_through_inputs`),
`45_sort_alt` (`sort_alternates_suits`), `48_focus_add_jump`
(`focus_jump_to_first_fit_meld`) and `50_meld_nav` (`table_nav_visits_melds_only`). `47_select_toggle`,
`46_ghost_suit` and `49_round_counter` stay in VICE as render/scheduler
checks; every remaining scripted scenario is still built and run. Screenshot
checks now also run `tests/vice/check_shot.py` (>= 4 colours, >= 2 % ink) on
every captured frame so a blank/flat screen fails even when its PNG clears
the 10 KB size floor. Verified `make`, `make check-map`, `make check-parity`,
`make test` (0.70 s warm) and `make vice-test` (57 passed, 0 failed, 5m27.0 s
warm). Clean warm `SKIP_SLOW=1` timing on an idle machine: 2m16.99 s on the
2c284d0 baseline (47 passed, 7 skipped) vs 2m16.87 s now (43 passed, 7 skipped
— four retired scenarios, 18 new PNG checks); earlier ~10m runs were cold
rebuilds running alongside other builds.

0.1.55 meld-only table navigation verification: the table zone no longer
targets the stock, discard pile or face-up Jolly Card. Up from the hand enters
the action bar; the next Up enters the table only if `game.meldCount > 0`
(otherwise `enter_table_zone()` plays `SFX_INVALID` and stays on the action
bar) and focuses meld 0 (or the first accepting meld from
`game_find_add_meld()` in the action phase with one selected card).
`g_tableFocus` is now a meld index, `table_target_count()`,
`table_target_kind()`, `table_focus_kind()`, `meld_base_target()`,
`draw_table_target()`, the stock/pile/Jolly focus colours and status texts and
`already_drew_msg` were removed; `sync_table_highlight()` only recolours
old/new meld borders. Left/Right cycles melds only, Fire calls
`do_add_to_meld(g_tableFocus)`, Down returns to the action bar, and undoing the
last meld while focused on the table falls back to the action bar. New VICE
scenario `50_meld_nav` (step 50) crafts a round-3 draw phase with two melds,
stock, discard and a face-up Jolly Card and uses real inputs to verify hand ->
action bar -> meld 0, 0->1->0 wrap, Left to meld 1, Down to the action bar and
Up staying on the action bar after the melds are removed; it fails if any
non-meld focus target is reached. The UI code shrink shifted the IEC code, so
`wait_line_t()` is 64-byte aligned and padded to a full 64-byte block (three
NOPs on the timeout exit, `$3000–$3040`), staying inside one 6502 page, and
`iec_writeb()` remains 64-byte aligned at `$3040–$308A`; `tools/check_map.py`
now rejects any `wait_line_t()` crossing a 6502 page or unaligned
`iec_writeb()` on every build that links the IEC layer. Verified `make`,
`make check-map`, `make check-parity`, `make core-test`, `make test`
(62 engine + 6 ASan core + 4 ASan UI text tests, 1,500 rules, 401 AI baseline,
200-game battle), `make d64` and full `make vice-test` (51 scenarios, 61/61
checks); `27_cpu_ai_budget` measured 2,719,149 cycles <= 2,948,400 and
`28_frame_budget` ran 57 jobs with worst 19,244 cycles <= 19,656 (min 396).
Production code is 36,769 B (-650), data 1,894 B (+0), BSS 0 B, 38,663 B
code+data (-650), 730 B free before the 683 B soft stack at `$A261` (252 B
STACK `$A261–$A35C` / 250 B usable, 422 B static frames, 9 B `sstack`, worst
dynamic 0 B); `ro_gap_ai` 121 B, `bss_ai` 2,165 B, `ai_code` 3,009 B ending
`$B9CA` (54 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51,201 B.
Tightest scripted build `50_meld_nav` (step 50) ends at `$9FF5` with 620 B
free (36,871 B code + 1,902 B data, STACK 286 B usable); `38_meld_focus_redraw`
ends `$9FC8` (665 B free), `22_read_wedge` ends `$9FAF` (690 B free),
`44_joker_add` ends `$9FAB` (694 B free), `47_select_toggle` ends `$9F9D`
(708 B free), `48_focus_add_jump` ends `$9F97` (714 B free), `49_round_counter`
ends `$9F81` (736 B free), `27_cpu_ai_budget` ends `$9F3D` (804 B free,
STACK 200 B usable), `45_sort_alt` ends `$9F23` (830 B free),
`19_cpu_ai_hard` ends `$9F25` (828 B free), `17_sound_irq_io` ends `$9F1E`
(835 B free), `46_ghost_suit` ends `$9EFC` (869 B free).

0.1.54 round-counter redraw verification: the top-right `ROUND` label is
drawn only by `DIRTY_TOP0`, and `game_cpu_discard()` advanced `game.round`
without setting that bit (only full-screen schedules did), so the counter
stayed on `ROUND 1`. `cpu_tick()` now sets `DIRTY_TOP0` in its post-CPU-
discard step (`g_dirty |= DIRTY_CPUINFO | DIRTY_BANNER | DIRTY_STATUS |
DIRTY_TOP0;`). New VICE scenario `49_round_counter` (step 49) plays a new
game through rounds 1 → 2 → 3 with real inputs and checks the rendered
compact digit cell (row 0 col 38 colour `0x76` and bitmap bytes against
`font_glyphs`) at each round; it blanked the screen against the previous
binary and passes now. The fix adds no code size: the compiler emits the same
single immediate `ORA #$B1` instead of `ORA #$31`, so the production map and
all addresses are unchanged (`wait_line_t` stays inside one 6502 page and
`iec_writeb()` remains 64-byte aligned at `$3100`). Verified `make`,
`make check-map`, `make check-parity`, `make core-test`, `make test`
(62 engine + 6 ASan core + 4 ASan UI text tests, 1,500 rules, 401 AI baseline,
200-game battle), `make d64` and full `make vice-test` (50 scenarios, 60/60
checks); `27_cpu_ai_budget` measured 2,718,408 cycles <= 2,948,400 and
`28_frame_budget` ran 57 jobs with worst 19,297 cycles <= 19,656 (min 379).
Production map unchanged: code 37,419 B, data 1,894 B, BSS 0 B, 39,313 B
code+data, 80 B free before the 683 B soft stack at `$A261` (251 B STACK
`$A261–$A35C` / 249 B usable, 423 B static frames, 9 B `sstack`, worst
dynamic 0 B); `ai_code` 3,009 B ending `$B9D4` (44 B before `mus_r1`),
`bss_high` ends `$C61F`, PRG 51,201 B. New scripted `49_round_counter`
(step 49) ends at `$A20C` with 85 B free (37,414 B code + 1,894 B data,
STACK 285 B usable); all other scripted maps remain as in 0.1.53.

0.1.53 pinned-joker additions verification: fixed the reported
`8,9,10,J + ghost Q` / add `6` acceptance by adding `rules_validate_fixed()`
(existing table joker representations are pinned; multi-joker melds, mixed
pinned/unpinned jokers and combined runs of 12+ cards are rejected). Engine
adds, focus scanning, CPU application, AI lay-offs and the diff_ai validator
use it; the matching-joker swap path and 3-card set completion exception
remain (the matching-joker focus scan is out-of-line in
`rules_has_swap_target()`, and the `wait_line_t` delay/SEI path was
compacted so IEC timing code stays in one 6502 page with `iec_writeb()`
64-byte aligned at a page offset; `hand_attrs()` uses the shared card
helpers to keep `ai_code` inside its region). `rules_organize()` now returns
invalid melds untouched (the conflict cleanup loop was removed for memory; 5
invalid-meld fixture OUT lines were updated). `tests/host/test_engine.c` has 62 tests including
`run_joker_pin_blocks_shifted_add`, `cpu_layoff_keeps_set_jokers` and the
rewritten 3-card-set completion/undo test; `test_core.c` has 6 tests /
224,441 checks / 133,738 organiser calls including exhaustive
`joker_pinned_additions` (971 allowed / 219,210 rejected, 0 shifted jokers);
`diff_ai` organizes fixture table melds on load and reports
`legal_failures=0 card_regressions=0 open_regressions=0 more_cards=213
same_cards=188 lower_points=1`. Verified `make`, `make check-map`,
`make check-parity`, `make core-test` (~0.3 s warm), `make test` (62 engine
+ 6 ASan core + 4 ASan UI text tests, 1,500 rules, 401 AI baseline, 200-game
battle), `make d64` and full `make vice-test` (49 scenarios, 59/59 checks);
`27_cpu_ai_budget` measured 2,718,408 cycles <= 2,948,400 and
`28_frame_budget` ran 57 jobs with worst 19,297 cycles <= 19,656 (min 379).
Production map: code 37,419 B (+74), data 1,894 B, BSS 0 B, 39,313 B
code+data (+74), 80 B free before the 683 B soft stack at `$A261`
(251 B STACK `$A261–$A35C` / 249 B usable, 423 B static frames, 9 B `sstack`,
worst dynamic 0 B); zero page 120 B `$0080–$00F7` (`r_fixed` at `$C2`).
`ai_code` shrinks to 3,009 B ending `$B9D4` (44 B before `mus_r1`), `bss_high`
ends `$C61F`, PRG 51,201 B. Tightest scripted build `38_meld_focus_redraw`
(step 33, freeze 120) ends `$A25E` with 3 B free (37,496 B code + 1,894 B
data, STACK 285 B usable); `22_read_wedge` (step 99) ends `$A23C` with 37 B
free (37,462 B code + 1,894 B data, STACK 247 B usable); `44_joker_add`
ends `$A232` (47 B free, 37,433 B code + 1,913 B data, STACK 285 B usable);
`48_focus_add_jump` ends `$A222` (63 B free), `47_select_toggle` ends `$A221`
(64 B free), `30_wide_meld` ends `$A216` (75 B free), `31_title_music` ends
`$A202` (95 B free), `27_cpu_ai_budget` ends `$A1CB` (150 B free, STACK 199 B
usable), `45_sort_alt` ends `$A1AE` (179 B free), `19_cpu_ai_hard` ends
`$A1AC` (181 B free), `17_sound_irq_io` ends `$A1A8` (185 B free),
`46_ghost_suit` ends `$A188` (217 B free).

0.1.52 core property tests + canonical meld verification: added the fast
C-only `tests/host/test_core.c` suite (shared `meld_invariants.h`
`meld_canonical()` checks valid type, canonical ordering, exact joker
suit/rank at each displayed position, unique set suits, natural reps clear
and displayed values equal to `rules_validate().points`) and the `make
core-test` target (also run by `make test`). It exhaustively checks 3,796
valid runs and 377 valid sets, every valid one-card transition including
set↔run reinterpretation, stale joker rep bytes 0–51/NO_REP, 8,000-iteration
random meld fuzz, the crafted CPU lay-off set→run regression and >4-joker
rejection: 5 tests, 217,531 checks / 133,738 organizer calls in ~0.3 s
(built/run under ASan/UBSan). The same invariant now runs on every table meld in
`tests/host/ai_battle.c` and `full_random_games` (`full_state_invariants`).
The organizer also validates set joker rank/suit claims, places multi-joker
run ends one per end matching validation points, and rejects >4 jokers
(fixes the `jstore` overflow ASan found on overfull input). Added engine test
`cpu_layoff_repairs_set_to_run_jokers` (61 engine tests); 20 exported rule
fixture cases corrected to canonical organizer output (1,500/0).
a warm `make test` runs the entire host suite in ~0.4 s. Verified `make`,
`make check-map`, `make check-parity`, `make core-test`, `make test`, `make
d64` and full `make vice-test` (49 scenarios, 59/59 checks);
`27_cpu_ai_budget` measured 2,712,977 cycles <= 2,948,400 and
`28_frame_budget` ran 57 jobs with worst 19,305 cycles <= 19,656 (min 379).
Production map: code 37,345 B (+160), data 1,894 B, BSS 0 B, 39,239 B
code+data (+160), 154 B free before the stack at `$A261`, 683 B stack
(251 B STACK `$A261–$A35C` / 249 B usable, 423 B static frames, 9 B `sstack`,
worst dynamic 0 B); tightest scripted builds `38_meld_focus_redraw` (step
33) ends `$A20E` with 83 B free (37,416 B code + 1,894 B data, STACK 286 B
usable); `22_read_wedge` (step 99) ends `$A1ED` with 116 B free (37,383 B
code + 1,894 B data, STACK 247 B usable); `44_joker_add` (step 44) ends
`$A1DF` with 130 B free (37,350 B code + 1,913 B data, STACK 285 B usable);
`48_focus_add_jump` (step 48) ends `$A1D5` with 140 B free (37,348 B code +
1,905 B data, STACK 285 B usable); `47_select_toggle` ends `$A1D1` with 144 B
free (37,355 B code + 1,894 B data, STACK 285 B usable); `45_sort_alt` ends
`$A161` (256 B free, 37,227 B code + 1,910 B data, STACK 285 B usable);
`46_ghost_suit` ends `$A13C` (293 B free, 37,202 B code + 1,898 B data,
STACK 283 B usable); `30_wide_meld` ends `$A1C6` (155 B free, 37,344 B code
+ 1,894 B data, STACK 285 B usable); `31_title_music` ends `$A1AF` (178 B
free, 37,305 B code + 1,910 B data, STACK 285 B usable); `27_cpu_ai_budget`
ends `$A17B` (230 B free, 37,256 B code + 1,907 B data, STACK 199 B usable);
`19_cpu_ai_hard` ends `$A15F` (258 B free, 37,229 B code + 1,906 B data,
STACK 285 B usable); `ai_code`/`bss_ai` end `$B9FF` (1 B before `mus_r1`),
`bss_high` ends `$C61F`, PRG 51,201 B.

0.1.51 stale joker representation + high-ace ordering verification:
`rules_organize()` no longer preserves existing run joker representations; it
clears every run joker and rebuilds them from the natural cards (filling gaps
and extending ends deterministically), fixing the CPU set-to-run
reinterpretation where adding `4♣` to a table set of `5♣` plus two jokers
left both ghost jokers claiming the old rank and displayed `4,5,5,5`.
`rules_validate()` records the chosen ace-low orientation in
`r_ace_low` (zero-page promoted) and `rules_organize()` follows it, so a
legal high run `3..A` stays in `3,4,...,K,A` order rather than placing the
Ace low first. New host test `rules_organize_stale_jokers_and_high_ace`
(60 engine tests) covers the direct organiser repair, stale ace claim, engine
`game_add_to_meld()` repair and high-run ordering; four stale-rep expected
OUT lines in `tests/host/data/rules_cases.txt` (667, 784, 879, 1409) were
corrected to canonical organiser output, keeping 1,500/0 differentials.
`make`, `make check-map`, `make check-parity`, `make test` (60 engine + 4
ASan UI text tests, 1,500 rules, 401 AI baseline, 200-game battle), `make d64`
and full `make vice-test` passed (49 scenarios, 59/59 checks);
`27_cpu_ai_budget` measured 2,712,923 cycles <= 2,948,400 and
`28_frame_budget` ran 57 jobs with worst 19,265 cycles <= 19,656 (min 379).
Production map: code 37,185 B (−210), data 1,894 B, BSS 0 B, 39,079 B
code+data (−210), 314 B free before the stack at `$A261`, 683 B stack
(251 B STACK `$A261–$A35C` / 249 B usable, 423 B static frames, 9 B `sstack`,
worst dynamic 0 B); `r_ace_low` is promoted in the zero page (`$0080–$00F6`
119 B used); tightest scripted builds `38_meld_focus_redraw` (step 33) ends
`$A16E` with 243 B free (37,256 B code + 1,894 B data, STACK 286 B usable);
`22_read_wedge` (step 99) ends `$A14C` with 277 B free (37,222 B code +
1,894 B data, STACK 247 B usable); `44_joker_add` (step 44) ends `$A13F` with
290 B free (37,190 B code + 1,913 B data, STACK 285 B usable);
`48_focus_add_jump` (step 48) ends `$A135` with 300 B free (37,188 B code +
1,905 B data, STACK 285 B usable); `47_select_toggle` ends `$A131` with 304 B
free (37,195 B code + 1,894 B data, STACK 285 B usable); `45_sort_alt` ends
`$A0C1` (416 B free, 37,067 B code + 1,910 B data, STACK 285 B usable);
`46_ghost_suit` ends `$A09C` (453 B free, 37,042 B code + 1,898 B data,
STACK 283 B usable); `30_wide_meld` ends `$A126` (315 B free, 37,184 B code
+ 1,894 B data, STACK 285 B usable); `31_title_music` ends `$A10F` (338 B
free, 37,145 B code + 1,910 B data, STACK 285 B usable); `27_cpu_ai_budget`
ends `$A0DB` (390 B free, 37,096 B code + 1,907 B data, STACK 199 B usable);
`19_cpu_ai_hard` ends `$A0BF` (418 B free, 37,069 B code + 1,906 B data,
STACK 285 B usable); `ai_code`/`bss_ai` end `$B9FF` (1 B before `mus_r1`),
`bss_high` ends `$C61F`, PRG 51,201 B.

0.1.50 border-only table meld focus verification: moving table focus onto,
between or off melds now calls `meld_recolor_outline()` directly from
`sync_table_highlight()` and rewrites only the old/new melds' visible frame
cells in one scheduler job. Top/bottom borders update as one contiguous
strip; middle rows update every other visible card column plus the last
card's right edge; overlapping hidden right halves are skipped, the cell
high nibble is preserved for white and light-grey ghost-joker faces, and
bitmaps/interior glyph cells are never touched. The compact inline-asm loop
handles clipping at column 40. `D2_FLASH` is now only the CPU green-flash
cleanup path (one meld border per frame, full meld repaint fallback for
layouts taller than `MELD_BANDS`). Scenario `38_meld_focus_redraw` now
requires exactly 1 job, the old/new border bytes swapped and a sentinel
border-bitmap byte untouched.
`make`, `make check-map`, `make check-parity`, `make test` (59 engine + 4
ASan UI text tests, 1,500 rules, 401 AI baseline, 200-game battle), `make d64`
and full `make vice-test` passed (49 scenarios, 59/59 checks);
`27_cpu_ai_budget` measured 2,713,219 cycles <= 2,948,400 and
`28_frame_budget` ran 57 jobs with worst 19,283 cycles <= 19,656 (min 379).
Production map: code 37,395 B (−17), data 1,894 B, BSS 0 B, 39,289 B
code+data (−17), 104 B free before the stack at `$A261`, 683 B stack
(251 B STACK `$A261–$A35C` / 249 B usable, 423 B static frames, 9 B `sstack`,
worst dynamic 0 B); tightest scripted builds `38_meld_focus_redraw` (step
33) ends `$A24B` with 22 B free (37,477 B code + 1,894 B data, STACK 286 B
usable); `22_read_wedge` (step 99) ends `$A227` with 58 B free (37,441 B
code + 1,894 B data, STACK 247 B usable); `44_joker_add` (step 44) ends
`$A21F` with 66 B free (37,414 B code + 1,913 B data, STACK 285 B usable);
`48_focus_add_jump` (step 48) ends `$A20F` with 82 B free (37,406 B code +
1,905 B data, STACK 285 B usable); `47_select_toggle` ends `$A20E` with 83 B
free (37,416 B code + 1,894 B data, STACK 285 B usable); `45_sort_alt` ends
`$A19B` (198 B free, 37,285 B code + 1,910 B data, STACK 285 B usable);
`46_ghost_suit` ends `$A176` (235 B free, 37,260 B code + 1,898 B data,
STACK 283 B usable); `30_wide_meld` ends `$A206` (91 B free), `31_title_music`
ends `$A1EC` (117 B free), `27_cpu_ai_budget` ends `$A1B8` (169 B free,
STACK 199 B usable), `19_cpu_ai_hard` ends `$A199` (200 B free, STACK 285 B
usable); `ai_code`/`bss_ai` end `$B9FF` (1 B before `mus_r1`), `bss_high`
ends `$C61F`, PRG 51,201 B.

0.1.49 focus add-meld jump verification: with exactly one selected hand
card during the action phase, pressing Up from the action bar now calls
`game_find_add_meld()` and focuses the first table meld that can accept it
(scanning in order, respecting the opening gate for existing melds while
allowing melds created this turn, validating combined cards through
`rules_validate()`, and falling back to the first meld when nothing fits).
New host test `find_add_meld_focus_target` pins first-match ordering, set/run
and joker-run fits, the unopened old/created-meld gate, full-meld skipping
and unchanged state (59 engine tests). New VICE scenario `48_focus_add_jump`
uses real inputs to jump from hand 7♥ over a non-matching set to the 4-5-6♥
run and add it; `13_meld_swap` and `44_joker_add` now reach meld 1 without a
Right press, proving the jump through their swap/add checks. The duplicate
104 B `rank_cells` and 8 B `star_cell` tables were removed (cards now read
the identical rows from `font_glyphs`), offsetting the new focus code.
`make`, `make check-map`, `make check-parity`, `make test` (59 engine + 4
ASan UI text tests, 1,500 rules, 401 AI baseline, 200-game battle), `make d64`
and full `make vice-test` passed (49 scenarios, 59/59 checks);
`27_cpu_ai_budget` measured 2,713,236 cycles <= 2,948,400 and
`28_frame_budget` ran 57 jobs with worst 19,271 cycles <= 19,656 (min 379).
Production map: code 37,412 B (+99), data 1,894 B (−112), BSS 0 B, 39,306 B
code+data (−13), 87 B free before the stack at `$A261`, 683 B stack (251 B
STACK `$A261–$A35C` / 249 B usable, 423 B static frames, 9 B `sstack`, worst
dynamic 0 B); tightest scripted builds `38_meld_focus_redraw` (step 33) ends
`$A243` with 30 B free (37,469 B code + 1,894 B data, STACK 286 B usable);
`22_read_wedge` (step 99) ends `$A23B` with 38 B free (37,461 B code + 1,894 B
data, STACK 247 B usable); `44_joker_add` (step 44) ends `$A22A` with 55 B
free (37,425 B code + 1,913 B data, STACK 285 B usable); `48_focus_add_jump`
(step 48) ends `$A21D` with 68 B free (37,420 B code + 1,905 B data, STACK
285 B usable); `47_select_toggle` ends `$A21C` with 69 B free (37,430 B code
+ 1,894 B data, STACK 285 B usable); `45_sort_alt` ends `$A1A9` (184 B free,
37,299 B code + 1,910 B data, STACK 285 B usable); `46_ghost_suit` ends
`$A18A` (215 B free, 37,280 B code + 1,898 B data, STACK 283 B usable);
`30_wide_meld` ends `$A211` (80 B free), `31_title_music` ends `$A1FA`
(103 B free), `27_cpu_ai_budget` ends `$A1C9` (152 B free, STACK 199 B
usable), `19_cpu_ai_hard` ends `$A1AA` (183 B free, STACK 285 B usable);
`ai_code`/`bss_ai` end `$B9FF` (1 B before `mus_r1`), `bss_high` ends
`$C61F`, PRG 51,201 B.

0.1.48 cancel-addition joker rep verification: `game_cancel_turn_melds()`
now clears every remaining table card's joker `rep` before calling
`rules_organize()` when reverting an addition. Reproduced the reported
"meld 2,4,5,6 missing 3, Ace will not fit": extending a table run
`4H-5H-6H-joker(7H)` with `AH+3H` on an unopened opening turn produced
`A-2(joker)-3-4-5-6`; undoing the addition removed `AH` and `3H` but left the
joker's stale `2H` representation, so the meld displayed `2,4,5,6` with a gap
at 3 and a subsequent Ace add was rejected. Rebuilding from the remaining
natural cards restores `4H-5H-6H-joker(7H)`. New host test
`cancel_addition_restores_joker_rep` pins the round-trip (58 engine tests).
`make`, `make check-map`, `make check-parity`, `make test` (58 engine + 4
ASan UI text tests, 1,500 rules, 401 AI baseline, 200-game battle), `make d64`
and full `make vice-test` passed (48 scenarios, 58/58 checks);
`27_cpu_ai_budget` measured 2,667,837 cycles <= 2,948,400 and
`28_frame_budget` ran 57 jobs with worst 19,266 cycles <= 19,656 (min 379).
Production map: code 37,313 B (−1), data 2,006 B, BSS 0 B, 74 B free before
the stack at `$A261`, 683 B stack (267 B STACK `$A261–$A36C` / 265 B usable,
407 B static frames, 9 B `sstack`, worst dynamic 0 B); tightest scripted
builds `38_meld_focus_redraw` (step 33) ends `$A254` with 13 B free (37,374 B
code + 2,006 B data, STACK 302 B usable); `22_read_wedge` (step 99) and
`44_joker_add` (step 44) end `$A249` with 24 B free (37,363 B code + 2,006 B
data and 37,344 B code + 2,025 B data, STACK 263 B / 301 B usable);
`47_select_toggle` ends `$A22D` with 52 B free (37,335 B code + 2,006 B data,
STACK 301 B usable); `45_sort_alt` ends `$A1BA` (167 B free, 37,204 B code +
2,022 B data, STACK 301 B usable); `46_ghost_suit` ends `$A19B` (198 B free,
37,185 B code + 2,010 B data, STACK 299 B usable); `30_wide_meld` ends
`$A222` (63 B free), `31_title_music` ends `$A20E` (83 B free),
`27_cpu_ai_budget` ends `$A1D6` (139 B free, STACK 215 B usable),
`19_cpu_ai_hard` ends `$A1B8` (169 B free); `ai_code`/`bss_ai` end `$B9FF`
(1 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51,201 B.

0.1.47 selection-toggle recolour and IEC EOI verification: focused-card
selection toggles now rewrite only the 14 outline colour bytes and two yellow
mark cells (`mark_hand_toggle()`), leaving the face bitmap untouched instead
of scheduling a two-frame hand-band clear/repaint that flashed while the VIC
beam scanned the hand row; `hand_x()` uses closed-form 8-bit arithmetic to fit
the helper. `iec_eoib()` now polls the listener EOI ACK directly with
`data_check()` instead of a fixed 40-unit delay, removing the VIC
badline/raster-phase sensitivity that had truncated `37_corrupt_save` after the
layout shift; the corrupt-save hook also compares a rolling 16-bit
`GameState` digest instead of writing a snapshot into `ai_code`. New VICE
scenario `47_select_toggle` pins the exact outline/mark colour changes and the
untouched face bitmap sentinel. `make`, `make check-map`, `make check-parity`,
`make test` (57 engine + 4 ASan UI text tests, 1,500 rules, 401 AI baseline,
200-game battle), `make d64` and the full `make vice-test` passed
(48 scenarios, 58/58 checks); `27_cpu_ai_budget` measured 2,667,816 cycles
<= 2,948,400 and `28_frame_budget` ran 57 jobs with worst 19,264 cycles <=
19,656 (min 379); `37_corrupt_save` rejected the invalid save and wrote the
full 1,180 B `ZOLIKY.SAV`. Production map: code 37 314 B (+33), data 2 006 B,
BSS 0 B, 73 B free before the stack at `$A261`, 683 B stack (267 B STACK
`$A261–$A36C` / 265 B usable, 407 B static frames, 9 B `sstack`, worst
dynamic 0 B); tightest scripted builds `38_meld_focus_redraw` (step 33)
ends `$A255` with 12 B free (37 375 B code + 2 006 B data, STACK 302 B
usable); `22_read_wedge` and `44_joker_add` end `$A24A` with 23 B free
(37 364 B code + 2 006 B data and 37 345 B code + 2 025 B data, STACK 263 B /
301 B usable); new `47_select_toggle` ends `$A22E` with 51 B free
(37 336 B code + 2 006 B data, STACK 301 B usable);
`45_sort_alt` ends `$A1BB` (166 B free, 37 205 B code + 2 022 B data, STACK
301 B usable); `46_ghost_suit` ends `$A19C` (197 B free, 37 186 B code +
2 010 B data, STACK 299 B usable); `30_wide_meld` ends `$A223` (62 B free),
`31_title_music` ends `$A20F` (82 B free), `27_cpu_ai_budget` ends `$A1D7`
(138 B free, STACK 215 B usable), `19_cpu_ai_hard` ends `$A1B9` (168 B free);
`ai_code`/`bss_ai` end `$B9FF` (1 B before `mus_r1`), `bss_high` ends `$C61F`,
PRG 51 201 B.

0.1.46 documentation audit verification: `make`, `make check-map`,
`make check-parity`, `make test` (57 engine + 4 ASan UI text tests, 1,500
rules, 401 AI baseline, 200-game battle) and `make d64` passed with the
production layout unchanged from 0.1.45. The audit corrected stale docs (57
engine tests in RULES/ARCHITECTURE, eight automation layers, 42 B tightest
scripted headroom, 82 B startup / 119 B zero page / 263-215-302 B scripted
stack numbers, current `35_settings_redraw` and `36_over_redraw` traces,
47 scenarios / 57 checks, complete `SKIP_SLOW` list, source paths and a
duplicated layout item) and refreshed the committed `docs/screenshots/`
captures from the current 0.1.45 VICE run (including the ghost-joker table
card and the centred round-over score row). No production code or layout
changed.

0.1.44 alternate suit sort verification (full VICE suite rerun):
`make`, `make test` (map/parity, 57 engine + 4 ASan UI text tests, 1,500
rules, 401 AI baseline, 200-game battle), `make d64` and the full
`make vice-test` (56/56 scenarios) passed. `28_frame_budget` ran 57 jobs with
worst 19,406 cycles <= 19,656 (min 530); `27_cpu_ai_budget`
measured 2,658,417 cycles <= 2,948,400; `38_meld_focus_redraw` passed in
7 jobs; `42_intro_slide` observed 10 felt strips -> stock -> 33 card draws;
`43_confetti_fall` observed sprites enabled, 141 increasing falling-Y updates,
X registers `$30`..`$3E` and `$D010 = $C0`; `44_joker_add` observed the joker
returned to hand with the must-meld obligation; new `45_sort_alt` observed
real SORT input change a hearts/clubs/diamonds hand to alternating H-C-D
blocks with the joker first. The run also exposed that the old `iec_writeb()`
if/else made 1-bits one cycle shorter, causing the 1541 to NAK byte `0x64`
(checksum `0x0464`) and truncate `ZOLIKY.SAV` at 6 bytes; writing DATA
branchlessly fixed it and `37_corrupt_save` wrote the full 1,180 B save.
Production map at 0.1.44: code 37 318 B, data 2 006 B, BSS 0 B, 69 B free
before the stack at `$A261`, 683 B stack (267 B STACK `$A261–$A36C` / 265 B
usable, 407 B static frames, 9 B `sstack`, worst dynamic path 0 B, margin
265 B), `ai_code`/`bss_ai` ending `$B9FF` (1 B before `mus_r1`), `bss_high`
ending `$C61F` (3 B before `mus_r2`), PRG 51 201 B. Tightest scripted build
`38_meld_focus_redraw` (step 33) ends `$A256` with 11 B free (37 376 B code +
2 006 B data, STACK 302 B usable); `22_read_wedge` ends `$A248` (25 B free,
37 362 B code + 2 006 B data, STACK 263 B usable); `44_joker_add` ends
`$A249` (24 B free, 37 344 B code + 2 025 B data, STACK 301 B usable);
`45_sort_alt` ends `$A1BD` (164 B free, 37 207 B code + 2 022 B data,
STACK 301 B usable); `30_wide_meld` ends `$A225` (60 B free),
`31_title_music` ends `$A20E` (83 B free), `27_cpu_ai_budget` ends `$A1D9`
(136 B free, STACK 215 B usable), `19_cpu_ai_hard` ends `$A1BB` (166 B free).

0.1.45 ghost joker suit + round-over score row verification (full VICE suite
rerun): `make`, `make test` (map/parity, 57 engine + 4 ASan UI text tests,
1,500 rules, 401 AI baseline, 200-game battle), `make d64` and the full
`make vice-test` (57/57 scenarios) passed. `28_frame_budget` ran 57 jobs with
worst 19,267 cycles <= 19,656 (min 379); `27_cpu_ai_budget`
measured 2,658,773 cycles <= 2,948,400; `38_meld_focus_redraw` passed in
7 jobs; `42_intro_slide` observed 10 felt strips -> stock -> 33 card draws;
`43_confetti_fall` observed sprites enabled, 141 increasing falling-Y updates,
X registers `$30`..`$3E` and `$D010 = $C0`; `44_joker_add` observed the joker
returned to hand with the must-meld obligation; `45_sort_alt` returned H-C-D
with the joker first; new `46_ghost_suit` verified ghost Q♥/Q♠/Q♦/Q♣ mini
cards place each represented suit's `pip_small` pattern in the visible
left-half bitmap cell (the 11_meld_open screenshot also shows 6♥ for the
table run joker and the round-over screenshot shows SCORE on row 10 between
the row 8 and row 12 blue lines); `37_corrupt_save` wrote the full 1,180 B
save. Production map at 0.1.45: code 37 281 B, data 2 006 B, BSS 0 B,
106 B free before the stack at `$A261`, 683 B stack (267 B STACK
`$A261–$A36C` / 265 B usable, 407 B static frames, 9 B `sstack`, worst
dynamic path 0 B, margin 265 B), `ai_code`/`bss_ai` ending `$B9FF` (1 B
before `mus_r1`), `bss_high` ending `$C61F` (3 B before `mus_r2`), PRG
51 201 B. Tightest scripted build `38_meld_focus_redraw` (step 33) ends
`$A237` with 42 B free (37 345 B code + 2 006 B data, STACK 302 B usable);
`22_read_wedge` ends `$A229` (56 B free, 37 331 B code + 2 006 B data, STACK
263 B usable); new `46_ghost_suit` ends `$A17E` (227 B free, 37 156 B code +
2 010 B data, STACK 299 B usable); `44_joker_add` ends `$A22C` (53 B free,
37 315 B code + 2 025 B data, STACK 301 B usable); `45_sort_alt` ends
`$A19D` (196 B free, 37 175 B code + 2 022 B data, STACK 301 B usable);
`30_wide_meld` ends `$A205` (92 B free), `31_title_music` ends `$A1EE`
(115 B free), `27_cpu_ai_budget` ends `$A1B6` (171 B free, STACK 215 B
usable), `19_cpu_ai_hard` ends `$A19B` (198 B free).

0.1.43 joker add-return verification (full VICE suite rerun):
`make`, `make test` (map/parity, 56 engine + 4 ASan UI text tests, 1,500
rules, 401 AI baseline, 200-game battle), `make d64` and the full
`make vice-test` (55/55 scenarios) passed. `28_frame_budget` ran 57 jobs with
worst 19,406 cycles <= 19,656 (min 530); `27_cpu_ai_budget`
measured 2,658,780 cycles <= 2,948,400; `38_meld_focus_redraw` passed in
7 jobs; `42_intro_slide` observed 10 felt strips -> stock -> 33 card draws;
`43_confetti_fall` observed sprites enabled, 141 increasing falling-Y updates,
X registers `$30`..`$3E` and `$D010 = $C0`; new `44_joker_add` observed the
joker returned to hand with the must-meld obligation after adding 6♥ to the
table 5-joker(6)-7♥ run during an unopened opening-met turn; `37_corrupt_save`
wrote the full 1,180 B save. Production map at 0.1.43: code 37 321 B, data
2 006 B, BSS 0 B, 66 B free before the stack at `$A261`, 683 B stack (267 B
STACK `$A261–$A36C` / 265 B usable, 407 B static frames, 9 B `sstack`, worst
dynamic path 0 B, margin 265 B), `ai_code`/`bss_ai` ending `$B9FD` (3 B before
`mus_r1`), `bss_high` ending `$C61F` (3 B before `mus_r2`), PRG 51 201 B.
Tightest scripted build `38_meld_focus_redraw` (step 33) ends `$A259` with
8 B free (37 379 B code + 2 006 B data, STACK 302 B usable); `44_joker_add`
ends `$A24F` (18 B free, 37 350 B code + 2 025 B data, STACK 301 B usable);
`22_read_wedge` ends `$A24B` (22 B free, 37 365 B code + 2 006 B data, STACK 263 B usable), `30_wide_meld` ends `$A22B` (54 B free), `31_title_music` ends `$A211` (80 B free), `27_cpu_ai_budget` ends `$A1D9` (136 B free, STACK 215 B usable), `19_cpu_ai_hard` ends `$A1BE` (163 B free).

0.1.42 confetti spread + status-row border fix verification (full VICE suite
rerun): `make`, `make test` (map/parity, 55 engine + 4 ASan UI text tests,
1,500 rules, 401 AI baseline, 200-game battle), `make d64` and the full
`make vice-test` (54/54 scenarios) passed. `28_frame_budget` ran 57 jobs with
worst 19,354 cycles <= 19,656 (min 573); `27_cpu_ai_budget` measured 2,663,632
cycles <= 2,948,400; `38_meld_focus_redraw` passed in 7 jobs; `42_intro_slide`
observed 10 felt strips -> stock -> 33 card draws; `43_confetti_fall` observed
sprites enabled, 141 increasing falling-Y updates, X registers `$30`..`$3E`
and `$D010 = $C0` (full-width pieces 24–294 px inside the 320 px screen);
`37_corrupt_save` wrote the full 1,180 B save. Production map at 0.1.42: code
37 267 B, data 2 006 B, BSS 0 B, 120 B free before the stack at `$A261`, 683 B
stack (273 B STACK `$A261–$A372` / 271 B usable, 401 B static frames, 9 B
`sstack`, worst dynamic path 0 B, margin 271 B), `ai_code`/`bss_ai` ending
`$B9FB` (5 B before `mus_r1`), `bss_high` ending `$C61F` (3 B before `mus_r2`),
PRG 51 201 B. Tightest scripted builds `38_meld_focus_redraw` (step 33) and
`22_read_wedge` (step 99) end `$A220` / `$A215` with 65 B / 76 B free (37 322 B
/ 37 311 B code + 2 006 B data; STACK usable 308 B / 269 B); `30_wide_meld`
step 27 ends `$A1EF` (114 B free), `31_title_music` step 28 ends `$A1DB`
(134 B free), `27_cpu_ai_budget` step 22 ends `$A1A0` (193 B free),
`19_cpu_ai_hard` step 20 ends `$A188` (217 B free).

0.1.41 new-game intro + falling confetti verification (full VICE suite
rerun): `make`, `make test` (map/parity, 55 engine + 4 ASan UI text tests,
1,500 rules, 401 AI baseline, 200-game battle), `make d64` and the full
`make vice-test` (54/54 scenarios including new `42_intro_slide`,
`43_confetti_fall`) passed. `28_frame_budget` ran 57 jobs with worst 19,351
cycles <= 19,656; `27_cpu_ai_budget` measured 2,659,913 cycles <= 2,948,400;
`38_meld_focus_redraw` passed in 7 jobs; `42_intro_slide` observed 10 felt
strips -> stock -> 33 card draws; `43_confetti_fall` observed sprites enabled
plus 141 increasing falling-Y updates; `37_corrupt_save` wrote the full
1,180 B save after aligning `iec_writeb()` to 64 bytes so its bit-loop branch
cannot cross a page boundary. Production map at 0.1.41: code 37 293 B, data
2 006 B, BSS 0 B, 94 B free before the stack at `$A261`, 683 B stack (273 B
STACK `$A261–$A372` / 271 B usable, 401 B static frames, 9 B `sstack`, worst
dynamic path 0 B, margin 271 B), `ai_code`/`bss_ai` ending `$B9FB` (5 B before
`mus_r1`), `bss_high` ending `$C61F` (3 B before `mus_r2`), PRG 51 201 B.
Tightest scripted builds `38_meld_focus_redraw` (step 33) and `22_read_wedge`
(step 99) end `$A232` / `$A22C` with 47 B / 53 B free (37 340 B / 37 334 B
code + 2 006 B data; STACK usable 308 B / 269 B); `30_wide_meld` step 27 ends
`$A204` (93 B free), `31_title_music` step 28 ends `$A1F0` (113 B free),
`27_cpu_ai_budget` step 22 ends `$A1B5` (172 B free), `19_cpu_ai_hard` step
20 ends `$A19D` (196 B free).

0.1.40 targeted redraw verification (full VICE suite rerun): `make`,
`make test` (map/parity, 55 engine + 4 ASan UI text tests, 1,500 rules, 401
AI baseline, 200-game battle), `make d64` and the full `make vice-test`
(52/52 scenarios including new `40_menu_redraw`, `41_help_redraw` and updated
`35_settings_redraw`, `36_over_redraw`, `39_title_menu_redraw`) passed.
`28_frame_budget` ran 54 jobs with worst 19,556 cycles <= 19,656;
`27_cpu_ai_budget` measured 2,659,336 cycles <= 2,948,400 (150 frames, Hard AI
work budget; the pre-0.1.37 50-frame ceiling was stale and failed identically
on the 0.1.39 baseline); `38_meld_focus_redraw` passed in 7 jobs. Production
map at 0.1.40: code 37 280 B, data 2 039 B, BSS 0 B, 74 B free before the stack
at `$A261`, 683 B stack (273 B STACK `$A261–$A372` / 271 B usable, 401 B static
frames, 9 B `sstack`, worst dynamic path 0 B, margin 271 B), `ai_code`/`bss_ai`
ending `$B9FB` (5 B before `mus_r1`), `bss_high` ending `$C61F` (3 B before
`mus_r2`), PRG 51 201 B. Tightest scripted builds `38_meld_focus_redraw` (step
33) and `22_read_wedge` (step 99) end `$A244` / `$A243` with 29 B / 30 B free
(37 325 B / 37 324 B code + 2 039 B data; STACK usable 308 B / 269 B);
`27_cpu_ai_budget` step 22 ends `$A1C9` (152 B free), `19_cpu_ai_hard` step 20
ends `$A1AE` (179 B free), `30_wide_meld` step 27 ends `$A218` (73 B free),
`31_title_music` step 28 ends `$A201` (96 B free).

0.1.39 title menu verification (full VICE suite not rerun): `make`,
`make test`, `make d64` passed; production title screen screenshot and
targeted VICE scenarios `39_title_menu_redraw` (`menu_draw=1 hint=1
item_draws=13`), `38_meld_focus_redraw` (7 jobs), `05_menu` and
`31_title_music` passed; scripted tightest builds `22_read_wedge` step 99 and
`38_meld_focus_redraw` step 33 compile and pass `tools/check_map.py`. Production map at 0.1.39: code 37 280 B (−16),
data 2 028 B, BSS 0 B, 85 B free before the stack at `$A261`, 683 B stack
(273 B STACK `$A261–$A372` / 271 B usable, 401 B static frames, 9 B
`sstack`, worst dynamic path 0 B, margin 271 B), `ai_code`/`bss_ai` ending
`$B90A` (246 B before `mus_r1`), `bss_high` ending `$C61F` (3 B before
`mus_r2`), PRG 51 201 B. Tightest scripted builds `22_read_wedge` (step 99)
and `38_meld_focus_redraw` (step 33) end `$A24A` with 23 B free (37 342 B
code + 2 028 B data; STACK 683 B, usable 269 B and 308 B respectively);
`27_cpu_ai_budget` step 22 ends `$A1C7` (154 B free), `19_cpu_ai_hard` step 20
ends `$A1BF` (162 B free). The `31_title_music` step-28 hook build now also
compiles and passes `tools/check_map.py` after moving `diag_cols` from
`bss_high` to `bss_ai` (its `bss_ai`/`ai_code` end `$B912`, 238 B before
`mus_r1`; production is unchanged with `diag_cols` still in zero page).

0.1.38 meld focus verification (full VICE suite not rerun): `make test`,
`make`, `make d64` passed; targeted VICE scenarios `38_meld_focus_redraw`,
`11_meld_open`, `12_meld_add`, `13_meld_swap`, `19_cpu_ai_hard`,
`28_frame_budget` (62 jobs, worst 17,880 cycles, min 514),
`29_key_edge_redraw`, `30_wide_meld` passed; all tightest/representative
scripted builds compile and pass `tools/check_map.py`. Production map at
0.1.38: code 37 296 B, data 2 028 B, BSS 0 B, 69 B free before the stack at
`$A261`, 683 B stack (273 B STACK `$A261–$A372` / 271 B usable, 401 B static
frames, 9 B `sstack`, worst dynamic path 0 B, margin 271 B), `ai_code`/`bss_ai`
ending `$B90A` (246 B before `mus_r1`), `bss_high` ending `$C61F` (3 B before
`mus_r2`), PRG 51 201 B. Tightest scripted builds `22_read_wedge` (step 99)
and `38_meld_focus_redraw` (step 33) end `$A25A` with 7 B free (37 358 B
code + 2 028 B data; STACK 683 B, usable 269 B and 308 B respectively);
`27_cpu_ai_budget` step 22
ends `$A1D7` (138 B free), `19_cpu_ai_hard` step 20 ends `$A1CF` (146 B free).

0.1.37 AI engine verification (full VICE suite intentionally not rerun per
request): `make test` passed (map/parity, 55 engine + 4 UI text tests, 1,500
rules, 401 AI legality/baseline cases, 200-game battle smoke), `make` and
`make d64` passed, tightest/representative scripted builds (`22_read_wedge`
step 99, `27_cpu_ai_budget` step 22, `19_cpu_ai_hard` step 20,
`30_wide_meld` step 30, `33_async_save` step 31, `37_corrupt_save` step 32)
compiled and passed `tools/check_map.py`, and the CPU-hard hook state
(round 4, opened, 1 meld, 7 cards) was reproduced on the host. External
`ai_battle` runs: 10,000 Hard-vs-Hard games (0 stalls, 0 invariant/engine
errors, avg 9.9 rounds, max 40) plus Hard 731–269 Normal, Normal 206–794 Hard,
Hard 950–50 Easy and Easy 34–966 Hard over 1,000 games each. Production
map at 0.1.37: code 37 224 B, data 2 028 B, BSS 0 B, 141 B free before the
stack at `$A261`, 683 B stack (273 B STACK `$A261–$A372` / 271 B usable,
401 B static frames, 9 B `sstack`, worst dynamic path 0 B, margin 271 B),
`ai_code`/`bss_ai` ending `$B90A` (246 B before `mus_r1`), `bss_high` ending
`$C61F` (3 B before `mus_r2`), PRG 51 201 B.

0.1.36 full VICE run: **48 checks, 0 failures** (the dump/screenshot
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
are left-aligned (the then-separate `rank_cells`/`star_cell` copies were
later removed as duplicates of `font_glyphs`), corner suit pips reuse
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
pressing M, frozen at frame 80 in the shots run) that shows the red
`INVALID MELD - CHECK CARDS` message, and step 4 exercises the pause menu,
save, quit, continue and load paths.

### Additional manual/exploratory runs done during development

* Long autoplay runs (step 10: draw, discard, 200-frame cycle) reached round
  34 with `CPU ... OPENED`, a 1-meld table and the CPU flashing its new
  meld, proving the then-current AI works on the real 6502 build (not just
  the host).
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
* Long multi-game stability is covered by the host `ai_battle` suite (e.g.
  10,000 seeded Hard-vs-Hard games) and the 120-game random engine simulation;
  the scripted VICE suite still uses its fixed scenarios.

## 6. Reproducing the results

```sh
make            # build/zoliky64.prg via tools/oscar64-src/bin/oscar64
make d64        # build/zoliky64.d64 (ZOLIKY64.PRG + room for ZOLIKY.CFG/.SAV)
make core-test  # fastest host-C core checks (62 engine + 6 property tests; no UI/VICE)
make test       # map/parity + 62 engine + 6 core property + 4 ASan UI text + 1,500 rules + 401 AI baseline + 200-game battle
make ai-battle  # fast full-game AI battle (BATTLE_GAMES=10000 for a long run)
make vice-test  # 60 scripted VICE checks (needs x64sc + c1541)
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
