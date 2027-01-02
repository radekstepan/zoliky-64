# Memory Map

The C64 has 64 KB of address space, 4 KB of which is I/O (`$D000–$DFFF`) and
8 KB of which is normally hidden behind a ROM. Zoliky/64 is a PAL C64 game
with a hires bitmap (8 KB), a 1 KB colour matrix, two sprite patterns, about
39 KB of code/data/game state, a 5.1 KB AI/state/code region and the exact
BAL8TRO SID soundtrack engine/data (about 4 KB, relocated around the game).
The layout below fits all of that into a stock 64 KB machine without REU or
other expansion, and keeps the code that draws the screen completely outside
the VIC's video memory.

## Address map (production build)

| Range | Size | Contents | CPU visibility |
|---|---|---|---|
| `$0000–$00FF` | 256 B | Zero page: Oscar64 runtime pointer/scratch and `-Oz`-promoted globals (121 B used at `$0080–$00F9`, including the `r_fixed` validation flag at `$C2`); `$FE/$FF` are temporarily used by the BAL8TRO player and saved/restored around every tick | always RAM |
| `$0100–$01FF` | 256 B | Hardware stack (6502 SP) | always RAM |
| `$0200–$03FF` | 512 B | KERNAL/DOS buffers (used by the stock KERNAL LOAD at boot); `$0314/$0315` hold the KERNAL-mode IRQ vector (`music_irq_kernal`) | always RAM |
| `$0400–$07FF` | 1 024 B | BAL8TRO runtime image: writable player state `$0400–$046C` (109 B) plus relocated handler/frequency tables, sequences, order streams and patterns 0–3,9 from `$046D`; 1 022 of 1 024 bytes used. Copied here at boot from `mus_boot` | always RAM |
| `$0801–$0852` | 82 B | BASIC `SYS` stub + Oscar64 startup code (`$0853–$087F` unused gap before code) | always RAM |
| `$0880–$092C` | 173 B | `iec_code` – IEC timing block placed at a fixed address: `wait_line_t` (64 B, one 6502 page at `$0880–$08C0`) and `iec_writeb` (109 B, 64-byte aligned at `$08C0–$092D`) (`tools/check_map.py` enforces the placement) | always RAM |
| `$092D–$9A0A` | 37 086 B | `code` – engine, main AI planner (`build_plan`/`pick_discard` and CPU glue), session core (`sess_*`), view producers, UI/text, renderer, sound, custom IEC/storage, validation, font/asset data inlined by the compiler | always RAM |
| `$9A0B–$A170` | 1 894 B | `data` – read-only tables (including the 69 B save scalar-limit table), the packed `STOCK` header strip, win-screen confetti colour table, action-bar colour/length tables, strings and inlined assets | always RAM |
| `$A171–$A260` | 240 B | Free padding before the stack region (the empty `bss` section leaves all of it free; stack starts at `$A261`) | always RAM |
| `$A261–$A50B` | 683 B | Soft stack budget (`#pragma stacksize(683)`): 238 B STACK section `$A261–$A34E` (236 B usable for dynamic frames; worst path 0 B, margin 236 B), 436 B compiler static frames `$A34F–$A502` (includes the 16 B selected-id array in `enter_table_zone()` and the session action/selection frames) and 9 B `sstack` at `$A503–$A50C`; `heap` size is 0 | always RAM |
| `$A50C–$A51A` | 15 B | `ro_gap_low` – `v_cont` card-container descriptor table (region `$A50C–$A51B`, immediately before `bss_ai`) | RAM under BASIC ROM (visible in `$01=$35` and `$36`) |
| `$A51B–$A593` | 121 B | `ro_gap_ai` – packed read-only tables at the start of the `bss_ai` region: `expand_nibble` (16 B), `settings_msg` (9 B) and `help_lines` (96 B); `already_drew_msg` was removed with the stock/pile table targets | RAM under BASIC ROM (visible in `$01=$35` and `$36`) |
| `$A594–$AE10` | 2 173 B | `bss_ai` section – relocatable working memory: `ai_ram` 2 019 B at `$A626–$AE09` (392 candidate masks + packed meta byte, three 16-state beam arrays, discard/visibility bitsets, working hand, table override and scratch plan) plus 146 B of relocated UI/sound/cfg/session/input/storage/AI state, diagnostics, save status and scheduler state and 8 B `diag_cols` at `$AE09–$AE11`; not zeroed at startup, every field initialised before use. Region `$A51B–$BA00` | RAM under BASIC ROM (visible in `$01=$35` and `$36`) |
| `$AE11–$B9C8` | 3 000 B | `ai_code` section – Hard AI helpers and draw-choice code (`ai_cpu_draw_choice`, `hand_attrs`, `gen_set_combo`, `gen_add`, `gen_run_interval`, `try_run_pts`, `can_add_to_meld`, `plan_layoffs`, `make_swap_hand`, `find_swap_for_meld` and outlined code) plus the UI `action_recolor()` colour-only highlighter and `diag_draw_joy()` diagnostic helper, placed after `bss_ai` inside the `$A51B–$BA00` region; never overlaps `ai_scratch()` save staging | RAM under BASIC ROM (visible in `$01=$35` and `$36`) |
| `$B9C9–$B9FF` | 55 B | Free before `mus_r1` at `$BA00` (production ends `$B9C9`; scripted hook builds end at `$B9C9`; `bss_ai` remains 2 173 B and all hot globals stay promoted to zero page) | RAM under BASIC ROM |
| `$BA00–$BFFF` | 1 536 B | `mus_r1` – relocated BAL8TRO player code `$BA00–$BE5D`, handler/frequency-mode low table `$BE5E–$BE72`, note-frequency table `$BE73–$BF32`, patterns 4,5,6,7,8,11 from `$BF33` (1 529 of 1 536 bytes used) | RAM under BASIC ROM (visible in `$01=$35` and `$36`) |
| `$C000–$C01C` | 29 B | `ro_gap_mid` – `dot_pat` (8 B), `suit_chars` (4 B) and `hex_chars` (17 B) read-only tables (region `$C000–$C01D`, immediately before `bss_high`) | always RAM |
| `$C01D–$C083` | 103 B | `ro_gap_hi` – packed read-only tables at the start of the `bss_high` region: `loading_msg` (22 B), `res_msgs` (54 B), `cpu_thinking_msg` (19 B) and `back_lat` (8 B) | always RAM |
| `$C084–$C61E` | 1 435 B | `bss_high` section – `TextBuf sbuf` (49 B at `$C084–$C0B5`), game state (`game` 1 173 B at `$C0B6–$C54B`), expanded `AiMove`/engine/rules scratch; region `$C01D–$C622`, section ends `$C61F`, 3 B free | always RAM |
| `$C61F–$C621` | 3 B | Free padding before `mus_r2` at `$C622` | always RAM |
| `$CC00–$CFE7` | 1 000 B | VIC hires colour matrix (40×25 bytes). During load this range holds `mus_boot` (the PRG's initial `$0400` music image), copied to `$0400` before `gfx_init()` clears the matrix | always RAM |
| `$CFE8–$CFF7` | 16 B | Unused padding between the colour matrix and sprite pointers | always RAM |
| `$CFF8–$CFFF` | 8 B | VIC sprite pointers 0–7 (sprite 0 → `$FF40` arrow block `$FD`; sprites 1–7 → `$FF80` confetti block `$FE` on the win screen; all start at `$FF40`) | always RAM |
| `$D000–$DFFF` | 4 KB | I/O: VIC-II, SID, CIA1/2, colour RAM (not used for video) | I/O |
| `$E000–$FF3F` | 8 000 B | VIC hires bitmap (320×200, 1 bpp, cell-major) | RAM under KERNAL ROM (`$01=$35` only) |
| `$FF40–$FF7F` | 64 B | Sprite 0 pattern (arrow above the focused hand card) | RAM under KERNAL ROM |
| `$FF80–$FFBF` | 64 B | Win-screen confetti sprite pattern (4×4 block, shared by sprites 1–7) | RAM under KERNAL ROM |
| `$FFC0–$FFF9` | 58 B | Unused tail of the bitmap block | RAM under KERNAL ROM |
| `$FFFA–$FFFF` | 6 B | CPU vectors: NMI/RESET (`$FFFA–$FFFD`) point at `rti_opcode` (`RTI`); RAM IRQ vector `$FFFE–$FFFF` points at `music_irq_hw` (used while `$01=$35`; in `$36` KERNAL mode the ROM vector runs and calls `$0314` = `music_irq_kernal`) | RAM under KERNAL ROM |

Counted total: `iec_code` 173 B + `code+data` 38 980 B + `bss` 0 B = 39 153 B plus
the 683 B soft stack = 39 836 B
in the main program (region `$0880–$A50C`, 240 B free before the stack region),
`ro_gap_ai` 121 B + `bss_ai` 2 173 B + `ai_code` 3 000 B (sections inside region
`$A51B–$BA00`, 55 B free before `mus_r1`, including the 2 019 B `ai_ram`),
15 B `ro_gap_low` at `$A50C–$A51B`, 29 B `ro_gap_mid` at `$C000–$C01D`,
103 B `ro_gap_hi` + 1 435 B `bss_high` (sections inside region
`$C01D–$C622`, 3 B free before `mus_r2`), relocated music runtime 4 062 B
(`$0400` 1 024 B + `mus_r1` 1 536 B + `mus_r2` 1 502 B), VIC data 9 064 B,
and I/O 4 096 B. The PRG is **51 201 B** (`$0801–$CFFF` including the 2-byte
load address): it contains `mus_boot` at `$CC00–$CFFF`, copied to `$0400` at
boot and then overwritten by `gfx_init()` with the colour matrix.

Sections are produced by Oscar64 and can be inspected in `build/zoliky64.map`
(rebuilt by `make`); `make` and every scripted VICE build also run
`tools/check_map.py` on the map/asm pair and fail on any layout, music-bound
or dynamic-stack violation. `make test` additionally runs
`tools/check_parity.py`, which parses the region/stack declarations in
`src/main.c` and `tests/vice/script_main.c` and the source lists/compiler
flags in the Makefile and `build_script.sh`, failing if production and
scripted builds ever declare different layouts.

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
  (`$A50C–$A51B`, 15 B) and `ro_gap_ai`+`bss_ai`+`ai_code` (region
  `$A51B–$BA00`, sections `$A51B–$A594`, `$A594–$AE09` and `$AE09–$B9CA`)
  are physically disjoint, leaving 54 B free before `mus_r1`. `mus_r2`
  (`$C622–$CBFF`), preceded by `ro_gap_mid` (`$C000–$C01D`), `ro_gap_hi`
  (`$C01D–$C084`) and `bss_high` (`$C01D–$C622`, section ending `$C61F`), is
  likewise separate. Production and scripted builds use the same region
  placement (`main` to `$A50C`, `ro_gap_low`/`bss_ai` to `$BA00`,
  `ro_gap_mid`/`bss_high` to `$C622`).

## VIC-II layout (VIC bank 3, `$C000–$FFFF`)

| Resource | Address | Notes |
|---|---|---|
| VIC bank | 3 | CIA2 PRA (`$DD00`) bits 0–1 = `00` (the bank bits are inverted: 00 = bank 3) |
| Bitmap | `$E000–$FF3F` | offset `$2000` in the bank, 8 000 bytes used by the 320×200 display |
| Colour matrix | `$CC00–$CFE7` | offset `$0C00` in the bank, 1 000 bytes |
| Sprite pointers | `$CFF8–$CFFF` | colour matrix block + `$3F8` |
| Sprite patterns | `$FF40–$FF7F`, `$FF80–$FFBF` | unused tail of the bitmap block; blocks `$FD` (arrow) and `$FE` (falling win confetti) |
| Registers | `$D011 = $3B` | BMM=1 (bitmap), DEN=1, RSEL=1, YSCROLL=3 |
| | `$D016 = $08` | CSEL=1, MCM=0, XSCROLL=0 (hires, 40 columns) |
| | `$D018 = $38` | high nibble 3 = matrix at bank+`$0C00`; bit 3 = bitmap at bank+`$2000` |

Two 64-byte sprite patterns are kept in the bitmap tail: block `$FD` is the
arrow above the focused hand card (sprite 0, the only sprite enabled during
play), and block `$FE` is a 4×4 confetti square shared by sprites 1–7 on the
win screen, animated top-to-bottom by updating their Y registers each frame.
The bitmap occupies 8 000 of the 8 192 bytes of its 8 KB block, so the last
192 bytes hold both sprite patterns, 58 unused bytes and the CPU vectors.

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
3. **Game state and UI scratch at `$C084–$C61F`** – always visible in every
   banking mode, including while the IEC disk layer runs in `$36` mode.
   `ro_gap_mid` packs the 29 B read-only tables at `$C000–$C01D` and
   `ro_gap_hi` packs 103 B of strings/tables at `$C01D–$C084` before
   `bss_high` (`$C084–$C61F`, 1 435 B); its region ends at `$C622`, leaving
   3 B free before the relocated BAL8TRO pattern data at `$C622–$CBFF`.
4. **AI/working state+code under the BASIC ROM (`$A594–$B9C9`)** – region
   `$A51B–$BA00`: `ro_gap_ai` 121 B (`$A51B–$A594`), the `bss_ai` section
   `$A594–$AE11` (2 173 B: 2 019 B `ai_ram` with a compact 392-candidate table,
   three 16-state beam arrays and scratch plan, plus 146 B relocated
   UI/sound/cfg/session/input/storage/AI state and diagnostics and 8 B
   `diag_cols`) and the `ai_code` section `$AE11–$B9C9` (3 000 B: Hard AI
   helpers/draw-choice code plus the UI `action_recolor()` and
   `diag_draw_joy()` helpers, placed after `bss_ai` so save staging in
   `ai_scratch()` cannot overwrite it). 55 B remains free before `mus_r1`; all
   of `$A000–$BFFF` is RAM in both `$01=$35` and `$36`.
5. **Program in `$0880–$A171`** – 173 B fixed `iec_code` timing block at
   `$0880–$092D` (`wait_line_t` 64 B within one page, `iec_writeb` 64-byte
   aligned) plus 38 980 B of code and read-only data at `$092D–$A171` (empty
   default `bss`) and a 683 B soft stack (`#pragma stacksize(683)`), 240 B
   free before the stack region. Heap size is 0 (`#pragma heapsize(0)`),
   there is no `malloc` anywhere. The STACK section is 238 B (236 B usable
   dynamic frames; worst call path 0 B, margin 236 B), compiler static frames
   are 436 B (`$A34F–$A503`) and `sstack` is 9 B; the old exact-DP solver and
   its 14-frame static array are gone, replaced by the bounded 16-state beam
   in `ai_ram` and `AiMove` scratch in `bss_ai`/`bss_high`.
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
  `ZOLIKY.CFG` writes and save/load transfers. Background settings saves
  split the long 1541 busy waits (data-channel LISTEN and close unlisten)
  across main-loop frames with `iec_disk_atn_begin()`, `iec_disk_close_begin()`
  and the `iec_data_ready()` PRA poll. Every wait is bounded (short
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
#pragma stacksize(683)

#pragma region( main, 0x0880, 0xA50C, , , {code, data, bss, stack} )
#pragma section( bss_high, 0, , , bss )
#pragma section( bss_ai, 0, , , bss )
#pragma section( ai_code, 0 )
/* small read-only tables packed at the start of the working-state regions */
#pragma section( ro_gap_low, 0 )
#pragma section( ro_gap_mid, 0 )
#pragma section( ro_gap_ai, 0 )
#pragma section( ro_gap_hi, 0 )
/* relocated BAL8TRO music blob (see tools/music/gen_music.py) */
#pragma section( mus_boot, 0 )
#pragma section( mus_r1, 0 )
#pragma section( mus_r2, 0 )
#pragma region( ro_gap_low, 0xA50C, 0xA51B, , , {ro_gap_low} )
#pragma region( bss_ai, 0xA51B, 0xBA00, , , {ro_gap_ai, bss_ai, ai_code} )
#pragma region( ro_gap_mid, 0xC000, 0xC01D, , , {ro_gap_mid} )
#pragma region( bss_high, 0xC01D, 0xC622, , , {ro_gap_hi, bss_high} )
#pragma region( mus_boot, 0xCC00, 0xD000, , , {mus_boot} )
#pragma region( mus_r1, 0xBA00, 0xC000, , , {mus_r1} )
#pragma region( mus_r2, 0xC622, 0xCC00, , , {mus_r2} )
```

* `tests/vice/script_main.c` uses the same regions and the same music/VIC
  placement; scripted test code simply fills more of the free area in `main`.
  Production uses a 683 B soft stack (`$A261–$A50C`; 238 B STACK section
  `$A261–$A34E` with 236 B usable, 436 B static frames, 9 B `sstack` at
  `$A503–$A50C`); scripted builds use the same 683 B budget (`22_read_wedge`
  234 B usable, `27_cpu_ai_budget` 186 B, `46_ghost_suit` 270 B,
  `19_cpu_ai_hard` 272 B, `47_select_toggle` 272 B, `38_meld_focus_redraw`
  286 B). The tightest scripted builds by free bytes are
  `38_meld_focus_redraw` (step 33), `22_read_wedge` (step 99, which preserves
  the boot config/save probes) and `47_select_toggle` (step 47), ending at
  `$A1BE` / `$A1AD` / `$A199`, leaving 163 B / 180 B / 200 B before `$A261`;
  they total 37 163 B / 37 146 B / 37 126 B code, 1 894 B data and 0 B BSS.
  `30_wide_meld` (step 27) ends at `$A18E` (211 B free; 37 115 B code +
  1 894 B data), `49_round_counter` (step 49) ends at `$A184` (221 B free;
  37 105 B code + 1 894 B data), `31_title_music` (step 28) ends at `$A176`
  (235 B free), `27_cpu_ai_budget` (step 22) ends at `$A12D` (308 B free;
  37 005 B code + 1 907 B data), `19_cpu_ai_hard` (step 20) ends at `$A130`
  (305 B free; 37 009 B code + 1 906 B data), `17_sound_irq_io` (step 18)
  ends at `$A11A` (327 B free; 36 999 B code + 1 894 B data),
  `46_ghost_suit` (step 46) ends at `$A0FF` (354 B free; 36 968 B code +
  1 898 B data); production ends at `$A171` (240 B free; 37 086 B code +
  1 894 B data after the 173 B `iec_code` block at `$0880–$092D`). `ai_code`
  ends at `$B9C9` in production and every scripted build (55 B before `mus_r1`
  at `$BA00`) and `bss_high` ends `$C61F` (3 B before `mus_r2` at `$C622`).
  Scripted test-only hook/script tables are kept compact to preserve this
  headroom.
* `bss_ai` is used by `src/game/ai.c` (`ai_ram`, 2 019 bytes at
  `$A626–$AE09`: 392-entry candidate masks + meta byte; three 16-state beam
  arrays; discard/visibility bitsets, working hand, table override and scratch
  plan) and `ai_code` after it (`$AE11–$B9C9`, 3 000 B of non-inlined AI
  helpers/draw-choice code plus the UI `action_recolor()`/`diag_draw_joy()`
  helpers); the UI modules (shared screen state and the 42 B `tm_msg` in `ui.c`;
  game action/CPU state and `g_msg` in `ui_game.c`; scheduler state in
  `ui_game_render.c`; per-screen selection state in the screen modules;
  `ui_status_seen` in `ui.c`), `src/c64/sound.c` (sound/music state),
  `src/c64/storage.c` (`cfg`,
  `save_exists`, `cfg_dirty`/`cfg_status`/`cfg_idle`/`cfg_job`) and `src/c64/input.c`
  (input state, fixed-cadence latch events). `ro_gap_ai` immediately before it
  (`$A51B–$A594`, 121 B) holds `expand_nibble` (16 B, shared by title cards
  and big text), `settings_msg` (9 B) and `help_lines` (96 B); the unused
  `already_drew_msg` string was removed with the stock/pile table targets.
  `ai_scratch()` returns `&ai_ram` for the
  save-load staging buffer; the relocated state lies outside the 1 173 B
  staged into `ai_ram`, and the validator's 108-byte seen array uses the
  free tail after those staged bytes.
* `bss_high` is used by `src/c64/ui.c` (`game`, 49 B `TextBuf sbuf`),
  `src/c64/ui_game_render.c` (`meld_posX`; `meld_bandOf` is promoted to zero
  page), `src/c64/ui_diag.c` (`diag_cols`, promoted to zero page),
  `src/game/engine.c` (`e_sel`, `e_cand`, `e_move`; validation uses no BSS
  besides the seen tail in `ai_scratch()`) and `src/game/rules.c` (`o_idx`,
  `o_item`; `r_fixed` is zero-page promoted; the old `o_tmp`/`o_nonj`/`o_joker`/`o_avail`/`o_final` scratch
  arrays are gone or reused). `ro_gap_mid` holds `ui_title.c`'s 8 B `dot_pat`
  at `$C000–$C008` and `text.c`'s 4 B `suit_chars`/17 B `hex_chars` at
  `$C008–$C01D`; `ro_gap_hi` immediately before `bss_high` (`$C01D–$C084`,
  103 B) holds `loading_msg` (22 B), `res_msgs` (54 B, `ui_game.c`),
  `cpu_thinking_msg` (19 B, `ui_game.c`) and `back_lat` (8 B). `-Oz`
  promotes many small scalars/arrays (including `diag_cols`, `meld_bandOf`
  and the per-module focus/selection bytes) into the 120 B used zero page
  window `$0080–$00F7`.
* The default `bss` is empty in the current layout (the 2 B IEC status state
  is promoted to zero page/other sections), so startup has no BSS loop to
  clear. `bss_high` and `bss_ai` are not zeroed by startup; their contents
  are explicitly initialised by the code that uses them (`game_init`,
  `storage_defaults()`, `input_init()`, `sound_init()`,
  `reset_candidates()`, etc.).
  `sound_irq_init()` sets `music_playing`/`sfx_active` false before enabling
  the raster IRQ, so the disk probe/settings load at boot cannot run an
  uninitialised player.
* Compile-time BSS/section pragmas are ignored by the host compiler, so the
  same `src/game/*.c` files (including `text.c`) compile for the host tests.
  `src/game/text.c/.h` holds the bounded UI string builder, bounded copy/
  truncate helpers and card name formatter; its 4-byte `suit_chars` and
  17-byte `hex_chars` tables live in `ro_gap_mid` along with `ui_title.c`'s
  8-byte `dot_pat`.

## Memory budget history

| Build | Program bytes (code+data+bss+stack) | Notes |
|---|---|---|
| Initial working build (`-O2 -Oo`) | did not fit | `-O2` inlining made code too large |
| `-Os -Oo`, bitmap at `$A000`, matrix at `$8400` | ~38 400 B main + 3 072 `bss_ram` + 5 770 `bss_kernal` | Bug: colour matrix `$8400–$87E7` overlapped code/data |
| 0.1.7–0.1.8 (`-Os -Oo`, heap 0) | 37 710 B `code+data+bss` (+ 1 024 B stack) in `main`, 1 569 B `bss_high`, 7 272 B `bss_ai` | Clean separation, 50 B free before the stack in `main` (PRG 37 349 B), no overlap |
| 0.1.9 raster-IRQ sound (768 B stack) | 37 850 B `code+data+bss` (+ 768 B stack) in `main`, 1 569 B `bss_high`, 7 272 B `bss_ai` | Clean separation, 166 B free before the stack in `main` (PRG 37 489 B), no overlap |
| 0.1.11 rounded card frames + 8×10 title cards | 37 886 B `code+data+bss` (+ 768 B stack) in `main`, 1 569 B `bss_high`, 7 272 B `bss_ai` | Clean separation, 126 B free before the stack in `main` (PRG 37 525 B), no overlap |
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
| 0.1.29 bounded render + input latch | 39 138 B `code+data+bss` (+ 683 B stack) in `main`, 1 427 B `bss_high` (`$C084–$C617`), 5 189 B `bss_ai` (`$A5B3–$B9F8`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 255 B free before stack at `$A261`; code 37 150 B, data 1 988 B, BSS 0; stack 683 B (318 B STACK `$A261–$A39F` with 316 B usable, 365 B static frames, empty `sstack`; worst dynamic path 0 B, margin 316 B); bound renderer runs one dirty component per PAL frame with pre-shifted card cells and shared nibble table, split table/meld/hand bands, incremental meld cards, split action/status bars and diag matrix cache; fixed-cadence raster-IRQ input latch with `input_poll()` swap under `SEI`/`CLI`; VICE scenarios `28_frame_budget` (75 scheduler jobs, worst 17 869 cycles <= 19 656) and `29_key_edge_redraw` (hardware joystick edge during a 75-frame worst-state redraw survives); scripted tightest `27_cpu_ai_budget` step 22 = 37 368 B code + 2 001 B data ending `$A249`, 24 B free (STACK 216 B / 214 B usable), step 25/26 hooks end `$A1D1`/`$A1AA` (144/183 B free); PRG 51 201 B; no overlap |
| 0.1.30 clamp wide-meld rendering | 39 152 B `code+data+bss` (+ 683 B stack) in `main`, 1 427 B `bss_high` (`$C084–$C617`), 5 189 B `bss_ai` (`$A5B3–$B9F8`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 241 B free before stack at `$A261`; code 37 164 B (+14), data 1 988 B, BSS 0; stack 683 B (318 B STACK `$A261–$A39F` with 316 B usable, 365 B static frames, empty `sstack`; worst dynamic path 0 B, margin 316 B); `layout_melds()` clamps each meld width to `MELD_AREA_W` (29 cells), `card_draw_front()` rejects columns past `clipR`, and `draw_meld_hdr()` appends `+` for a clipped meld so a legal 14-card run (13 natural + joker) draws its last card in columns 37–39 without wrapping col 40 into col 0; VICE scenario `30_wide_meld` sentinels the wrap cells around an isolated 14-card meld draw then repaints the game screen, host test 49 `rules_fourteen_card_run` pins legality (86 points, joker duplicate-Ace end rep, 15 cards invalid, reachable via `game_add_to_meld()`); scenario `28_frame_budget` 75 jobs, worst 17 947 cycles <= 19 656 (min 492); `27_cpu_ai_budget` 960 234 cycles; scripted tightest `27_cpu_ai_budget` step 22 = 37 382 B code + 2 001 B data ending `$A257`, 10 B free (STACK 216 B / 214 B usable), step 25/26 hooks end `$A1E3`/`$A1B8` (126/169 B free), wide-meld step 27 ends `$A230` (49 B free); PRG 51 201 B; no overlap |
| 0.1.31 restart title music | 39 152 B `code+data+bss` (+ 683 B stack) in `main`, 1 427 B `bss_high` (`$C084–$C617`), 5 189 B `bss_ai` (`$A5B3–$B9F8`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 241 B free before stack at `$A261`; layout unchanged: code 37 164 B, data 1 988 B, BSS 0; stack 683 B (318 B STACK `$A261–$A39F` with 316 B usable, 365 B static frames, empty `sstack`; worst dynamic path 0 B, margin 316 B); `ui_enter_title()` calls `music_start()` (honoring `snd_music_on`) instead of starting music only once in `ui_init()`, so title music restarts after round over and from the pause menu and stays silent with MUSIC OFF; VICE scenario `31_title_music` (step 28) verifies music state/ticks on after a finished game and silent/no ticks with MUSIC OFF; scripted tightest `27_cpu_ai_budget` step 22 = 37 382 B code + 2 001 B data ending `$A257`, 10 B free (STACK 216 B / 214 B usable), step 25/26 hooks end `$A1E3`/`$A1B8` (126/169 B free), wide-meld step 27 ends `$A230` (49 B free), title-music step 28 ends `$A223` (62 B free, 37 327 B code + 2 004 B data); PRG 51 201 B; no overlap |
| 0.1.32 split UI + engine undo | 39 108 B `code+data+bss` (+ 683 B stack) in `main`, 1 427 B `bss_high` (`$C084–$C617`), 5 189 B `bss_ai` (`$A5B3–$B9F8`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 285 B free before stack at `$A261`; code 37 120 B, data 1 988 B, BSS 0; stack 683 B (318 B STACK `$A261–$A39F` with 316 B usable, 365 B static frames, empty `sstack`; worst dynamic path 0 B, margin 316 B); UI split into `ui.c` dispatcher/shared state, `ui_art.c`, `ui_game.c` + `ui_game_render.c`, `ui_title/help/menu/settings/hof/diag/over.c` and `ui_internal.h` (largest module 866 lines); `text_copy()`/`text_trunc()` in `src/game/text.c`; undo classification/dispatch in engine (`game_undo_kind()`, signed `game_undo()`), host test 50 `undo_dispatch_engine_rules`; `iec_writeb()` settle `delay(15)` plus wrap-safe save-validator card-id checks fix saved-game reload; scripted tightest `30_wide_meld` step 27 = 37 395 B code + 1 988 B data ending `$A257`, 10 B free (STACK 316/314), frame-budget/key-edge hooks end `$A213`/`$A1E9` (78/120 B free), `27_cpu_ai_budget` step 22 ends `$A22B` (54 B free), title-music step 28 ends `$A254` (13 B free, 37 376 B code + 2 004 B data); PRG 51 201 B; no overlap |
| 0.1.33 full-width card pips | 39 070 B `code+data+bss` (+ 683 B stack) in `main`, 1 427 B `bss_high` (`$C084–$C617`), 5 189 B `bss_ai` (`$A5B3–$B9F8`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 323 B free before stack at `$A261`; code 37 114 B (−6), data 1 956 B (−32), BSS 0; stack 683 B (318 B STACK `$A261–$A39F` with 316 B usable, 365 B static frames, empty `sstack`; worst dynamic path 0 B, margin 316 B); full-card centre suit pips and joker star redrawn as 8px-wide 11–12px-high art centred in the 16px column with 2px padding (replacing the horizontally halved 8×16 slivers), corner rank/star left-aligned and corner suit pips reuse `pip_small`, widening the gap beside the `10` glyph and removing the redundant 32 B shifted corner table; scripted tightest `30_wide_meld` step 27 = 37 389 B code + 1 956 B data ending `$A231`, 48 B free (STACK 316/314), frame-budget/key-edge hooks end `$A1ED`/`$A1C3` (116/158 B free), `27_cpu_ai_budget` step 22 ends `$A205` (92 B free, STACK 216/214), title-music step 28 ends `$A22E` (51 B free, 37 370 B code + 1 972 B data); PRG 51 201 B; no overlap |
| 0.1.34 table/win UI polish | 39 095 B `code+data+bss` (+ 683 B stack) in `main`, 1 427 B `bss_high` (`$C084–$C617`), 5 189 B `bss_ai` (`$A5B3–$B9F8`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 298 B free before stack at `$A261`; code 37 067 B (−47), data 2 028 B (+72), BSS 0; stack 683 B (318 B STACK `$A261–$A39F` with 316 B usable, 365 B static frames, empty `sstack`; worst dynamic path 0 B, margin 316 B); packed 4-cell `STOCK` header (`stock_hdr_cells`), removed deck count and JOLLY table label, Jolly Card at row 8 peeking under the stock pile via `D2_JOLLY` before `D2_STOCK` rescheduling, table-coloured tight header backgrounds with felt-cleared right header, static 16-cell/6-piece win-screen confetti (`conf_pos`/`conf_pat`), shared over-screen score/button paths, and `wait_line_ack()` fully-masked short ATN polls preserving long-wait loop timing; scripted tightest `30_wide_meld` step 27 = 37 344 B code + 2 028 B data ending `$A24C`, 21 B free (STACK 316/314), frame-budget/key-edge hooks end `$A204`/`$A1DE` (93/131 B free), `27_cpu_ai_budget` step 22 ends `$A220` (65 B free, STACK 216/214), title-music step 28 ends `$A249` (24 B free, 37 325 B code + 2 044 B data); PRG 51 201 B; no overlap |
| 0.1.35 freeze/flash fixes | 39 226 B `code+data+bss` (+ 683 B stack) in `main`, 1 427 B `bss_high` (`$C084–$C617`), 5 189 B `bss_ai` (`$A5B3–$B9F8`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 167 B free before stack at `$A261`; code 37 198 B (+131), data 2 028 B, BSS 0; stack 683 B (318 B STACK `$A261–$A39F` with 316 B usable, 365 B static frames, empty `sstack`; worst dynamic path 0 B, margin 316 B); non-blocking background settings write job (`iec_disk_atn_begin()`, `iec_disk_close_begin()`, `iec_disk_unlisten_end()`, per-frame `iec_data_ready()` polling of the two long 1541 busy waits; `storage_tick()` drives it and save/load drain it), status changes update only the status row (`disk_status_row()` clears/marks `ui_status_seen`; `settings_draw_status()`/`over_draw_status()`) eliminating double flashes, hand focus wrap redraws disjoint old/new 4-column ranges via `g_handPendL` in 4 frames instead of 20, and scripted test boot skips boot disk probes except `22_read_wedge`; tightest scripted `22_read_wedge` step 99 = 37 236 B code + 2 028 B data ending `$A1E0` (129 B free, STACK 316/314), `30_wide_meld` step 27 ends `$A1BE` (163 B free, STACK 354/352), `31_title_music` step 28 ends `$A1AA` (183 B free, 37 166 B code + 2 044 B data), `27_cpu_ai_budget` step 22 ends `$A17B` (230 B free, STACK 253/251), `28_frame_budget` ends `$A159` (264 B free), `29_key_edge_redraw` ends `$A12D` (308 B free); PRG 51 201 B; no overlap |
| 0.1.36 regression tests + doc sync | 39 226 B `code+data+bss` (+ 683 B stack) in `main`, 1 427 B `bss_high` (`$C084–$C617`), 5 189 B `bss_ai` (`$A5B3–$B9F8`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | Production layout unchanged: 167 B free before stack at `$A261`; code 37 198 B, data 2 028 B, BSS 0; stack 683 B (318 B STACK `$A261–$A39F` with 316 B usable, 365 B static frames, empty `sstack`; worst dynamic path 0 B, margin 316 B); test-only hooks guarded by `VICE_HOOKS`/`SCRIPT_STEP` do not enter the PRG; `make test` runs `tools/check_parity.py` enforcing identical production/scripted regions, 683 B stack, 25 shared sources and flags; VICE adds `32_meld_all_win` (UI meld-all win), `33_async_save` (UI responsive during background save), `34_hand_wrap_frames` (4-job wrap redraw), `35_settings_redraw`/`36_over_redraw` (row-only status redraw), `37_corrupt_save` (transactional staged save rejection, 1 180 B file); tightest scripted remains `22_read_wedge` step 99 = 37 236 B code + 2 028 B data ending `$A1E0` (129 B free, STACK 316/314), new hook scenarios fit with 181 B (`34_hand_wrap_frames`, 37 184 B code + 2 028 B data ending `$A1AC`), 237 B (`32_meld_all_win`), 247 B (`33_async_save`), 252 B (`37_corrupt_save`), 339 B (`35_settings_redraw`) and 392 B (`36_over_redraw`); PRG 51 201 B; no overlap |
| 0.1.37 strong Hard AI engine | 39 252 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A5B3–$AE29`), 2 785 B `ai_code` (`$AE29–$B90A`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 141 B free before stack at `$A261`; code 37 224 B (+26), data 2 028 B, BSS 0; stack 683 B (273 B STACK `$A261–$A372` with 271 B usable, 401 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 271 B); complete set/run candidate generation (sets with 0–3 jokers, ace-low/duplicate/joker-gap/end runs), width-16 bounded beam planner replacing exact DP/memo, Hard-only useful discard/Jolly pickup, swap trials with joker-use obligation, lay-offs with opening protection, rank-presence/duplicate/dead-card discard heuristic, round 1–2 heuristic discards; `ai_code` shares the `$A51B–$BA00` region after `bss_ai`; `ai_ram` shrinks to 2 019 B; new `tests/host/ai_battle.c` + `make ai-battle`; host tests 55, diff_ai legality/baseline-dominance 401/0 regressions, 10,000-game hard battle 0 errors/stalls; tightest scripted build `22_read_wedge` step 99 ends `$A212` (79 B free, STACK 683 B/269 B usable), `27_cpu_ai_budget` step 22 ends `$A18F` (210 B free), `19_cpu_ai_hard` step 20 ends `$A187` (218 B free); PRG 51 201 B; no overlap |
| 0.1.38 meld focus redraw | 39 324 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A5B3–$AE29`), 2 785 B `ai_code` (`$AE29–$B90A`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 69 B free before stack at `$A261`; code 37 296 B (+72), data 2 028 B, BSS 0; stack 683 B (273 B STACK `$A261–$A372` with 271 B usable, 401 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 271 B); meld-to-meld table focus changes reuse the one-card-per-frame `D2_FLASH` loop to redraw only the old and new meld card ranges when `layout_melds()` fits in `MELD_BANDS` (multi-band layouts still full redraw); full-screen schedule clears `D2_FLASH`, removing a redundant second meld pass (worst-case scheduler 75 -> 62 jobs, worst job 17 880 cycles); new VICE scenario `38_meld_focus_redraw` (step 33) requires exactly 7 jobs (1 sync + 6 card draws); tightest scripted builds `22_read_wedge` step 99 and `38_meld_focus_redraw` step 33 end `$A25A` with 7 B free (37 358 B code + 2 028 B data; STACK usable 269 B and 308 B respectively), `27_cpu_ai_budget` step 22 ends `$A1D7` (138 B free), `19_cpu_ai_hard` step 20 ends `$A1CF` (146 B free); PRG 51 201 B; no overlap |
| 0.1.39 title menu focus redraw | 39 308 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A5B3–$AE29`), 2 785 B `ai_code` (`$AE29–$B90A`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 85 B free before stack at `$A261`; code 37 280 B (−16), data 2 028 B, BSS 0; stack 683 B (273 B STACK `$A261–$A372` with 271 B usable, 401 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 271 B); title-menu focus moves repaint only the old/new items via `title_draw_item()`, restore the dotted row background under the 16-column item bar using the backdrop column phase, and only refresh the hint row when clearing a message; `title_draw_menu()` no longer clears/redraws the full menu rows, and difficulty changes redraw just the selected item; new VICE scenario `39_title_menu_redraw` (step 34) traces `title_draw_menu=1`, `title_draw_hint=1` and `title_draw_item=13` across three focus moves; tightest scripted builds `22_read_wedge` step 99 and `38_meld_focus_redraw` step 33 end `$A24A` with 23 B free (37 342 B code + 2 028 B data; STACK usable 269 B and 308 B respectively), `27_cpu_ai_budget` step 22 ends `$A1C7` (154 B free), `19_cpu_ai_hard` step 20 ends `$A1BF` (162 B free); `diag_cols` moved from `bss_high` to `bss_ai` so the `31_title_music` step-28 build no longer overflows `bss_high` when zero page is full (`bss_ai`/`ai_code` end `$B912`, 238 B before `mus_r1`; production layout unchanged 246 B free); PRG 51 201 B; no overlap |
| 0.1.40 targeted redraws | 39 319 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A5B3–$AE29`), 3 026 B `ai_code` (`$AE29–$B9FB`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 74 B free before stack at `$A261`; code 37 280 B, data 2 039 B (+11 for action length/colour tables), BSS 0; stack 683 B (273 B STACK `$A261–$A372` with 271 B usable, 401 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 271 B); menu/settings/over/help navigation repaints only changed items, body/page rows or choice row; action-bar focus/selection updates use colour-only `action_recolor()` (placed in `ai_code`), full action draw is single-phase, status row uses a fast direct clear (`clear_status_row`) plus pointer/literal `status_default()` and stays inside one PAL frame; hand cancel repaints selected cards only, joker swap repaints the hand tail only, single-card LEFT/RIGHT is a no-op, redundant `D2_STOCK` stock redraws are gone, CPU info caches the right status segment, meld outline changes flash old/new cards and leaving/entering a meld uses `D2_FLASH`; duplicate banners removed and Jolly sets the banner; diagnostic redraw split into joy/held/hex updates; sorting an already-sorted hand skips the hand redraw; 52 VICE scenarios including new `40_menu_redraw` / `41_help_redraw` and updated `35`/`36`/`39` traces; scenario `27_cpu_ai_budget` ceiling retuned to 150 PAL frames for the Hard AI work budget (measured 2 659 336 cycles); full suite 52/52 passed; scripted tightest `38_meld_focus_redraw` step 33 ends `$A244` (29 B free, 37 325 B code + 2 039 B data; STACK 308 B usable), `22_read_wedge` step 99 ends `$A243` (30 B free, 37 324 B code; STACK 269 B usable), `30_wide_meld` step 27 `$A218` (73 B free), `31_title_music` step 28 `$A201` (96 B free), `27_cpu_ai_budget` step 22 `$A1C9` (152 B free), `19_cpu_ai_hard` step 20 `$A1AE` (179 B free); `ai_code`/`bss_ai` end `$B9FB` (5 B before `mus_r1`), `bss_high` ends `$C61F` (3 B before `mus_r2`), PRG 51 201 B; no overlap |
| 0.1.41 new-game intro + falling confetti | 39 299 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A5B3–$AE29`), 3 026 B `ai_code` (`$AE29–$B9FB`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 94 B free before stack at `$A261`; code 37 293 B (+13), data 2 006 B (−33), BSS 0; stack 683 B (273 B STACK `$A261–$A372` with 271 B usable, 401 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 271 B); full-screen felt wipe slides left-to-right in 4-column strips across all 40×25 cells, then the scheduler draws stock, Jolly card and hand cards before the remaining UI chrome; win-screen confetti replaces static 16-cell data with 7 falling hardware-sprite pieces (4×4 block in `$FF80–$FFBF` block `$FE`, Y advanced 1–2 px/frame, wrap at bottom, only on win, sprites off on exit) and `gfx_init` clears `$E000–$FFBF`; `gfx_sprite_setup` removed/arrow copy inlined, `sprites_off()` clears `sprites_enable` and UI arrow hides during wipe/stock; `iec_writeb` 64-byte aligned so its bit-loop BNE never takes a page-cross cycle penalty (fixes 1,180 B save on shifted layouts); new VICE scenarios `42_intro_slide` (trace 10 felt strips -> stock -> card draws), `43_confetti_fall` (enable + 141 increasing Y writes), total 54/54 passed; `28_frame_budget` 57 jobs worst 19 351 cycles (min 530), `27_cpu_ai_budget` 2 659 913 cycles; scripted tightest `38_meld_focus_redraw` step 33 ends `$A232` (47 B free, 37 340 B code + 2 006 B data), `22_read_wedge` step 99 `$A22C` (53 B free, 37 334 B code), `30_wide_meld` step 27 `$A204` (93 B free), `31_title_music` step 28 `$A1F0` (113 B free), `27_cpu_ai_budget` step 22 `$A1B5` (172 B free), `19_cpu_ai_hard` step 20 `$A19D` (196 B free); `ai_code`/`bss_ai` end `$B9FB`, `bss_high` ends `$C61F`, PRG 51 201 B; no overlap |
| 0.1.42 confetti spread + border fix | 39 273 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A5B3–$AE29`), 3 026 B `ai_code` (`$AE29–$B9FB`), 15 B `ro_gap_low`, 152 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 120 B free before stack at `$A261`; code 37 267 B (−26), data 2 006 B, BSS 0; stack 683 B (273 B STACK `$A261–$A372` with 271 B usable, 401 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 271 B); win-screen confetti hardware sprites placed at VIC X 48/93/138/183/228/273/318 (visible pixels 24–294 after the 24 px VIC X offset) with `$D010 = $C0` for sprites 6–7 so pieces span the full 320 px width, and `disk_status_row()` clears only columns 1–38 so the cyan left/right box border stays intact under saving/failed/saved status text; `43_confetti_fall` now also asserts the X register range `$30..$3E` and `$D010 = $C0`, total 54/54 VICE scenarios passed; `28_frame_budget` 57 jobs worst 19 354 cycles (min 573), `27_cpu_ai_budget` 2 663 632 cycles; scripted tightest `38_meld_focus_redraw` step 33 ends `$A220` (65 B free, 37 322 B code + 2 006 B data, STACK 308 B usable), `22_read_wedge` step 99 `$A215` (76 B free, 37 311 B code, STACK 269 B usable), `30_wide_meld` step 27 `$A1EF` (114 B free), `31_title_music` step 28 `$A1DB` (134 B free), `27_cpu_ai_budget` step 22 `$A1A0` (193 B free), `19_cpu_ai_hard` step 20 `$A188` (217 B free); `ai_code`/`bss_ai` end `$B9FB`, `bss_high` ends `$C61F`, PRG 51 201 B; no overlap |
| 0.1.43 joker add return | 39 327 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A59D–$AE13`), 3 050 B `ai_code` (`$AE13–$B9FD`), 15 B `ro_gap_low`, 130 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 66 B free before stack at `$A261`; code 37 321 B (+54), data 2 006 B, BSS 0; stack 683 B (267 B STACK `$A261–$A36C` with 265 B usable, 407 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 265 B); adding a single natural card that takes a table joker's represented place now delegates through `game_attempt_joker_swap()`, returns the joker to hand with the same-turn must-meld obligation and replaces the joker's slot (runs and 4-card sets); the human swap gate uses `game_is_opening_met()` so it works on an unopened opening-met turn, while 3-card sets keep the joker as the missing fourth suit and a full swap table returns `RES_ERR_TABLE_FULL`; AI `decode_candidate()` organizes planned new melds, `can_add_to_meld()` rejects matching cards and allows at most one lay-off on any joker-containing meld, and planned joker lay-offs are marked, preventing implicit obligations; UI reuses shared "MELD THE SWAPPED JOKER FIRST" and shortens add/draw messages (`CARD ADDED`, `YOU DREW`) to fit; host test `add_returns_replaced_joker` (56 engine tests), VICE scenario `44_joker_add`, `diff_ai` 0 regressions / 213 more cards / 188 tied, 10 000 Hard-vs-Hard battle games 0 errors; full `make vice-test` 55/55 passed; `28_frame_budget` 57 jobs worst 19 406 cycles (min 530), `27_cpu_ai_budget` 2 658 780 cycles; `44_joker_add` returned the joker with the must-meld obligation; scripted tightest `38_meld_focus_redraw` step 33 ends `$A259` (8 B free, 37 379 B code + 2 006 B data, STACK 302 B usable), `44_joker_add` ends `$A24F` (18 B free, 37 350 B code + 2 025 B data, STACK 301 B usable), `22_read_wedge` step 99 ends `$A24B` (22 B free, 37 365 B code + 2 006 B data, STACK 263 B usable), `30_wide_meld` step 27 `$A22B` (54 B free), `31_title_music` step 28 `$A211` (80 B free), `27_cpu_ai_budget` step 22 `$A1D9` (136 B free), `19_cpu_ai_hard` step 20 `$A1BE` (163 B free); `ai_code`/`bss_ai` end `$B9FD` (3 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51 201 B; no overlap |
| 0.1.44 alternate suit sort | 39 324 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A59D–$AE13`), 3 052 B `ai_code` (`$AE13–$B9FF`), 15 B `ro_gap_low`, 130 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 69 B free before stack at `$A261`; code 37 318 B (−3), data 2 006 B, BSS 0; stack 683 B (267 B STACK `$A261–$A36C` with 265 B usable, 407 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 265 B); `sort_hand()` packs suit order and rank into one byte and uses a stable pointer insertion sort; present suits alternate red/black where possible (all four H-S-D-C, without spades H-C-D, without diamonds S-H-C), same-colour pairs keep canonical order, jokers first, equal cards stable; `iec_writeb()` writes DATA branchlessly so 0/1 bits take identical cycles (the old if/else made 1-bits one cycle shorter and broke the 1541 ACK on checksum byte `0x64` after the sort change altered the corrupt-save test state), costing 5 B; host test `hand_sort_alternates_suit_colors` (57 engine tests), VICE scenario `45_sort_alt` (56/56 scenarios passed); `28_frame_budget` 57 jobs worst 19 406 cycles (min 530), `27_cpu_ai_budget` 2 658 417 cycles; scripted tightest `38_meld_focus_redraw` step 33 ends `$A256` (11 B free, 37 376 B code + 2 006 B data, STACK 302 B usable), `22_read_wedge` step 99 ends `$A248` (25 B free, 37 362 B code + 2 006 B data, STACK 263 B usable), `44_joker_add` step 44 ends `$A249` (24 B free, 37 344 B code + 2 025 B data, STACK 301 B usable), `45_sort_alt` step 45 ends `$A1BD` (164 B free, 37 207 B code + 2 022 B data, STACK 301 B usable), `30_wide_meld` step 27 `$A225` (60 B free), `31_title_music` step 28 `$A20E` (83 B free), `27_cpu_ai_budget` step 22 `$A1D9` (136 B free), `19_cpu_ai_hard` step 20 `$A1BB` (166 B free); `ai_code`/`bss_ai` end `$B9FF` (1 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51 201 B; no overlap |
| 0.1.45 ghost joker suit + over score row | 39 287 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A59D–$AE13`), 3 052 B `ai_code` (`$AE13–$B9FF`), 15 B `ro_gap_low`, 130 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 106 B free before stack at `$A261`; code 37 281 B (−37), data 2 006 B, BSS 0; stack 683 B (267 B STACK `$A261–$A36C` with 265 B usable, 407 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 265 B); ghost table-joker mini cards now draw their represented rank/pip in the visible left half like natural mini cards in grey (right half mirrored for the final full card), removing the special rep branches and fixing ghost jokers whose hidden suit pip left the star glyph reading as a diamond; round-over rows are spaced evenly with score at row 10 between blue lines at rows 8/12 and result at row 14; VICE scenario `46_ghost_suit` checks all four ghost suit pips (57/57 scenarios passed); `28_frame_budget` 57 jobs worst 19 267 cycles (min 379), `27_cpu_ai_budget` 2 658 773 cycles; scripted tightest `38_meld_focus_redraw` step 33 ends `$A237` (42 B free, 37 345 B code + 2 006 B data, STACK 302 B usable), `22_read_wedge` step 99 ends `$A229` (56 B free, 37 331 B code + 2 006 B data, STACK 263 B usable), `46_ghost_suit` ends `$A17E` (227 B free, 37 156 B code + 2 010 B data, STACK 299 B usable), `44_joker_add` step 44 ends `$A22C` (53 B free, 37 315 B code + 2 025 B data, STACK 301 B usable), `45_sort_alt` step 45 ends `$A19D` (196 B free, 37 175 B code + 2 022 B data, STACK 301 B usable), `30_wide_meld` step 27 `$A205` (92 B free), `31_title_music` step 28 `$A1EE` (115 B free), `27_cpu_ai_budget` step 22 `$A1B6` (171 B free), `19_cpu_ai_hard` step 20 `$A19B` (198 B free); `ai_code`/`bss_ai` end `$B9FF` (1 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51 201 B; no overlap |
| 0.1.46 documentation audit | 39 287 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A59D–$AE13`), 3 052 B `ai_code` (`$AE13–$B9FF`), 15 B `ro_gap_low`, 130 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | Production layout unchanged from 0.1.45 (106 B free before stack at `$A261`; code 37 281 B, data 2 006 B, BSS 0; stack 683 B: 267 B STACK `$A261–$A36C` with 265 B usable, 407 B static frames, 9 B `sstack`; `ai_code`/`bss_ai` end `$B9FF`, `bss_high` ends `$C61F`, PRG 51 201 B); docs audited and corrected (57 engine tests, 8 automation layers, 82 B startup row, 119 B zero page, 42 B tightest scripted free, 263/215/302 B scripted stack usable, current 35/36 redraw traces, 47 scenarios / 57 checks, SKIP_SLOW list, fixed source paths and removed duplicate layout item); README/docs screenshots refreshed from current VICE captures; no code or layout change |
| 0.1.47 selection toggle recolour + IEC EOI | 39 320 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A59D–$AE13`), 3 052 B `ai_code` (`$AE13–$B9FF`), 15 B `ro_gap_low`, 130 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 73 B free before stack at `$A261`; code 37 314 B (+33), data 2 006 B, BSS 0; stack 683 B (267 B STACK `$A261–$A36C` with 265 B usable, 407 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 265 B); `mark_hand_toggle()` recolours only the focused card's 14 outline colour-RAM bytes (`0x13`/`0x17`) and two mark cells (`0x00`/`0x77`) on selection toggle, leaving the face bitmap untouched (no two-frame hand-band clear/repaint flash), with `hand_x()` using closed-form 8-bit arithmetic; `iec_eoib()` polls `data_check()` directly instead of a fixed 40-unit pre-delay so VIC badline/raster phase cannot miss the 1541 EOI ACK (fixes truncated saves after the layout shift), while `iec_writeb()` stays 64-byte aligned and branchless; `37_corrupt_save` hook compares a rolling 16-bit `GameState` digest instead of a snapshot into `ai_code`; new VICE scenario `47_select_toggle` checks all 14 outline cells, both marks, selection bit and sentinel face-bitmap byte via real FIRE input; full `make vice-test` 48/48 scenarios / 58/58 checks passed; `28_frame_budget` 57 jobs worst 19 264 cycles (min 379), `27_cpu_ai_budget` 2 667 816 cycles; scripted tightest `38_meld_focus_redraw` step 33 ends `$A255` (12 B free, 37 375 B code + 2 006 B data, STACK 302 B usable), `22_read_wedge` step 99 ends `$A24A` (23 B free, 37 364 B code + 2 006 B data, STACK 263 B usable), `47_select_toggle` ends `$A22E` (51 B free, 37 336 B code + 2 006 B data, STACK 301 B usable), `44_joker_add` ends `$A24A` (23 B free, 37 345 B code + 2 025 B data, STACK 301 B usable), `45_sort_alt` ends `$A1BB` (166 B free, 37 205 B code + 2 022 B data, STACK 301 B usable), `46_ghost_suit` ends `$A19C` (197 B free, 37 186 B code + 2 010 B data, STACK 299 B usable), `30_wide_meld` `$A223` (62 B free), `31_title_music` `$A20F` (82 B free), `27_cpu_ai_budget` `$A1D7` (138 B free), `19_cpu_ai_hard` `$A1B9` (168 B free); `ai_code`/`bss_ai` end `$B9FF` (1 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51 201 B; no overlap |
| 0.1.48 cancel addition joker rep | 39 319 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A59D–$AE13`), 3 052 B `ai_code` (`$AE13–$B9FF`), 15 B `ro_gap_low`, 130 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 74 B free before stack at `$A261`; code 37 313 B (−1), data 2 006 B, BSS 0; stack 683 B (267 B STACK `$A261–$A36C` with 265 B usable, 407 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 265 B); `game_cancel_turn_melds()` clears every remaining table card's `rep` before `rules_organize()` when reverting an addition, so a joker whose stale representation pointed at a removed rank cannot leave a non-contiguous meld (adding `AH`+`3H` to `4H-5H-6H-J(7H)`, then undoing, previously left `J(2H)-4H-5H-6H` displayed as `2,4,5,6` and made Ace addition fail); host test `cancel_addition_restores_joker_rep` (58 engine tests); `make`, `make check-map`, `make check-parity`, `make test` (58 engine + 4 ASan UI text tests, 1,500 rules, 401 AI baseline, 200-game battle), `make d64` and full `make vice-test` (48/48 scenarios, 58/58 checks) passed; `28_frame_budget` 57 jobs worst 19 266 cycles (min 379), `27_cpu_ai_budget` 2 667 837 cycles; scripted tightest `38_meld_focus_redraw` step 33 ends `$A254` (13 B free, 37 374 B code + 2 006 B data, STACK 302 B usable), `22_read_wedge` step 99 ends `$A249` (24 B free, 37 363 B code + 2 006 B data, STACK 263 B usable), `44_joker_add` ends `$A249` (24 B free, 37 344 B code + 2 025 B data, STACK 301 B usable), `47_select_toggle` ends `$A22D` (52 B free, 37 335 B code + 2 006 B data, STACK 301 B usable), `45_sort_alt` ends `$A1BA` (167 B free, 37 204 B code + 2 022 B data, STACK 301 B usable), `46_ghost_suit` ends `$A19B` (198 B free, 37 185 B code + 2 010 B data, STACK 299 B usable), `30_wide_meld` `$A222` (63 B free), `31_title_music` `$A20E` (83 B free), `27_cpu_ai_budget` `$A1D6` (139 B free), `19_cpu_ai_hard` `$A1B8` (169 B free); `ai_code`/`bss_ai` end `$B9FF` (1 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51 201 B; no overlap |
| 0.1.49 focus add meld jump + dedupe card glyphs | 39 306 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A59D–$AE13`), 3 052 B `ai_code` (`$AE13–$B9FF`), 15 B `ro_gap_low`, 130 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 87 B free before stack at `$A261`; code 37 412 B (+99), data 1 894 B (−112), BSS 0; stack 683 B (251 B STACK `$A261–$A35C` with 249 B usable, 423 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 249 B); selecting one hand card in the action phase and pressing Up from the action bar focuses the first table meld that can accept it (`game_find_add_meld()` scans melds in order, requires the opening gate for existing melds and allows melds created this turn while unopened, validates combined cards through `rules_validate()`, and returns `NO_CARD` when none fits); host test `find_add_meld_focus_target` (59 engine tests); removed the duplicate 104 B `rank_cells` and 8 B `star_cell` asset tables (cards read `font_glyphs[rank_glyph(rank)]` / `font_glyphs[63 + CH_STAR]` with identical pixels); VICE scenario `48_focus_add_jump` plus updated `13_meld_swap` / `44_joker_add` navigation (no Right press); `make`, `make check-map`, `make check-parity`, `make test` (59 engine + 4 ASan UI text tests, 1 500 rules, 401 AI baseline, 200-game battle), `make d64` and full `make vice-test` (49 scenarios, 59/59 checks) passed; `28_frame_budget` 57 jobs worst 19 271 cycles (min 379), `27_cpu_ai_budget` 2 713 236 cycles; scripted tightest `38_meld_focus_redraw` step 33 ends `$A243` (30 B free, 37 469 B code + 1 894 B data, STACK 286 B usable), `22_read_wedge` step 99 ends `$A23B` (38 B free, 37 461 B code + 1 894 B data, STACK 247 B usable), `44_joker_add` ends `$A22A` (55 B free, 37 425 B code + 1 913 B data, STACK 285 B usable), `48_focus_add_jump` ends `$A21D` (68 B free, 37 420 B code + 1 905 B data, STACK 285 B usable), `47_select_toggle` ends `$A21C` (69 B free, 37 430 B code + 1 894 B data, STACK 285 B usable), `45_sort_alt` ends `$A1A9` (184 B free, 37 299 B code + 1 910 B data, STACK 285 B usable), `46_ghost_suit` ends `$A18A` (215 B free, 37 280 B code + 1 898 B data, STACK 283 B usable), `30_wide_meld` `$A211` (80 B free), `31_title_music` `$A1FA` (103 B free), `27_cpu_ai_budget` `$A1C9` (152 B free, STACK 199 B usable), `19_cpu_ai_hard` `$A1AA` (183 B free, STACK 285 B usable); `ai_code`/`bss_ai` end `$B9FF` (1 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51 201 B; no overlap |
| 0.1.50 border-only meld focus | 39 289 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A59D–$AE13`), 3 052 B `ai_code` (`$AE13–$B9FF`), 15 B `ro_gap_low`, 130 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 104 B free before stack at `$A261`; code 37 395 B (−17), data 1 894 B, BSS 0; stack 683 B (251 B STACK `$A261–$A35C` with 249 B usable, 423 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 249 B); table focus changes recolour only the old/new melds' visible border cells in one highlight-sync job via `meld_recolor_outline()` (inline-asm row-strip loops; hidden overlapping halves skipped, high nibble preserved for ghost-joker faces, interior cells/bitmaps untouched; multi-band layouts still full repaint); `D2_FLASH` now only clears the CPU green flash one meld border per frame with multi-band fallback; VICE scenario `38_meld_focus_redraw` now requires 1 job, `0x13`/`0x10` border swaps and an untouched border-bitmap sentinel; `make`, `make check-map`, `make check-parity`, `make test` (59 engine + 4 ASan UI text tests, 1 500 rules, 401 AI baseline, 200-game battle), `make d64` and full `make vice-test` (49 scenarios, 59/59 checks) passed; `28_frame_budget` 57 jobs worst 19 283 cycles (min 379), `27_cpu_ai_budget` 2 713 219 cycles; scripted tightest `38_meld_focus_redraw` step 33 ends `$A24B` (22 B free, 37 477 B code + 1 894 B data, STACK 286 B usable), `22_read_wedge` step 99 ends `$A227` (58 B free, 37 441 B code + 1 894 B data, STACK 247 B usable), `44_joker_add` ends `$A21F` (66 B free, 37 414 B code + 1 913 B data, STACK 285 B usable), `48_focus_add_jump` ends `$A20F` (82 B free, 37 406 B code + 1 905 B data, STACK 285 B usable), `47_select_toggle` ends `$A20E` (83 B free, 37 416 B code + 1 894 B data, STACK 285 B usable), `45_sort_alt` ends `$A19B` (198 B free, 37 285 B code + 1 910 B data, STACK 285 B usable), `46_ghost_suit` ends `$A176` (235 B free, 37 260 B code + 1 898 B data, STACK 283 B usable), `30_wide_meld` `$A206` (91 B free), `31_title_music` `$A1EC` (117 B free), `27_cpu_ai_budget` `$A1B8` (169 B free, STACK 199 B usable), `19_cpu_ai_hard` `$A199` (200 B free, STACK 285 B usable); `ai_code`/`bss_ai` end `$B9FF` (1 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51 201 B; no overlap |
| 0.1.51 stale joker reps + high-ace order | 39 079 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A59D–$AE13`), 3 052 B `ai_code` (`$AE13–$B9FF`), 15 B `ro_gap_low`, 130 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 314 B free before stack at `$A261`; code 37 185 B (−210), data 1 894 B, BSS 0; stack 683 B (251 B STACK `$A261–$A35C` with 249 B usable, 423 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 249 B); `rules_organize()` now clears every run joker representation and rebuilds it from the natural cards on each call (never preserving stale ghost ranks across an added card or a set-to-run reinterpretation: adding `4♣` to a table set of `5♣` + two jokers previously displayed `4,5,5,5`, rebuilt as a canonical same-suit run); `rules_validate()` records the chosen ace-low orientation in zero-page-promoted `r_ace_low` and `rules_organize()` follows it (high-first), keeping a legal high run `3..A` in `3..K,A` order instead of moving Ace low; new host test `rules_organize_stale_jokers_and_high_ace` (60 engine tests); four stale-rep `rules_cases.txt` OUT lines (667, 784, 879, 1409) corrected to canonical organiser output (`cases=1500 val_mismatch=0 org_mismatch=0`); `make`, `make check-map`, `make check-parity`, `make test` (60 engine + 4 ASan UI text tests, 1 500 rules, 401 AI baseline, 200-game battle), `make d64` and full `make vice-test` (49 scenarios, 59/59 checks) passed; `28_frame_budget` 57 jobs worst 19 265 cycles (min 379), `27_cpu_ai_budget` 2 712 923 cycles; scripted tightest `38_meld_focus_redraw` step 33 ends `$A16E` (243 B free, 37 256 B code + 1 894 B data, STACK 286 B usable), `22_read_wedge` step 99 ends `$A14C` (277 B free, 37 222 B code + 1 894 B data, STACK 247 B usable), `44_joker_add` ends `$A13F` (290 B free, 37 190 B code + 1 913 B data, STACK 285 B usable), `48_focus_add_jump` ends `$A135` (300 B free, 37 188 B code + 1 905 B data, STACK 285 B usable), `47_select_toggle` ends `$A131` (304 B free, 37 195 B code + 1 894 B data, STACK 285 B usable), `45_sort_alt` ends `$A0C1` (416 B free, 37 067 B code + 1 910 B data, STACK 285 B usable), `46_ghost_suit` ends `$A09C` (453 B free, 37 042 B code + 1 898 B data, STACK 283 B usable), `30_wide_meld` `$A126` (315 B free), `31_title_music` `$A10F` (338 B free), `27_cpu_ai_budget` `$A0DB` (390 B free, STACK 199 B usable), `19_cpu_ai_hard` `$A0BF` (418 B free, STACK 285 B usable); `ai_code`/`bss_ai` end `$B9FF` (1 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51 201 B; no overlap |
| 0.1.52 core property tests + canonical melds | 39 239 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A59D–$AE13`), 3 052 B `ai_code` (`$AE13–$B9FF`), 15 B `ro_gap_low`, 130 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 154 B free before stack at `$A261`; code 37 345 B (+160), data 1 894 B, BSS 0; stack 683 B (251 B STACK `$A261–$A35C` with 249 B usable, 423 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 249 B); new C-only `tests/host/test_core.c` + shared `tests/host/meld_invariants.h` (`make core-test`, also in `make test`) cover exhaustive 3 796 valid runs / 377 valid sets, every valid one-card transition incl. set↔run, stale joker reps, 8 000-iteration meld fuzz, crafted CPU lay-off and >4-joker rejection: 5 tests, 217 531 checks / 133 738 organizer calls in <1 s, built/run under ASan/UBSan; `meld_canonical()` also enforced in `ai_battle.c` and `full_random_games`; organizer now validates set joker rank/suit claims, places multi-joker run ends one per end like validation (displayed values equal `rules_validate().points`), rejects >4 jokers (fixes `jstore` overflow found by ASan); 20 exported rule-fixture cases corrected to canonical organizer outputs; host engine tests 61 (`cpu_layoff_repairs_set_to_run_jokers` added); a warm `make test` runs the entire host suite in ~0.4 s; `28_frame_budget` 57 jobs worst 19 305 cycles (min 379), `27_cpu_ai_budget` 2 712 977 cycles; `make d64` and full `make vice-test` (49 scenarios, 59/59 checks) passed; scripted tightest `38_meld_focus_redraw` step 33 ends `$A20E` (83 B free, 37 416 B code + 1 894 B data, STACK 286 B usable), `22_read_wedge` ends `$A1ED` (116 B free, 37 383 B code + 1 894 B data, STACK 247 B usable), `44_joker_add` ends `$A1DF` (130 B free, 37 350 B code + 1 913 B data, STACK 285 B usable), `48_focus_add_jump` `$A1D5` (140 B free), `47_select_toggle` `$A1D1` (144 B free), `45_sort_alt` `$A161` (256 B free), `46_ghost_suit` `$A13C` (293 B free), `30_wide_meld` `$A1C6` (155 B free), `31_title_music` `$A1AF` (178 B free), `27_cpu_ai_budget` `$A17B` (230 B free, STACK 199 B usable), `19_cpu_ai_hard` `$A15F` (258 B free, STACK 285 B usable); `ai_code`/`bss_ai` end `$B9FF`, `bss_high` ends `$C61F`, PRG 51 201 B; no overlap |
| 0.1.53 pinned-joker additions | 39 313 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A59D–$AE13`), 3 009 B `ai_code` (`$AE13–$B9D4`), 15 B `ro_gap_low`, 130 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 80 B free before stack at `$A261`; code 37 419 B (+74), data 1 894 B, BSS 0; zero page 120 B `$0080–$00F7` (`r_fixed` at `$C2`); stack 683 B (251 B STACK `$A261–$A35C` with 249 B usable, 423 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 249 B); `rules_validate_fixed()` pins existing table joker reps for additions (rejects moving a ghost rank/suit: multi-joker melds, mixed pinned/unpinned jokers, 12+ card runs; swaps, 3-card set completion and new jokers on pure melds retained); engine adds, focus scan, CPU addition, AI layoffs and diff_ai use it; matching-joker focus scan moved out-of-line into `rules_has_swap_target()` and `wait_line_t` delay/SEI path compacted so IEC timing code fits one 6502 page with `iec_writeb()` 64-byte aligned at a page offset; `rules_organize()` invalid melds untouched (5 fixture outputs corrected); 62 engine tests (`run_joker_pin_blocks_shifted_add`, `cpu_layoff_keeps_set_jokers`, rewritten 3-card-set undo test); 6 core tests / 224 441 checks / 133 738 organizer calls (`joker_pinned_additions`: 971 allowed / 219 210 rejected); `diff_ai` 401 cases, 0 legal/card/opening regressions, 213 more cards / 188 tied; full `make vice-test` 59/59 checks passed; `27_cpu_ai_budget` 2 718 408 cycles <= 2 948 400, `28_frame_budget` 57 jobs worst 19 297 cycles <= 19 656 (min 379); scripted tightest `38_meld_focus_redraw` step 33 ends `$A25E` (3 B free, 37 496 B code + 1 894 B data, STACK 285 B usable), `22_read_wedge` ends `$A23C` (37 B free, 37 462 B code + 1 894 B data, STACK 247 B usable), `44_joker_add` ends `$A232` (47 B free, 37 433 B code + 1 913 B data, STACK 285 B usable), `48_focus_add_jump` `$A222` (63 B free), `47_select_toggle` `$A221` (64 B free), `30_wide_meld` `$A216` (75 B free), `31_title_music` `$A202` (95 B free), `27_cpu_ai_budget` `$A1CB` (150 B free, STACK 199 B usable), `45_sort_alt` `$A1AE` (179 B free), `19_cpu_ai_hard` `$A1AC` (181 B free), `17_sound_irq_io` `$A1A8` (185 B free), `46_ghost_suit` `$A188` (217 B free); `ai_code`/`bss_ai` end `$B9D4` production (`$B9D4–$B9DC` scripted; 44 B / 36 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51 201 B; no overlap |
| 0.1.55 table meld navigation | 38 663 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 165 B `bss_ai` (`$A594–$AE09`), 3 009 B `ai_code` (`$AE09–$B9CA`), 15 B `ro_gap_low`, 121 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | 730 B free before stack at `$A261`; code 36 769 B (−650), data 1 894 B, BSS 0; zero page 120 B `$0080–$00F7`; stack 683 B (252 B STACK `$A261–$A35C` with 250 B usable, 422 B static frames, 9 B `sstack`; worst dynamic path 0 B, margin 250 B); table zone now focuses melds only (`g_tableFocus` is a meld index; `table_target_count`/`table_target_kind`/`table_focus_kind`/`meld_base_target`/`draw_table_target`, stock/pile/Jolly focus colours and status texts and `already_drew_msg` removed, `ro_gap_ai` 130 → 121 B); Up from hand enters action bar, next Up enters table only when `game.meldCount > 0` (otherwise `SFX_INVALID` stays on action bar) and focuses first meld or the accepting meld for one selected card; Left/Right cycles melds only, Fire adds/swaps on focused meld, Down returns to action bar, undoing the last meld from table falls back to action bar; `sync_table_highlight()` recolours only old/new meld borders; UI shrink shifted IEC code, so `wait_line_t()` is 64-byte aligned and padded to a full 64-byte block (3 NOPs on timeout exit, `$3000–$3040` within one page) and `iec_writeb()` remains 64-byte aligned (`$3040–$308A`); `tools/check_map.py` now enforces both IEC placements (exempting minimal builds that dead-strip the IEC layer); new VICE scenario `50_meld_nav` step 50 drives hand → action bar → meld 0 with stock/pile/Jolly present, wraps melds 0↔1, returns via Down and stays on action bar with no melds; full `make vice-test` 51 scenarios / 61/61 checks passed; `27_cpu_ai_budget` 2 719 149 cycles <= 2 948 400, `28_frame_budget` 57 jobs worst 19 244 cycles <= 19 656 (min 396); `50_meld_nav` tightest scripted build ends `$9FF5` (620 B free, 36 871 B code + 1 902 B data, STACK 286 B usable), `38_meld_focus_redraw` `$9FC8` (665 B free), `22_read_wedge` `$9FAF` (690 B free), `44_joker_add` `$9FAB` (694 B free), `47_select_toggle` `$9F9D` (708 B free), `48_focus_add_jump` `$9F97` (714 B free), `30_wide_meld` `$9F8F` (722 B free), `49_round_counter` `$9F81` (736 B free), `31_title_music` `$9F7E` (739 B free), `27_cpu_ai_budget` `$9F3D` (804 B free, STACK 200 B usable), `45_sort_alt` `$9F23` (830 B free), `19_cpu_ai_hard` `$9F25` (828 B free), `17_sound_irq_io` `$9F1E` (835 B free), `46_ghost_suit` `$9EFC` (869 B free); `ai_code`/`bss_ai` end `$B9CA` production (`$B9D2` in `17_sound_irq_io`/`31_title_music`; 54 B / 46 B before `mus_r1`), `bss_high` ends `$C61F`, PRG 51 201 B; no overlap |
| 0.1.54 round-counter redraw | 39 313 B `code+data+bss` (+ 683 B stack) in `main`, 1 435 B `bss_high` (`$C084–$C61F`), 2 166 B `bss_ai` (`$A59D–$AE13`), 3 009 B `ai_code` (`$AE13–$B9D4`), 15 B `ro_gap_low`, 130 B `ro_gap_ai`, 29 B `ro_gap_mid`, 103 B `ro_gap_hi`, 4 062 B music runtime | Production layout unchanged from 0.1.53 (80 B free before stack at `$A261`; code 37 419 B, data 1 894 B, BSS 0; zero page 120 B `$0080–$00F7`; stack 683 B: 251 B STACK `$A261–$A35C` with 249 B usable, 423 B static frames, 9 B `sstack`, worst dynamic path 0 B; `ai_code`/`bss_ai` end `$B9D4`, `bss_high` ends `$C61F`, PRG 51 201 B); `cpu_tick()` post-CPU-discard step also sets `DIRTY_TOP0` so `draw_top0()` repaints top-right `ROUND N` after `game_cpu_discard()` increments `game.round` (previously stuck at `ROUND 1` because only full-screen schedules set that bit); the dirty mask stays one immediate `ORA`, so the PRG differs only by that immediate byte and IEC page/alignment layout is unchanged; new VICE scenario `49_round_counter` step 49 plays rounds 1 → 2 → 3 with real inputs and checks the compact digit cell (row 0 col 38 colour `0x76` + `font_glyphs` bitmap) at each round; it blanked on the previous binary; ends `$A20C` (85 B free; 37 414 B code + 1 894 B data, STACK 285 B usable); full `make vice-test` 50 scenarios / 60/60 checks passed; `27_cpu_ai_budget` 2 718 408 cycles <= 2 948 400, `28_frame_budget` 57 jobs worst 19 297 cycles <= 19 656 (min 379); all other scripted maps unchanged; no overlap |

`-Os -Oo -Oz -xz` (size optimisation, outliner, auto zero-page
placement and extended zero-page use) is used for production and scripted
builds; `-O2` / `-O2 -Oo` either overflow the region or trigger a compiler
assertion in Oscar64 v1.32.273. `-Oz`/`-xz` and the code-size compactions
(moved read-only tables to `ro_gap_ai`/`ro_gap_hi`, slim `gfx`/card
primitives, shared string arrays) keep the 683 B stack layout inside 64 KB.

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
through `ZOLIKY.CFG` and save/load transfers. The EOI handshake polls the
listener ACK directly with `data_check()` rather than waiting a fixed 40-unit
pre-delay, so VIC badline/raster-phase shifts cannot miss the 1541 ACK. Every IEC wait is bounded: the
initial OPEN ATN acknowledge uses a short timeout (~25 ms) so an absent drive
fails before the title screen (~50 K cycles for the boot config/save probes;
other ATN frames tolerate a busy drive), line waits are bounded, and
`iec_read()`'s per-bit clock loops use a 250-iteration timeout;
errors reset the IEC lines with `iec_init()`. `iec_disk_close()` returns a
bool and successful writes check the DOS error channel with
`iec_disk_status_ok()` (channel 15 first two bytes must be `00`). Settings
writes are coalesced behind a dirty flag and run as a non-blocking background
job after 30 idle frames or on screen exit (`storage_tick()` polls the long
drive-ready waits once per frame); failures surface `SAVE FAILED - CHECK
DRIVE 8!`. A save is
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
  `tools/check_map.py <map> <asm>`; a layout, music-bound, IEC-placement or
  stack-margin violation fails the build. `make check-map` re-checks the
  production pair explicitly, and `make test` runs `tools/check_parity.py` to
  require identical production/scripted region, stack, source-list and flag
  declarations.
* The checker enforces disjoint physical regions: `main` `$0880–$A50C`,
  `ro_gap_low` `$A50C–$A51B`, `bss_ai` `$A51B–$BA00` (which also holds the
  121 B `ro_gap_ai` at `$A51B–$A594`, the 2 165 B `bss_ai` section and the
  3 009 B `ai_code` section ending `$B9CA`, 54 B free), `mus_r1`
  `$BA00–$C000`, `ro_gap_mid` `$C000–$C01D`, `bss_high` `$C01D–$C622` (which
  also holds the 103 B `ro_gap_hi` at `$C01D–$C084`; actual `bss_high`
  section ends `$C61F`, 3 B free), `mus_r2` `$C622–$CC00`, `mus_boot`
  `$CC00–$D000`; the checker validates both packed `ro_gap_ai`/
  `ro_gap_hi` sections inside their regions, no section may overlap another,
  cross a music boundary or reach `$E000`, and when the IEC layer is linked it
  rejects any `wait_line_t()` spanning two 6502 pages or an `iec_writeb()`
  start that is not 64-byte aligned.
* `bss` is empty in the current layout; the free padding `$A171–$A260` (240 B
  in production) ends before the soft stack at `$A261`. Keep the soft stack at
  least 683 B: 683 B gives a 238 B STACK section (236 B usable) in production,
  with 436 B static frames and 9 B `sstack` at `$A503–$A50C`, and the same
  683 B stack budget in the scripted builds (step 99: 234 B usable, step 22:
  186 B usable, step 33: 286 B usable, most others 272 B). The checker parses the generated
  assembly for `SP` frame adjustments and `JSR` call edges, rejects recursive
  cycles, adds the IRQ handler path to `main`'s worst path and requires that
  worst dynamic stack plus a 16 B margin fits the usable STACK section. The
  old `dp_solve()` static frames are gone; the beam planner keeps its states
  in `ai_ram`, so the current dynamic worst path is 0 B.
* `$0400–$07FF` belongs to the BAL8TRO runtime; do not reuse it for text or
  scratch. `$BA00–$BFFF` is `mus_r1` and must not overlap `bss_ai`/`ai_code`,
  `ro_gap_low` or the free 54 B before it; `$C622–$CBFF` is `mus_r2` and must
  not overlap `bss_high`, `ro_gap_mid` or the 3 B padding before it.
* Production and scripted builds use the same region declarations: `main` to
  `$A50C`, `ro_gap_low` `$A50C–$A51B`, `ro_gap_ai`/`bss_ai`/`ai_code`
  `$A51B–$BA00`, `ro_gap_mid` `$C000–$C01D`, `ro_gap_hi`/`bss_high`
  `$C01D–$C622`, and the same 683 B stack budget (`$A261–$A50B`). In the
  tightest scripted builds `38_meld_focus_redraw` (step 33),
  `22_read_wedge` (step 99, which keeps the boot config/save probes) and
  `47_select_toggle` (step 47) code+data ends at `$A1BE` / `$A1AD` / `$A199`,
  leaving 163 B / 180 B / 200 B before the stack (`37 163 B` / `37 146 B` /
  `37 126 B` code + 1 894 B data, empty `bss`);
  `30_wide_meld` step 27 ends at `$A18E` (211 B free), `49_round_counter`
  step 49 at `$A184` (221 B free), `31_title_music` step 28 at `$A176`
  (235 B free), `27_cpu_ai_budget` step 22 at `$A12D` (308 B free),
  `19_cpu_ai_hard` step 20 at `$A130` (305 B free), `17_sound_irq_io`
  step 18 at `$A11A` (327 B free), `46_ghost_suit` step 46 at `$A0FF` (354 B
  free); production ends at `$A171` with 240 B free (`37 086 B code + 1 894 B
  data`, after the 173 B `iec_code` block at `$0880–$092D`); `ai_code` ends
  `$B9C9` in production and every scripted build (55 B before `mus_r1`) and
  `bss_high` ends `$C61F` (3 B before `mus_r2`).
* `mus_boot` is only a PRG load image at `$CC00–$CFFF`, copied once by
  `music_boot_copy()` before `gfx_init()` clears the colour matrix; never
  call `music_boot_copy()` after startup.
* Do not place code, strings or BSS at `$8400–$87E7` (old screen), `$CC00–
  $CFFF` (new screen/sprite pointers/mus_boot load image) or `$E000–$FF3F`
  (bitmap).
* VIC memory constants live in `src/c64/gfx.c` (`GFX_SCREEN`, `GFX_BITMAP`,
  `GFX_SPRITES`, `GFX_SPR_BLOCK`) and `gfx_init()` (`cia2.pra`, `vic.memptr`).
