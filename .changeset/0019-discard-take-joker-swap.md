---
"zoliky64": patch
---

Fix the discard-pile take + joker-swap turn deadlock:
`game_attempt_joker_swap()` now sets `discardCardUsed` when the card swapped
into the table meld is `drawnFromDiscardId`, so taking the matching card from
the discard pile, swapping it in, melding the swapped joker and discarding
completes normally instead of sticking on `RES_ERR_MUST_MELD_DISCARD`.
Stock-drawn swaps leave the flag untouched. Compact the swap opening check
(`turn`-selected open flag) to keep the production build inside 64 KB: code
36,342 B (+2), data 1,732 B, BSS 3 B, 704 B stack, 3 B padding before the
stack, PRG 51,201 B. Add host regression test `discard_take_joker_swap` and
document the rule and updated test/build counts. Verified `make`, `make test`
(42/42 host, rules 1,500/0, AI 401/0) and the full scripted VICE suite.
