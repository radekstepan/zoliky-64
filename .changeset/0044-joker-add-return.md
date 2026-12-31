---
"zoliky64": patch
---

Fix adding a natural card that takes a table joker's represented place, so the
joker comes back to hand with the same-turn must-meld obligation instead of
staying on the table and shifting to another rank:

- `game_add_to_meld()` now resolves a single-card add that matches a table
  joker's represented card code through `game_attempt_joker_swap()`: the
  natural card takes the joker's slot (runs and 4-card sets), the joker returns
  to hand, `swappedJokerCount`/`swappedJokerIds` record the obligation, and
  `RES_ERR_MUST_MELD_JOKER`/`RES_ERR_CANNOT_DISCARD_JOKER` block discarding
  until it is melded this turn. A full swap table propagates
  `RES_ERR_TABLE_FULL`; 3-card sets still require four cards to swap and keep
  the joker as the missing fourth suit.
- The human joker-swap opening gate uses `game_is_opening_met()` so the swap
  works during the opening turn once 36+ points and a pure run are on the
  table (not only after the opening discard sets `hasOpenedHuman`).
- The AI plan keeps jokers safe: `decode_candidate()` organizes planned new
  melds so their joker representations are known, `can_add_to_meld()` organizes
  the planned meld state and rejects lay-offs that match a joker's represented
  card or make a second lay-off onto a joker meld, and planned joker lay-offs
  are marked. This prevents CPU/human-proxy lay-offs from triggering implicit
  swap obligations while keeping explicit swap planning and Hard AI strength
  (401-case baseline: 0 regressions; 213 positions play more cards; 10,000
  Hard-vs-Hard battle games with 0 stalls/errors).
- UI status messages reuse shared strings to keep the layout inside the
  memory budget (`"MELD THE SWAPPED JOKER FIRST"` from
  `RES_ERR_MUST_MELD_JOKER`; `"CARD ADDED"` and `"YOU DREW"`).
- Tests: new host test `add_returns_replaced_joker` (unopened opening-met add,
  opened add, obligation checks, melding the joker to clear it, and 3-card set
  preservation) and new VICE scenario `44_joker_add` (real UI input adds 6♥ to
  the table 5-joker(6)-7♥ run during an unopened opening-met turn and checks
  the joker is in hand with the obligation); full `make test` (56 engine +
  4 ASan UI text tests, 1,500 rules, 401 AI baseline, 200-game battle),
  `make d64` and 55/55 `make vice-test` pass.

Memory: production map code 37,321 B, data 2,006 B, BSS 0 B, 66 B free before
the stack at `$A261`; stack 683 B (267 B STACK `$A261–$A36C` / 265 B usable,
407 B static frames, 9 B `sstack`, worst dynamic 0 B, margin 265 B);
`ro_gap_ai` 130 B + `bss_ai` 2,166 B + `ai_code` 3,050 B end `$B9FD` (3 B
before `mus_r1`); `bss_high` ends `$C61F`; PRG 51,201 B. Tightest scripted
build `38_meld_focus_redraw` (step 33) ends `$A259` with 8 B free (37,379 B
code + 2,006 B data; STACK 302 B usable); `44_joker_add` ends `$A24F` (18 B
free, 37,350 B code + 2,025 B data; STACK 301 B usable).
