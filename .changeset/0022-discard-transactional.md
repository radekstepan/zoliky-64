---
"zoliky64": patch
---

Make `game_attempt_discard()` transactional: validate every precondition
(phase, Jolly Hand, opening 36+ points/pure run, discard-take and swapped-joker
obligations, card in hand, unopened go-out) before the first mutation, then
commit the opening flag, cleared turn counters, hand/discard move, winner
score and CPU turn transition in one block. A failed discard now leaves
`hasOpenedHuman`, opening melds and turn counters intact instead of opening
the player and wiping undo bookkeeping, and `RES_ERR_CANNOT_WIN_UNOPENED` no
longer removes and re-appends the card. Add host test
`failed_discard_is_transactional` (44 tests total) covering every failure code
with `same_game_state()` and checking that failed discards leave opening
melds, hand/table contents, counters and the previous discard bit-identical
and keep `game_undo_draw()` refused. Also make the interruptible settings-write
`wait_line()` fast path enable IRQs only after its first 255 masked poll
iterations (same timeout), so the 50 Hz music IRQ still runs during long
drive-busy waits without preempting tight IEC handshakes. Memory map updated:
PRG 51,201 B; code 36,416 B (+24), data 1,732 B, BSS 3 B, 704 B stack (331 B
STACK section `$9F90–$A0DB` with 329 B usable, 369 B static frames
`$A0DB–$A24C`, 4 B `sstack`, 15 B dynamic stack margin), 521 B free before the
stack in `main` (`$0880–$A250`); largest scripted hook build 36,848 B code /
1,807 B data / 3 B BSS with 14 B before the stack. Verified `make`,
`make test` (44/44 host, rules 1,500/0, AI 401/0), `make d64`, and
`make vice-test` (28/28 checks, 0 failures).
