# Technical Architecture

Zoliky/64 is a native 6502 application written in C and compiled with
Oscar64 for the Commodore 64 (PAL, 50 Hz). It runs on a standard 64 KB C64 and
on the Commodore 64 Ultimate. It uses only documented C64 hardware: VIC-II,
SID, CIA 1/2, and KERNAL IEC calls for disk access. No REU, cartridge,
Ultimate-specific register or undocumented API is used.

## 1. Feasibility assessment

### 1.1 Oscar64 suitability

Oscar64 v1.32.273 compiles the complete game (≈ 37 KB of code + read-only
data + BSS) as a single 36.6 KB `.PRG` that loads at `$0801` and starts with a
BASIC stub. It provides everything the project needs: C99 without an OS,
inline assembler (`sei`/`cli`), memory-mapped `vic`/`sid`/`cia` structs,
KERNAL file helpers (`c64/kernalio.h`), explicit region/section placement
(`#pragma region`, `#pragma section`, `#pragma bss`) and a readable `.map` file.

Practical findings that shaped the build (`-Os -Oo`, size optimisation +
outliner):

* `-O2` inlines too aggressively and the program no longer fits; `-O2 -Oo`
  trips an optimizer assertion in v1.32.273. `-Os -Oo` is reliable and roughly
  5 KB smaller.
* `size_t` is not defined in the C64 target; code uses `uint8_t` / `uint16_t`
  / `int` explicitly.
* The default `heap` region silently takes all free space before the stack
  unless `heap` is left out of the `main` region list (`heapsize(0)` alone
  still produced a 664-byte heap). Removing `heap` from the region gave the
  head-room now free in `main` (75 bytes after the title-rounding/selection polish).
* Some `#pragma` region/section constructs require the pragmas to appear after
  all includes in the translation unit that declares the regions (`main.c`).
* Writing to `$E000–$FFFF` always reaches the RAM under the KERNAL ROM even
  while the ROM is mapped in, but **reading** only returns that RAM when
  HIRAM is 0. Vector installation therefore works before or after switching
  `$01`, drawing does not.
* A single-return-function style keeps the outliner effective; `-Oo` rewrites
  many repeated `gfx_text`/`gfx_bar`/`g_set_msg` call sequences into shared
  "outline" helpers.

### 1.2 Graphics mode and card rendering

**Chosen: VIC-II hires bitmap, 320×200, 40×25 cells, 2 colours per 8×8
cell.** Reasons:

* The reference mockup (`olky-c64-game-development.zip`) shows 1-pixel-thin
  letter strokes, card borders, rank digits and suit pips at 320×200, which is
  exactly hires bitmap resolution; multicolour mode (160×200, 4-colour 4×8
  cells) would halve horizontal resolution and blur small ranks.
* A bitmap allows arbitrary 8×8 glyphs (the custom 80-glyph font is generated
  by `tools/art/fontdata.py` + `gen_assets.py`), framed boxes, felt dither
  patterns, card backs and procedural mini cards for melds.
* Card faces are **drawn procedurally** in `src/c64/cards_render.c` (corner
  rank + suit glyph, large pips, 5×5-cell full cards, 4×4-cell mini meld
  cards and 8×9-cell title cards) — no per-card bitmaps are stored, which
  keeps memory small and makes every card crisp at all sizes. Full cards are
  40×40 px with dedicated frame columns at cells 0 and 4; the face sits in
  columns 1–3 (index rank/small pip in column 1, 16×16 centre pip in columns
  2–3, bottom pip in column 2). Mini meld cards are 32×32 px with frame
  columns 0 and 3 and a 2×2-cell face inside; title cards are 8×9 cells with
  the 3×3 face pixel-doubled into the six interior columns and their own
  rounded white-on-blue corner cells. Keeping coloured
  face cells out of the border cells means the rounded 1px frame (1px left
  and right outlines, 2px rounded corners) stays continuous on every row
  instead of rank/pip cells poking out past the left and right sides. The
  corner rank/suit index has a 1px left inset inside its interior column on
  full and mini cards, and the full card's bottom suit pip uses its own
  `pip_bottom` art one pixel lower (so it clears the 16×16 centre pip). The
  `10` corner index uses the custom `CH_TEN` glyph — an upright `1` (centred
  stem with flag and base) followed by a `0` — across the full 7-row digit
  height so it reads clearly on full, title and mini cards. The
  game top row, banner and `STOCK` `PILE` `MELDS` headers use
  `gfx_text_off()`: a compact 6px-high glyph (`GFX_TEXT_C6`) leaves 1px of
  padding above and below inside the cell, so headers clear the cards below
  and the yellow banner has breathing room; the action-bar buttons, status
  row (including `JOLLY HAND READY!`) and normal/highlighted labels in the
  pause, settings, title and round-over menus use the same compact glyph so
  they get 1px top/bottom padding inside their cells/buttons; `GFX_TEXT_R1`
  adds 1px left padding to the table headers.
* Hardware sprites are used only for the **selection/cursor arrow** above the
  focused hand card (sprite 0, 24×21, yellow); the sprite pattern lives in the
  unused tail of the bitmap block. All other indicators are in-bitmap
  (lifted/selected cards, yellow highlight bars, coloured frames).
* Text rendering and drawing are incremental: screens track dirty flags
  (`DIRTY_TOP`, `DIRTY_TABLE`, `DIRTY_ACTION`, `DIRTY_STATUS`, `DIRTY_HAND`)
  so a turn step redraws only the affected strips and there is no flicker
  (no double buffering is needed because the serial-drawn changes finish well
  inside the vertical blanking interval; a full screen redraw takes one or
  two frames during transitions only).

### 1.3 Memory budget

Detailed in [MEMORY.md](MEMORY.md). Summary: the 8 KB hires bitmap sits in
the RAM under the KERNAL ROM (`$E000–$FF3F`, VIC bank 3), the colour matrix
at `$CC00`, game state at `$C000–$C621`, AI working memory (7.3 KB) in the
RAM under the BASIC ROM (`$A000–$BC67`), and the program itself in
`$0880–$9FFF` (code 35 712 B, data 1 684 B, BSS 490 B, 768 B soft stack, 130 B
free). An earlier layout (bitmap at `$A000`, matrix at `$8400`) overlapped
the colour matrix with code/rodata and was discarded.

### 1.4 Controller / Xbox dongle compatibility

Detailed in
[CONTROLLER_COMPATIBILITY.md](CONTROLLER_COMPATIBILITY.md). In short: the
C64 Ultimate's USB-A ports are mass-storage ports; an Xbox wireless dongle
plugged into them is not visible to C64 software, and no Ultimate API exists
for C64 programs to read USB HID devices. The practical path is a
USB-HID→DB9 bridge (MouSTer, which lists Xbox 360 wired/wireless dongle
support) or any DB9 joystick/gamepad on game port 2; the C64 keyboard is a
complete fallback. The game reads standard CIA joystick lines and the C64
keyboard matrix only.

### 1.5 Input architecture

`src/c64/input.c` polls both sources once per frame and exposes logical
actions (`IN_UP … IN_CANCEL`) through `input_event()` (edge-triggered
events) and `input_held[]`. Directions auto-repeat after an initial delay;
fire and hotkeys never repeat. All screens (title, game, pause, help,
settings, Hall of Fame, input test, round over) consume only these logical
actions, so keyboard, joystick, a MouSTer bridge and the scripted VICE test
injector are interchangeable. `input_flush()` clears pending events on every
screen transition.

### 1.6 Game-state representation

`GameState` (`src/game/engine.h`) is a compact plain-old-data struct
(1 173 bytes, 2-byte aligned fields where useful, no pointers, no dynamic
memory):

* `deck[108]`, `discard[108]`, `pHand[16]`, `cHand[16]` of `Card {uint8_t id;
  uint8_t rep;}` — ids 0–107, `rep` = joker representation (card code 0–51)
  or `NO_REP`;
* table `melds[16][16]` with `meldLen[16]` and `meldCount`;
* face-up `bottom` card and `hasBottom`;
* turn/phase/round/difficulty, opening and pure-run flags for both players,
  per-turn meld list and points, additions, discard-take state, swapped-joker
  ids, Jolly Hand flag, observed-card bitset (for opponent-aware discards),
  last winner/score and CPU bookkeeping (`cpuDrawnId`, `cpuDiscardId`, …).

The entire struct can be written to disk and restored after validation
(`game_state_valid`). Card ids make hand operations, set membership tests and
AI bitmasks (13-bit hand masks) cheap on a 1 MHz 6502.

### 1.7 Performance constraints

* One PAL frame is 19 656 cycles. `gfx_wait_frame()` synchronises to raster
  line 0; the main loop runs `input_poll → script/test hook → ui_frame` once
  per frame, while a VIC raster IRQ at line 250 calls `sound_frame()` once
  per PAL frame independently of how long `ui_frame` takes.
* Drawing is byte-per-cell and only dirty regions are repainted; transitions
  (title, full table redraw) take at most a frame or two. There is no
  measurable flicker in captured VICE frames.
* The expensive step is the CPU AI (`ai_cpu_move`). The port uses the same
  exact DP as zoliky-95 with a 512-entry memo table; typical turns complete in
  a fraction of a second on a 1 MHz 6502, and the UI deliberately paces the
  CPU turn over several steps (`cpu_tick`: draw → think → discard → wrap-up
  with 10–42 frame pauses) so the human can follow what happened and the
  machine never appears frozen.
* Sound effects run on SID voice 3, music on voices 1–2 (`sound_frame` adds
  envelopes/slides in software), a few hundred cycles per frame. Because the
  raster IRQ drives it, the music tempo stays locked to 50 Hz even while a
  full-screen menu redraw is in progress or the main loop is blocked in a
  KERNAL disk save/load (which can take ~125 frames on an emulated 1541).

### 1.8 Development and testing workflow

Host C99 compiler → unit tests and differential rules/AI tests; Oscar64 → PRG;
VICE (`x64sc`) headless with `-autostartprgmode 1 -warp -limitcycles N
-exitscreenshot` → scripted integration tests and screenshots; `c1541` creates
and inspects D64 images. The scripted test binary
(`tests/vice/script_main.c`) links against the real UI/engine and injects
logical actions at exact frame numbers; `SCRIPT_FREEZE=n` stops the main loop
after frame `n` so a late VICE screenshot is frame-exact. Details in
[TESTING.md](TESTING.md).

## 2. Source layout

```
src/
  main.c                 entry point, memory regions, banking setup, main loop
  game/                  portable C rules engine + AI (host-testable, no C64 headers)
    cards.h/.c           card model, deck, sort, shuffle
    rules.h/.c           meld validation and organisation (sets, runs, jokers)
    engine.h/.c          GameState + all turn actions, scoring, CPU glue
    ai.h/.c              deterministic exact-DP CPU (zoliky-95 ai.ts port)
  c64/                   platform layer
    random.c/.h          rng_next/rng_seed (SID noise/raster/timers)
    gfx.h/.c             VIC hires bitmap renderer, cells, boxes, sprites
    assets.h, assets_data.c  generated font, frames, pips, patterns (tools/art)
    cards_render.h/.c    card backs, hand cards, mini meld cards, title cards, frames
    input.h/.c           keyboard matrix + joystick port 2, logical actions
    sound.h/.c           SID SFX bank + D-minor music loop
    storage.h/.c         ZOLIKY.CFG / ZOLIKY.SAV via KERNAL sequential files
    ui.h/.c              screen state machine, game HUD, overlays, CPU pacing
tests/
  host/test_engine.c     unit + integration + random-simulation tests (41)
  host/diff_rules.c      differential rules/organisation test vs zoliky-95
  host/diff_ai.c         differential AI test vs exported zoliky-95 results
  host/data/rules_cases.txt 1,500 exported meld validation/organisation cases
  host/data/ai_cases.txt 401-case AI fixture (400 original + known-card regression)
  vice/script_main.c     scripted test binary (real sources + input injection)
  vice/build_script.sh   builds a scripted test PRG with a chosen scenario
  vice/run_shot.sh       one VICE screenshot run
  vice/x64sc_bg.sh       background VICE launcher (no foreground window)
  vice/run_scenarios.sh  full scripted VICE suite + screenshot collection
tools/
  art/                   Python font/asset generator and mock-up renderers
  export_ai_cases.ts     exporter that produced the differential cases from zoliky-95
  export_rules_cases.ts  exporter for the differential rules/organisation fixture
  oscar64-src/           Oscar64 v1.32.273 source + built compiler
docs/                    this document and the other deliverables
```

Compared with the suggested structure in `prompt.md`, files are grouped by
responsibility rather than split further: `cards.c` covers deck and
combinations helpers, `engine.c` covers game state, actions and scoring,
`rules.c` covers validation/organisation, `ai.c` is the AI, and the C64 layer
splits graphics (`gfx.c`, `cards_render.c`, `assets_data.c`), input, sound,
storage and UI. The rules engine has no dependency on C64 headers; the C64
layer has no game-rule logic beyond presentation and input mapping.

## 3. Runtime architecture

### 3.1 Boot sequence (`main.c`)

1. `enter_kernal_ram_mode()`: `SEI`, `$01 = $35` (RAM under both ROMs visible
   + I/O), install the NMI/RESET vectors `$FFFA–$FFFD` pointing at a single
   `RTI` byte.
2. `gfx_init()`: VIC bank 3, `$D018 = $38`, `$D011 = $3B`, `$D016 = $08`,
   border/background black, clear bitmap and colour matrix, set sprite
   pointers, load the arrow sprite.
3. `sound_irq_init()`: install the RAM IRQ vector `$FFFE/$FFFF`
   (`music_irq_hw`) and the KERNAL-mode `$0314/$0315` vector
   (`music_irq_kernal`), disable CIA1 timer IRQs, enable the VIC raster IRQ
   at line 250 and `CLI`. `sound_frame()` now runs once per PAL frame in the
   IRQ; before `sound_init()` its state is zeroed so the tick is a no-op.
4. Seed RNG from SID noise, raster and CIA timer B; `rng_seed()`.
5. `storage_defaults()`; `storage_load_settings()` (KERNAL call, returns to
   `$35`); apply sound flags.
6. `sound_init()` (critical section), `input_init()`, `storage_probe_save()`.
7. `ui_init()`: apply settings, start music, draw title.
8. Main loop: `gfx_wait_frame(); input_poll(); ui_frame();`.

### 3.2 UI state machine (`ui.c`)

Screens: `SCR_TITLE`, `SCR_GAME`, `SCR_HELP`, `SCR_MENU` (pause),
`SCR_SETTINGS`, `SCR_HOF`, `SCR_DIAG`, `SCR_OVER`. `ui_frame()` dispatches to
`*_frame()`. Each `ui_enter_*()` switches screen, hides sprites where
irrelevant, draws the static screen and calls `input_flush()`. Overlays
(help, pause, settings) remember a return screen and redraw what they covered
when left (`ui_leave_overlay()`). Entering the pause menu always records
`SCR_GAME` as its return target, and returning from the help/settings
sub-screens restores that target too, so `RESUME` always goes back to the
game.

### 3.3 Title screen

Logo rows 2–5, tagline row 6, then a fan of five 8×9-cell pixel-doubled
cards with rounded 1px frames (centre cards on rows 7–15, outer cards lowered
one row to rows 8–16). Row 17 is a clear gap above the two-column menu on rows
18–21, which leaves row 22 blank below `HIGH SCORES` and the hint line on row
23 above the frame. Title cards use dedicated blue-backed rounded corner cells so the
white card silhouette itself has noticeably rounder outer corners (the
2-colour hires cell holds white + blue there; straight edges keep the black
1px outline from the shared frame cells).
Menu labels (highlighted and normal) use the compact padded glyph; highlight
bars get 1px top/bottom text padding.

### 3.4 Game screen

Layout constants at the top of `ui.c` mirror the reference mock-up:

* rows 0–2: top bar (title, difficulty, round; CPU card count + pips +
  `OPENED`/`NO MELDS YET`/`NOT OPENED`; banner: `YOUR TURN…` highlighted
  yellow or `CPU IS THINKING…`). Row 0 uses the compact padded glyph and
  the banner text has 1px top/bottom padding inside its bar;
* rows 3–15: table (stock back + count at cols 0–4, discard top card at
  cols 5–9 leaving a one-column gap before the meld area at col 11, face-up
  Jolly Card + `JOLLY` label, meld area with 4×4-cell mini cards in up to
  three bands with paging `1/2` when needed, `N MELDS`, felt pattern green or
  blue);
* row 16: action bar (`DRAW`, `TAKE PILE`, `JOLLY`, `MELD`, `DISCARD`,
  `UNDO`, `SORT`, `MENU`), enabled actions blue/white, focused action
  highlighted yellow, disabled grey; CPU turn only shows `MENU`; labels use
  the compact padded glyph so text has 1px top/bottom padding inside each
  button;
* row 17: status line – either the transient message (`g_msg`, `g_msgTimer`)
  or a context help text from `status_default()` (stock/pile/meld focus,
  round 1–2 notice, jolly ready, opening progress `n/36 PTS`, selection
  hints, …), also using the compact padded glyph so `JOLLY HAND READY!` and
  other messages have 1px top padding;
* rows 18–24: hand of 5×5-cell cards, pitch 2 columns, focused/selected
  cards lifted one row and highlighted with a yellow outline and tab (the
  focused card stays yellow when selected; unselected focus uses cyan);
  sprite 0 arrow above the focused card; zone focus (hand / actions / table)
  shown by the orange focus frames on the stock, discard, jolly or focused
  meld.

Rendering dirty flags (`g_dirty`) decide which strips are repainted:
`game_render_dirty()` calls `draw_top`, `draw_table`, `draw_action_bar`,
`draw_status`, `draw_hand` as needed. Hand layout (`meld_posX`,
`meld_bandOf`) is precomputed for hit/selection display.

The human turn is driven by `game_handle_input()` using logical actions:
hotkeys (`D`, `P`, `M`, `X`, `J`, `U`, `S`, `H`, `Q`, `DEL`, fire) or zones
navigated with the joystick/cursor keys. Actions call `do_draw`,
`do_meld`, `do_add_to_meld`, `do_discard`, `do_jolly`, `do_undo`, `do_sort`,
play the matching SFX and set a status message; invalid actions call
`res_text(r)` for a human-readable reason.

CPU turns are paced by `cpu_tick()` with `g_cpuState` 0 draw → 1 think →
2 discard → 3 wrap-up and `g_cpuTimer` delays; `g_cpuFlashTimer` flashes newly
placed melds. `do_discard()` accepts the single selected card, or falls back
to the focused hand card when nothing is selected, so `X` discards
immediately. `handle_game_over()` records the score, updates the Hall of
Fame (saving `ZOLIKY.CFG` if ranked) and enters the round-over screen; the
Hall of Fame columns are aligned under `RANK SCORE LEVEL ROUNDS RESULT`.

### 3.5 Rendering layer

`gfx.c` exposes cell-granular primitives (`gfx_cell`, `gfx_cell_zero`,
`gfx_bar`, `gfx_box`, `gfx_felt`, `gfx_text`, `gfx_text_center`,
`gfx_text_right`, sprite helpers). Two details matter:

* **Cell addressing**: in hires bitmap mode the VIC fetches the 8 bytes of
  character cell `(col,row)` consecutively; cell address = `bitmap +
  ((row*40 + col) << 3)`, colour matrix index = `row*40 + col`. This is
  cell-major and differs from the linear layout some tools assume.
* **Charset mapping**: text bytes ≥ 32 map to glyph `ch-32`; control codes
  1–16 (`CH_TEN`, `CH_RARR`, `CH_HEART`, `CH_DIAM`, `CH_SPADE`, `CH_CLUB`,
  `CH_STAR`, `CH_CHECK`, `CH_DOT`, …) map to glyph `ch+63`, allowing card
  suits and custom icons to be embedded in ordinary C strings.

`tools/art/gen_assets.py` deterministically regenerates `assets_data.c`
(80 glyphs, big pips, star, frame cells, title corner cells, felt pattern, back lattice) from
the same Python font/tile definitions used to render the reference mock-ups.

### 3.6 Sound (`sound.c`)

SID 6581/8580 compatible register writes. Voice 3 plays a bank of short SFX
(select, move, deal, draw, discard, meld, invalid, jolly, win, lose) with
attack/decay/sustain/release envelopes and optional pitch slides advanced per
frame; voices 1–2 play a quiet D-minor two-voice loop (triangle bass, pulse
lead) stepped every few frames. SFX and music can be disabled independently
in Settings; both persist in `ZOLIKY.CFG`. `music_stop()` silences the music
voices on the round-over screen; `music_start()` restarts it on returning to
the title/game.

`music_irq_tick()` (compiled as an Oscar64 `__interrupt` function so its
zero-page temporaries are preserved) calls `sound_frame()` from the 50 Hz
VIC raster IRQ at line 250. Two small assembly wrappers enter it:
`music_irq_hw` (RAM vector at `$FFFE`, used in `$35` mode; saves A/X/Y, clears
`$D019` bit 0 and ends in `RTI`) and `music_irq_kernal` (`$0314` target while
the KERNAL ROM is visible in `$36` mode; clears `$D019`, calls the tick and
jumps to `$EA81` to restore the KERNAL-saved registers and `RTI`). CIA1
timer IRQs are disabled so this is the only IRQ source. Public sound state
mutators (`sfx_play`, `music_start`, `music_stop`, `sound_init`) wrap their
updates in short `SEI`/`CLI` critical sections. This keeps the music tempo
locked to 50 Hz while menus redraw or the main loop blocks in KERNAL disk
I/O; `storage.c` leaves interrupts enabled across `kernal_leave()`.

### 3.7 Storage (`storage.c`)

KERNAL only: `@0:ZOLIKY.CFG,P,W/R` and `@0:ZOLIKY.SAV,P,W/R` on drive 8 via
`krnio_open/read/write/close`, wrapped in `kernal_enter()` (`$01=$36`, `CLI`)
and `kernal_leave()` (`$01=$35`; interrupts stay enabled so the raster sound
IRQ keeps running through the transfer via the `$0314` KERNAL-mode handler).
Both files begin with a magic/version header; the save adds length and a
rotating 16-bit checksum over the `GameState` bytes. Loads of the save are
staged in the AI scratch area and copied into `game` only after validation.
Settings (33 bytes) are saved immediately whenever changed; the save file is
written from the pause menu (`SAVE GAME`) and offered through `CONTINUE` on
the title and `LOAD GAME` in the pause menu when present. The files live on
the D64 mounted as drive 8; the launcher and `make run` attach
`build/zoliky64.d64` (and `make d64` preserves existing CFG/SAV files when
rebuilding it), so high scores and settings survive emulator restarts.

### 3.8 AI (`src/game/ai.c`)

* Candidate generation enumerates every valid set and run subset of the
  13-card hand (≤ 5-card melds, jokers included via representation search).
* `dp_solve(mask)` computes the best `(card count, points)` partition of a
  hand mask with an open-addressing memo table of 512 entries; it also tracks
  the best partition containing a pure run so an unopened CPU knows whether it
  can satisfy the opening requirement.
* `reconstruct()` recovers the chosen melds; `pick_best_discard()` scores
  each remaining card by meld potential, static value and opponent
  observation; `find_joker_swaps()` finds swap opportunities on table sets.
* Difficulty tuning (easy/normal/hard) as listed in [RULES.md](RULES.md).
* All AI working arrays (`ai_ram`, 7 272 bytes) live in the `bss_ai` region
  (`$A000–$BC67`); the rest of the code never touches that memory.

## 4. Deliberate limitations and possible extensions

* One human vs one CPU opponent labelled CPU (zoliky-95 scope); the rules
  engine has fixed opening/round values rather than a rule-editor UI, because
  the full feature set fills the 64 KB address space (see [RULES.md](RULES.md)
  for every constant to change for house rules).
* No animations beyond card lift/highlight, meld flash and the sprite arrow;
  no bitmap double buffer.
* SQL-like driver or floppy fast-loader: disk I/O uses stock KERNAL calls, so
  it works with any device 8 (1541, SD2IEC, Ultimate virtual drives, VICE).
* Ultimate hardware features (REU, turbo, stereo SID) are intentionally not
  used so the same PRG runs on an unmodified C64.
