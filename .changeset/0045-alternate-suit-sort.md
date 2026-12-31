---
"zoliky64": patch
---

Sort hands with alternating red and black suit blocks wherever possible:

- `sort_hand()` now computes the present-suit mask and orders suits so red and
  black alternate: with all four suits the order stays hearts, spades,
  diamonds, clubs (H-S-D-C); a hand without spades sorts H-C-D instead of
  H-D-C, and a hand without diamonds sorts S-H-C instead of H-S-C. Same-colour
  pairs keep canonical order; jokers stay first, ranks ascend within each suit,
  and equal cards keep their relative order (stable sort).
- The sorter packs the suit order and rank into one byte (joker key 0) and uses
  a compact stable pointer insertion sort, saving 8 B of code.
- `iec_writeb()` now updates the DATA bit branchlessly so 0 and 1 bits take
  identical cycles. The old if/else made 1-bits one cycle shorter; after the
  sort change altered the corrupt-save test's checksum to `0x0464`, the 1541
  failed the ACK after byte `0x64` and truncated `ZOLIKY.SAV` at 6 bytes. The
  branchless update costs 5 B, making production code 3 B smaller than 0.1.43
  overall. Production map: code 37,318 B, data 2,006 B, BSS 0 B, 69 B free
  before the stack at `$A261`; stack 683 B (267 B STACK `$A261–$A36C` / 265 B usable,
  407 B static frames, 9 B `sstack`, worst dynamic 0 B, margin 265 B);
  `ro_gap_ai` 130 B + `bss_ai` 2,166 B + `ai_code` 3,052 B end `$B9FF` (1 B
  before `mus_r1`); `bss_high` ends `$C61F`; PRG 51,201 B. Tightest scripted
  build `38_meld_focus_redraw` (step 33) ends `$A256` with 11 B free (37,376 B
  code + 2,006 B data; STACK 302 B usable); new `45_sort_alt` ends `$A1BD`
  with 164 B free (37,207 B code + 2,022 B data; STACK 301 B usable).
- The shared order is also used by engine/AI sorts, changing deterministic
  tie-breaking only for those three-suit hands; Hard AI logic is unchanged.
  `diff_ai` stays at 0 legal/card/opening regressions (213 positions play more
  cards, 188 tie); 10,000 Hard-vs-Hard battle games passed with 0 stalls,
  invariant or engine errors, average 10.0 rounds; Hard beat Normal 718–282
  and Easy 943–57 over 1,000 games each.
- Tests: new host test `hand_sort_alternates_suit_colors` (H-D-C -> H-C-D,
  H-S-C -> S-H-C, same-colour pairs, joker-first and stability; 57 engine
  tests total) and new VICE scenario `45_sort_alt` (real SORT input on an
  unspaded hearts/clubs/diamonds hand verifies H-C-D with the joker first;
  56/56 VICE scenarios). `make`, `make test` (57 engine + 4 ASan UI text
  tests, 1,500 rules, 401 AI baseline, 200-game battle), `make d64` and full
  `make vice-test` (56/56 scenarios, including `37_corrupt_save` writing the
  full 1,180 B save with the branchless IEC DATA update) pass.
