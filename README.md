# Žolíky/64 — Czech Rummy for the Commodore 64 & C64 Ultimate

A complete, native C64 card game: Czech Rummy (*Žolíky*) played against the
computer opponent (**CPU**) on a green or blue card table, in the style of
late-1980s C64 games. Written in C with [Oscar64](https://github.com/drmortalwombat/oscar64),
running on any PAL Commodore 64 (64 KB, VIC-II hires bitmap, SID, CIA) — and
therefore on the Commodore 64 Ultimate as well, without using any
Ultimate-specific hardware or APIs.

![Title screen](docs/screenshots/01_title.png)

![Gameplay — human turn at the card table](docs/screenshots/02_human_turn.png)

## What is in the game

* **Faithful zoliky-95 rules** (ported from the sibling web project): 2 decks
  + 4 jokers = 108 cards, 13/12 cards, Joker hunt, face-up Jolly Card, rounds
  1–2 without melding, opening with 36+ points **and** a pure run, runs and
  sets, adding to melds (including returning a table joker to hand when the
  added card takes its represented place), joker swaps, the Jolly Hand, undo,
  going out, ±cards scoring and a 5-entry Hall of Fame.
* **Strong hard AI engine** with Easy / Normal / Hard personalities: complete
  set/run generation (ace-low, duplicate cards, joker gaps/ends, multi-joker
  sets), a bounded beam planner (width 16, 3,200-unit work budget and legal
  partial-plan fallback), useful discard pickups, Jolly Hand wins, joker-swap
  planning that melds the acquired joker, lay-offs onto table melds (with
  opening protection) and an improved discard heuristic. A fast host battle
  suite (`make ai-battle`) plays full games through the real engine; 10,000
  seeded Hard-vs-Hard games were clean (0 stalls, 0 invariant/engine errors,
  avg 10.0 rounds), and Hard beat Normal 718–282 and Easy 943–57. The 401-case
  zoliky-95 fixture now checks legality and baseline dominance (0 legal, card
  or opening regressions; 213 cases play more cards). Rules validation and
  meld organisation are still checked against the TypeScript engine on 1,500
  exported cases (0 mismatches; 20 stale-joker or non-canonical multi-joker
  placement expectations were intentionally corrected to the canonical C
  organiser output after the organiser stopped preserving stale ghost ranks,
  validates set joker ranks/suits, follows the high-first ace orientation
  from validation and places end jokers on opposite ends like validation).
* **Hires bitmap card table** (320×200, 2 colours per cell): custom 80-glyph
  font, card backs, narrow 4×5-cell full cards with full-width centre suit
  pips, 4×4-cell meld cards, rounded title cards, pips and suit symbols,
  compact 4-cell `STOCK` header, Jolly Card peeking from under the stock pile,
  framed selection/highlight with instant outline/mark recolour (hand
  selection and table meld borders update without card-face repaint flash),
  top-bar `ROUND N` counter repainting as the CPU advances the round,
  meld organisation that recomputes joker faces from natural cards (no stale
  ghost ranks after a set/run reinterpretation), meld-only table navigation
  that jumps to the first meld accepting a single selected card when
  navigating up (stock/pile/Jolly stay on the action bar and D/P/J hotkeys),
  felt dither, a horizontal felt slide-in/deal animation
  when a new game starts and animated hardware-sprite confetti
  falling top-to-bottom across the full win screen, hardware sprite arrow over
  the focused card, separate title, help,
  pause, settings, Hall of Fame, input-test and round-over screens.
* **SID sound**: the exact BAL8TRO soundtrack by Jammer ported intact as a
  25-register, three-voice SID snapshot player (fast pulse arpeggios/chords,
  chromatic lead, filter sweeps and noise percussion, seamless loop) plus ten
  sound effects overlaid on voice 3 with priority; SFX and music can be
  switched off independently and MUSIC OFF/ON silences/restarts cleanly.
* **Persistence on drive 8**: `ZOLIKY.CFG` (difficulty, sound/music, table
  colour, high scores) and `ZOLIKY.SAV` (full game state with header +
  checksum, validated in scratch memory before replacing the live game;
  loadable via `CONTINUE` / `LOAD GAME`).
* **Keyboard + joystick**: full keyboard control with hotkeys and a complete
  standard DB9 joystick/gamepad mapping on port 2; an on-screen input
  diagnostic. (An Xbox dongle plugged straight into the C64 Ultimate's USB
  port is **not** visible to C64 software — see
  [docs/CONTROLLER_COMPATIBILITY.md](docs/CONTROLLER_COMPATIBILITY.md).)

| Table (human turn) | CPU meld on the table |
|---|---|
| ![Human turn](docs/screenshots/02_human_turn.png) | ![Meld](docs/screenshots/11_meld_open.png) |
| Opening melds placed | Joker swapped out |
| ![Meld add](docs/screenshots/12_meld_add.png) | ![Joker swap](docs/screenshots/13_meld_swap.png) |

## Running it

### Quick start (macOS / Linux)

```sh
./zoliky64.sh
```

The launcher works from any directory, builds `build/zoliky64.prg` with
`make` if it is missing, creates the D64 with `c1541` when available, finds
VICE (`x64sc`) on `PATH` or in `/Applications/VICE*/bin`, and boots the game
with the disk attached on drive 8 (so `ZOLIKY.CFG` / `ZOLIKY.SAV` persist).
Set `X64SC=/path/to/x64sc` to choose a specific emulator binary; extra
arguments are passed to VICE.

### VICE manually

```sh
make d64                    # build build/zoliky64.d64 (preserves existing saves)
make run                    # builds, creates the D64 if needed, attaches it on drive 8
# or, from the repository root:
x64sc -autostartprgmode 1 -autostart build/zoliky64.prg -8 build/zoliky64.d64
```

High scores, settings and saved games are written to `ZOLIKY.CFG` /
`ZOLIKY.SAV` inside the disk image attached on **drive 8**
(`build/zoliky64.d64` when using `./zoliky64.sh` or `make run`). Settings
changes are coalesced and saved by a non-blocking background job at
idle/screen exit (the UI, input and music keep running during the long drive
waits); every IEC bus wait is bounded, and failed writes report
`SAVE FAILED - CHECK DRIVE 8!` instead of looking accepted. If you start the bare PRG without a disk image on drive
8, the game still runs, but those files cannot be written and scores/settings
disappear when VICE exits.

### Real C64 / C64 Ultimate

* Copy `build/zoliky64.prg` (or the D64 `build/zoliky64.d64`) to a USB stick
  or mounted drive, then `LOAD"ZOLIKY64.PRG",8,1` (`LOAD"ZOLIKY64",8,1` from
  the D64) and `RUN`. The program starts with a BASIC `SYS` stub.
* The D64 also has room for `ZOLIKY.CFG` and `ZOLIKY.SAV` written by the game
  on drive 8. Without a drive the game still runs; settings and saves are just
  not persisted.
* PAL 50 Hz is assumed for pacing (runs at NTSC speed too, just faster).

## Controls

| Action | Keyboard | Joystick port 2 |
|---|---|---|
| Move focus / navigate | Cursor keys (SHIFT = up / left) | Stick directions |
| Select / confirm / activate | `SPACE` or `RETURN` | Fire |
| Cancel / deselect / back | `DEL` | — (keyboard) |
| Draw from stock | `D` | Action bar → `DRAW` + Fire |
| Take top discard | `P` | Action bar → `TAKE PILE` + Fire |
| Add to meld | Table meld + Fire | Table meld + Fire |
| Meld selected cards | `M` | Action bar → `MELD` + Fire |
| Discard focused/selected card | `X` | Action bar → `DISCARD` + Fire |
| Take Jolly Card | `J` | Action bar → `JOLLY` + Fire |
| Undo draw / take back melds | `U` | Action bar → `UNDO` |
| Sort hand | `S` | Action bar → `SORT` |
| Help / rules | `H` or `F1` | — |
| Pause menu | `RUN/STOP` or `Q` | Action bar → `MENU` |

Game keys: in the hand zone Left/Right moves the arrow (wrapping from the
first card to the last and back), Fire selects cards (they lift and turn
yellow; a selected focused card keeps its yellow outline), Up enters the
action bar, and Up again focuses the table melds when at least one meld is
on the table (with no melds it stays on the action bar). Down from the table
returns to the action bar and again to the hand. `X` immediately discards the
single selected card, or the focused hand card when nothing is selected. Table
navigation is meld-only: Left/Right cycles the melds and Fire adds/swaps on
the focused meld; the stock, discard pile and Jolly Card keep their normal
frames and are used through the action bar (`DRAW`, `TAKE PILE`, `JOLLY`) or
the `D`/`P`/`J` shortcuts. In the action phase with exactly one selected card,
Up from the action bar jumps straight to the first meld that can take it (or
stays on the first meld when none fits). `S` sorts jokers first, then suits in alternating
red/black colour order (hearts, spades, diamonds, clubs when all four are
present; the remaining suits still alternate where possible, e.g. H-D-C
becomes H-C-D and H-S-C becomes S-H-C), with ranks ascending inside each
suit. See
[docs/CONTROLLER_MAPPING.md](docs/CONTROLLER_MAPPING.md) for the
screen-by-screen map and the Xbox-vs-DB9 discussion.

## Building

Requirements: a C99 host compiler, Python 3 (map/stack checker and art
generator), and Oscar64 **v1.32.273**. This workspace keeps a built checkout at
`tools/oscar64-src/bin/oscar64` (third-party upstream source at tag
`v1.32.273`, built with CMake and excluded from git via `.gitignore`); the
Makefile uses it automatically when present, otherwise it falls back to
`oscar64` on `PATH` or `OSCAR64=/path/to/oscar64`.

```sh
make            # build build/zoliky64.prg; runs tools/check_map.py on the map/asm
make check-map  # re-check production regions, music bounds and stack margin
make check-parity # verify production/scripted region, stack, source and flag parity
make d64        # create build/zoliky64.d64 (needs VICE's c1541)
make core-test  # fastest host-C core checks (62 engine + 6 ASan property tests; <1 s, no UI/VICE)
make test       # map/parity + 62 engine + 6 core property + 4 ASan UI text + rules (1,500) + AI baseline (401) + 200-game battle
make ai-battle  # fast host AI battle suite; BATTLE_GAMES=10000 make ai-battle for a long run
make vice-test  # 61 scripted VICE integration checks (x64sc + c1541)
make vice-test VICE_FILTER=02_human_turn   # run matching scenario id(s) only
SKIP_SLOW=1 make vice-test                 # skip >50M-cycle scenarios
make shots      # generate build/shots/*.png screenshots
# vice-test/shots launch VICE in the background (background-only app on macOS,
# xvfb-run on Linux) and never take focus from the desktop
make assets     # regenerate src/c64/assets_data.c from tools/art/gen_assets.py
make clean
```

The scripted VICE PRGs are cached in `build/vice/*.prg.key` and keyed on the
game sources/headers, `script_main.c`, scenario step/freeze/seed and
`SCRIPT_DEFS`; unchanged re-runs skip all rebuilds. A single scenario can also
be run directly as `tests/vice/run_scenarios.sh test 02_human_turn` (names
match as substrings or shell globs; `SKIP_SLOW=1` skips the D64 boot and other
>50M-cycle scenarios). For faster iteration `X64SC=x64` selects the
non-cycle-exact `x64` emulator, though frame-exact freezes may shift — the
scripted screenshot checks only assert a non-blank size. Do not disable True
Drive Emulation: the game bit-bangs IEC with its own routines, so the
save/settings tests need the emulated 1541.

Build notes: `-Os -Oo` is required to fit the 64 KB memory map; `-O2` is too
large and `-O2 -Oo` hits a compiler assertion in v1.32.273. The PRG is
51,201 B (`$0801–$CFFF`) because it also carries the 1 KB boot music image at
`$CC00–$CFFF`, copied to `$0400` before the colour matrix is cleared.
`tools/art/` contains the Python font/asset generators and mock-up renderers
used to design the screens and cards; `tools/art/gen_assets.py` output is
byte-identical to the committed `src/c64/assets_data.c`. `tools/music/`
contains the verbatim `$B000–$BF50` BAL8TRO image (music by Jammer) and
`gen_music.py` that relocates it into `src/c64/music_blob.c/.h`.

## Changesets

Every commit carries a changeset file in `.changeset/` (Changesets-style
frontmatter, bumping the `zoliky64` package) and records it in
[CHANGELOG.md](CHANGELOG.md). See
[.changeset/README.md](.changeset/README.md) for the file format.

## Repository layout

```
.changeset/             changeset carried by each commit (Changesets format)
CHANGELOG.md            changelog recorded from the changesets
zoliky64.sh             launcher: build if needed + start VICE (macOS/Linux)
src/main.c              memory regions, banking, main loop
src/game/               portable rules engine + AI + text helpers (also compiled on the host)
  cards.[ch]            card model, deck, shuffle, sort
  text.[ch]             bounded 48-byte UI string builder, copy/truncate helpers + card name formatting
  rules.[ch]            set/run validation and organisation
  engine.[ch]           GameState, turn actions, scoring, CPU glue
  ai.[ch]               Hard AI engine (complete meld generator, beam planner, swaps/lay-offs)
src/c64/                C64 platform layer
  gfx.[ch]              hires bitmap renderer, sprites, cells, boxes, text
  cards_render.[ch]     procedural card faces, backs, mini cards, frames
  assets.h assets_data.c generated font/pips/frames/patterns
  input.[ch]            keyboard matrix + joystick port 2, logical actions
  sound.[ch]            SID sound effects + exact BAL8TRO music tick/reset/overlay
  music_blob.[ch]       generated relocated BAL8TRO player/data regions
  iec.[ch]              interrupt-friendly CBM IEC serial I/O for drive 8
  storage.[ch]          ZOLIKY.CFG / ZOLIKY.SAV via standard CBM DOS files
  ui.[ch], ui_internal.h  screen dispatcher, shared UI state/strings/helpers
  ui_art.c              shared screen art primitives (rules, highlights, sprites)
  ui_title.c            title screen and menu
  ui_game.c             game flow, human actions, engine undo wiring, CPU pacing
  ui_game_render.c      game screen layout, dirty scheduler and bounded redraws
  ui_help.c             help screen
  ui_menu.c             pause menu overlay
  ui_settings.c         settings overlay
  ui_hof.c              Hall of Fame screen
  ui_diag.c             input diagnostic screen
  ui_over.c             round-over screen
  random.[ch]           platform RNG
tests/host/             test_engine.c, test_ui_text.c, diff_rules.c, diff_ai.c, ai_battle.c, data/*.txt
tests/vice/             scripted VICE test binary and runner scripts
tools/art/              Python font/asset generator + mock-ups
tools/music/            BAL8TRO extract (by Jammer) + relocation generator
tools/check_map.py      memory-region/music-bound/dynamic-stack map checker
tools/check_parity.py   production/scripted region + stack + source/flag parity check
tools/export_ai_cases.ts     zoliky-95 → C AI baseline fixture exporter (dominance/legality)
tools/export_rules_cases.ts  zoliky-95 → C rules/meld fixture exporter
tools/oscar64-src/      bundled Oscar64 v1.32.273
docs/                   documentation deliverables
prompt.md               original brief
```

## Documentation

* [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — technical architecture and
  feasibility assessment (compiler, graphics mode, memory budget, input, game
  state, performance, workflow)
* [docs/MEMORY.md](docs/MEMORY.md) — final memory map, VIC layout, banking,
  Oscar64 regions/sections
* [docs/RULES.md](docs/RULES.md) — rules as implemented and every parameter
  to change for house rules
* [docs/CONTROLLER_COMPATIBILITY.md](docs/CONTROLLER_COMPATIBILITY.md) —
  C64 Ultimate USB/Xbox dongle investigation and practical alternatives
* [docs/CONTROLLER_MAPPING.md](docs/CONTROLLER_MAPPING.md) — controller and
  keyboard mapping, repeat/debounce, diagnostic screen
* [docs/TESTING.md](docs/TESTING.md) — automated tests, scripted VICE
  scenarios, how to reproduce them

## Screens

| | |
|---|---|
| ![Help](docs/screenshots/04_help.png) | ![Pause menu](docs/screenshots/05_menu.png) |
| ![Settings](docs/screenshots/06_settings.png) | ![Round over](docs/screenshots/07_round_over.png) |
| ![Input test](docs/screenshots/09_diag.png) | ![Hall of Fame](docs/screenshots/10_hof.png) |

## Credits and sources

* Music: **BAL8TRO** soundtrack by Jammer, from
  [ko-ko74.itch.io/bal8tro](https://ko-ko74.itch.io/bal8tro), ported intact
  with its original player and tune data.
* Game mechanics: faithful C port of
  [zoliky-95](https://github.com/radekstepan/zoliky-95) (TypeScript). The
  Hard AI engine keeps the same ruleset but adds complete meld generation,
  lay-offs, discard pickups, Jolly Hand and safe joker swaps; the 401-case
  zoliky-95 fixture verifies legality and baseline dominance.
* Visual reference: the olky C64 mock-ups supplied with the original brief
  (originally `olky-c64-game-development.zip`, not tracked in the repository);
  the bitmap layout, palette and typography follow that late-1980s C64 look.
* Toolchain: [Oscar64](https://github.com/drmortalwombat/oscar64) v1.32.273
  (bundled source in `tools/oscar64-src`), VICE 3.10 for testing.
