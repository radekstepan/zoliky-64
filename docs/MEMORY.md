# Memory Map

The C64 has 64 KB of address space, 4 KB of which is I/O (`$D000–$DFFF`) and
8 KB of which is normally hidden behind a ROM. Zoliky/64 is a PAL C64 game
with a hires bitmap (8 KB), a 1 KB colour matrix, a sprite pattern, about
39 KB of code/data/game state, a 5.3 KB AI/state region and the exact
BAL8TRO SID soundtrack engine/data (about 4 KB, relocated around the game).
The layout below fits all of that into a stock 64 KB machine without REU or
other expansion, and keeps the code that draws the screen completely outside
the VIC's video memory.

## Address map (production build)

| Range | Size | Contents | CPU visibility |
|---|---|---|---|
| `$0000–$00FF` | 256 B | Zero page: Oscar64 runtime pointer/scratch; `$FE/$FF` are temporarily used by the BAL8TRO player and saved/restored around every tick | always RAM |
| `$0100–$01FF` | 256 B | Hardware stack (6502 SP) | always RAM |
| `$0200–$03FF` | 512 B | KERNAL/DOS buffers (used by the stock KERNAL LOAD at boot); `$0314/$0315` hold the KERNAL-mode IRQ vector (`music_irq_kernal`) | always RAM |
| `$0400–$07FF` | 1 024 B | BAL8TRO runtime image: writable player state `$0400–$046C` (109 B) plus relocated handler/frequency tables, sequences, order streams and patterns 0–3,9 from `$046D`; 1 022 of 1 024 bytes used. Copied here at boot from `mus_boot` | always RAM |
| `$0801–$0853` | 83 B | BASIC `SYS` stub + Oscar64 startup code | always RAM |
| `$0880–$995C` | 37 084 B | `code` – engine, AI, UI/text, renderer, sound, custom IEC/storage, validation, font/asset data inlined by the compiler | always RAM |
| `$995C–$A148` | 2 028 B | `data` – read-only tables (including the 69 B save scalar-limit table), strings and inlined assets | always RAM |
| `$A148–$A14A` | 2 B | `bss` – IEC state (zeroed by startup); the other working state lives in `bss_ai` | always RAM |
| `$A14A–$A24B` | 258 B | Free padding before the stack region (the stack is placed at `$A24C–$A50B` by `main`'s region end `$A50C`) | always RAM |
| `$A24C–$A50B` | 704 B | Soft stack budget (`#pragma stacksize(704)`): 331 B STACK section `$A24C–$A397` (SP starts at `$A395`, leaving 329 B usable for dynamic frames), 365 B compiler static frames `$A397–$A504` and 8 B `sstack` `$A504–$A50C`; `heap` size is 0. `dp_solve()` is iterative with a fixed 14-entry × 16 B frame array (`$A424–$A504`, 224 B) in static frames, so the worst dynamic call path measured by `tools/check_map.py` is 0 B and leaves the full 329 B dynamic margin | always RAM |
| `$A50C–$A51A` | 15 B | `ro_gap_low` – `v_cont` card-container descriptor table (region `$A50C–$A51B`, immediately before `bss_ai`) | RAM under BASIC ROM (visible in `$01=$35` and `$36`) |
| `$A51B–$B9FE` | 5 347 B | `bss_ai` section – CPU AI working memory (`ai_ram` 5 016 B at `$A642–$B9DA`: 392-entry candidate arrays, 512-entry packed direct-mapped DP memo, discard stats) plus relocated UI/sound/cfg/input/storage/AI globals, AI budget diagnostics (`ai_work_used`, `ai_cand_limit`, `ai_budget_hits`), save dirty/status bytes and meld layout scratch (331 B); not zeroed at startup, every field initialised before use. Region `$A51B–$BA00`, actual end `$B9FE`, 2 B free | RAM under BASIC ROM (visible in `$01=$35` and `$36`) |
| `$B9FE–$B9FF` | 2 B | Free before `mus_r1` at `$BA00` (production and scripted builds use the same `bss_ai` placement) | RAM under BASIC ROM |
| `$BA00–$BFFF` | 1 536 B | `mus_r1` – relocated BAL8TRO player code `$BA00–$BE5D`, handler/frequency-mode low table `$BE5E–$BE72`, note-frequency table `$BE73–$BF32`, patterns 4,5,6,7,8,11 from `$BF33` (1 529 of 1 536 bytes used) | RAM under BASIC ROM (visible in `$01=$35` and `$36`) |
| `$C000–$C01C` | 29 B | `ro_gap_mid` – `dot_pat` (8 B), `suit_chars` (4 B) and `hex_chars` (17 B) read-only tables (region `$C000–$C01D`, immediately before `bss_high`) | always RAM |
| `$C01D–$C61E` | 1 538 B | `bss_high` section – game state (`game` `$C04E–$C4E2`, 1 173 B), `TextBuf sbuf` (49 B at `$C01D–$C04E`), engine/rules scratch; region `$C01D–$C622`, actual end `$C61F`, 3 B free | always RAM |
| `$C61F–$C621` | 3 B | Free padding before `mus_r2` at `$C622` | always RAM |
| `$C622–$CBFF` | 1 502 B | `mus_r2` – relocated BAL8TRO patterns 10,12–45 plus the state-init pairs and code-reset table at the end (1 422 of 1 502 bytes used) | always RAM |
| `$CC00–$CFE7` | 1 000 B | VIC hires colour matrix (40×25 bytes). During load this range holds `mus_boot` (the PRG's initial `$0400` music image), copied to `$0400` before `gfx_init()` clears the matrix | always RAM |
| `$CFE8–$CFF7` | 16 B | Unused padding between the colour matrix and sprite pointers | always RAM |
| `$CFF8–$CFFF` | 8 B | VIC sprite pointers 0–7 (all point to `$FF40`) | always RAM |
| `$D000–$DFFF` | 4 KB | I/O: VIC-II, SID, CIA1/2, colour RAM (not used for video) | I/O |
| `$E000–$FF3F` | 8 000 B | VIC hires bitmap (320×200, 1 bpp, cell-major) | RAM under KERNAL ROM (`$01=$35` only) |
| `$FF40–$FF7F` | 64 B | Sprite 0 pattern (arrow above the focused hand card) | RAM under KERNAL ROM |
| `$FF80–$FFF9` | 122 B | Unused tail of the bitmap block | RAM under KERNAL ROM |
| `$FFFA–$FFFF` | 6 B | CPU vectors: NMI/RESET (`$FFFA–$FFFD`) point at `rti_opcode` (`RTI`); RAM IRQ vector `$FFFE–$FFFF` points at `music_irq_hw` (used while `$01=$35`; in `$36` KERNAL mode the ROM vector runs and calls `$0314` = `music_irq_kernal`) | RAM under KERNAL ROM |

Counted total: `code+data+bss` = 39 114 B plus the 704 B soft stack = 39 818 B
in the main program (region `$0880–$A50C`, 258 B free before the stack region),
`bss_high` section 1 538 B (region `$C01D–$C622`, 3 B free before `mus_r2`),
`bss_ai` section 5 347 B including 5 016 B `ai_ram` (region `$A51B–$BA00`,
2 B free before `mus_r1`), 15 B `ro_gap_low` at `$A50C–$A51B` and 29 B
`ro_gap_mid` at `$C000–$C01D`, relocated music runtime 4 062 B
(`$0400` 1 024 B + `mus_r1` 1 536 B + `mus_r2` 1 502 B), VIC data 9 064 B,
I/O 4 096 B. The PRG is **51 201 B** (`$0801–$CFFF` including the 2-byte load
address): it contains `mus_boot` at `$CC00–$CFFF`, which is copied to `$0400`
at boot and then overwritten by `gfx_init()` with the colour matrix.

Sections are produced by Oscar64 and can be inspected in `build/zoliky64.map`
(rebuilt by `make`); `make` and every scripted VICE build also run
`tools/check_map.py` on the map/asm pair and fail on any layout, music-bound
or dynamic-stack violation.

## Music regions and boot copy

* `tools/music/bal8tro_music.bin` is the exact `$B000–$BF50` image (3 921 B)
  extracted from `bal8tro.prg`: the BAL8TRO player code/tables, writable state,
  frequency table, song/pattern tables, sequences, order streams and 46
  patterns. `tools/music/gen_music.py` relocates absolute operands and
  internal pointers unchanged and emits `src/c64/music_blob.c/.h`.
* Runtime layout:
  * `$0400–$07FF` (runtime R0) – 109 B player state (`$0400–$046C`)
    plus tables/sequences/order/patterns 0,1,2,3,9.
  * `$BA00–$BFFF` (`mus_r1`) – relocated player code (same low byte as the
    original `$B000` so handler low-byte table entries stay valid), constants,
    frequency table and patterns 4,5,6,7,8,11.
  * `$C622–$CBFF` (`mus_r2`) – patterns 10,12–45 plus the data bytes needed by
    `music_reset_player()` to restore state and the 12 self-modified code
    operands.
* `$CC00–$CFFF` is only a boot load image in the PRG (`mus_boot`). `main()`
  calls `music_boot_copy()` right after switching to `$01=$35` and before
  `gfx_init()` clears the colour matrix at `$CC00–$CFE7`. The source is never
  needed again; do not call `music_boot_copy()` later (the colour matrix and
  the AI/game scratch area may have overwritten it).
* `mus_r1` occupies its own region `$BA00–$BFFF`. Before it, `ro_gap_low`
  (`$A50C–$A51B`, 15 B) and `bss_ai` (region `$A51B–$BA00`, actual section
  `$A51B–$B9FE`) are physically disjoint regions, leaving 2 B free before
  `mus_r1`. `mus_r2` (`$C622–$CBFF`), preceded by `ro_gap_mid`
  (`$C000–$C01D`) and `bss_high` (`$C01D–$C622`, actual section ending
  `$C61F`), is likewise separate. Production and scripted builds use the same
  region placement (`main` to `$A50C`, `ro_gap_low`/`bss_ai` to `$BA00`,
  `ro_gap_mid`/`bss_high` to `$C622`).

## VIC-II layout (VIC bank 3, `$C000–$FFFF`)

| Resource | Address | Notes |
|---|---|---|
| VIC bank | 3 | CIA2 PRA (`$DD00`) bits 0–1 = `00` (the bank bits are inverted: 00 = bank 3) |
| Bitmap | `$E000–$FF3F` | offset `$2000` in the bank, 8 000 bytes used by the 320×200 display |
| Colour matrix | `$CC00–$CFE7` | offset `$0C00` in the bank, 1 000 bytes |
| Sprite pointers | `$CFF8–$CFFF` | colour matrix block + `$3F8` |
| Sprite pattern | `$FF40–$FF7F` | unused tail of the bitmap block; block number `$FD` |
| Registers | `$D011 = $3B` | BMM=1 (bitmap), DEN=1, RSEL=1, YSCROLL=3 |
| | `$D016 = $08` | CSEL=1, MCM=0, XSCROLL=0 (hires, 40 columns) |
| | `$D018 = $38` | high nibble 3 = matrix at bank+`$0C00`; bit 3 = bitmap at bank+`$2000` |

Only one 64-byte sprite pattern is kept (all eight pointers reference it);
only sprite 0 is ever enabled, showing the arrow above the focused hand card.
The bitmap occupies 8 000 of the 8 192 bytes of its 8 KB block, so the last
192 bytes are free for the sprite and the CPU vectors.

## Why this layout

The first working build placed the bitmap at `$A000`, the colour matrix at
`$8400` and the program at `$0880–$9FFF`. That silently overlapped the colour
matrix with program code and string literals; every text draw wrote colour
bytes into the code, producing corrupted messages and occasional crashes.
The present layout moves all VIC memory to addresses the linker never uses:

1. **Bitmap under the KERNAL ROM (`$E000–$FFFF`)** – the VIC always sees the
   RAM under the ROM, so the 8 KB bitmap costs no ordinary RAM. The CPU writes
   it while the KERNAL is banked out (`$01 = $35`). Writes to `$E000–$FFFF`
   always reach RAM, so the vectors at `$FFFA–$FFFF` can be installed before
   or after switching.
2. **Colour matrix at `$CC00`** – inside VIC bank 3, 1 KB aligned, outside the
   program's regions. The PRG's temporary `mus_boot` image shares this range
   only until `music_boot_copy()` runs before `gfx_init()`.
3. **Game state and UI scratch at `$C01D–$C61F`** – always visible in every
   banking mode, including while the IEC disk layer runs in `$36` mode.
   `ro_gap_mid` packs the 29 B read-only tables at `$C000–$C01D` before
   `bss_high` (`$C01D–$C61F`, 1,538 B); its region ends at `$C622`, leaving
   3 B free before the relocated BAL8TRO pattern data at `$C622–$CBFF`.
4. **AI/working state under the BASIC ROM (`$A51B–$B9FE`)** – 5 347 B
   (region `$A51B–$BA00`): the 5 016 B `ai_ram` working arrays (392 candidate
   entries; 512-entry direct-mapped DP memo packed to 5 B per entry; discard
   stats) plus 331 B of relocated UI/sound/cfg/input/storage/AI globals, AI
   budget diagnostics, save dirty/status bytes and meld layout scratch. The large AI arrays are only
   touched while the CPU is thinking or while a save load is staged in
   `ai_scratch()` (the validator's 108-byte seen array lives in the free tail
   of `ai_scratch()` after the staged `GameState`); the relocated state is
   explicitly initialized before use (and `sound_irq_init()` keeps the first
   raster ticks silent). The 15 B `ro_gap_low` table sits before it at
   `$A50C–$A51B`, and 2 B remain free before `mus_r1` at `$BA00–$BFFF`.
5. **Program in `$0880–$A50B`** – 39 114 B of code, read-only data and small
   BSS plus a 704 B soft stack (`#pragma stacksize(704)`), 258 B free before
   the stack region. Heap size is 0 (`#pragma heapsize(0)`), there is no
   `malloc` anywhere. `dp_solve()` is an iterative DFS with a fixed 14 × 16 B
   frame array in static stack (`$A424–$A504`), so its depth cannot grow the
   dynamic stack; the STACK section is 331 B (329 B usable) and the worst
   dynamic call path is 0 B. Earlier recursive `dp_solve()` used 24 B per
   frame (14 frames + `main` = 342 B) and had already begun using the padding
   below the 333 B usable STACK section; the earlier 432 B stack overflowed
   into `bss_ai`/game state on a 13-card round-3 CPU turn, freezing the game.
6. **Music runtime at `$0400–$07FF`, `$BA00–$BFFF`, `$C622–$CBFF`** – the
   `$0400–$07FF` area is no longer free text-screen RAM; it belongs to the
   boot-copied BAL8TRO state/tables/sequences/order and early patterns.

## CPU banking (`$01`)

| Mode | `$01` | `$A000–$BFFF` | `$D000–$DFFF` | `$E000–$FFFF` | Used for |
|---|---|---|---|---|---|
| KERNAL + I/O | `$36` | RAM (BASIC ROM off) | I/O | KERNAL ROM | `storage.c` disk I/O: custom IEC driver in `iec.c`, `kernal_enter()`/`kernal_leave()`; IRQ vector runs from KERNAL ROM and calls `$0314` = `music_irq_kernal` |
| RAM under KERNAL + I/O | `$35` | RAM (BASIC ROM off) | I/O | RAM | normal gameplay: rendering bitmap, AI, input, music (`$FFFE` = `music_irq_hw`) |
| `$34` | `$34` | RAM | RAM (I/O hidden!) | RAM | never used: I/O stays visible only when CHAREN=1 and at least one of LORAM/HIRAM is 1 |

* `main()` calls `enter_kernal_ram_mode()` first: `SEI`, `$01 = $35`, then
  writes the NMI/RESET vectors at `$FFFA–$FFFD` to point at a single `RTI`
  opcode (`rti_opcode`). With HIRAM=0 the 6510 fetches vectors from RAM; a
  RESTORE-key NMI just returns.
* `music_boot_copy()` copies the 1 024-byte `mus_boot` PRG image from
  `$CC00–$CFFF` to `$0400–$07FF` before `gfx_init()` clears the colour matrix.
* After `gfx_init()` the boot sequence calls `sound_irq_init()`. It installs
  the RAM IRQ vector at `$FFFE–$FFFF` (`music_irq_hw`), installs the
  KERNAL-mode `$0314/$0315` vector (`music_irq_kernal`), disables CIA1 timer
  IRQs (`cia1.icr = 0x7F`), enables the VIC raster IRQ at line 250
  (`$D012 = 250`, `$D01A = 1`) and runs `CLI`. From then on `sound_frame()`
  runs once per PAL frame from the raster IRQ, independent of the main loop.
* `storage.c` wraps every disk transfer with `kernal_enter()` (`$01 = $36`,
  `CLI`) and `kernal_leave()` (`$01 = $35`, interrupts stay enabled). The
  stock KERNAL is used for the initial PRG/D64 LOAD at boot; at runtime
  `iec.c` bit-bangs the standard CBM IEC serial protocol on CIA2 port A
  (`$DD00` bits 3–5 outputs, 6–7 inputs) without calling blocking KERNAL file
  routines. During the `$36` window the KERNAL ROM IRQ vector runs and jumps
  through `$0314` to `music_irq_kernal`, which acknowledges the VIC raster
  IRQ, calls the sound tick and returns through the KERNAL's `$EA81`
  register restore/RTI. In `$35` mode the RAM vector goes directly to
  `music_irq_hw`.
* The IEC code keeps the raster IRQ masked around pulse-sensitive IEC
  bit-banging, ACK checks and data-line polling, and lets a pending raster IRQ
  run at the static byte-ready point of a sent byte and at the end of each
  received byte (`irq_window()`). Long line polls become interruptible after
  the first 256 polls, so the 50 Hz music tick keeps running through
  `ZOLIKY.CFG` writes and save/load transfers. Every wait is bounded (short
  ATN-acknowledge timeout, bounded line polls, 250-try per-bit read loops) and
  errors reset the bus lines with `iec_init()`. Stock KERNAL IEC routines keep
  interrupts masked across whole disk transfers and would freeze music for
  tens of frames.
* The AI runs in `$35` where `$A000–$BFFF` is already RAM, so no extra
  switching is needed.
* While the KERNAL is mapped in, the CPU cannot see the bitmap at
  `$E000–$FF3F`, but the VIC still displays it. No drawing happens during
  file I/O. The relocated music regions (`$0400`, `$BA00`, `$C622`) are in
  ordinary RAM visible in both `$35` and `$36`.

## Oscar64 regions and sections

`src/main.c` (and `tests/vice/script_main.c` for the scripted test builds)
declares the regions (all physically disjoint and checked per build by
`tools/check_map.py`):

```c
#pragma heapsize(0)
#pragma stacksize(704)

#pragma region( main, 0x0880, 0xA50C, , , {code, data, bss, stack} )
#pragma section( bss_high, 0, , , bss )
#pragma section( bss_ai, 0, , , bss )
/* small read-only tables packed at the start of the working-state regions */
#pragma section( ro_gap_low, 0 )
#pragma section( ro_gap_mid, 0 )
/* relocated BAL8TRO music blob (see tools/music/gen_music.py) */
#pragma section( mus_boot, 0 )
#pragma section( mus_r1, 0 )
#pragma section( mus_r2, 0 )
#pragma region( ro_gap_low, 0xA50C, 0xA51B, , , {ro_gap_low} )
#pragma region( bss_ai, 0xA51B, 0xBA00, , , {bss_ai} )
#pragma region( ro_gap_mid, 0xC000, 0xC01D, , , {ro_gap_mid} )
#pragma region( bss_high, 0xC01D, 0xC622, , , {bss_high} )
#pragma region( mus_boot, 0xCC00, 0xD000, , , {mus_boot} )
#pragma region( mus_r1, 0xBA00, 0xC000, , , {mus_r1} )
#pragma region( mus_r2, 0xC622, 0xCC00, , , {mus_r2} )
```

* `tests/vice/script_main.c` uses the same regions and the same music/VIC
  placement; scripted test code simply fills more of the free area in `main`.
  The scripted build uses the same 704 B stack budget (`$A24C–$A50B`; usable
  STACK varies from 329 B in production/step-13 builds down to 231 B in the
  step-22 budget hook depending on the compiler's static frames). The
  tightest scripted build by free bytes is `27_cpu_ai_budget` (step 22),
  ending at `$A242`, leaving 10 B before the stack region at `$A24C`; it
  totals 37 319 B code, 2 041 B data and 2 B BSS (`11_meld_open`/
  `12_meld_add`, step 13, are 37 255 B code / 2 087 B data / 2 B BSS ending
  `$A230` with 28 B free and 327 B STACK usable; `19_cpu_ai_hard` is
  37 413 B code, 1 926 B data, 2 B BSS ending `$A22D`, 31 B free). `bss_ai`
  still ends `$B9FE`, with 2 B free before `mus_r1` at `$BA00`, and 3 B before
  `mus_r2` at `$C622`. Scripted test-only hook/script tables were compacted
  to keep this headroom.
* `bss_ai` is used by `src/game/ai.c` (`ai_ram`, 5 016 bytes at
  `$A642–$B9DA`: 392-entry candidate arrays; 512-entry direct-mapped DP memo
  packed to 5 bytes/entry; discard stats; max candidates observed 387),
  `src/c64/ui.c`
  (UI state, the 42 B `g_msg`/`t_msg`/`m_msg` message buffers,
  `ui_status_seen` and the 32 B `meld_posX`/`meld_bandOf` layout scratch),
  `src/c64/sound.c`
  (sound/music state), `src/c64/storage.c` (`cfg`, `save_exists`,
  `cfg_dirty`/`cfg_status`/`cfg_idle`) and `src/c64/input.c` (input state).
  `ai_scratch()` returns `&ai_ram` for the
  save-load staging buffer; the relocated state lies outside the 1 173 B
  staged into `ai_ram`, and the validator's 108-byte seen array uses the
  free tail after those staged bytes.
* `bss_high` is used by `src/c64/ui.c` (`game`, 49 B `TextBuf sbuf`),
  `src/game/engine.c` (`e_sel`, `e_cand`, `e_move`; validation uses no BSS
  besides the seen tail in `ai_scratch()`) and `src/game/rules.c` (`o_tmp`,
  `o_nonj`, `o_joker`, `o_idx`, `o_item`, `o_avail`, `o_final`).
  `ro_gap_mid` holds `ui.c`'s 8 B `dot_pat` at `$C000–$C008` and
  `text.c`'s 4 B `suit_chars`/17 B `hex_chars` at `$C008–$C01D`.
* Only the 2 B IEC state remains in the default `bss`, so Oscar64's startup
  clears it as usual. `bss_high` and `bss_ai` are not zeroed by startup; their
  contents are explicitly initialised by the code that uses them (`game_init`,
  `storage_defaults()`, `input_init()`, `sound_init()`, `memset(ai_memo_key,
  0xFF, …)`, `reset_candidates()`, etc.). `sound_irq_init()` sets
  `music_playing`/`sfx_active` false before enabling the raster IRQ, so the
  disk probe/settings load at boot cannot run an uninitialised player.
* Compile-time BSS/section pragmas are ignored by the host compiler, so the
  same `src/game/*.c` files (including `text.c`) compile for the host tests.
  `src/game/text.c/.h` holds the bounded UI string builder and card name
  formatter; its 4-byte `suit_chars` and 17-byte `hex_chars` tables live in
  `ro_gap_mid` along with `ui.c`'s 8-byte `dot_pat`.

## Memory budget history

| Build | Program bytes (code+data+bss+stack) | Notes |
|---|---|---|
| Initial working build (`-O2 -Oo`) | did not fit | `-O2` inlining made code too large |
| `-Os -Oo`, bitmap at `$A000`, matrix at `$8400` | ~38 400 B main + 3 072 `bss_ram` + 5 770 `bss_kernal` | Bug: colour matrix `$8400–$87E7` overlapped code/data |
| 0.1.7–0.1.8 (`-Os -Oo`, heap 0) | 37 710 B `code+data+bss` (+ 1 024 B stack) in `main`, 1 569 B `bss_high`, 7 272 B `bss_ai` | Clean separation, 50 B free before the stack in `main` (PRG 37 349 B), no overlap |
| 0.1.9 raster-IRQ sound (768 B stack) | 37 850 B `code+data+bss` (+ 768 B stack) in `main`, 1 569 B `bss_high`, 7 272 B `bss_ai` | Clean separation, 166 B free before the stack in `main` (PRG 37 489 B), no overlap |
| 0.1.11 rounded card frames + 8×10 title cards | 37 886 B `code+data+bss` (+ 768 B stack) in `main`, 1 569 B `bss_high`, 7 272 B `bss_ai` | Clean separation, 130 B free before the stack in `main` (PRG 37 525 B), no overlap |
| 0.1.12 5×5 full cards + 4×4 mini cards + 8×9 title cards | 37 860 B `code+data+bss` (+ 768 B stack) in `main`, 1 569 B `bss_high`, 7 272 B `bss_ai` | Clean separation, 156 B free before the stack in `main` (PRG 37 454 B), no overlap |
| 0.1.13 rounded/lower title cards + selection/discard polish | 37 941 B `code+data+bss` (+ 768 B stack) in `main`, 1 569 B `bss_high`, 7 272 B `bss_ai` | Clean separation, 75 B free before the stack in `main` (PRG 37 535 B), no overlap |
| 0.1.15 pile shifted left + title fan raised | 37 938 B `code+data+bss` (+ 768 B stack) in `main`, 1 569 B `bss_high`, 7 272 B `bss_ai` | Clean separation, 78 B free before the stack in `main` (PRG 37 532 B), no overlap |
| 0.1.16 exact BAL8TRO music (432 B stack, custom IEC) | 38 335 B `code+data+bss` (+ 432 B stack) in `main`, 1 569 B `bss_high`, 6 056 B `bss_ai` (480 candidates), 4 062 B music runtime | 17 B free before the stack region in `main`; PRG 51 201 B includes 1 024 B `mus_boot` at `$CC00–$CFFF`; no overlap. Later found too little dynamic stack for recursive `dp_solve` |
| 0.1.17 narrow cards + AI stack fix (704 B stack, 424 candidates) | 38 075 B `code+data+bss` (+ 704 B stack) in `main`, 1 569 B `bss_high`, 6 012 B `bss_ai` (292 B relocated state + 5 720 B `ai_ram`), 4 062 B music runtime | 5 B free before the stack region in `main`; 17 B dynamic stack margin (314 B worst vs 331 B usable); script builds 704 B stack, `bss_ai` `$A250–$B9CC`; PRG 51 201 B; no overlap |
| 0.1.18 discard-take + joker-swap fix | 38 077 B `code+data+bss` (+ 704 B stack) in `main`, 1 569 B `bss_high`, 6 012 B `bss_ai`, 4 062 B music runtime | 3 B free before the stack region in `main`; code +2 B, data/BSS unchanged; 17 B dynamic stack margin unchanged; script builds 704 B stack, `bss_ai` `$A250–$B9CC`, largest hook 36 773 B code / 1 807 B data / 3 B BSS with 89 B before the stack; PRG 51 201 B; no overlap |
| 0.1.20 meld-all / empty-hand wins | 38 127 B `code+data+bss` (+ 704 B stack) in `main`, 1 569 B `bss_high`, 6 012 B `bss_ai` (292 B relocated state + 5 720 B `ai_ram`), 4 062 B music runtime | 545 B free before the stack region in `main` (`main` to `$A250`, `bss_ai` `$A250–$B9CC`, 52 B before `mus_r1`); code +50 B, data/BSS unchanged; 15 B dynamic stack margin (314 B worst vs 329 B usable); script builds same regions, largest hook 36 824 B code / 1 807 B data / 3 B BSS with 38 B before the stack; PRG 51 201 B; no overlap |
| 0.1.21 transactional discard | 38 151 B `code+data+bss` (+ 704 B stack) in `main`, 1 569 B `bss_high`, 6 012 B `bss_ai` (292 B relocated state + 5 720 B `ai_ram`), 4 062 B music runtime | 521 B free before the stack region in `main`; code +24 B, data/BSS unchanged; 15 B dynamic stack margin unchanged (314 B worst vs 329 B usable); script builds same regions, largest hook 36 848 B code / 1 807 B data / 3 B BSS with 14 B before the stack; PRG 51 201 B; no overlap |
| 0.1.22 bounded UI strings | 37 964 B `code+data+bss` (+ 704 B stack) in `main`, 1 539 B `bss_high`, 6 044 B `bss_ai` (324 B relocated state + 5 720 B `ai_ram`), 4 062 B music runtime | 708 B free before the stack region in `main`; code −191 B (36 225), data +4 B (1 736), BSS unchanged (3); `TextBuf sbuf` uses 49 B (+2 B vs the old 48 B array including 1 B alignment padding) and 32 B meld layout scratch moved to `bss_ai`, so `bss_high` ends `$C603` (31 B before `mus_r2`) and `bss_ai` ends `$B9EC` (20 B before `mus_r1`); 23 B dynamic stack margin (314 B worst vs 337 B usable); script builds same regions, largest hook 36 657 B code / 1 811 B data / 3 B BSS with 201 B before the stack; PRG 51 201 B; no overlap |
| 0.1.23 transactional save validation | 38 429 B `code+data+bss` (+ 704 B stack) in `main`, 1 539 B `bss_high`, 6 044 B `bss_ai` (324 B relocated state + 5 720 B `ai_ram`), plus 15 B `ro_gap_low` (`$B9EC–$B9FB`) and 29 B `ro_gap_mid` (`$C604–$C621`), 4 062 B music runtime | 243 B free before the stack region in `main`; code +425 B (36 650), data +40 B (1 776), BSS unchanged (3); `v_limits` (69 B) added to data, `v_cont` (15 B) / `dot_pat` (8 B) / `suit_chars` (4 B) / `hex_chars` (17 B) packed into free gaps so `bss_high` still ends `$C603` (1 B + 29 B gap + 1 B before `mus_r2`) and `bss_ai` ends `$B9EC` (15 B gap + 5 B before `mus_r1`); 23 B dynamic stack margin unchanged (314 B worst vs 337 B usable); script builds same regions, largest hook 36 876 B code / 1 788 B data / 3 B BSS with 5 B before the stack; PRG 51 201 B; no overlap |
| 0.1.24 joystick port-2 input | 38 434 B `code+data+bss` (+ 704 B stack) in `main`, 1 539 B `bss_high`, 6 044 B `bss_ai` (324 B relocated state + 5 720 B `ai_ram`), plus 15 B `ro_gap_low` (`$B9EC–$B9FB`) and 29 B `ro_gap_mid` (`$C604–$C621`), 4 062 B music runtime | 238 B free before the stack region in `main`; code +5 B (36 655), data/BSS unchanged (1 776 / 3); `raw_scan()` samples CIA1 PRA `$DC00` with `DDRA=$E0` and masks active `$DC01` row lines out of keyboard columns while keeping the same 704 B stack and 23 B dynamic margin; `bss_high`/`bss_ai`/gap ends unchanged; script builds same regions, largest hook 36 879 B code / 1 788 B data / 3 B BSS with 2 B before the stack; PRG 51 201 B; no overlap |
| 0.1.25 bounded IEC waits + coalesced writes | 39 085 B `code+data+bss` (+ 704 B stack) in `main`, 1 539 B `bss_high`, 5 344 B `bss_ai` (328 B relocated state + 5 016 B `ai_ram`), plus 15 B `ro_gap_low` (`$B9EC–$B9FB`) and 29 B `ro_gap_mid` (`$C604–$C621`), 4 062 B music runtime | 287 B free before the stack region in `main`; `main`/`bss_ai` boundary moved from `$A250` to `$A50C` so `bss_ai` still ends `$B9EC`; code 37 307 B (+652), data 1 776 B, BSS 2 B (−1); stack 704 B (335 B STACK `$A24C–$A39B` with 333 B usable, 361 B static, 8 B `sstack`; 19 B dynamic margin); `ai_ram` 5 016 B (392 candidates, 5 B memo entries); `bss_high`/gap ends unchanged; script builds same regions, largest hook 37 543 B code / 1 788 B data / 2 B BSS with 39 B before the stack; PRG 51 201 B; no overlap |
| 0.1.26 memory safety + iterative DP | 39 108 B `code+data+bss` (+ 704 B stack) in `main`, 1 538 B `bss_high` (`$C01D–$C61F`), 5 344 B `bss_ai` (`$A51B–$B9FB`), 15 B `ro_gap_low` (`$A50C–$A51B`), 29 B `ro_gap_mid` (`$C000–$C01D`), 4 062 B music runtime | 264 B free before the stack region in `main`; code 37 330 B (+23), data 1 776 B, BSS 2 B; stack 704 B (289 B STACK `$A24C–$A36D` with 287 B usable, 407 B static frames including 154 B iterative `dp_solve` frames, 8 B `sstack`; no dynamic frame usage, 287 B margin); regions disjoint and enforced by `tools/check_map.py`; static assertions pin `GameState` 1 173 B, 7 B `SaveHeader`, total save 1 180 B, `ai_ram >= GameState + 108 seen bytes`, UI buffers; script builds same regions, largest hook 37 566 B code / 1 788 B data / 2 B BSS ending `$A23C` with 16 B before the stack; PRG 51 201 B; no overlap |
| 0.1.27 Jolly/draw/swap/cancel edge guards | 39 137 B `code+data+bss` (+ 704 B stack) in `main`, 1 538 B `bss_high` (`$C01D–$C61F`), 5 344 B `bss_ai` (`$A51B–$B9FB`), 15 B `ro_gap_low` (`$A50C–$A51B`), 29 B `ro_gap_mid` (`$C000–$C01D`), 4 062 B music runtime | 235 B free before the stack region in `main`; code 37 221 B (−109), data 1 914 B (+138; duplicated UI strings deduplicated into shared arrays), BSS 2 B; stack 704 B (289 B STACK `$A24C–$A36D` with 287 B usable, 407 B static frames, 8 B `sstack`; 287 B dynamic margin); Jolly undo by id, max-hand draw/swap/cancel guards, shared error strings; script builds same regions, tightest `11_meld_open`/`12_meld_add` 37 390 B code / 1 973 B data / 2 B BSS ending `$A245` with 7 B before the stack, `19_cpu_ai_hard` 37 413 B code / 1 926 B data / 2 B BSS ending `$A22D` with 31 B before the stack; PRG 51 201 B; no overlap |
| 0.1.28 bounded CPU AI work + fit cache | 39 114 B `code+data+bss` (+ 704 B stack) in `main`, 1 538 B `bss_high` (`$C01D–$C61F`), 5 347 B `bss_ai` (`$A51B–$B9FE`), 15 B `ro_gap_low` (`$A50C–$A51B`), 29 B `ro_gap_mid` (`$C000–$C01D`), 4 062 B music runtime | 258 B free before the stack region in `main`; code 37 084 B (−137), data 2 028 B (+114), BSS 2 B; stack 704 B (331 B STACK `$A24C–$A397` with 329 B usable, 365 B static frames including 224 B iterative `dp_solve` 14 × 16 B frames, 8 B `sstack`; no dynamic frame usage, 329 B margin); direct candidate generation, difficulty caps 64/160/392, 3 200-unit work budget with 5 B diagnostics in `bss_ai` and legal-discard fallback, Hard per-turn `fits_on_table` cache; full 2,822-case fixture stays exact (max 2,890 units); VICE scenario `27_cpu_ai_budget` enforces a 50-frame (982 800-cycle) ceiling and measured 859 999 cycles (~43.8 frames); script builds share regions, tightest `27_cpu_ai_budget` step 22 37 319 B code / 2 041 B data / 2 B BSS ending `$A242` with 10 B before the stack, `11_meld_open`/`12_meld_add` step 13 37 255 B code / 2 087 B data ending `$A230` with 28 B free, `19_cpu_ai_hard` 37 413 B code / 1 926 B data ending `$A22D` with 31 B free; PRG 51 201 B; no overlap |

`-Os -Oo` (size optimisation + outliner) is required; `-O2` / `-O2 -Oo`
either overflow the region or trigger a compiler assertion in Oscar64
v1.32.273. Adding `-Oz` saves about 100 bytes only.

## Storage layout on disk (drive 8)

| File | Size | Contents |
|---|---|---|
| `ZOLIKY.CFG` | 33 B | `Settings` struct: magic `'Z','6'`, version 1, difficulty, SFX on, music on, table colour, Hall-of-Fame count and 5 entries (`score` int8, `rounds` uint16, `difficulty`, `won`) |
| `ZOLIKY.SAV` | 1 180 B | `SaveHeader` (magic `'Z','S'`, version 1, length, 16-bit checksum; 7 B) + `GameState` (1 173 B) |

Files are standard CBM DOS sequential files (`@0:NAME,P,W` / `,P,R`) on drive
8, written/read by the custom IEC implementation in `src/c64/iec.c` (and the
header/checksum handling in `src/c64/storage.c`). The 1541 handshakes rely on
short pulses, so bit-banging and data-line polling run with interrupts masked;
a pending raster IRQ is let in at the static byte-ready boundary of sent bytes
and at the end of each received byte (`irq_window()`), and long line polls are
interruptible after the first 256 polls so the 50 Hz music tick keeps running
through `ZOLIKY.CFG` and save/load transfers. Every IEC wait is bounded: the
initial OPEN ATN acknowledge uses a short timeout (~25 ms) so an absent drive
fails before the title screen (~50 K cycles for the boot config/save probes;
other ATN frames tolerate a busy drive), line waits are bounded, and
`iec_read()`'s per-bit clock loops use a 250-iteration timeout;
errors reset the IEC lines with `iec_init()`. `iec_disk_close()` returns a
bool and successful writes check the DOS error channel with
`iec_disk_status_ok()` (channel 15 first two bytes must be `00`). Settings
writes are coalesced behind a dirty flag and flushed after 30 idle frames or
on screen exit, surfacing `SAVE FAILED - CHECK DRIVE 8!` on failure. A save is
loaded into the AI scratch area and validated there (header, checksum, then
the shared full semantic `game_state_valid()`; its seen array uses the free
tail after the staged `GameState`); `game_state_restore()` copies over `game`
only after every check passes, so a failed or corrupted load never corrupts
the current game. The files live on the D64
mounted as drive 8; `make run` and `./zoliky64.sh` attach
`build/zoliky64.d64`, and `make d64` preserves an existing `ZOLIKY.CFG` /
`ZOLIKY.SAV` pair when rebuilding that image.

## Memory-map maintenance checklist

* `make` and every scripted VICE build (`tests/vice/build_script.sh`) run
  `tools/check_map.py <map> <asm>`; a layout, music-bound or stack-margin
  violation fails the build. `make check-map` re-checks the production pair
  explicitly.
* The checker enforces disjoint physical regions: `main` `$0880–$A50C`,
  `ro_gap_low` `$A50C–$A51B`, `bss_ai` `$A51B–$BA00` (actual end `$B9FE`,
  2 B free), `mus_r1` `$BA00–$C000`, `ro_gap_mid` `$C000–$C01D`, `bss_high`
  `$C01D–$C622` (actual end `$C61F`, 3 B free), `mus_r2` `$C622–$CC00`,
  `mus_boot` `$CC00–$D000`; no section may overlap another or cross a music
  boundary or `$E000`.
* `bss` must stay below `$A24C` (dynamic stack start; 258 B head-room in
  production after 0.1.28). Keep the soft stack at least 683 B: 704 B gives a
  331 B STACK section (329 B usable) in production, 329 B (327 B usable) in
  the step-13 `11_meld_open`/`12_meld_add` build and 233 B (231 B usable) in
  the step-22 `27_cpu_ai_budget` build, with 365–463 B of static frames and
  8 B `sstack`. The checker parses the generated assembly for `SP` frame
  adjustments and `JSR` call edges, rejects recursive cycles, adds the IRQ
  handler path to `main`'s worst path and requires that worst dynamic stack
  plus a 16 B margin fits the usable STACK section. `dp_solve()` is iterative
  (14 × 16 B = 224 B in static frames), so the current dynamic worst path is
  0 B; do not turn it back into recursion without revisiting the stack budget.
* `$0400–$07FF` belongs to the BAL8TRO runtime; do not reuse it for text or
  scratch. `$BA00–$BFFF` is `mus_r1` and must not overlap `bss_ai`,
  `ro_gap_low` or the free 2 B before it; `$C622–$CBFF` is `mus_r2` and must
  not overlap `bss_high`, `ro_gap_mid` or the 3 B padding before it.
* Production and scripted builds use the same region declarations: `main` to
  `$A50C`, `ro_gap_low` `$A50C–$A51B`, `bss_ai` `$A51B–$BA00`, `ro_gap_mid`
  `$C000–$C01D`, `bss_high` `$C01D–$C622`, and the same 704 B stack budget
  (`$A24C–$A50B`). In the tightest scripted build (`27_cpu_ai_budget`, step
  22) `bss` ends at `$A242`, leaving 10 B before the stack (`37 319 B code +
  2 041 B data + 2 B BSS`); `11_meld_open`/`12_meld_add` end at `$A230` with
  28 B free (`37 255 B code + 2 087 B data + 2 B BSS`); `19_cpu_ai_hard`
  ends at `$A22D` with 31 B free; `bss_high`/`bss_ai` ends are unchanged.
* `mus_boot` is only a PRG load image at `$CC00–$CFFF`, copied once by
  `music_boot_copy()` before `gfx_init()` clears the colour matrix; never
  call `music_boot_copy()` after startup.
* Do not place code, strings or BSS at `$8400–$87E7` (old screen), `$CC00–
  $CFFF` (new screen/sprite pointers/mus_boot load image) or `$E000–$FF3F`
  (bitmap).
* VIC memory constants live in `src/c64/gfx.c` (`GFX_SCREEN`, `GFX_BITMAP`,
  `GFX_SPRITES`, `GFX_SPR_BLOCK`) and `gfx_init()` (`cia2.pra`, `vic.memptr`).
