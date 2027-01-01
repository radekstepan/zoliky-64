# Controller & Keyboard Mapping

All input is funnelled through a small logical action layer
(`src/c64/input.h`): `IN_UP, IN_DOWN, IN_LEFT, IN_RIGHT, IN_FIRE, IN_DRAW,
IN_TAKE, IN_MELD, IN_DISCARD, IN_JOLLY, IN_UNDO, IN_SORT, IN_HELP, IN_MENU,
IN_CANCEL`. Screens only test these actions, never raw keys or joystick bits,
so the keyboard and a DB9 stick are interchangeable.

Input is polled once per frame (PAL 50 Hz) in `main()`:
`gfx_wait_frame(); input_poll(); ui_frame();` (plus the scripted test hook in
the test build). Sound/music runs independently from the VIC raster IRQ, and
the KERNAL ROM is banked out during gameplay, so scanning the CIA matrix
directly has no side effects.

## Keyboard (always available, complete fallback)

| Key | Action | Typical use |
|---|---|---|
| `CRSR ←→` (unshifted = right, with SHIFT = left) | `IN_RIGHT` / `IN_LEFT` | Move focus, switch menu column / page, change difficulty |
| `CRSR ↑↓` (unshifted = down, with SHIFT = up) | `IN_DOWN` / `IN_UP` | Move focus, switch zone (hand ↔ actions ↔ table melds) |
| `SPACE` or `RETURN` | `IN_FIRE` | Select / confirm / activate |
| `DEL` (backspace) | `IN_CANCEL` | Deselect all / cancel / leave overlay |
| `D` | `IN_DRAW` | Draw from the stock pile |
| `P` | `IN_TAKE` | Take the top discard / add selected cards to a meld |
| `M` | `IN_MELD` | Meld the selected cards |
| `X` | `IN_DISCARD` | Discard the selected card (or the focused hand card when none is selected) |
| `J` | `IN_JOLLY` | Take the face-up jolly card (Jolly Hand) |
| `U` | `IN_UNDO` | Undo draw / take back melds placed this turn |
| `S` | `IN_SORT` | Sort hand |
| `H` or `F1` | `IN_HELP` | How-to-play / rules help overlay |
| `RUN/STOP` or `Q` | `IN_MENU` | Pause menu (Save, Load, Quit…) |
| `SHIFT` | — | Modifier for cursor left / cursor up |

Suggested defaults from `prompt.md` map as: cursor keys = navigate,
`RETURN`/`SPACE` = select/confirm, `X` = discard, `D` = draw, `S` = sort,
`Q`/`RUN/STOP` = menu, `H`/`F1` = help, `DEL` = cancel/deselect, `M` = meld,
`P` = take pile / add to meld, `J` = jolly, `U` = undo.

## Joystick / gamepad on port 2 (DB9)

Standard Atari/Commodore 9-pin joystick wiring on control port 2, read
active-low from CIA 1 port A (`$DC00` bits 0–4). `raw_scan()` releases the
keyboard columns and switches PA0–PA4 to inputs (`DDRA=$E0`) before sampling
port 2, then restores the column outputs (`$FF`) to scan the matrix. Low row
bits sampled on CIA 1 port B (`$DC01` bits 0–4, joystick port 1) while the
columns are released are masked out of the keyboard scan, so a held joystick
or shared-line key cannot ghost keyboard hotkeys:

| Stick | Logical action | Game use |
|---|---|---|
| Up | `IN_UP` | Hand → action bar → table melds; menu up |
| Down | `IN_DOWN` | Table melds → action bar → hand; menu down |
| Left | `IN_LEFT` | Previous card / previous table meld / previous action / previous menu entry |
| Right | `IN_RIGHT` | Next card / next table meld / next action / next menu entry |
| Fire (button 1 / A) | `IN_FIRE` | Select card, activate action / focused meld, confirm menu |

That is everything a DB9 port can carry: 4 directions + 1 fire. The paddle
lines (pins 5 and 9) are not used. A C64 Ultimate can swap port 1 and port 2
in its menu (*Joystick & Controllers → Joystick Input → Normal / Swapped*), so
a stick plugged into port 1 also works without changes.

### Using an Xbox controller through a USB→DB9 bridge (MouSTer)

The C64 Ultimate's USB-A ports do not expose gamepads to C64 software (see
[CONTROLLER_COMPATIBILITY.md](CONTROLLER_COMPATIBILITY.md)). With a **MouSTer**
on game port 2, configure `MOUSTER.INI` for gamepad mode, for example:

```ini
[mouster]
mode=gpad
heartbeat=off

[gamepad]
gbutton01=01   ; A      -> fire (select / confirm)
gbutton02=00   ; B      -> none (use keyboard DEL to cancel)
gbutton03=00   ; X      -> none (use key D to draw)
gbutton04=00   ; Y      -> none (use key X to discard)
gbutton05=00   ; LB     -> none
gbutton06=00   ; RB     -> none
gbutton07=00   ; Back   -> none (key H = help)
gbutton08=00   ; Start  -> none (key RUN/STOP or Q = pause menu)
```

The D-pad (HAT switch) always drives the four joystick directions. The labels
`gbutton01..08` follow the MouSTer's default Xbox-style order (A, B, X, Y, LB,
RB, Back, Start); run the in-game **INPUT TEST** screen to confirm which button
reports as Fire and adjust `gbuttonNN=01` / `fire` assignments in the INI file.

## The proposed Xbox layout vs what the hardware allows

`prompt.md` proposed a full Xbox mapping. On a real C64 the DB9 port only
delivers directions and one fire button. The table shows how each proposed
action is reached in Zoliky/64:

| Proposed Xbox control | Proposed action | Zoliky/64 |
|---|---|---|
| D-pad left | Previous card | **Left** (stick or cursor key) |
| D-pad right | Next card | **Right** (stick or cursor key) |
| D-pad up | Move to table | **Up** (stick or SHIFT+cursor up) |
| D-pad down | Return to hand | **Down** (stick or cursor down) |
| A | Select / confirm | **Fire** (stick button, SPACE or RETURN) |
| B | Cancel / deselect | Key `DEL` (or `DEL` in menus) |
| X | Draw card | Key `D` |
| Y | Discard focused/selected card | Key `X` |
| LB / RB | Previous / next meld | Stick/cursor Left/Right while in the table zone |
| LT / RT | Sort hand (alternating suit colours, rank inside suit) | Key `S` (single colour-alternating sort) |
| Start | Pause / game menu | Key `RUN/STOP` or `Q` |
| Back | Rules / help | Key `H` or `F1` |

Buttons that are not reachable through a DB9 bridge (B, X, Y, LB, RB,
triggers, Start, Back) are single keyboard keys, so one hand can stay on the
stick for navigation/selection and the other can reach the labelled hotkeys.
The in-game action bar and status line always show the available actions and
the matching keys (e.g. `DRAW  TAKE PILE  JOLLY  MENU`).

## Screen-by-screen navigation

* **Title menu** – Up/Down moves within the current column; Left/Right crosses
  to the other column, or, on the `DIFF` row, cycles `EASY → NORMAL → HARD`
  (saved to disk immediately). Fire activates the entry.
  Entries: `NEW GAME`, `DIFF`, `CONTINUE`, `HIGH SCORES` (left column) and
  `HOW TO PLAY`, `INPUT TEST`, `SETTINGS` (right column).
* **Table (human turn)** – three focus zones cycled with Up/Down:
  * `HAND` (default): Left/Right moves the arrow above the cards and wraps
    around (Left on the first card goes to the last; Right on the last goes
    back to the first), Fire selects/deselects the focused card (cards lift
    up and get a yellow bar), Up goes to the action bar.
  * `ACTIONS`: Left/Right chooses an enabled action (`DRAW`, `TAKE PILE`,
    `JOLLY`, `MELD`, `DISCARD`, `UNDO`, `SORT`, `MENU`), Fire executes it,
    Up goes to the table melds (when at least one meld exists; otherwise it
    stays on the action bar), Down returns to the hand. Disabled actions are
    grey. In the action phase with exactly one selected hand card, Up jumps
    straight to the first meld that can accept that card (falling back to the
    first meld when none fits).
  * `TABLE` (melds only): Left/Right cycles the table melds (highlighted with
    a coloured frame; meld focus moves recolour only the border cells,
    leaving card faces untouched), Fire adds the selected cards or swaps a
    joker on the focused meld; Down goes to the action bar. The stock, discard
    pile and face-up Jolly Card are not focus targets — draw/take/Jolly are
    reached through the action bar or the `D`/`P`/`J` hotkeys.
* **Pause menu** (`RUN/STOP`, `Q` or `MENU` action) – Up/Down + Fire; entries
  `RESUME`, `SAVE GAME`, `LOAD GAME` (enabled when a save exists),
  `HOW TO PLAY`, `SETTINGS`, `QUIT TO TITLE`. `DEL`/`RUN/STOP` resumes.
  `Q` or `DEL` on the over screen returns to the title.
* **Help** – Left/Right or Fire cycles pages, `DEL`/`RUN/STOP`/`H` returns.
* **Settings** – Up/Down chooses `SOUND FX`, `MUSIC`, `TABLE` (green/blue
  felt), `BACK`; Fire or Left/Right toggles/changes (saved to disk at once).
* **Hall of Fame** – Fire or `DEL` returns.
* **Input Test** – live display; `RUN/STOP` or `DEL` returns.
* **Round over** – Left/Right toggles `PLAY AGAIN` / `MAIN MENU`, Fire
  confirms, `DEL` goes to the title.

## Repeat, debounce and anti-double-action

* Directional inputs (Up/Down/Left/Right, stick or keys) are edge-triggered,
  then auto-repeat after `REPEAT_INITIAL = 13` frames (~260 ms) and every
  `REPEAT_PERIOD = 3` frames (~60 ms) while held.
* Fire and all hotkeys are strictly edge-triggered: one press = one action,
  so holding Fire cannot select/deselect repeatedly.
* `input_flush()` is called whenever a screen or overlay opens, swallowing
  events from the frame that triggered the transition.
* The action bar is rebuilt each frame from the game state and actions that
  are not currently legal are greyed and ignored (with an "invalid" sound and
  a status-line reason when triggered through a hotkey).

## Remapping and configuration

* **Keyboard** – every key is one line in `raw_scan()` in `src/c64/input.c`
  (C64 matrix column, row); change the coordinates there and rebuild.
* **Joystick** – the five DB9 lines are fixed by hardware; a remapping is done
  in the adapter (MouSTer `MOUSTER.INI`) or by the C64 Ultimate port-swap
  option. The game always reads port 2 (the traditional C64 game port).
* **Difficulty** – title-screen `DIFF` row, persisted in `ZOLIKY.CFG`.
* Mapping preferences are not stored in `ZOLIKY.CFG` because the C64 hardware
  mapping itself is fixed; the file stores difficulty, sound/music switches,
  table colour and the Hall of Fame.

## Input diagnostic screen

*Title → INPUT TEST* (right column, middle row) shows:

* live `UP / DOWN / LEFT / RIGHT / FIRE` indicator cells decoded from port 2,
* raw `$DC00`/`$DC01` joystick value and masked sense value (`RAW JOY $DC00/01`),
* the list of logical actions currently held (keyboard and joystick),
* a one-line hardware note (Xbox pad needs a USB→DB9 bridge; any DB9 pad or
  the keyboard works),
* the 8 keyboard matrix columns as hex for wiring/key debugging (active
  joystick rows are shown masked high).

It reads `input_joy_raw` and `input_key_cols` from the same polling code used
by the game, so it is a true end-to-end check of the input path on real
hardware.
