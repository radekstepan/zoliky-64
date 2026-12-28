# Controller Compatibility Report

## Summary

| Question | Answer |
|---|---|
| Can an Xbox wireless controller's USB dongle be plugged straight into the **Commodore 64 Ultimate** and be read by C64 software? | **No.** The C64 Ultimate's USB-A ports are intended for mass storage devices; USB gamepads, joysticks and mice are not exposed to the emulated C64. |
| Does the C64 Ultimate offer a C64-visible controller API or driver interface? | **No undocumented API is assumed or used.** The C64 side only ever sees the two legacy DB9 game ports through CIA 1 and the paddle lines through SID, exactly like an original C64. |
| What works today? | Any **DB9 joystick / Atari-style gamepad on game port 2**, or a **USB-HID-to-DB9 adapter (MouSTer)** on game port 2 with a USB gamepad / Xbox wireless dongle plugged into the adapter. The **C64 keyboard** is always available as a complete fallback. |
| What does the game do about it? | It reads the standard DB9 joystick lines on port 2 (directions + fire) and the full keyboard matrix. It never relies on Ultimate-specific hardware or APIs, so the same `.PRG` runs on a real C64, a C64 Ultimate and in VICE. An on-screen **INPUT TEST** diagnostic shows live port-2 and keyboard state. |

## Background: the Commodore 64 Ultimate

The Commodore 64 Ultimate (C64U, released 2025) is an FPGA recreation of the
C64 built around an AMD Xilinx Artix-7 with two 9-pin DB9 game ports, an IEC
disk-drive port, a cartridge port and three USB-A ports (plus an internal USB-C
keyboard port). Its own documentation and community wiki state:

* The USB-A ports are intended for **mass storage only**. USB keyboards have
  been reported to work for the C64U menu, but mice, gamepads and joysticks do
  **not** work when plugged directly into USB.
* Game controllers are connected to the two DB9 game ports (port 1 = front,
  port 2 = rear on the right side). The C64U menu can **swap the identities of
  the two game ports** (*Menu → Joystick & Controllers → Joystick Input →
  Normal / Swapped*) so a game that expects port 2 can be used without moving
  cables.
* Some firmware versions can emulate a joystick from keyboard keys through the
  C64U menu (*Joystick & Controllers*); this is a menu-level feature, not a C64
  software interface, and was reported broken on some batch-2 boards until a
  firmware fix.

Sources consulted (December 2026):

* Commodore 64 Ultimate User's Guide, 1st edition (Commodore) – *Joysticks,
  Gamepads, and Mice*.
* C64 Ultimate Wiki – *Technical specifications* (Connections, modified
  2026-02-11) and *Hardware FAQ* (Gamepad / MouSTer).
* Retrocomputing Stack Exchange question 32764 about keyboard joystick
  emulation on batch-2 units.

### Where the Xbox wireless dongle fits

An Xbox wireless controller dongle is a USB host device: it enumerates on a USB
bus as an HID/XInput gamepad. On the C64 Ultimate that bus is wired to the
Ultimate's storage subsystem, not to the C64's CIA joystick registers, so
**C64 software cannot see the dongle or the controller**. The game therefore
does not pretend to support a dongle plugged directly into the C64 Ultimate.

### Practical alternatives (in order of preference)

1. **MouSTer USB-HID → DB9 adapter on game port 2** (retrohax.net). The MouSTer
   is a configurable USB HID adapter that emulates an Atari/C64 joystick or
   gamepad on a DB9 port. Its author lists Commodore 64, C64 Ultimate and
   "Xbox 360 (wired + wireless dongle)" among supported devices, and the
   `MOUSTER.INI` file can lock it to gamepad mode (`mode=gpad`) and remap
   buttons (`gbuttonNN=fire|u|d|l|r|none`). The C64 only sees directions and
   one fire button — see [CONTROLLER_MAPPING.md](CONTROLLER_MAPPING.md) for
   what that means for the proposed Xbox layout.
2. **A native DB9 joystick or Atari-style gamepad on port 2** — e.g. a
   Competition Pro style stick, an Atari CX78+, a Retro Games / retroGameBoyz
   DB9 pad, or a wireless DB9 pad such as the Turbo 2000 Super Wireless V2.
3. **The C64 keyboard** — the game is fully playable with keys (cursor keys,
   SPACE/RETURN + single-letter hotkeys); see
   [CONTROLLER_MAPPING.md](CONTROLLER_MAPPING.md). The C64U "Joystick Input"
   swap option can be used if a stick is plugged into port 1 by preference.

## What the C64 actually exposes to the game

The DB9 joystick port is not a serial protocol; each direction and fire is one
switch to ground. Control port 2 is wired to CIA 1 port A (`$DC00` bits 0–4,
active-low); control port 1 is wired to port B (`$DC01` bits 0–4):

| Bit (port 2 = `$DC00`, port 1 = `$DC01`) | 0 means |
|---|---|
| 0 | Up |
| 1 | Down |
| 2 | Left |
| 3 | Right |
| 4 | Fire |

The game reads control port 2 from `$DC00` every frame (`src/c64/input.c`):
it releases the keyboard columns and switches PA0–PA4 to inputs (`DDRA=$E0`)
before sampling, rather than relying on output pins being overdriven. Low
`$DC01` row bits sampled while columns are released (port 1 lines or keys
coupled through an active port-2 column) are masked out of the keyboard matrix
scan so a stick cannot ghost hotkeys. The decoded actions pass through edge
detection / repeat so holding a direction repeats after a short delay and
fire/hotkeys trigger once per press.
A DB9 adapter cannot expose more than these five digital lines (plus the two
analog paddle lines, which this game does not use), so triggers, bumpers,
Start/Back etc. are necessarily keyboard functions on a real C64.

## Verification performed

* **Input diagnostic PRG** (in-game *INPUT TEST* screen) shows live port-2
  bits, decoded directions/fire, logical action list and the raw keyboard
  matrix columns. It is reachable from the title screen and needs no
  controller to navigate.
* **Keyboard scanning** is exercised by the scripted VICE tests through
  logical input injection; the matrix table itself follows the standard C64
  key matrix (verified against VICE).
* **Joystick port 2 line levels** are driven in VICE through the joyport I/O
  simulation (`-controlport2device 37` and monitor `jpdb 1` commands): scenario
  `20_joystick_port2` steps the real CIA1 PRA lines through every direction,
  fire, all pressed and release, checks the decoded actions, edge events and
  masked keyboard columns, and uses a conditional load tracepoint
  (`@io:$dc02 == $e0`) to prove the read uses input mode. Debounce/repeat and
  the diagnostic screen are also exercised by the scripted suite; a physical
  DB9 stick, MouSTer or real C64 Ultimate hardware was not available in this
  environment, so real-hardware verification of the adapter remains the one
  open test item.
* **C64 Ultimate compatibility** is by construction: no Ultimate registers,
  ROM calls, cartridges, REU or USB APIs are used; only documented C64
  hardware (VIC-II, SID, CIA, standard CBM IEC serial bus) and PAL 50 Hz timing.

## Limitations

* No direct USB gamepad / Xbox dongle support is possible from C64 software on
  the C64 Ultimate as of the December 2026 documentation; a USB→DB9 bridge
  (MouSTer) or a DB9 controller is required for gamepad play.
* A DB9 connection has one fire button, so the rich Xbox mapping proposed in
  `prompt.md` is implemented as: directions + fire on the stick, everything
  else on the keyboard. The C64U's port-swap menu option covers port-1
  joysticks.
* The C64U's own menu-level "keyboard joystick emulation" is a firmware
  feature outside the game's control.
