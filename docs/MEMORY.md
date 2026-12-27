# Memory Map

The C64 has 64 KB of address space, 4 KB of which is I/O (`$D000–$DFFF`) and
8 KB of which is normally hidden behind a ROM. Zoliky/64 is a PAL C64 game
with a hires bitmap (8 KB), a 1 KB colour matrix, a sprite pattern and about
47 KB of code, data, game state and AI working memory. The layout below fits
all of that into a stock 64 KB machine without REU or other expansion, and
keeps the code that draws the screen completely outside the VIC's video
memory.

## Address map (production build)

| Range | Size | Contents | CPU visibility |
|---|---|---|---|
| `$0000–$00FF` | 256 B | Zero page: Oscar64 runtime pointers, KERNAL | always RAM |
| `$0100–$01FF` | 256 B | Hardware stack (6502 SP) | always RAM |
| `$0200–$03FF` | 512 B | KERNAL/DOS buffers (used during file I/O); `$0314/$0315` hold the KERNAL-mode IRQ vector (`music_irq_kernal`) | always RAM |
| `$0400–$07E7` | 1000 B | Unused (the VIC does not use the text screen) | always RAM, free |
| `$0801–$0853` | 83 B | BASIC `SYS` stub + Oscar64 startup code | always RAM |
| `$0880–$93E6` | 35 687 B | `code` – engine, AI, UI, renderer, sound, storage, font/asset data inlined by the compiler | always RAM |
| `$93E7–$9A9A` | 1 716 B | `data` – read-only tables and all strings | always RAM |
| `$9A9B–$9CB1` | 535 B | `bss` – small globals (input, sound, cfg, UI flags) – zeroed by startup | always RAM |
| `$9CB2–$9CFF` | 78 B | Free (head-room for code/data growth) | always RAM |
| `$9D00–$9FFF` | 768 B | Soft stack region (`#pragma stacksize(768)`): runtime stack `$9D00–$9E8D` (SP starts at `$9E8B`) plus compiler static frames `$9E8D–$9FFF`; `heap` size is 0 | always RAM |
| `$A000–$BC67` | 7 272 B | `bss_ai` – CPU AI working memory (`ai_ram`: candidate tables, seen bitmap, DP memo, discard stats) | RAM under BASIC ROM (`$01=$35` or `$36`) |
| `$BC68–$BFFF` | 920 B | Free | RAM under BASIC ROM |
| `$C000–$C621` | 1 569 B | `bss_high` – game state (`game` 1173 B), `sbufA`, meld layout arrays, engine/rules scratch | always RAM |
| `$C622–$CBFF` | ~1 500 B | Free | always RAM |
| `$CC00–$CFE7` | 1 000 B | VIC hires colour matrix (40×25 bytes) | always RAM |
| `$CFF8–$CFFF` | 8 B | VIC sprite pointers 0–7 (all point to `$FF40`) | always RAM |
| `$D000–$DFFF` | 4 KB | I/O: VIC-II, SID, CIA1/2, colour RAM (not used for video) | I/O |
| `$E000–$FF3F` | 8 000 B | VIC hires bitmap (320×200, 1 bpp, cell-major) | RAM under KERNAL ROM (`$01=$35` only) |
| `$FF40–$FF7F` | 64 B | Sprite 0 pattern (arrow above the focused hand card) | RAM under KERNAL ROM |
| `$FF80–$FFF9` | 122 B | Unused tail of the bitmap block | RAM under KERNAL ROM |
| `$FFFA–$FFFF` | 6 B | CPU vectors: NMI/RESET (`$FFFA–$FFFD`) point at `rti_opcode` (`RTI`); RAM IRQ vector `$FFFE–$FFFF` points at `music_irq_hw` (used while `$01=$35`; in `$36` KERNAL mode the ROM vector runs and calls `$0314` = `music_irq_kernal`) | RAM under KERNAL ROM |

Counted total: `code+data+bss` = 37 938 B plus the 768 B soft stack =
38 706 B in the main region (78 B free before the stack), AI working memory
7 272 B, VIC data 9 064 B, I/O 4 096 B. The compiler static stack frames
occupy `$9E8D–$9FFF` (371 B); the runtime stack only needs ~28 B of its 397 B
dynamic area (`main` 6 B + `dp_solve` 22 B), leaving a wide safety margin.

Sections are produced by Oscar64 and can be inspected in `build/zoliky64.map`
(rebuilt by `make`).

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
   program's regions.
3. **Game state and UI scratch at `$C000–$CBFF`** – always visible in every
   banking mode, including while the KERNAL handles disk I/O.
4. **AI working memory under the BASIC ROM (`$A000–$BFFF`)** – 7.3 KB that is
   only touched while the CPU AI is thinking. It is visible in both `$35`
   (KERNAL off) and `$36` (KERNAL on) because the BASIC ROM only appears when
   both LORAM and HIRAM are 1. The human UI, renderer and storage code never
   need it.
5. **Program in `$0880–$9FFF`** – 38.8 KB contiguous for code, read-only data,
   small BSS and a 768 B soft stack (`#pragma stacksize(768)`). Heap size is 0
   (`#pragma heapsize(0)`), there is no `malloc` anywhere.

## CPU banking (`$01`)

| Mode | `$01` | `$A000–$BFFF` | `$D000–$DFFF` | `$E000–$FFFF` | Used for |
|---|---|---|---|---|---|
| KERNAL + I/O | `$36` | RAM | I/O | KERNAL ROM | `krnio_*` file calls (storage.c: `kernal_enter()`/`kernal_leave()`) |
| RAM under KERNAL + I/O | `$35` | RAM (BASIC ROM is off because HIRAM=0) | I/O | RAM | normal gameplay: rendering bitmap, AI, input |
| `$34` | `$34` | RAM | RAM (I/O hidden!) | RAM | never used: I/O stays visible only when CHAREN=1 and at least one of LORAM/HIRAM is 1 |

* `main()` calls `enter_kernal_ram_mode()` first: `SEI`, `$01 = $35`, then
  writes the NMI/RESET vectors at `$FFFA–$FFFD` to point at a single `RTI`
  opcode (`rti_opcode`). With HIRAM=0 the 6510 fetches vectors from RAM; a
  RESTORE-key NMI just returns.
* After `gfx_init()` the boot sequence calls `sound_irq_init()`. It installs
  the RAM IRQ vector at `$FFFE–$FFFF` (`music_irq_hw`), installs the
  KERNAL-mode `$0314/$0315` vector (`music_irq_kernal`), disables CIA1 timer
  IRQs (`cia1.icr = 0x7F`), enables the VIC raster IRQ at line 250
  (`$D012 = 250`, `$D01A = 1`) and runs `CLI`. From then on `sound_frame()`
  runs once per PAL frame from the raster IRQ, independent of the main loop.
* `storage.c` wraps every KERNAL call with `kernal_enter()` (`$01 = $36`,
  `CLI`) and `kernal_leave()` (`$01 = $35`, interrupts stay enabled). During
  the `$36` window the KERNAL ROM IRQ vector runs and jumps through `$0314`
  to `music_irq_kernal`, which acknowledges the VIC raster IRQ, calls the
  sound tick and returns through the KERNAL's `$EA81` register restore/RTI.
  In `$35` mode the RAM vector goes directly to `music_irq_hw`.
* The AI runs in `$35` where `$A000–$BFFF` is already RAM, so no extra
  switching is needed. (An earlier draft switched to `$36` around
  `ai_cpu_move()`; it was unnecessary and has been removed.)
* While the KERNAL is mapped in, the CPU cannot see the bitmap at
  `$E000–$FF3F`, but the VIC still displays it. No drawing happens during
  file I/O.

## Oscar64 regions and sections

`src/main.c` (and `tests/vice/script_main.c` for the scripted test builds)
declares the regions:

```c
#pragma heapsize(0)
#pragma stacksize(768)

#pragma region( main, 0x0880, 0xa000, , , {code, data, bss, stack} )
#pragma section( bss_high, 0, , , bss )
#pragma region( bss_high, 0xC000, 0xCC00, , , {bss_high} )
#pragma section( bss_ai, 0, , , bss )
#pragma region( bss_ai, 0xA000, 0xC000, , , {bss_ai} )
```

* `tests/vice/script_main.c` uses the same region layout with test-only
  headroom and a 1 024 B stack for the scripted VICE scenarios; the shipped
  `src/main.c` uses `stacksize(768)`.
* `bss_ai` is used by `src/game/ai.c` (`ai_ram`, 7 272 bytes).
* `bss_high` is used by `src/c64/ui.c` (`game`, `sbufA`, `meld_posX`,
  `meld_bandOf`), `src/game/engine.c` (`e_sel`, `e_cand`, `e_move`) and
  `src/game/rules.c` (`o_tmp`, `o_nonj`, `o_joker`, `o_idx`, `o_item`,
  `o_avail`, `o_final`).
* The default `bss` stays in `main`, so Oscar64's startup clears it as usual.
  `bss_high` and `bss_ai` are not zeroed by startup; their contents are
  explicitly initialised by the code that uses them (`game_init`,
  `memset(ai_memo_key, 0xFF, …)`, `reset_candidates()`, etc.).
* Compile-time BSS pragmas are ignored by the host compiler, so the same
  `src/game/*.c` files compile for the host tests.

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

`-Os -Oo` (size optimisation + outliner) is required; `-O2` / `-O2 -Oo`
either overflow the region or trigger a compiler assertion in Oscar64
v1.32.273. Adding `-Oz` saves about 100 bytes only.

## Storage layout on disk (drive 8)

| File | Size | Contents |
|---|---|---|
| `ZOLIKY.CFG` | 33 B | `Settings` struct: magic `'Z','6'`, version 1, difficulty, SFX on, music on, table colour, Hall-of-Fame count and 5 entries (`score` int8, `rounds` uint16, `difficulty`, `won`) |
| `ZOLIKY.SAV` | 1 183 B | `SaveHeader` (magic `'Z','S'`, version 1, length, 16-bit checksum) + `GameState` |

Files are written as KERNAL sequential files (`@0:NAME,P,W` / `,P,R`) through
`krnio_open`/`krnio_read`/`krnio_write`. A save is loaded into the AI scratch
area first and only copied over `game` after the header and checksum match, so
a failed load never corrupts the current game. The files live on the D64
mounted as drive 8; `make run` and `./zoliky64.sh` attach
`build/zoliky64.d64`, and `make d64` preserves an existing `ZOLIKY.CFG` /
`ZOLIKY.SAV` pair when rebuilding that image.

## Memory-map maintenance checklist

* After changing code or data, run `make` and check `build/zoliky64.map`:
  `bss` must stay below `$9D00` (production stack start; 78 B head-room
  before it after 0.1.15), `bss_high` below `$CC00`, `bss_ai` below `$C000`,
  and no section may cross `$CC00` or `$E000`.
* The scripted test builds add test-only code and borrow headroom from the
  start of the AI region: `tests/vice/script_main.c` extends the main region
  to `$A200` for plain scenarios and to `$A380` with `VICE_HOOKS` defined,
  moving `bss_ai` to match (still under the BASIC ROM).
* Do not place code, strings or BSS at `$8400–$87E7` (old screen) or `$CC00–
  $CFFF` (new screen/sprite pointers).
* VIC memory constants live in `src/c64/gfx.c` (`GFX_SCREEN`, `GFX_BITMAP`,
  `GFX_SPRITES`, `GFX_SPR_BLOCK`) and `gfx_init()` (`cia2.pra`, `vic.memptr`).
