# Rules & Configuration

Zoliky/64 implements the rules of the sibling web project **zoliky-95**
(`/Users/radekstepan/dev/zoliky-95`, TypeScript). The rules engine in `src/game/`
is a line-by-line port of zoliky-95, verified with host unit tests and the
1,500-case differential rules test. The CPU opponent started from the
zoliky-95 AI and now has a stronger Hard engine (complete meld generation,
beam planner, lay-offs, discard pickups, Jolly Hand and safe joker swaps)
checked by a fast full-game battle suite and a legality/baseline-dominance
regression over the original 401 exported AI positions (see [TESTING.md](TESTING.md)).
Where `prompt.md` suggested generic, configurable Czech Rummy rules, the
implementation follows the zoliky-95 house ruleset chosen for this game; this
document lists every rule and where each parameter lives so other house rules
can be derived.

## The zoliky-95 ruleset as implemented

### Cards and deal

| Rule | Value | Source |
|---|---|---|
| Deck | 2 × 52 standard French cards + 4 jokers = **108 cards** | `NUM_CARDS` in `src/game/cards.h` |
| Card ids | `id 0..107`; `id % 54` selects the copy, `0..51` natural card code, `52..53` jokers | `src/game/cards.c` |
| Natural card code | `suit * 13 + rank`; suits hearts, spades, diamonds, clubs; ranks 2…10, J, Q, K, A | `cards.h` |
| Hand sizes | human 13, CPU 12 after the deal (both play with 13 after drawing) | `game_init()` in `src/game/engine.c` |
| Opening deal | 12 cards to each player, then **Joker hunt**: the bottom three stock cards are inspected and any joker found is moved to the human hand | `game_init()` |
| The Jolly Card | the bottom stock card is placed face up beside the stock (`hasBottom`, `bottom`) | `game_init()` |
| First turn | the human starts in the action phase and opens the game by discarding one card (no draw) | `game_init()` |
| Shuffle | Fisher–Yates using the platform RNG (`rng_next()`; seeded from SID noise + raster + CIA timer on the C64) | `shuffle_cards()` |

### Round counter and melding phases

`GameState.round` starts at 1 and is incremented after **every** discard (by
either player), exactly like zoliky-95.

| Round | What is allowed |
|---|---|
| 1 and 2 | Draw and discard only. No melds, no joker swaps, no Jolly Hand, no taking the discard pile. |
| 3 and later | Normal game: draw from stock or take the top discard, meld, extend melds, swap jokers, take the Jolly Hand, discard. |

### Combinations (melds)

Validated by `rules_validate()` in `src/game/rules.c`, arranged by
`rules_organize()`:

* **Set** – 3 or 4 cards of the same rank with distinct suits. A second copy
  of the same suit (from the second deck) is not allowed. A set can be
  extended up to 4 cards. A joker may stand in for a missing card.
* **Run** (sequence) – 3 or more consecutive ranks of the same suit. The ace
  may be low (A-2-3) or high (Q-K-A); wrapping is not allowed. Jokers fill
  gaps (never two jokers adjacent). The longest accepted run is **14 cards**:
  all 13 natural ranks plus a joker (zoliky-95 parity organizes the joker as a
  duplicate ace at the high end when the natural ace is low) or 12 natural
  cards plus two jokers; 15+ cards fail validation. The UI clips a 14-card
  meld inside the 29-column meld area and marks the meld header with `+`.
* **Jokers** take the value of the card they represent. `rep` stores the
  represented card code (0..51) or `NO_REP` (0xFF). `rules_organize()`
  recomputes every run joker representation from the natural cards (never
  preserving a stale ghost rank across an added card or a set-to-run
  reinterpretation) and follows the same high-first Ace orientation as
  validation, so a legal high run `3..A` stays in `3,4,...,K,A` order while
  ace-low runs use `A,2,3,...`. Multi-joker run ends follow validation's
  one-joker-per-end placement, so the displayed card values sum to
  `rules_validate().points`. Sets keep an existing joker claim only when its
  rank matches the natural rank and its suit is unused, otherwise missing
  suits are filled deterministically. Melds with more than the deck's four
  jokers are rejected. Invalid melds are returned untouched by
  `rules_organize()`.
* **Pinned table jokers on additions**: `rules_validate_fixed()` treats every
  table joker with a known `rep` as the represented card when validating a
  combined meld, so adding cards cannot reinterpret an existing ghost joker
  into a different rank/suit. An addition is accepted only when the resulting
  meld is valid with all pinned jokers left in place: at most one pinned
  joker, no new joker added alongside a pinned joker, and a combined run
  shorter than 12 cards (long ace runs can flip high/low orientation). Melds
  that would need a joker to move are rejected with `RES_ERR_CANNOT_ADD`
  (e.g. adding `6` to `8,9,10,J` plus a ghost `Q` joker, which wildcard
  validation would accept as `6,7(joker),8,9,10,J`). Adding a new joker to a
  pure meld is still allowed. A single natural card matching a table joker's
  `rep` is handled as a swap (or, for a 3-card set, completes the set and
  moves the conflicting joker to the missing fourth suit).
* **Card points** (`rank_value`, `card_value`): 2–10 = face value, J/Q/K = 10,
  A = 10 in sets and ace-high runs (or 1 in an ace-low run). A meld's points
  are the sum of its cards with jokers counting as the card they represent.

### Opening requirement

A player (human or CPU) is **unopened** until, in one turn, they place new
melds that

1. total **at least 36 points** (`turnPoints >= 36`), and
2. contain at least one **pure run** (a run with no joker).

The opening is checked when the turn's discard is made
(`game_attempt_discard()`): if both conditions hold, `hasOpenedHuman` (or
`hasOpenedCpu`) becomes true. Before opening, a player may add cards to melds
they created that turn, but may only extend existing table melds or swap
jokers once the opening conditions are met in the current turn. A player
cannot go out without having opened (`RES_ERR_CANNOT_WIN_UNOPENED`). A meld
or addition that would empty an unopened hand is rejected with
`RES_ERR_CANNOT_WIN_UNOPENED` without changing the state, unless that action
completes the opening in the same turn.

### Turn actions

* **Draw phase**: draw the top stock card, or (round ≥ 3) take the top
  discard. Taking from the discard marks `drawnFromDiscardId`; that card must
  be melded this turn before discarding (`RES_ERR_MUST_MELD_DISCARD`).
  Melding or adding it, or swapping it into a table joker meld, marks
  `discardCardUsed` and fulfils the requirement. The hand limit is checked
  before popping the stock/discard or reshuffling the discard pile, so a
  draw attempted at `MAX_HAND` fails without losing or moving any card.
  *Intentional fix vs zoliky-95:* card id 0 (2♥ of deck 1) is a valid pickup.
  zoliky-95 tests `if (state.drawnFromDiscardId)`, so JavaScript treats id 0 as
  falsy and skips the requirement; the C port uses the `NO_CARD` (0xFF)
  sentinel, so the rule and `undoDraw` work for every card, including id 0
  (covered by `discard_draw_card_zero_requirement`).
* **Action phase** (after drawing):
  * meld any selection of cards into a new meld (`game_attempt_meld`),
  * add selected cards to an existing meld (`game_add_to_meld`). A single
    natural card that takes a table joker's represented place is resolved as
    a joker swap: the card takes the joker's slot, the joker returns to the
    hand and must be melded before discarding (`RES_ERR_MUST_MELD_JOKER`).
    In the UI, when exactly one card is selected during the action phase,
    pressing Up from the action bar to the table focuses the first meld that
    could accept it (`game_find_add_meld()`): melds are checked in table
    order, using the same opening gate as adding (opened, opening conditions
    met this turn, or created this turn) and pinned-joker combined-card
    validation (plus matching swap targets); if no meld fits, focus stays on
    the first meld. Non-swap additions to melds with pinned jokers (including
    multi-joker melds) are rejected with `RES_ERR_CANNOT_ADD` rather than
    moving a table joker.
    Runs always allow this replacement; sets need four cards to swap, so
    adding the matching fourth card to a 3-card set instead reassigns the
    joker to the missing suit. A full swap table (`RES_ERR_TABLE_FULL`)
    leaves the state unchanged,
  * swap a joker from a table meld (`game_attempt_joker_swap`): requires the
    player to be opened or to have met the opening conditions in the current
    turn (`game_is_opening_met()`), the meld to contain a joker with a known
    represented card, the matching natural card in hand (same card code);
    sets must have 4 cards to swap. The joker goes into the hand and the
    swapped-in card takes its place; the joker must then be melded before
    discarding (`RES_ERR_MUST_MELD_JOKER`). At most `MAX_SWAPS` (4) joker
    swaps can be recorded per turn; a further swap is rejected with
    `RES_ERR_TABLE_FULL` without changing the state.
  * discard exactly one selected card (`game_attempt_discard`). Every
    precondition (phase, Jolly Hand, opening, discard-take and swapped-joker
    obligations, card in hand, unopened go-out) is checked before any state is
    changed, so a failed discard leaves the hand, table melds, opening flag
    and turn counters untouched.
* **Going out**: discarding, melding or adding the last card(s) wins the game
  for that player. An unopened player may only go out on the action that also
  completes the opening (36+ points with a pure run this turn); meld/add
  attempts that would empty the hand without satisfying the opening are
  rejected with `RES_ERR_CANNOT_WIN_UNOPENED` and leave the state unchanged.
* **Undo**: before discarding, eligibility and dispatch live in the engine
  (`game_undo_kind()` / `game_undo()`), which classifies the turn and calls
  the explicit inverse operation:
  * taking from the discard pile can be undone (`game_undo_draw`) if no meld,
    addition or swap has happened this turn; stock draws are not undoable;
  * the Jolly Hand take can be undone before any meld/addition/swap
    (`game_undo_jolly`); the Jolly Card is stored in `bottom` while
    `hasBottom` is false, so undo finds and removes it by id rather than
    assuming it is still the last hand card;
  * melds and additions placed this turn can be taken back while the player
    is still unopened (the UI calls `game_cancel_turn_melds()`); if restoring
    them would exceed `MAX_HAND`, the call returns `RES_ERR_TABLE_FULL` and
    leaves the state untouched instead of dropping cards. When reverting an
    addition, all remaining table cards have their joker `rep` cleared before
    `rules_organize()` rebuilds the meld from the remaining natural cards, so
    a removed rank cannot leave a stale ghost-joker representation. Joker
    swaps are not undone and a swapped joker's meld obligation remains;
    cancelling after a discard-take swap keeps `discardCardUsed` set because
    that card stays on the table.

### Hand sorting

`sort_hand()` places jokers first, then natural cards by rank ascending
within each suit. Suit blocks alternate red and black colours wherever the
present suits allow it: all four suits keep hearts, spades, diamonds, clubs
(H-S-D-C, red-black-red-black); without spades H-D-C becomes H-C-D and
without diamonds H-S-C becomes S-H-C, so the remaining suits still alternate.
Two suits of the same colour (or a single suit) keep their canonical order
because no colour alternation is possible. Equal cards keep their relative
order (stable sort). Sorting is disabled during the Jolly turn.

### Jolly Hand (face-up Jolly Card)

From round 3, an unopened player whose hand has exactly **12 cards** in the
draw phase may take the face-up bottom card (the Jolly Card) instead of
drawing (`game_attempt_jolly`, `game_can_take_jolly`):

* the player must meld all cards except one, then discard the last card
  (`RES_ERR_JOLLY_MUST_MELD`);
* the take can be undone before any meld is placed (`game_undo_jolly`);
  sorting the hand is disabled during the Jolly turn, and undo still finds
  the card by id if the array was reordered;
* once the player has opened, the Jolly Hand is no longer available
  (`RES_ERR_JOLLY_OPENED`).

### CPU opponent

The AI engine lives in `src/game/ai.c` and is deterministic given the game
state (plus `rng_next()` for Easy random discards and the Normal 50% swap
skip).

* **Meld generation** enumerates every valid 3–5-card set and run available
  from the 13-card hand: sets of 3–4 cards with distinct suits and 0–3
  jokers; runs over rank intervals with ace-low, duplicate-card choices,
  joker gaps and joker end extensions. Each candidate stores its card mask
  and `(points << 1) | pureRun` in a compact 392-entry table (the pure-run
  bit is tracked only while unopened). Disjoint masks are combined with `+`
  rather than chained `|` because of the Oscar64 v1.32.273 codegen issue
  noted in [ARCHITECTURE.md](ARCHITECTURE.md).
* **Planner** is a bounded beam search (`AI_BEAM_WIDTH=16`) over disjoint
  candidates. States keep `(cards << 8) | points` plus a pure-run flag and up
  to four selected meld masks; each candidate merges the existing beam with
  states that add the candidate, keeping the top 16 deduplicated masks by
  score. When unopened, pure-run candidates are processed in a first pass,
  impure states are dropped after that pass, and the final state must contain
  a pure run with at least 36 points; this guarantees the opening rule is
  visible to the planner. Ties prefer pure states.
* **Hard turn pipeline** (`ai_cpu_draw_choice()` / `ai_cpu_move()`):
  * at draw time, takes the Jolly Card only when a complete 12-card meld
    plan leaves at most one card to discard; takes the top discard only when
    the planned turn actually uses it (meld, lay-off or swap);
  * evaluates legal single joker swaps on table melds (sets need four cards;
    runs are allowed) by substituting the natural card into the table meld
    and putting the joker into a trial hand; the acquired joker must be used
    by the plan, and a swap is chosen only when it improves the plan;
  * after playing new melds, lays off leftover cards onto any table/new meld
    where the addition is valid, iterating to a fixed point. New melds are
    organized with their joker representations while planning; lay-offs skip
    melds containing a joker once that meld already has a planned addition,
    reject a card that matches a joker's represented card, and validate
    combined additions with `rules_validate_fixed()` so a lay-off never moves
    an existing table joker; joker replacements stay in the explicit swap
    planner instead of becoming implicit obligations. While unopened it
    protects the pure-run opening and refuses additions that would reduce a
    new meld's points or destroy its purity; obligations for a taken discard
    or swapped joker are enforced before the discard;
  * discards from the remaining hand using rank/suit presence masks,
    duplicate-card penalties, visible dead-card bitsets built from table and
    discard piles, avoidance of cards that fit table melds (stronger when the
    human has at most two cards) and observed-card danger weights. Rounds 1–2
    use the same discard heuristic without melding.
* **Work budget**: `AI_WORK_LIMIT` in `src/game/ai.h` is 3,200 units;
  generating a candidate costs 4 units, scanning a beam state 1 unit, and
  each lay-off/fit validation 12 units. `ai_work_used`, `ai_budget_hits` and
  `ai_cand_limit` are reset per turn and exported for tests/diagnostics. If
  the budget trips during the planner, the current beam/melds are dropped to
  the best legal partial result (or just a legal discard); lay-off validation
  stops cleanly. A 13-card four-joker Hard hand still trips the budget as
  required by the VICE budget hook, while retaining a legal discard.
* **Difficulties** (`DIFF_EASY`, `DIFF_MEDIUM`, `DIFF_HARD`, chosen on the
  title screen and stored in `ZOLIKY.CFG`):
  * Easy — random natural discard, at most one new meld per turn, no joker
    swaps, no smart discard/Jolly pickup, no lay-offs; candidate cap 64;
  * Normal — deterministic discard scoring without the Hard defense terms,
    normal melds, skips joker swaps with probability 1/2
    (`rng_next() & 0x80`), no smart discard/Jolly pickup, no lay-offs;
    candidate cap 160;
  * Hard — full pipeline above (smart draw/Jolly, swap evaluation, lay-offs,
    Hard discard defense), candidate cap 392.
* CPU rounds 1–2 still draw stock only and never meld; the UI paces the CPU
  turn over several steps (`cpu_tick` in `src/c64/ui_game.c`) and shows
  discard pickups, Jolly takes, swaps, new melds and lay-offs.

### Scoring and Hall of Fame

* A win scores **+ the number of cards left in the loser's hand**; a loss
  scores **− the number of cards left in your own hand** (int8).
* The result is shown on the round-over screen together with rounds played,
  difficulty and "NEW HIGH SCORE!" if it entered the Hall of Fame.
* The Hall of Fame keeps the best **5** scores (`HOF_MAX` in `storage.h`),
  sorted descending, with difficulty and rounds; ties go below. It is shown
  from *Title → HIGH SCORES* and saved immediately in `ZOLIKY.CFG` on
  **drive 8** (the D64 attached by `./zoliky64.sh` / `make run`, i.e.
  `build/zoliky64.d64`). Without a drive-8 disk image the game runs but
  cannot persist scores or settings.
* A game is a single round: the round-over screen offers `PLAY AGAIN` or
  `MAIN MENU`.

## Runtime-configurable options

Stored in `ZOLIKY.CFG` (33 bytes) and editable on the **SETTINGS** screen
(changes are saved immediately):

| Option | Values | Effect |
|---|---|---|
| `difficulty` | Easy / Normal / Hard | CPU difficulty (also selectable on the title screen `DIFF` row) |
| `sfx_on` | 0 / 1 | SID sound effects |
| `music_on` | 0 / 1 | SID background soundtrack (BAL8TRO by Jammer) |
| `table_color` | 0 = green, 1 = blue | Felt colour on the table screen |
| `hof` | 5 entries | High scores (score, rounds, difficulty, won), shown aligned under `RANK SCORE LEVEL ROUNDS RESULT` |

Saved games (`ZOLIKY.SAV`) contain the complete `GameState` (hands, stock,
discard, table melds, round, opening flags, Jolly Card, counters) and can be
continued from the title (`CONTINUE`) or the pause menu (`LOAD GAME`).

## House-rule parameters and where to change them

The zoliky-95 ruleset is fixed in the code as compile-time constants; there is
no rules editor screen (the 64 KB C64 build runs close to its memory limit).
The table below lists every parameter that a different variant would touch.

| Parameter | Current value | Where |
|---|---|---|
| Decks / jokers / deck size | 2 × 52 + 4 jokers = 108 | `NUM_CARDS`, `NUM_SUITS`, `NUM_RANKS`, `NUM_CARD_CODES`, jokers `52..53` in `src/game/cards.h`, `src/game/cards.c` |
| Cards dealt | human 13, CPU 12 (deal loops) | `game_init()` in `src/game/engine.c` |
| Joker hunt (bottom 3 cards) | on | `game_init()` loop `for (k = 2; k >= 0; k--)` |
| Face-up Jolly Card | bottom card | `game_init()` (`g->bottom`) and `game_attempt_jolly()` |
| No-melding rounds | round < 3 | `game_attempt_meld`, `game_add_to_meld`, `game_draw_card`, `game_attempt_jolly`, `game_cpu_think` in `engine.c` |
| Opening points | 36 | `game_is_opening_met`, `game_add_to_meld`, `game_attempt_discard`, `ai_cpu_move` |
| Opening pure-run requirement | required | `game_has_pure_run_this_turn`, `game_is_opening_met`, AI `play` condition |
| Set size | 3–4, unique suits | `rules_validate()` in `rules.c` |
| Run length | 3–14, ace low or high (15+ rejected) | `rules_validate()` / `try_sequence()` |
| Joker swap rules | opened or opening met this turn, 4-card sets only, matching natural card; single-card add delegates to swap | `game_attempt_joker_swap()`, `game_add_to_meld()` in `engine.c` |
| Jolly Hand | round ≥ 3, unopened, 12 cards | `game_can_take_jolly()`, `game_attempt_jolly()` in `engine.c` |
| Card values | 2–10 face, J/Q/K 10, A 10 (1 low) | `rank_value()` / `card_value()` in `cards.c` |
| Win/loss score | ± cards left in the losing hand | `game_attempt_discard()`, `game_cpu_discard()` in `engine.c` |
| Hand / meld table limits | 16 cards, 16 melds, 16 meld cards, 16 additions, 4 swapped-joker slots | `MAX_HAND`, `MAX_MELDS`, `MAX_MELD_CARDS`, `MAX_ADDS`, `MAX_SWAPS` in `engine.h` |
| AI candidate / beam limits | difficulty caps 64/160/392, 16-state beam, 4 selected melds, 13-card hand | `AI_CAND_*`, `AI_BEAM_WIDTH`, `MAX_CAND`, `MAX_AI_HAND`, `MAX_AI_MELDS` in `ai.h` / `ai.c` |
| AI per-turn work budget | 3,200 units; generation 4, beam state 1, lay-off/fit check 12; overflow keeps best legal partial plan/discard | `AI_WORK_LIMIT` in `ai.h`, `ai_spend()` in `ai.c` |
| CPU pacing in the UI | 14/42/10 frame delays | `cpu_tick()` in `src/c64/ui_game.c` |
| CPU label | `CPU` | top bar in `src/c64/ui_game_render.c` and message strings in `src/c64/ui_game.c` |
| Hall of Fame size | 5 | `HOF_MAX` in `src/c64/storage.h` |

Changing any rule that affects decisions or validation must be mirrored in
the host tests (`tests/host/test_engine.c`) and the differential fixtures
(`tests/host/data/rules_cases.txt`, `tests/host/data/ai_cases.txt`). The
rules engine is completely separate from the C64 layer: `src/game/*.c`
compiles unchanged on a host with any C99 compiler.

## Fidelity verification

* `tests/host/test_engine.c` – **62** unit/integration tests covering the card
  model and colour-alternating hand sorting, deck creation, deterministic Joker hunt, set/run
  validation and joker organisation (including cancelling a 3-card set
  completion that restores the joker's original claim, the UI focus-jump
  target scan `game_find_add_meld()` (first matching meld, joker run,
  opening/created-meld gate, full meld skip, no state mutation), pinned table
  jokers blocking shifted additions such as adding `6` to `8,9,10,J` plus a
  ghost `Q` while allowing `7` or `6+7`, and the 14-card run legality pin,
  duplicate-Ace joker rep and 15-card rejection through `rules_validate()`,
  `rules_organize()` and `game_add_to_meld()`), direct-organizer stale-joker
  recomputation after a set-to-run reinterpretation (while the engine rejects
  moving pinned table jokers), high-run `3..A` ordering, and the crafted CPU
  lay-off keeping a two-joker table set unchanged and discarding instead, opening
  checks (including
  additions to old and newly created melds), drawing from stock/discard and
  undo, the card id 0 fix, joker swaps and obligations (including adding the
  represented natural card to a run or 4-card set and taking the joker back
  with its same-turn obligation), the discard-take + joker-swap regression,
  Jolly Hand errors/win/undo/edge guards, max-hand
  guards, going out, scoring, CPU draw sources, split CPU turn, complete meld
  generation (duplicate ranks, ace-low with extra suit cards, two-joker sets,
  joker-extended runs), Hard lay-off wins, useful discard pickup, CPU Jolly
  wins/refusals, swap planning and no-duplicate checks, work-budget fallback
  and difficulty caps, state-preserving error paths and a 120-game random
  simulation with full card-conservation/limit/meld invariants. All pass.
* `tests/host/diff_rules.c` – replays **1,500** meld validation and
  organisation cases exported from zoliky-95 (`tests/host/data/rules_cases.txt`):
  0 validation mismatches, 0 organisation mismatches. Twenty-five exported
  cases were intentionally corrected: 20 stale joker representations or
  non-canonical multi-joker end placements to the canonical C organiser
  result (11 set-rep, 4 run-rep and 5 multi-joker placement cases), and 5
  invalid melds whose legacy `OUT` cleared conflicting joker reps (the
  organizer now returns invalid melds untouched).
* `tests/host/test_core.c` – fast C-only property suite (`make core-test`,
  under 1 s, built under ASan/UBSan): exhaustive **3 796** valid runs and
  **377** valid sets, every valid one-card transition (including set↔run
  reinterprets), stale joker rep injection, random multi-step meld fuzzing,
  crafted CPU lay-off keeping pinned jokers, exhaustive pinned-joker addition
  checks (971 allowed / 219 210 rejected), the reported `8,9,10,J + ghost Q`
  / add `6` regression and >4-joker rejection: **224 441 checks / 133 738
  organiser calls**; `tests/host/ai_battle.c` and the engine random
  game invariants now also enforce canonical meld representations and
  preserved joker positions.
* `tests/host/diff_ai.c` – replays the 401-checked-in zoliky-95 AI positions as
  a **legality and baseline-dominance** regression: every new plan is legal
  (valid unique melds/lay-offs, legal swap with the acquired joker used, legal
  discard, opening rule when unopened), removes at least as many cards as the
  old TypeScript plan and opens whenever the old plan opened. Current result:
  `legal_failures=0 card_regressions=0 open_regressions=0` with 213 positions
  playing more cards and 188 tied (one tied position has lower points, which
  does not affect rounds or opening). The new Hard engine deliberately
  diverges from the old exact fixture (it finds more melds, lay-offs, pickups
  and useful swaps).
* `make ai-battle` (`tests/host/ai_battle.c`) – fast host battle harness that
  plays full games through the real engine and human action API, checking card
  conservation, `game_state_valid()`, every table meld and engine return code
  after every action. Verified externally with 10,000 Hard-vs-Hard games: 0
  stalls, 0 invariant errors, 0 engine errors, average 10.0 rounds, max 40
  rounds, 94,352 CPU turns, 6,636 discard pickups, 165 Jolly takes and 687
  swaps; Hard beat Normal 718–282 and Easy 943–57 over 1,000 games each. A
  200-game smoke run is part of `make test`.
