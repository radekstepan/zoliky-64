# Technical Architecture

Zoliky/64 is a native 6502 application written in C and compiled with
Oscar64 for the Commodore 64 (PAL, 50 Hz). It runs on a standard 64 KB C64 and
on the Commodore 64 Ultimate. It uses only documented C64 hardware: VIC-II,
SID, CIA 1/2, and the standard CBM IEC serial bus for disk access. No REU,
cartridge, Ultimate-specific register or undocumented API is used.

## 1. Feasibility assessment

### 1.1 Oscar64 suitability

Oscar64 v1.32.273 compiles the complete game (≈ 38 KB of code + read-only
data + BSS, plus a 4 KB relocated music engine/data and a 1 KB boot music
image) as a single 51 201 B `.PRG` that loads at `$0801` through `$CFFF` and
starts with a BASIC stub. It provides everything the project needs: C99
without an OS, inline assembler (`sei`/`cli`), memory-mapped `vic`/`sid`/`cia`
structs, explicit region/section placement (`#pragma region`,
`#pragma section`, `#pragma bss`) and a readable `.map` file. Stock KERNAL
helpers are used only for the boot LOAD and initial boot/IRQ vector setup; the
runtime disk layer in `src/c64/iec.c` bit-bangs the documented CBM IEC serial
protocol on CIA2 port A so long drive waits stay interruptible.

Practical findings that shaped the build (`-Os -Oo -Oz -xz`, size
optimisation + outliner + zero-page placement + extended zero page):

* `-O2` inlines too aggressively and the program no longer fits; `-O2 -Oo`
  trips an optimizer assertion in v1.32.273. `-Os -Oo` is reliable and roughly
  5 KB smaller; `-Oz -xz` lets Oscar64 place small globals/arrays in the
  extended zero page (`$0080–$00F7`, 120 B used in production, including the
  promoted `r_fixed` validation flag) and saves additional code/data bytes.
* `size_t` is not defined in the C64 target; code uses `uint8_t` / `uint16_t`
  / `int` explicitly.
* The default `heap` region silently takes all free space before the stack
  unless `heap` is left out of the `main` region list (`heapsize(0)` alone
  still produced a 664-byte heap). Removing `heap` from the region gave the
  head-room now free in `main` (80 B in the current production build).
* Some `#pragma` region/section constructs require the pragmas to appear after
  all includes in the translation unit that declares the regions (`main.c`).
* Writing to `$E000–$FFFF` always reaches the RAM under the KERNAL ROM even
  while the ROM is mapped in, but **reading** only returns that RAM when
  HIRAM is 0. Vector installation therefore works before or after switching
  `$01`, drawing does not.
* A single-return-function style keeps the outliner effective; `-Oo` rewrites
  many repeated `gfx_text`/`gfx_bar`/`g_set_msg` call sequences into shared
  "outline" helpers.
* Oscar64 v1.32.273 miscompiles a chained bitwise OR of three or more
  `uint16_t` operands on the C64 target (dropping or duplicating bits while
  host builds stay correct). The AI builds disjoint card-bit masks with `+`
  in its candidate generators; C64 fixtures verify the generated masks and
  plans match the host.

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
  rank + suit glyph, full-width centre pips, narrow 4×5-cell full cards,
  4×4-cell mini meld cards and 8×9-cell title cards) — no per-card bitmaps are
  stored, which keeps memory small and makes every card crisp at all sizes.
  Full cards are 32×40 px with dedicated frame columns at cells 0 and 3; the
  face sits in columns 1–2 (index rank/small pip in column 1, 8×11–12 px
  `pip_tall`/`star_tall` centre pip and bottom pip in column 2). The centre
  pips fill the 8px interior cell width and are centred vertically with 2px
  padding instead of the earlier horizontally halved 8×16 slivers. Mini meld
  cards are 32×32 px with frame columns 0 and 3 and a 2×2-cell face inside.
  Title cards remain 8×9
  cells with the 3×3 face (16×16 `pip_big`/`star_big`) pixel-doubled into the
  six interior columns and their own rounded white-on-blue corner cells.
  Keeping coloured face cells out of the border cells means the rounded 1px
  frame (1px left and right outlines, 2px rounded corners) stays continuous
  on every row instead of rank/pip cells poking out past the left and right
  sides. The corner rank/suit index is left-aligned in its interior column on
  full and mini cards (no 1px right inset), leaving a clear white gap between
  the wide `10` glyph and the full-width centre pip. The full card's bottom
  suit pip uses its own `pip_bottom` art one pixel lower (so it clears the
  centre pip).
  The `10` corner index uses the custom `CH_TEN` glyph — an upright `1`
  (centred stem with flag and base) followed by a `0` — across the full
  7-row digit height so it reads clearly on full, title and mini cards. The
  game top row, banner and `PILE`/`MELDS` headers use
  `gfx_text_c6()`/`gfx_text_center_c6()`: a compact 6px-high glyph leaves 1px
  of padding above and below inside the cell, so headers clear the cards
  below and the yellow banner has breathing room; the action-bar buttons,
  status row (including `JOLLY HAND READY!`) and normal/highlighted labels in
  the pause, settings, title and round-over menus use the same compact glyph
  so they get 1px top/bottom padding inside their cells/buttons;
  `gfx_text_c6_r1()` adds 1px left padding to the table headers. `STOCK` is a
  pre-packed 4-cell strip (`stock_hdr_cells`, five 5px glyphs at 6px pitch in
  the compact 6px-high row set) so it fits exactly above the 32px-wide stock
  deck instead of overflowing into the pile gap. Table headers and the
  right-aligned `N MELDS` count draw on the active table background
  (`COL_BLACK` on the green felt, `COL_BLUE` on blue) only in their glyph
  cells instead of painting wide black bars; the dynamic meld header is
  cleared with `gfx_felt()` first so a shorter count leaves no trailing
  glyphs or a black extension to the left.
* Hardware sprites are used for the **selection/cursor arrow** above the
  focused hand card (sprite 0, 24×21, yellow, block `$FD` at `$FF40`) and, on
  the win screen only, for seven **falling confetti** pieces (sprites 1–7, a
  shared 4×4 block pattern in block `$FE` at `$FF80`). Play hides all sprites
  via `vic.spr_enable = 0`; other indicators are in-bitmap (lifted/selected
  cards, yellow highlight bars, coloured frames).
* Text rendering and drawing are incremental: the game screen tracks 16
  dirty component flags (`g_dirty`/`g_dirty2`) and `game_render_next()`
  paints one bounded component per PAL frame so a turn never blocks on one
  huge redraw. Full-screen occasions wipe the table felt left-to-right across
  the whole 40×25 screen in four-column strips, then draw the stock, Jolly
  card and hand cards (2-column reveal bands) before the rest of the chrome;
  the meld area clears in two horizontal halves, each meld card is drawn on
  its own frame, and the full action bar and status-row clear are single
  bounded jobs. Changing table focus onto, between or off melds recolours
  only the old/new melds' visible border cells in one highlight-sync job
  (`meld_recolor_outline()`), leaving card bitmaps and interior glyph cells
  untouched; protected high nibbles keep ghost-joker mini faces light grey,
  overlapped non-last cards skip their hidden right half, and multi-band
  layouts still fall back to a full meld redraw so the visible band scrolls.
  `D2_FLASH` remains for CPU green-flash cleanup, recolouring one meld's
  borders per frame (with the same multi-band fallback), and a full-screen
  schedule clears `D2_FLASH` so it does not queue a redundant meld pass.
  When the CPU's discard advances `game.round`, `cpu_tick()` also marks
  `DIRTY_TOP0` so the top-bar `ROUND N` label is repainted instead of staying
  on `ROUND 1`. On the title screen, moving focus
  between menu items repaints only the old and new items (restoring the
  dotted background under a lost highlight bar) and refreshes the hint row
  only when it clears a message, instead of clearing and redrawing all menu
  rows. Repeated card cell
  corner rank and joker-star cells are left-aligned font glyphs selected via
  `rank_glyph()` / `CH_STAR` (the old 104 B `rank_cells` and 8 B `star_cell`
  copies were removed as duplicates of `font_glyphs`; corner suit pips reuse
  `pip_small`), and the 2x title-card/big text nibble expansion shares
  `expand_nibble`.
  The diagnostic screen redraws its dynamic panel only when the sampled
  joystick/key matrix changes, and `gfx_clear()` was removed from navigation
  and the shipped code entirely. Card corner and compiled assets are
  generated by `tools/art/gen_assets.py`; `gfx.c` primitives write cells
  through compact inline 6502 blits.
* Dynamic UI strings use the shared bounded builder in `src/game/text.c/.h`
  (`TextBuf`: 48-byte buffer including NUL plus an explicit length; appends
  silently truncate). `card_name()` takes an output capacity with an
  8-byte-minimum contract for `"JK(10♥)"`+NUL; `text_app_card()` appends card
  labels directly to the builder, so the UI no longer keeps fixed `cn[6]`
  locals. `text_copy()`/`text_trunc()` provide the bounded fixed-buffer copy
  and status-line truncation used by the screen modules, so all string
  handling lives in that one module. Static assertions in `ui.c` and
  `ui_game.c` pin the builder (48-byte buffer, one-byte length) and the two
  42-byte message buffers (`g_msg`/`tm_msg`).

### 1.3 Memory budget

Detailed in [MEMORY.md](MEMORY.md). Summary: the 8 KB hires bitmap sits in
the RAM under the KERNAL ROM (`$E000–$FF3F`, VIC bank 3), the colour matrix
at `$CC00`, game state and engine/rules scratch in `bss_high` (`$C084–$C61F`,
1 435 B) with 29 B `ro_gap_mid` at `$C000–$C01D` and 103 B `ro_gap_hi` at
`$C01D–$C084` before it and 3 B free before `mus_r2` at `$C622`; the
AI/UI/sound/input working region (`bss_ai` 2 173 B including the 2 019 B
`ai_ram`), the `ai_code` helper-code section (3 000 B) and 121 B `ro_gap_ai`
occupy `$A51B–$B9C9` (55 B free before `mus_r1` at `$BA00`); the 15 B
`ro_gap_low` table sits at `$A50C–$A51B`. The relocated BAL8TRO music runtime
is at `$0400–$07FF`, `$BA00–$BFFF` and `$C622–$CBFF`. The program itself is
in `$0880–$A171`: the IEC timing block (`iec_code`: `wait_line_t` 64 B at
`$0880–$08C0`, `iec_writeb` 109 B at `$08C0–$092D`), then code 37 086 B and
data 1 894 B at `$092D–$A171` (empty `bss`, 683 B soft stack, 240 B free
before the stack at `$A261`); the tightest scripted build
`38_meld_focus_redraw` ends at `$A1BE` with 163 B free (code 37 163 B,
data 1 894 B, 286 B dynamic STACK usable); `22_read_wedge` ends at `$A1AD`
with 180 B free (234 B dynamic STACK usable).
The PRG
also carries a boot-only `mus_boot` image at `$CC00–$CFFF`
(over the colour-matrix range), copied to `$0400` before `gfx_init()` clears
the matrix, which is why the PRG is 51 201 B. All regions are physically
disjoint and `tools/check_map.py` validates every production and scripted
build's map and generated assembly against the layout, packed-read-only gaps,
worst-case dynamic stack path and IEC timing placement (`wait_line_t` within
one 6502 page, `iec_writeb` 64-byte aligned); `make test` also runs
`tools/check_parity.py`, which verifies that both `main.c` region/stack
declarations and the production/scripted source lists and flags stay
identical. An earlier layout (bitmap at `$A000`,
matrix at `$8400`) overlapped the colour matrix with code/rodata and was
discarded.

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

`src/c64/input.c` samples both sources once per 50 Hz raster interrupt and
exposes logical actions (`IN_UP … IN_CANCEL`) through `input_event()`
(edge-triggered events) and `input_held[]`. The raster IRQ calls
`input_irq_sample()` after `sound_frame()`, so key edges, auto-repeat timers
and joystick state are latched at a fixed cadence even while the main loop is
busy rendering a multi-frame dirty update. `input_poll()` copies the latched
edge mask into `input_events` and clears the pending mask inside a short
`SEI`/`CLI` critical section; the direct raw-scan path remains for tests (and
before `input_start_irq()`). `raw_scan()` samples joystick port 2 on CIA 1
port A (`$DC00` bits 0–4) with PA0–PA4 switched to inputs (`DDRA=$E0`) and
the keyboard columns released (`PRA=$FF`), masks low `$DC01` row bits active
while columns are released out of `input_key_cols[]` so a joystick cannot
ghost keyboard hotkeys, then restores `DDRA=$FF` for the 8×8 keyboard scan
and leaves the shared lines released/input between polls. Directions
auto-repeat after an initial delay; fire and hotkeys never repeat. All
screens (title, game, pause, help, settings, Hall of Fame, input test, round
over) consume only these logical actions, so keyboard, joystick, a MouSTer
bridge and the scripted VICE test injector are interchangeable.
`input_flush()` clears both pending event masks on every screen transition.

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

The entire struct can be written to disk and restored after shared full
validation (`game_state_valid()` checks ids, conservation/uniqueness, joker
reps, meld revalidation, turn-field bounds, scalar limits and turn/phase/
round/winner consistency). `storage_load_game()` reads the header and payload
into `ai_scratch()`, verifies the header/checksum, and calls
`game_state_restore()` so the live `game` is copied only when validation
passes; an invalid save leaves it bit-identical. The validation seen-array
uses the free tail of `ai_scratch()` after the staged `GameState`. Card ids
make hand operations, set membership tests and AI bitmasks (13-bit hand
masks) cheap on a 1 MHz 6502.

### 1.7 Performance constraints

* One PAL frame is 19 656 cycles. `gfx_wait_frame()` synchronises to raster
  line 0; the main loop runs `input_poll → script/test hook → ui_frame →
  storage_tick` once per frame (skipping `input_poll()` while `ui_busy()`),
  while a VIC raster IRQ at line 250 calls `sound_frame()` and
  `input_irq_sample()` once per PAL frame independently of how long
  `ui_frame` takes. `ui_busy()` is true while the game dirty scheduler has
  pending work, so input edges during a 57-step full redraw are latched by
  the IRQ and drained when the redraw completes.
* Drawing is byte-per-cell and only dirty regions are repainted one bounded
  component per frame. VICE scenario `28_frame_budget` runs all 57 scheduler
  jobs for a worst-case state (13 overlapping hand cards plus a 13-card
  table run) between monitor markers: the worst single job measured 19,297
  cycles including a raster-IRQ window, under the 19,656-cycle PAL frame
  budget. `29_key_edge_redraw` injects a hardware joystick fire edge with
  VICE `jpdb` during that same multi-frame redraw and verifies the latched
  edge selects the focused card afterwards. `30_wide_meld` draws the legal
  14-card run (13 natural hearts + joker) with its last card clipped inside
  the 29-column meld area and a `+` overflow marker in the header; the hook
  sentinels the stock-column cells a column-40 wrap would hit around an
  isolated meld repaint, then repaints the full game screen for the
  screenshot. `31_title_music` plays a game to round over and back to the
  title to require music ticks to resume with MUSIC ON, then toggles MUSIC OFF
  in Settings and verifies the title stays silent across a second finished
  game. `38_meld_focus_redraw` moves table focus between two 3-card melds and
  requires one highlight-sync job, the old/new border colour bytes swapped
  (`0x13`/`0x10`) and an untouched border bitmap sentinel byte, proving card
  faces are never repainted for a focus move. `47_select_toggle` verifies
  with real FIRE input that selecting and deselecting the focused hand card
  only recolours its outline and mark while a sentinel face-bitmap byte
  remains untouched, so the card face is never cleared/repainted during the
  toggle. `49_round_counter`
  drives a new game through two real CPU discards and checks the compact
  top-right digit glyph/colour for rounds 1, 2 and 3, catching a stale top
  bar that only full-screen schedules used to repaint. The focus-jump
  (`focus_jump_to_first_fit_meld`) and meld-only table navigation
  (`table_nav_visits_melds_only`) assertions moved to
  `tests/host/test_session.c` when the session core became host-testable
  (0.1.56); their VICE scenarios `48_focus_add_jump` and `50_meld_nav` were
  retired. There is no measurable flicker in captured VICE frames.
* The expensive step is the CPU AI (`ai_cpu_move`): the bounded 16-state
  beam over up to 392 generated meld candidates averages ~300 work units and
  stays under the 3,200-unit budget on ordinary turns (the 4-joker worst case
  trips the budget and falls back to a legal partial plan/discard). The UI
  deliberately paces the CPU turn over several steps (`cpu_tick`: draw →
  think → discard → wrap-up with 10–42 frame pauses) so the human can follow
  what happened and the machine never appears frozen.
* The soundtrack is the exact BAL8TRO track by Jammer: a relocated 25-register
  SID snapshot player writes all 25 SID registers once per PAL frame (pulse
  arpeggios/chords, chromatic lead, filter sweeps and noise percussion). Sound
  effects use a separate short bank overlaid on SID voice 3 (zero-based
  `voices[2]`, SID registers 14–20) after every music tick, with priority over
  the snapshot. Because the raster IRQ drives both, the music tempo stays
  locked to 50 Hz even while a full-screen menu redraw is in progress or the
  main loop is busy writing settings/high scores to disk. The IEC layer masks
  the raster IRQ around pulse-sensitive bit-banging and polling, lets it run
  at the static byte-ready boundary of sent bytes and at the end of every
  received byte (`irq_window()`), and makes long line polls interruptible
  after the first 256 polls so a drive-busy wait keeps a 50 Hz music cadence
  on both read and write paths. Settings edits are coalesced behind a dirty
  flag and driven as a non-blocking background job by `storage_tick()` after
  30 idle frames or on screen exit. The two long 1541 busy waits (~90 frames
  for the data-channel command and ~85 frames for the close unlisten) are
  polled once per main-loop frame through `iec_disk_atn_begin()` /
  `iec_disk_close_begin()` and `iec_data_ready()`, so the UI, input and 50 Hz
  music keep running; only the short open, data-byte and status transfers
  block for a few frames each. Edits made during a write queue one follow-up
  write, and a synchronous save/load drains any pending background job
  before touching the bus.

### 1.8 Development and testing workflow

Host C99 compiler → engine/UI-text unit tests (ASan/UBSan for the string
tests) and differential rules/AI tests; Oscar64 → PRG;
VICE (`x64sc`) headless with `-autostartprgmode 1 -warp -limitcycles N
-exitscreenshot` → scripted integration tests and screenshots; `c1541` creates
and inspects D64 images. The scripted test binary
(`tests/vice/script_main.c`) links against the real UI/engine and injects
logical actions at exact frame numbers; `SCRIPT_FREEZE=n` stops the main loop
after frame `n` so a late VICE screenshot is frame-exact. The scripted binary
and production `main.c` share the exact region/stack declarations, checked by
`tools/check_parity.py` in `make test` as well as `tools/check_map.py` on every
compiled map/assembly pair. Details in [TESTING.md](TESTING.md).

## 2. Source layout

```
src/
  main.c                 entry point, memory regions, banking setup, main loop
  game/                  portable C rules engine, session, view model and AI
                         (host-testable, no C64 headers)
    cards.h/.c           card model, deck, colour-alternating stable sort, shuffle
    text.h/.c            bounded UI string builder + card name formatting
    rules.h/.c           meld validation and organisation (sets, runs, jokers)
    engine.h/.c          GameState + all turn actions, scoring, CPU glue
    ai.h/.c              deterministic AI engine (complete melds, beam planner, swaps/lay-offs)
    input_codes.h        platform-neutral logical input codes (IN_*); included by c64/input.h
    colors.h             neutral 16-entry palette indices (COL_*); included by c64/gfx.h
    session.h/.c         SessionState: focus zones, selection, action bar, status
                         message, CPU pacing, command handlers, SFX/screen requests and
                         semantic change bits (chg/chg2); compiled unchanged into the
                         C64 PRG and the host harness/tests
    view.h/.c            pure display-content producers (card face with meld-only ghost
                         rule, hand/meld/pile views, banner, status, action labels,
                         result text, top-row content) shared by renderer and harness
  c64/                   platform layer
    random.c/.h          rng_next/rng_seed (SID noise/raster/timers)
    gfx.h/.c             VIC hires bitmap renderer, cells, boxes, sprites
    assets.h, assets_data.c  generated font, frames, pips, patterns (tools/art)
    cards_render.h/.c    card backs, hand cards, mini meld cards, title cards, frames
    input.h/.c           keyboard matrix + joystick port 2, logical actions
    sound.h/.c           SID SFX bank + exact BAL8TRO tick/reset/overlay layer
    music_blob.h/.c      generated relocated BAL8TRO player/data regions
    iec.h/.c             interrupt-friendly CBM IEC serial I/O for drive 8
    storage.h/.c         ZOLIKY.CFG / ZOLIKY.SAV sequential files via IEC
    ui.h, ui_internal.h  public UI API + shared screen state/module interfaces
    ui.c                 screen dispatcher, shared UI state/strings, overlay exit
    ui_art.c             shared screen art primitives (rules, highlights, sprites)
    ui_title.c           title screen and menu
    ui_game.c            thin C64 game adapter: input poll, sess_tick/sess_input/
                         sess_cpu_tick/sess_key, SFX and screen-request side effects,
                         chg->DIRTY mapping, timers, VICE test hooks
    ui_game_render.c     game HUD pixel layout, dirty scheduler and bounded redraws
    ui_help.c            help screen
    ui_menu.c            pause menu overlay
    ui_settings.c        settings overlay
    ui_hof.c             Hall of Fame screen
    ui_diag.c            input diagnostic screen
    ui_over.c            round-over screen
tests/
  host/test_engine.c     unit + integration + random-simulation tests (62)
  host/test_ui_text.c    ASan/UBSan bounded UI string + card name tests (4)
  host/test_session.c    ASan/UBSan session/view tests + change-bit oracle + key fuzz (12)
  host/session_harness.c host text harness: --script golden replay, --check, --play
  host/data/session_*.in/.txt session script fixtures and golden text screens
  host/diff_rules.c      differential rules/organisation test vs zoliky-95
  host/diff_ai.c         legality/baseline-dominance test over exported zoliky-95 results
  host/data/rules_cases.txt 1,500 exported meld validation/organisation cases
  host/ai_battle.c       fast full-game AI battle harness (invariants, difficulty matchups)
  host/data/ai_cases.txt 401-case AI baseline fixture (400 original + known-card regression)
  vice/script_main.c     scripted test binary (real sources + input injection)
  vice/build_script.sh   builds (and hash-caches) a scripted test PRG
  vice/run_shot.sh       one VICE screenshot run
  vice/x64sc_bg.sh       background VICE launcher (32x32 off-screen window)
  vice/run_scenarios.sh  scripted VICE suite (filter/slow-skip) + screenshots
tools/
  art/                   Python font/asset generator and mock-up renderers
  music/bal8tro_music.bin exact $B000-$BF50 BAL8TRO music image (by Jammer)
  music/gen_music.py     relocates it into src/c64/music_blob.c/.h
  check_map.py           memory-region/music-bound/dynamic-stack map checker
  check_parity.py        compares production/scripted regions, stack, sources and flags
  export_ai_cases.ts     exporter that produced the differential cases from zoliky-95
  export_rules_cases.ts  exporter for the differential rules/organisation fixture
  oscar64-src/           Oscar64 v1.32.273 source + built compiler
docs/                    this document and the other deliverables
```

Compared with the suggested structure in `prompt.md`, files are grouped by
responsibility: `cards.c` covers deck and combinations helpers, `engine.c`
covers game state, actions, undo eligibility/dispatch and scoring, `rules.c`
covers validation/organisation, `ai.c` is the AI, and the C64 layer splits
graphics (`gfx.c`, `cards_render.c`, `assets_data.c`), input, sound, storage
and UI. The UI is split into a small dispatcher/shared module (`ui.c`,
`ui_internal.h`), shared art (`ui_art.c`) and one module per screen
(`ui_title.c`, `ui_game.c` + `ui_game_render.c`, `ui_help.c`, `ui_menu.c`,
`ui_settings.c`, `ui_hof.c`, `ui_diag.c`, `ui_over.c`), with all bounded
string handling in `src/game/text.c`. The rules engine has no dependency on
C64 headers; the C64 layer has no game-rule logic beyond presentation and
input mapping.

The **session/view split** is what makes the interactive game host-testable.
`src/game/session.c` owns everything the player touches that is not pixels:
zone and hand/table/action focus, the selection bitmap, the status message
and its timer, the built action list, CPU turn pacing/flash state, the round
result summary, and every command handler behind a logical `IN_*` input. It
reports side effects as data (`sess.sfx` sound code, `sess.req` screen
request bits, `sess.chg`/`sess.chg2` change bits, hand repaint hints) instead
of calling C64 routines. `src/game/view.c` turns `SessionState` + `GameState`
into the text/card content the screen shows (hand cards and selection/focus,
meld cards with organized joker representations, pile cards, banner, status
line, action labels, result reasons, top-row values). `src/c64/ui_game.c` is
the thin adapter: it translates raw input into logical codes, pumps
`sess_tick()`/`sess_input()`/`sess_cpu_tick()`/`sess_key()`, maps the change
bits to the renderer's dirty flags, plays SFX, performs screen transitions,
and keeps the pacing timers and VICE test hooks. `src/c64/ui_game_render.c`
keeps only layout and pixel work and reads all content through `view_*`, so
the host harness (`tests/host/session_harness.c`) and tests
(`tests/host/test_session.c`) exercise the exact same session/view code as
the PRG.

## 3. Runtime architecture

### 3.1 Boot sequence (`main.c`)

1. `enter_kernal_ram_mode()`: `SEI`, `$01 = $35` (RAM under both ROMs visible
   + I/O), install the NMI/RESET vectors `$FFFA–$FFFD` pointing at a single
   `RTI` byte.
2. `music_boot_copy()`: copy the 1 024-byte `mus_boot` image from `$CC00` to
   `$0400–$07FF`, before `gfx_init()` clears the colour matrix that shares
   the `$CC00` range at load time.
3. `gfx_init()`: VIC bank 3, `$D018 = $38`, `$D011 = $3B`, `$D016 = $08`,
   border/background black, clear the bitmap and both sprite-pattern blocks
   (`$E000–$FFBF`) and the colour matrix, set all sprite pointers to the
   arrow block `$FD` and copy the arrow sprite to `$FF40`.
4. `sound_irq_init()`: install the RAM IRQ vector `$FFFE/$FFFF`
   (`music_irq_hw`) and the KERNAL-mode `$0314/$0315` vector
   (`music_irq_kernal`), disable CIA1 timer IRQs, enable the VIC raster IRQ
   at line 250 and `CLI`. `sound_frame()` now runs once per PAL frame in the
   IRQ; before `sound_init()` its state is zeroed so the tick is a no-op.
5. Seed RNG from SID noise, raster and CIA timer B; `rng_seed()`.
6. `storage_defaults()`; `storage_load_settings()` (IEC disk read in `$36`
   mode, returns to `$35`); apply sound flags.
7. `sound_init()` (critical section), `input_init()`, `storage_probe_save()`.
8. `ui_init()`: apply settings, start music, draw title.
9. `input_start_irq()`: enable fixed-cadence input sampling from the raster
   IRQ (`input_irq_active = 1`) after the title has been drawn.
10. Main loop:
    `gfx_wait_frame(); if (!ui_busy()) input_poll(); ui_frame(); storage_tick();`
    `storage_tick()` starts and advances the non-blocking settings-save job
    after 30 idle frames; screen exits and title/over actions call
    `storage_flush_settings()` to start it immediately. Long drive-ready waits
    are polled once per frame while the main loop keeps redrawing and polling
    input; synchronous save/load calls drain any pending settings job first.

### 3.2 UI state machine (`ui.c` + per-screen modules)

Screens: `SCR_TITLE`, `SCR_GAME`, `SCR_HELP`, `SCR_MENU` (pause),
`SCR_SETTINGS`, `SCR_HOF`, `SCR_DIAG`, `SCR_OVER`. `ui.c` is a small
dispatcher and owns only the shared UI state (`game`, `sbuf`, screen/return,
shared strings/messages, the temporary overlay message, disk status row and
`ui_leave_overlay()`); the screens live in their own modules:
`ui_title.c`, `ui_game.c` + `ui_game_render.c`, `ui_help.c`, `ui_menu.c`,
`ui_settings.c`, `ui_hof.c`, `ui_diag.c`, `ui_over.c`, with shared art in
`ui_art.c` and cross-module interfaces in `ui_internal.h`.
`ui_frame()` dispatches to each module's `ui_*_frame()`. Each module's
explicit `ui_enter_*()` entry init switches screen, resets its selection,
hides sprites where irrelevant, draws the static screen and calls
`input_flush()`. `ui_over.c` owns the round-over result fields (`over_won`,
`over_score`, `over_rounds`, `over_rank`); `handle_game_over()` fills them
before `ui_enter_over()` initializes the round-over screen (selection, music
stop, sprites, static draw and input flush). Storage status changes never
repaint a whole screen: `disk_status_row()` clears only the 38-column box
interior (columns 1–38, keeping the cyan border in columns 0 and 39 intact),
draws its status text and records `ui_status_seen`, while `ui_frame()` calls
`settings_draw_status()` / `over_draw_status()` for settings/round-over
status changes. Toggling SFX/music or entering the win screen therefore draws
once, and the saving-to-saved transition only refreshes the status row. The game module's
`ui_game_frame()` wraps the existing busy check
(`if (!(g_dirty|g_dirty2)) game_frame();` then one render step if still on
the game screen), preserving the bounded per-frame scheduler. Overlays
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

Layout constants at the top of `ui_game_render.c` mirror the reference mock-up:

* rows 0–2: top bar (title, difficulty, round; CPU card count + pips +
  `OPENED`/`NO MELDS YET`/`NOT OPENED`; banner: `YOUR TURN…` highlighted
  yellow or `CPU IS THINKING…`). Row 0 uses the compact padded glyph and
  the banner text has 1px top/bottom padding inside its bar;
* rows 3–15: table (packed 4-cell `STOCK` header over the 4×5 stock back at
  cols 0–3, no remaining deck count; discard top card at cols 5–8 under the
  `PILE` header; face-up Jolly Card at col 0 row 8 with no `JOLLY` label,
  peeking out from under the stock pile so the stock's bottom frame row
  covers the card's hidden top row; meld area at col 11 with 4×4-cell mini
  cards in up to three bands with paging `1/2` when needed, right-aligned
  `N MELDS`, felt pattern green or blue);
* row 16: action bar (`DRAW`, `TAKE PILE`, `JOLLY`, `MELD`, `DISCARD`,
  `UNDO`, `SORT`, `MENU`), enabled actions blue/white, focused action
  highlighted yellow, disabled grey; CPU turn only shows `MENU`; labels use
  the compact padded glyph so text has 1px top/bottom padding inside each
  button;
* row 17: status line – either the transient message (`g_msg`, `g_msgTimer`)
  or a context help text from `status_default()` (focused meld, round 1–2
  notice, jolly ready, opening progress `n/36 PTS`, selection hints, …), also
  using the compact padded glyph so `JOLLY HAND READY!` and
  other messages have 1px top padding;
* rows 18–24: hand of narrow 4×5-cell cards, pitch 3 columns for a normal
  hand of up to 13 cards (pitch 2 for 14–16 cards), so each overlapped card
  shows three columns — frame, rank/small suit and the tall centre suit pip —
  and the 13-card hand spans all 40 columns; focused/selected cards lift one
  row with a yellow outline and tab (the focused card stays yellow when
  selected; unselected focus uses cyan); sprite 0 arrow above the focused
  card. Zone focus is shown by the hand arrow and action-bar highlight; the
  table zone highlights only the focused meld's border, while the stock,
  discard pile and face-up Jolly Card keep their normal frames and are no
  longer navigation targets (use the action bar `DRAW`/`TAKE PILE`/`JOLLY`
  actions or the `D`/`P`/`J` hotkeys). Up from the hand enters the action bar;
  the next Up enters the table only when at least one meld exists (otherwise
  it stays on the action bar) and focuses the first meld. In the action phase
  with exactly one selected hand card, that Up calls `game_find_add_meld()`
  and focuses the first meld that can accept the card (respecting the
  opening/created-meld gate and combined-card validation), falling back to
  the first meld when none fits; Left/Right cycles melds only, Fire adds or
  swaps on the focused meld, and Down returns to the action bar. Undoing the
  last meld from the table zone falls back to the action bar. Table focus
  moves recolour only the old/new melds' visible border cells without
  touching card bitmaps or interiors. Selecting/deselecting the
  focused card calls `mark_hand_toggle()`: it rewrites only the 14 border
  colour-RAM bytes (white face with cyan/yellow outline) and the two yellow
  mark cells above the card, without touching the face bitmap or queueing a
  hand-band redraw. When focus wraps from the
  first card to the last or back, `mark_hand_focus()` schedules the new card's
  four-column range immediately and queues the old card in `g_handPendL`;
  `draw_hand_band_step()` paints the second disjoint range after the first
  (four frames total) instead of redrawing every column between the ends at
  two columns per frame (20 frames).

Rendering dirty flags (`g_dirty`/`g_dirty2`, 16 components, the session's
`chg`/`chg2` change bits) are drained by
`game_render_next()`, one bounded job per frame; `ui_busy()` blocks new game
input dispatch until the queue is empty while the raster IRQ continues
latching edges. The jobs wipe the full-screen table felt in 4-column strips
on full redraws, then draw stock, Jolly and hand cards first, followed by
headers, top row, CPU info, banner, discard, the meld region (two-half clear
plus per-card incremental draws), table focus, single-pass action bar,
2-column hand bands, direct-clear status line, incremental meld flash, meld
header and empty-table message. `D2_STOCK` and `D2_JOLLY` are prioritised
early; `draw_jolly()` refreshes the stock pile synchronously over the Jolly
Card's hidden top row. Hand/meld layout (`meld_posX`, `meld_bandOf`) is
precomputed for hit/selection/band display; `layout_melds()` clamps every
meld's packed width to `MELD_AREA_W` (29 cells), `card_draw_front()` rejects
columns past `clipR`, and `draw_meld_hdr()` appends `+` when any meld is
clipped, so a 14-card run (13 natural + joker, the longest valid run) keeps
its last card inside columns 37–39 instead of wrapping column 40 into the
next row. Table mini cards overlap at a 2-column pitch, so every non-final
card shows its left half (frame plus the rank/pip interior column). A ghost
joker (`rep != NO_REP`) therefore draws its represented rank in the
upper-left interior cell and its represented suit pip in the lower-left cell
(mirrored in the right cell when the joker is the final, fully visible card),
using the natural-card path in grey on a light-grey face. Plain jokers keep
the four-star mini face; previously a ghost joker drew the star glyph in the
visible lower-left cell and hid its actual suit pip in the covered right half,
so the star below the rank read as a diamond suit.

The round-over screen (`ui_over.c`) draws the blue framed result box and, on
a win only, sets up seven falling confetti pieces on hardware sprites 1–7:
`over_confetti_init()` writes a 4×4 block pattern to `$FF80` (block `$FE`),
sets sprite pointers/colours, places the pieces at X registers 48, 93, 138,
183, 228, 273, 318 (screen pixels 24–294 after the VIC's 24 px X offset, so
they span the full width), seeds each sprite Y near the top (46–94) and
enables sprites 1–7 (`$D015 = $FE`, `$D010 = $C0` for sprites 6–7's +256 X
MSB).
`over_confetti_step()` runs once per over-screen frame, advancing each
sprite's stored Y (kept in the unused `tm_msg` scratch) by alternating 1/2 px
per frame and wrapping from the bottom (`>= 250`) back to the top (`- 200`);
sprites are disabled on every other screen and on leaving the win screen.
Win/loss share the `CPU HAD`/`YOU HAD`, cards-left and score formatting paths
(`text_appi` prints the signed score), and both buttons use 14-cell
backgrounds cleared in one loop. Result rows use an even two-row rhythm:
row 8 cards-left line (light blue), row 10 score (yellow on a win, light red
on a loss, centred between the two blue lines), row 12 rounds/level (light
blue), row 14 high-score or result line, and row 16 the two choice buttons.

The human turn is driven by the platform-neutral session (`src/game/session.c`):
`sess_input(s, g, in_action)` receives one logical action (hotkeys `D`, `P`,
`M`, `X`, `J`, `U`, `S`, `H`, `Q`, `DEL`, fire, cursor keys, menu/help) and
`src/c64/ui_game.c` is only the adapter that polls `input_event()`, calls
`sess_tick()`/`sess_input()`/`sess_cpu_tick()`/`sess_key()`, plays the SFX code
returned in `sess.sfx`, performs the `sess.req` screen transition, and maps the
semantic change bits `sess.chg`/`sess.chg2` onto the renderer's `g_dirty`/
`g_dirty2` (`DIRTY_*`/`D2_*` are the same `CHG_*`/`CHG2_*` definitions).
Every content string the game screen shows (banner, status help, action
labels, result reasons, top-row text, card faces) is produced by
`src/game/view.c`, so the C64 renderer and the host text harness read the same
source; `view_card_face()` applies the ghost rule only at `PLACE_MELD`.
Actions call `do_draw`, `do_meld`, `do_add_to_meld`, `do_discard`, `do_jolly`,
`do_undo`, `do_sort` in the session, set the `sess.sfx` code and a status
message; `enter_table_zone()` uses
`game_find_add_meld()` to jump to the first meld that can take the single
selected card in the action phase; `do_sort()` uses
`sort_hand()`'s packed suit/rank key to put jokers first and order present
suits in alternating red/black blocks where possible (H-S-D-C normally,
H-C-D when spades are absent, S-H-C when diamonds are absent), ranks
ascending and equal cards stable. Invalid actions call
`res_text(r)` for a human-readable reason. Adding one natural card that takes
a table joker's represented place delegates to `game_attempt_joker_swap()`
(the human swap gate uses `game_is_opening_met()`, so it also works on the
opening turn once 36+ points and a pure run are on the table); the joker enters
hand and the yellow status reuses the shared `RES_ERR_MUST_MELD_JOKER` message
("MELD THE SWAPPED JOKER FIRST"). `do_add_to_meld` repaints the hand tail only
on an explicit swap and the full hand after other additions. Undo eligibility and dispatch are
engine-owned via `game_undo_kind()`/`game_undo()`: the UI no longer has a
`can_undo()` rule copy. `game_undo_kind()` classifies the turn
(`GAME_UNDO_DRAW`, `GAME_UNDO_JOLLY`, `GAME_UNDO_MELDS` or `GAME_UNDO_NONE`),
and `game_undo()` invokes the explicit inverse operation (`game_undo_draw()`,
`game_undo_jolly()` or `game_cancel_turn_melds()`) and returns 0 for nothing
to undo, the positive kind on success, or the negated `RES_ERR_*` code on
failure. The Jolly take keeps its card id in `bottom` and
`game_undo_jolly()` removes it by id (sorting is disabled during the Jolly
turn); failed draws at `MAX_HAND` return before popping or reshuffling; joker
swaps are bounded by `MAX_SWAPS` (4) and block draw/Jolly undo while pending;
and `game_cancel_turn_melds()` preflights hand capacity and returns
`RES_ERR_TABLE_FULL` instead of dropping cards; when it reverts an addition
it clears the remaining table cards' joker `rep` before `rules_organize()`, so
the meld is rebuilt from its remaining natural cards without a stale ghost
representation. `rules_organize()` itself always clears every run joker
representation and rebuilds it from the natural cards (using the high-first
ace-low orientation chosen by `rules_validate()` and the same one-joker-per-
end placement, so displayed values equal the validated points), so a set
reinterpreted as a run or an older stale ghost-joker face cannot survive
with the wrong suit or rank; high runs containing the Ace and low ranks stay
in 3..A order instead of being reordered ace-low. Set organization keeps a
joker's existing claim only when the rank matches and the suit is unique and
absent from the natural cards, otherwise it fills missing suits
deterministically; melds with more than four jokers are rejected; invalid
melds are returned untouched. Additions go through
`rules_validate_fixed()`, which treats every table joker with a known `rep` as
the card it represents (physical jokers still count for purity and the
four-joker cap). A combined addition is accepted only when pinned jokers stay
in place: single pinned joker, no new joker beside a pinned one, and combined
runs under 12 cards; otherwise the engine returns `RES_ERR_CANNOT_ADD` rather
than letting `rules_organize()` move a ghost joker. This blocks e.g. adding
`6` to `8,9,10,J` plus a ghost `Q` (wildcard validation would have produced
`6,7(joker),8,9,10,J`) while still allowing `7` or `6+7` and new jokers on
pure melds. Matching single-card swaps and the 3-card set completion exception
still work. (It does not undo swaps, so a discard-take card swapped onto the
table stays fulfilled.)

CPU turns are paced by `cpu_tick()` with `g_cpuState` 0 draw → 1 think →
2 discard → 3 wrap-up and `g_cpuTimer` delays; `g_cpuFlashTimer` flashes newly
placed melds. `cpu_tick()` (also in the session) holds `cpuState` 0 draw → 1 think →
2 discard → 3 wrap-up and `cpuTimer` delays; `cpuFlashTimer` flashes newly
placed melds. `do_discard()` accepts the single selected card, or falls back
to the focused hand card when nothing is selected, so `X` discards
immediately. `sess_game_over()` records the winner/score/rounds and sets the
`SESS_REQ_OVER` request together with the round-over summary (win flag, score,
rounds); the C64 adapter then updates the Hall of Fame (saving `ZOLIKY.CFG`
if ranked) and enters the round-over screen; the Hall of Fame columns are
aligned under `RANK SCORE LEVEL ROUNDS RESULT`. `sess_init()` resets the
session (and is called when a game is loaded; `SessionState` is never saved).

### 3.5 Rendering layer

`gfx.c` exposes cell-granular primitives (`gfx_cell`, `gfx_cell_zero`,
`gfx_bar`, `gfx_box`, `gfx_felt`, `gfx_text`, `gfx_text_center`,
`gfx_text_right`, sprite helpers). `gfx.h` includes `src/game/colors.h` for
the 16-entry `COL_*` palette indices, so the session and view modules speak
the same colour numbers without seeing C64 headers. `cards_render.c` draws a
card from a `ViewCard`/`CardFace` (`src/game/view.c`): the face decides
whether a joker is a plain star face or a grey ghost of its represented card,
and the ghost rule only applies at `PLACE_MELD` (hand, discard, pile and
title cards never draw a ghost). `card_draw_front()` covers full and mini
cards with direct cell blits (`card_put`), left-aligned corner rank/star
glyphs read from `font_glyphs` via `rank_glyph()`/`CH_STAR` (small corner pips
reuse `pip_small`) and `expand_nibble` for title-card/big-text scaling; the
old full-screen `gfx_clear()` was removed. Two details matter:

* **Cell addressing**: in hires bitmap mode the VIC fetches the 8 bytes of
  character cell `(col,row)` consecutively; cell address = `bitmap +
  ((row*40 + col) << 3)`, colour matrix index = `row*40 + col`. This is
  cell-major and differs from the linear layout some tools assume.
* **Charset mapping**: text bytes ≥ 32 map to glyph `ch-32`; control codes
  1–16 (`CH_TEN`, `CH_RARR`, `CH_HEART`, `CH_DIAM`, `CH_SPADE`, `CH_CLUB`,
  `CH_STAR`, `CH_CHECK`, `CH_DOT`, …) map to glyph `ch+63`, allowing card
  suits and custom icons to be embedded in ordinary C strings.

`tools/art/gen_assets.py` deterministically regenerates `assets_data.c`
(80 glyphs, the packed `stock_hdr_cells` strip, corner rank/star cells,
full-card centre and bottom pips, title pips, frame cells, title corner
cells, felt pattern, back lattice) from the same Python font/tile definitions
used to render the reference mock-ups.

### 3.6 Sound (`sound.c`, `music_blob.c`)

The music is the **actual BAL8TRO soundtrack by Jammer**, extracted verbatim
from `bal8tro.prg $B000–$BF50` (3 921 B; `tools/music/bal8tro_music.bin`).
`tools/music/gen_music.py` relocates the original 6502 player code, tables,
song/pattern data and writable state unchanged (only absolute operands and
internal pointers are patched) into three runtime regions:

* `$0400–$07FF` – 109 B writable state + tables, sequences, order streams and
  patterns 0–3,9; boot-copied from `mus_boot` at `$CC00–$CFFF` by
  `music_boot_copy()` before `gfx_init()`;
* `$BA00–$BFFF` (`mus_r1`) – relocated player code, constants, frequency table
  and patterns 4–8,11 (the code keeps the original low byte `$00` so handler
  low-byte table entries stay valid);
* `$C622–$CBFF` (`mus_r2`) – patterns 10,12–45 plus the state-init pairs and
  the 12 self-modified code reset operands used by `music_reset_player()`.

The player is a 25-register SID snapshot engine: its tick writes all 25 SID
registers `$D400–$D418` from a state shadow, driving three voices with fast
pulse arpeggios/chords, a chromatic rising lead, filtered sweeps and noise
percussion. It ticks once per PAL frame (`music_tick()` saves/restores
`$FE/$FF`, the only zero-page bytes the player uses, and A/X/Y because the
tick can interrupt disk I/O). `sound_init()` resets SID and the player;
`music_start()` resets the initial state/self-modified code and starts only if
`snd_music_on`; `music_stop()` silences music voices, filter and volume
(`resfilt=0`, `ffreq=0`, `fmodevol=0x0F`) while preserving an active SFX.
The IEC byte sender (`iec_writeb()`) waits for the listener's DATA release and
then holds the bus for `delay(15)` before clocking the eight data bits; this
settle gap keeps the cycle-exact 1541 handshake deterministic after code
timing shifts (including large `ZOLIKY.SAV` writes). The DATA bit itself is
written branchlessly so 0 and 1 bits take identical cycles (an if/else saved
one cycle on 1-bits and broke the 1541 ACK for byte patterns such as `0x64`),
and `iec_writeb()` is 64-byte aligned with `#pragma align` so its bit-loop
branch never crosses a 6502 page boundary (which would add one cycle per
taken iteration and shift the serial bit clock). `wait_line_t()` is likewise
64-byte aligned and padded to a full 64-byte block (three NOPs on the timeout
exit) so its delay/SEI poll loop also stays inside one 6502 page; the map
checker enforces both placements on every build. The EOI handshake
(`iec_eoib()`) polls the listener ACK directly with `data_check()` instead of
waiting a fixed 40 delay units first, so VIC badline/raster-IRQ phase changes
cannot shift the sampling window and miss a short 1541 ACK. `ui_enter_title()` calls `music_start()`, so returning to the title after the
round-over screen (which calls `music_stop()`) or from the pause menu
restarts the theme when MUSIC is ON and stays silent when it is OFF. MUSIC
OFF/ON in Settings therefore yields clean silence and a clean restart; the
track loops seamlessly (verified loop period 5 880 frames ≈ 117.31 s).

SFX are a ten-entry bank (select, move, deal, draw, discard, meld, invalid,
jolly, win, lose) with attack/decay/sustain/release envelopes and optional
pitch slides. Because BAL8TRO uses all three SID voices, `sound_frame()` ticks
the music snapshot first and then overlays any active SFX on SID voice 3
(zero-based `sid.voices[2]`, registers 14–20), restoring its PWM, ADSR and
gate/frequency every frame. Music snapshot writes cannot clobber an active
SFX or leave the voice stuck; when the SFX ends its release is left on the
voice and the next music snapshot resumes voice 3. SFX and music can be
disabled independently in Settings; both persist in `ZOLIKY.CFG`.

`music_irq_tick()` (compiled as an Oscar64 `__interrupt` function) calls
`sound_frame()` and then `input_irq_sample()` from the 50 Hz VIC raster IRQ
at line 250. Two small assembly
wrappers enter it: `music_irq_hw` (RAM vector at `$FFFE`, used in `$35` mode;
saves A/X/Y, clears `$D019` bit 0 and ends in `RTI`) and `music_irq_kernal`
(`$0314` target while the KERNAL ROM is visible in `$36` mode; clears
`$D019`, calls the tick and jumps to `$EA81` to restore the KERNAL-saved
registers and `RTI`). CIA1 timer IRQs are disabled so this is the only IRQ
source. Public sound state mutators (`sfx_play`, `music_start`, `music_stop`,
`sound_init`) wrap their updates in short `SEI`/`CLI` critical sections. This
keeps the music tempo locked to 50 Hz while menus redraw, the AI runs, or
disk I/O is in progress.

### 3.7 Storage (`storage.c`, `iec.c`)

`storage.c` uses standard CBM DOS sequential files `@0:ZOLIKY.CFG,P,W/R` and
`@0:ZOLIKY.SAV,P,W/R` on device 8 via the custom interrupt-aware IEC layer in
`src/c64/iec.c`. `kernal_enter()` (`$01=$36`, `CLI`) and
`kernal_leave()` (`$01=$35`) still select the KERNAL-mapped bank for I/O, so
the KERNAL ROM IRQ entry jumps through `$0314` to `music_irq_kernal` and the
50 Hz music tick keeps running in `$36` mode. The transfers themselves go
through `src/c64/iec.c`, an IEC bit-bang layer derived from the Oscar64
iecbus protocol: it drives CIA2 port A bits 3–5 (ATN/CLK/DATA outputs) and
reads bits 6–7, preserving VIC bank bits 0–1, and implements
LISTEN/TALK/OPEN/CLOSE, the pending-byte/EOI handshake and status bits with
the standard CBM DOS command sequences.

Why not the stock KERNAL `krnio_*` file calls? KERNAL IEC routines hold
`SEI` across their long waits for the drive (a `ZOLIKY.CFG` write takes
~3.6 M cycles ≈ 185 frames on an emulated 1541, with most of that spent in
masked drive wait loops), freezing the raster music IRQ. `iec.c` instead
masks interrupts around the pulse-sensitive bit-bang, ACK checks and data-line
polling, yields a pending raster IRQ at the static byte-ready boundary of a
sent byte and at the end of each received byte (`irq_window()`), and makes
long line polls interruptible after the first 256 polls (the short OPEN ATN
acknowledge uses the fully-masked `wait_line_ack()` so `wait_line_t()`'s
long-wait timing stays unchanged). Every IEC wait is bounded: the initial OPEN ATN acknowledge
uses a short `ATN_ACK_TRIES` timeout (~25 ms) so an absent drive fails fast
at boot (other ATN frames allow a busy drive the full line wait), line waits
use a bounded poll count, and `iec_read()`'s per-bit clock loops
time out after `IEC_BIT_TRIES` (250) iterations. Any timeout or protocol
error calls `iec_init()` to reset the ATN/CLK/DATA lines to idle before
returning. `iec_disk_close()` returns a bool; successful writes additionally
call `iec_disk_status_ok()`, which TALKs channel 15, reads the first two DOS
status bytes and requires `00` (then UNTALKs; any error resets the bus).
The protocol remains compatible with any device 8 (1541, SD2IEC, Ultimate
virtual drives, VICE) and writes the same files; the stock KERNAL is still
used for the initial PRG/D64 LOAD at boot.

Both files begin with a magic/version header; the save adds length and a
rotating 16-bit checksum over the `GameState` bytes. Loads of the save are
staged in the AI scratch area; only after the header, checksum and full
`game_state_valid()` semantic validation pass is the staged state copied over
`game` by `game_state_restore()`. A corrupted or semantically invalid save
never touches the live game. Card-presence fields accept `NO_CARD` (0xFF) or
card ids 0–107 via wrap-safe range tests (out-of-range 108–254 is rejected),
matching the host tests on the C64 build.
Settings (33 bytes) are coalesced behind a dirty flag: `storage_settings_touch()`
raises it and sets `STOR_SAVING`, `storage_tick()` drives a non-blocking
settings-save job after 30 idle frames, and `storage_flush_settings()` starts
the job immediately on screen exit/game start; `handle_game_over()` marks the
high-score dirty flag only after deciding the rank, so the round-over screen
is drawn before the write. The job splits the IEC handshake so the two long
1541 busy waits are polled once per main-loop frame (`iec_disk_atn_begin()`/
`iec_data_ready()` for the data channel and `iec_disk_close_begin()`/
`iec_data_ready()` for the final unlisten); the short open, data-byte,
unlisten and status checks still run synchronously. This keeps the UI and 50 Hz
music responsive while rapid edits coalesce into one transfer, with one
follow-up job if settings change mid-write; `storage_save_game()` and
`storage_load_game()` drain a pending job before using the IEC bus. Status
`STOR_FAILED` is surfaced as `SAVE FAILED - CHECK DRIVE 8!` on the settings
screen and as a message/status row on title/menu/game/round-over, so a failed
write never looks accepted; `STOR_SAVING`/`STOR_SAVED` transitions update only
the status row, avoiding full-screen flashes. The save
file is written from the pause menu (`SAVE GAME`) and offered through
`CONTINUE` on the title and `LOAD GAME` in the pause menu when present. The
files live on the D64 mounted as drive 8; the launcher and `make run` attach
`build/zoliky64.d64` (and `make d64` preserves existing CFG/SAV files when
rebuilding it), so high scores and settings survive emulator restarts.

### 3.8 AI engine (`src/game/ai.c`)

* **Candidate generation** precomputes rank/suit attributes once and
  enumerates every valid 3–5-card meld in the hand: sets (1–4 natural cards
  with distinct suits plus 0–3 jokers), natural runs including duplicate-rank
  and duplicate-suit copy choices, ace-low intervals, joker gaps and joker end
  extensions. Each candidate is a 13-bit card mask plus one byte
  `(points << 1) | pureRun`; the pure bit is tracked only while unopened.
  Disjoint masks are combined with `+` (see 1.1). Candidate generation fills
  at most the difficulty cap (64/160/392) and charges 4 work units per emitted
  candidate.
* **Beam planner** (`solve_melds()`): instead of the old 13-bit exact DP with
  a 512-entry memo (removed), it keeps `AI_BEAM_WIDTH=16` partial packings
  (`mask`, up to four selected meld masks, `(cards << 8) | points` and a pure
  flag) in three small state arrays. Each candidate merges existing states
  with states that add it, keeping the top 16 deduplicated masks by score.
  For unopened hands, pure-run candidates run first; impure states are
  dropped afterwards and the final state must contain a pure run with at
  least 36 points. A normal Hard hand averages ~300 work units; the 4-joker
  rich hook still trips the 3,200-unit budget, leaving a legal fallback.
  `ai_work_used`, `ai_budget_hits` and `ai_cand_limit` report usage per turn.
* **Full Hard turn pipeline**:
  * `ai_cpu_draw_choice()` evaluates the Jolly Hand (only when taking the
    bottom card yields a complete 12-card-win plan) and a useful top discard
    (only when the plan genuinely uses that card); Easy/Normal keep the old
    joker-only discard rule;
  * `ai_cpu_move()` trials legal single joker swaps on table sets/runs by
    substituting the natural card into the table meld and putting the joker
    into a trial hand; the acquired joker must be used by the plan and a swap
    is accepted only when it improves the plan score;
  * after melds, `plan_layoffs()` greedily adds leftover cards to table or
    newly created melds until a fixed point, validating each addition with
    `rules_validate_fixed()`. `decode_candidate()` organizes planned melds so
    jokers carry their represented card codes; `can_add_to_meld()` rejects a
    card matching a joker's represented card, allows at most one lay-off onto
    any meld containing a joker, and rejects any lay-off that would move a
    pinned table joker, so lay-offs cannot trigger an implicit joker
    replacement with a same-turn obligation (Hard AI swaps stay in the
    explicit swap planner). While unopened it protects the pure-run opening and
    refuses additions to new melds that would reduce points or lose purity,
    and all candidate/table layouts respect the table slot limit;
  * `must_id`/`must_joker` checks enforce the discard-take and swapped-joker
    obligations before discarding. Rounds 1–2 skip meld planning but use the
    same heuristic to choose a discard instead of the old random fallback;
  * `pick_discard()` scores the remaining hand with suit rank-presence masks
    (adjacent/gap run potential and ace-low edges), same-rank distinct-suit
    set potential, duplicate-card penalties, visible dead-card bitsets from
    table + discard piles, Hard-only table-fit and observed-card defense, and
    a static value penalty. Easy keeps random natural discards. The old
    52-byte per-card fits cache is replaced by a 13-entry per-hand-index cache
    (`ai_ram.fit`) evaluated with the same lay-off validation path.
* **Difficulty**: Easy — one meld, no swaps, random discard, no draw
  pickups/Jolly/lay-offs, cap 64. Normal — deterministic base discard,
  normal melds, 50% swap skip via `rng_next()`, no draw pickups/Jolly/
  lay-offs, cap 160. Hard — full pipeline above, cap 392.
* **Memory/layout**: `ai_ram` is now ~2 KB (`mask[392]` + `meta[392]` + three
  16-state beams + scratch hand/override/discard bitsets + scratch `AiMove`)
  and lives in the `bss_ai` region under the BASIC ROM together with the
  relocated UI/config/input/storage state. Because the new engine's code would
  not fit the `main` region, the hot AI helpers and `ai_cpu_move` support
  functions are placed in an `ai_code` section inside the same `$A51B–$BA00`
  region after `bss_ai` (`ai_code` occupies `$AE11–$B9C9`, leaving 55 B free
  before `mus_r1`; the UI `action_recolor()` and `diag_draw_joy()` helpers share the
  section; `dead_code()` and `pos_pts()` live in `main`; `$A000–$BFFF` is RAM
  in both `$35` and `$36`). `ai_scratch()` still returns the start of `ai_ram` for save
  staging; the code section is after all BSS and never overwritten by the
  loader. `check_map.py` includes `ai_code` code objects in its
  call-graph/stack analysis, validates the section inside the `bss_ai`
  region, and checks the IEC timing placement; production `main` code+data is
  38 980 B (code 37 086 B, data 1 894 B, empty BSS) after the 173 B
  `iec_code` block at `$0880–$092D`, with 240 B free before the
  stack at `$A261`; dynamic STACK usable is 236 B (worst path 0 B, margin
  236 B), PRG 51 201 B. The tightest scripted build `38_meld_focus_redraw` uses
  37 163 B code + 1 894 B data ending at `$A1BE` with 163 B free and 286 B
  dynamic STACK usable (`22_read_wedge` ends at `$A1AD` with 180 B free and
  234 B usable).
* **Verification**: `make core-test` runs the fastest C-only checks (62 engine
  tests plus 6 exhaustive/property core tests covering every valid run/set,
  one-card transitions, stale joker reps, pinned-joker expansion rules, the
  reported shifted-add regression and >4-joker rejection, 224 441 assertions
  / 133 738 organiser calls in <1 s under ASan/UBSan); `make test` runs 62 engine tests (including complete
  generation, lay-offs, discard pickup, Jolly, swap obligations, the table
  focus-jump target scan and alternating-colour hand sorting), a 401-case
  legality/baseline-dominance
  check over the original zoliky-95 AI positions (0 legal/card/opening
  regressions, 213 cases play more cards), and a 200-game `ai_battle` smoke
  test. `make ai-battle BATTLE_GAMES=N` runs the full-game battle harness;
  10,000 Hard-vs-Hard games passed with 0 stalls, 0 invariant/engine errors,
  average 10.0 rounds; Hard beat Normal 718–282 and Easy 943–57.
## 4. Deliberate limitations and possible extensions

* One human vs one CPU opponent labelled CPU (zoliky-95 scope); the rules
  engine has fixed opening/round values rather than a rule-editor UI, because
  the full feature set fills the 64 KB address space (see [RULES.md](RULES.md)
  for every constant to change for house rules).
* No bitmap double buffer; motion is done with bounded per-frame scheduler
  jobs or hardware sprites: the new-game full-screen felt slide/deal reveal,
  card lift/highlight, meld flash, the sprite arrow and the win-screen
  falling confetti (sprites 1–7).
* No floppy fast-loader: runtime disk I/O uses the standard CBM IEC bit-bang
  protocol in `iec.c` (slower or comparable to stock KERNAL; bounded line/bit
  timeouts, interruptible long line waits and byte-boundary `irq_window()`
  keep the 50 Hz music IRQ alive through reads and writes). Settings writes
  are coalesced and run as a background job at idle/screen exits, so a burst
  of menu changes causes one transfer while the UI stays responsive; only the
  short open/write/status chunks pause the main loop.
  It works with any device 8 (1541, SD2IEC, Ultimate virtual drives, VICE);
  the stock KERNAL is only used for the initial PRG/D64 LOAD at boot.
* Ultimate hardware features (REU, turbo, stereo SID) are intentionally not
  used so the same PRG runs on an unmodified C64.
