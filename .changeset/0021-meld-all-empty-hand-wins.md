---
"zoliky64": patch
---

Fix the meld-all soft-lock and unify empty-hand wins. `game_attempt_meld()`
and `game_add_to_meld()` now award `WIN_HUMAN` when they empty the hand only
if the player has already opened or the action completes the opening (36+
points with a pure run this turn); an unopened empty-hand meld/add that does
not open is rejected with `RES_ERR_CANNOT_WIN_UNOPENED` before any mutation
(bit-identical state). Opening-completing meld/add wins mark
`hasOpenedHuman`, and `do_meld()` routes wins through `handle_game_over()`
like `do_add_to_meld()`. Remove the random simulation's special-case
`pCount == 0` win and assert the engine sets `WIN_HUMAN` instead. Add host test
`meld_all_and_empty_hand_wins` (43 tests total) covering opened meld-all wins,
unopened meld-add rejections with untouched state (including 40 points without
a pure run), and unopened meld/add wins that complete the opening. Match the
production region boundary to the scripted builds (`main` to `$A250`,
`bss_ai` `$A250–$B9CC`, 52 B before `mus_r1`) and share the horizontal
separator drawing helper so the 64 KB build and largest hook build fit: code
36,392 B (+50), data 1,732 B, BSS 3 B, 704 B stack (331 B STACK, 329 B usable,
15 B dynamic margin), 545 B free before the stack; largest scripted hook
36,824 B code / 1,807 B data / 3 B BSS with 38 B before the stack. PRG
51,201 B.
