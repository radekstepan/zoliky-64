# Rules & Configuration

Zoliky/64 implements the rules of the sibling web project **zoliky-95**
(`/Users/radekstepan/dev/zoliky-95`, TypeScript). The C engine in `src/game/`
is a line-by-line port of that rules engine and AI, verified against it with
host unit tests and differential rules/AI tests (see [TESTING.md](TESTING.md)).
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
  represented card code (0..51) or `NO_REP` (0xFF).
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
  * add selected cards to an existing meld (`game_add_to_meld`),
  * swap a joker from a table meld (`game_attempt_joker_swap`): requires the
    player to be opened, the meld to contain a joker with a known represented
    card, the matching natural card in hand (same card code); sets must have
    4 cards to swap. The joker goes into the hand and the swapped-in card takes
    its place; the joker must then be melded before discarding
    (`RES_ERR_MUST_MELD_JOKER`). At most `MAX_SWAPS` (4) joker swaps can be
    recorded per turn; a further swap is rejected with `RES_ERR_TABLE_FULL`
    without changing the state.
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
    leaves the state untouched instead of dropping cards. Joker swaps are not
    undone and a swapped joker's meld obligation remains; cancelling after a
    discard-take swap keeps `discardCardUsed` set because that card stays on
    the table.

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

Ported from `zoliky-95/src/core/ai.ts` (`src/game/ai.c`):

* generates all possible set and run melds from the 13-card hand (including
  joker substitutions, with duplicate joker-run masks removed), then solves
  the best partition of the hand with an exact DP over 13-bit card masks
  (direct-mapped packed 512-entry memo, iterative `dp_solve`), tracking both
  the best value with and without a pure run for opening; generation uses
  precomputed rank/suit attributes and disjoint bitmasks assembled with `+`
  rather than chained `|` (an Oscar64 C64 codegen workaround);
* the synchronous turn has a deterministic work budget (`AI_WORK_LIMIT` in
  `src/game/ai.h`, 3,200 units: 4 per generated candidate, 1 per DP state or
  scan step, 24 per `fits_on_table()` meld check). If it trips, the DP stops,
  no melds are played and the CPU still returns a legal discard; the reset
  per-turn diagnostics `ai_work_used`, `ai_budget_hits` and `ai_cand_limit`
  expose this. All 401 checked-in differential cases stay under budget (max
  2,089 units, 0 hits) with 0 mismatches; the concurrent full 2,822-case
  development fixture also stays exact (0 mismatches, 0 hits, max 2,890 units
  on case 2698). The worst-case Hard hook in VICE finishes in 960,731 cycles
  (~48.9 PAL frames), under the 50-frame (982,800-cycle) test ceiling;
* if unopened, only plays when the opening requirement (36+ points and a pure
  run) is met; then discards the least useful remaining card using a
  heuristic over card value, remaining combinations and opponent knowledge;
* once opened, plays every meld the DP selected, may swap jokers out of table
  sets, and discards the best remaining card;
* **Difficulties** (`DIFF_EASY`, `DIFF_MEDIUM`, `DIFF_HARD`, chosen on the
  title screen and stored in `ZOLIKY.CFG`):
  * Easy – plays at most one meld per turn, never swaps jokers, candidate cap
    64 (`AI_CAND_EASY`);
  * Normal – normal play, skips joker swaps with probability 1/2
    (`rng_next() & 0x80`), candidate cap 160 (`AI_CAND_MEDIUM`);
  * Hard – full melds and all available joker swaps, candidate cap 392
    (`AI_CAND_HARD`), and a per-turn 52-byte `fits_on_table()` cache in
    discard scoring.
* The CPU draws from the discard pile only if its top card is a joker, then
  follows the normal draw/meld/discard turn. The UI paces the CPU turn over
  several steps (`cpu_tick` in `src/c64/ui.c`) so the player can follow it.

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
| Joker swap rules | opened player, 4-card sets only, matching natural card | `game_attempt_joker_swap()` in `engine.c` |
| Jolly Hand | round ≥ 3, unopened, 12 cards | `game_can_take_jolly()`, `game_attempt_jolly()` in `engine.c` |
| Card values | 2–10 face, J/Q/K 10, A 10 (1 low) | `rank_value()` / `card_value()` in `cards.c` |
| Win/loss score | ± cards left in the losing hand | `game_attempt_discard()`, `game_cpu_discard()` in `engine.c` |
| Hand / meld table limits | 16 cards, 16 melds, 16 meld cards, 16 additions, 4 swapped-joker slots | `MAX_HAND`, `MAX_MELDS`, `MAX_MELD_CARDS`, `MAX_ADDS`, `MAX_SWAPS` in `engine.h` |
| AI candidate / memo limits | difficulty caps 64/160/392, 512 direct-mapped packed memo entries, 13-card hand | `AI_CAND_*`, `MAX_CAND`, `MEMO_SIZE`, `MAX_AI_HAND` in `ai.h` / `ai.c` |
| AI per-turn work budget | 3,200 units; overflow drops melds and keeps a legal discard | `AI_WORK_LIMIT` in `ai.h`, `ai_spend()` in `ai.c` |
| CPU pacing in the UI | 14/42/10 frame delays | `cpu_tick()` in `src/c64/ui.c` |
| CPU label | `CPU` | `banner_text()` and strings in `src/c64/ui.c` |
| Hall of Fame size | 5 | `HOF_MAX` in `src/c64/storage.h` |

Changing any rule that affects decisions or validation must be mirrored in
the host tests (`tests/host/test_engine.c`) and the differential fixtures
(`tests/host/data/rules_cases.txt`, `tests/host/data/ai_cases.txt`). The
rules engine is completely separate from the C64 layer: `src/game/*.c`
compiles unchanged on a host with any C99 compiler.

## Fidelity verification

* `tests/host/test_engine.c` – **49** unit/integration tests covering the card
  model and hand sorting, deck creation, deterministic Joker hunt, set/run
  validation and joker organisation (including the 14-card run legality pin,
  duplicate-Ace joker rep and 15-card rejection through `rules_validate()`,
  `rules_organize()` and `game_add_to_meld()`), opening checks (including additions to
  old and newly created melds), drawing from stock/discard and undo, the card
  id 0 fix, joker swaps and their obligations, the discard-take + joker-swap
  regression, Jolly Hand errors and win, Jolly take → sort → undo by
  identity, max-hand draw/swap/cancel edge guards,
  going out via discard and via adding to a meld, scoring, CPU draw sources,
  the split CPU turn, Easy/Normal/Hard AI behaviour, opponent tracking, dead
  cards, work-budget fallback/difficulty candidate caps, state-preserving
  error paths and a 120-game random simulation with full
  card-conservation/limit/meld invariants. All pass with zero failures.
* `tests/host/diff_rules.c` – replays **1,500** meld validation and
  organisation cases exported from zoliky-95 (`tools/export_rules_cases.ts`,
  `tests/host/data/rules_cases.txt`): 0 validation mismatches, 0 organisation
  mismatches.
* `tests/host/diff_ai.c` – replays CPU positions exported from the original
  zoliky-95 TypeScript AI (`tools/export_ai_cases.ts`): **2,822** full
  development cases give 0 objective mismatches, 0 discard mismatches and 0
  swap mismatches. A 401-case subset covering all buckets (plus a known-card
  regression case) ships in `tests/host/data/ai_cases.txt` for `make test`.
