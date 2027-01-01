---
"zoliky64": patch
---

Remove the selection-toggle flash and harden IEC EOI/regression coverage:

- Selecting or deselecting the focused hand card now rewrites only the 14
  outline colour-RAM bytes and the two yellow mark cells
  (`mark_hand_toggle()`) instead of scheduling a full hand-band clear and
  card redraw across two PAL frames while the VIC beam scans the hand row.
  The card face bitmap is untouched, so only the outline and mark change and
  the card no longer flashes. `hand_x()` now uses closed-form 8-bit
  arithmetic (same layout positions) to fit the new helper in the memory map.
- IEC EOI handshake: `iec_eoib()` polls the listener EOI ACK directly through
  `data_check()` instead of delaying 40 units first; the fixed delay shifted
  the sampling window with VIC badlines/raster-IRQ phase and could miss the
  1541 ACK, truncating the save in `37_corrupt_save` after the code layout
  shift. `iec_writeb()` remains 64-byte aligned and branchless for
  byte-value-independent bit timing.
- The `37_corrupt_save` hook now compares a rolling 16-bit digest of the live
  `GameState` rather than copying a `GameState` snapshot at `ai_ram + 2048`
  (which overlapped `ai_code`). Add VICE scenario `47_select_toggle` (step
  47, `-DVICE_HOOKS`): real FIRE input selects and deselects the focused card,
  checking all 14 outline colours (`0x13`/`0x17`), both mark cells
  (`0x00`/`0x77`), the selection bit and a sentinel face-bitmap byte that
  must remain `0xFF` (a full card redraw would clear it).
- Layout: production code 37,314 B (+33), data 2,006 B, BSS 0 B, 73 B free
  before the 683 B soft stack (267 B STACK / 265 B usable); tightest scripted
  build `38_meld_focus_redraw` (step 33) ends `$A255` with 12 B free;
  `ai_code`/`bss_ai` end `$B9FF`, `bss_high` ends `$C61F`, PRG 51,201 B.
  Verified `make`, `make check-map`, `make check-parity`, `make test`
  (57 engine + 4 ASan UI text tests, 1,500 rules, 401 AI baseline, 200-game
  battle), `make d64` and full `make vice-test` (58/58 passed).
