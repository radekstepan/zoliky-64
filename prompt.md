# Project: Žolíky/64
## A Czech Rummy Card Game for Commodore 64 Ultimate

### 1. Project objective

Develop a polished, fully playable version of the Czech card game Žolíky (a variation of Rummy) for the Commodore 64.

The game must run natively on the Commodore 64 Ultimate and, wherever practical, remain compatible with a standard Commodore 64.

The goal is to create something that feels like a high-quality commercial C64 game from the late 1980s, with attractive graphics, responsive controls, good computer opponents, sound effects and an intuitive interface.

This is a native 6502 application, not a web application, emulator frontend or modern application running on the Ultimate.

The game should be designed specifically for playing on a television or monitor, using an Xbox controller connected to the C64 Ultimate through a USB wireless dongle.

### 2. Target hardware

Primary target:
- Commodore 64 Ultimate.
- Original C64-compatible 6510 CPU architecture.
- VIC-II graphics.
- SID sound.
- 64 KB standard C64 memory model.
- PAL video output (50 Hz).
- 40-column display.

Input:
- Xbox-compatible controller connected through a USB wireless dongle to the C64 Ultimate.
- USB controller compatibility must be investigated and verified.
- Keyboard fallback is mandatory.

Optional:
- Commodore 1351 mouse.
- REU memory expansion.
- Ultimate-specific hardware enhancements.

Compatibility requirements:
- Core gameplay must not depend on Ultimate-specific functionality.
- Optional Ultimate enhancements may improve the experience.
- Do not assume that a USB Xbox controller is automatically available through the standard C64 joystick interface.
- Verify the actual controller interface before implementing controller support.

### 3. Development technology

Preferred implementation:

- C language.
- Oscar64 compiler.
- 6502 assembly for performance-critical routines.
- Native VIC-II graphics.
- Native SID audio.

Compiler:
https://github.com/drmortalwombat/oscar64

Development environment:
- macOS or Linux development workstation.
- AI coding agent (OpenCode or equivalent).
- Oscar64 compiler.
- VICE emulator.
- C64 Ultimate for real-hardware testing.

Build output:
- A standalone `.PRG` executable.
- Optional `.D64` disk image.
- Source code and assets.
- Makefile with reproducible build commands.

Use no external runtime dependencies.

Do not assume modern C libraries, operating-system facilities or unlimited memory.

### 4. Game rules

Implement Czech Žolíky.

Start with a configurable rules engine because house rules vary.

Initial default configuration:

- Standard 52-card deck.
- Two jokers.
- 2–4 players.
- One human player and up to three computer opponents.
- Drawing from the deck or discard pile.
- Forming valid combinations.
- Sequences of consecutive cards in the same suit.
- Groups of cards of the same rank.
- Joker substitution.
- Laying down combinations.
- Extending existing combinations.
- Rearranging combinations where permitted.
- Discarding cards.
- Going out.
- End-of-round scoring.

Implement configurable parameters for:
- Number of players.
- Number of cards dealt.
- Initial meld requirements.
- Minimum meld points.
- Joker substitution rules.
- Whether and when jokers can be retrieved.
- Permitted combinations.
- Scoring rules.
- Number of rounds.

Do not hardcode assumptions about all Czech Žolíky variants.

Keep the rules engine entirely separate from the user interface.

### 5. User interface and graphics

Create an attractive card-table interface.

Visual direction:
- Classic late-1980s computer game aesthetic.
- Green or dark blue playing surface.
- Clearly recognisable playing cards.
- Traditional red and black suits.
- Attractive card borders and shadows where feasible.
- Carefully designed typography.
- Clear selection indicators.
- Subtle animations.
- Consistent colour palette.

Main screen layout:

TOP:
- Opponent names.
- Opponent card counts.
- Opponent status indicators.
- Current turn indicator.

CENTRE:
- Playing table.
- Existing melds and combinations.
- Draw pile.
- Discard pile.

BOTTOM:
- Human player's hand.
- Selected card indicator.
- Action hints.
- Current score and status.

Use the VIC-II appropriately.

Evaluate:
- Multicolour bitmap mode.
- Character-based rendering.
- Custom character sets.
- Hardware sprites.

Choose the graphics mode based on memory consumption, rendering speed and readability.

Cards must remain clearly legible on a television.

Avoid unnecessary full-screen redraws and flickering.

Use hardware sprites for the cursor and selection indicators where appropriate.

### 6. Xbox controller support

This is a critical requirement.

The primary controller is an Xbox-compatible wireless controller connected to the C64 Ultimate through its USB wireless dongle.

Do not assume that the USB dongle exposes a standard C64 joystick interface.

First investigate:
- C64 Ultimate USB host capabilities.
- Supported USB HID device classes.
- Game-controller support.
- Whether the Xbox dongle is recognised.
- Whether controller inputs can be accessed by a C64 program.
- Whether the Ultimate provides an API, device interface or other supported mechanism.

Use official C64 Ultimate documentation and actual hardware testing.

If the dongle exposes a standard HID joystick interface, implement the appropriate driver or input abstraction.

If the controller is only accessible through Ultimate-specific functionality, investigate whether a supported software interface exists.

Do not invent undocumented APIs or assume controller support without verification.

If direct controller support is unavailable, report the limitation and identify the most practical alternative rather than silently substituting another input method.

#### Proposed Xbox controller mapping

| Controller | Action |
|---|---|
| D-pad left | Previous card |
| D-pad right | Next card |
| D-pad up | Move to table |
| D-pad down | Return to hand |
| A | Select / confirm |
| B | Cancel / deselect |
| X | Draw card |
| Y | Discard selected card |
| LB | Previous meld |
| RB | Next meld |
| LT | Sort hand |
| RT | Sort hand by suit |
| Start | Pause / game menu |
| Back | Rules / help |

The mapping must be configurable.

Include:
- Button remapping.
- Controller connection detection where supported.
- Input diagnostic screen.
- Clear indication of the currently selected card.
- Repeat handling for directional inputs.
- Debouncing and prevention of accidental repeated actions.

The game must remain fully playable using the keyboard if the controller is unavailable.

### 7. Keyboard support

Provide complete keyboard controls.

Suggested defaults:
- Cursor left/right: navigate cards.
- Cursor up/down: change game area.
- Return: select/confirm.
- Escape: cancel.
- D: draw card.
- X: discard card.
- S: sort hand.
- M: menu.
- H: help.

Display contextual keyboard or controller hints on screen.

### 8. Game mechanics and AI

Implement competent computer opponents.

AI should:
- Identify possible sequences.
- Identify possible groups.
- Evaluate useful cards.
- Decide whether to draw from the deck or discard pile.
- Decide when to lay down combinations.
- Evaluate opportunities to extend existing combinations.
- Decide which card to discard.
- Consider cards potentially useful to opponents.
- Avoid obviously poor decisions.

Use a modular AI architecture.

Start with a deterministic rule-based AI.

Do not waste resources on sophisticated machine learning.

Difficulty settings:
- Easy.
- Normal.
- Hard.

Computer opponents should have distinct names and optionally different playing personalities.

### 9. Hand management

The player's hand should be easy to understand and manipulate.

Implement:
- Selection.
- Multi-card selection.
- Sorting by rank.
- Sorting by suit.
- Automatic arrangement.
- Moving cards between selected groups.
- Creating combinations.
- Laying down combinations.
- Adding cards to existing combinations.
- Undoing an unconfirmed action.

Use a visual selection indicator.

The player should never need to remember complicated keyboard combinations to perform ordinary actions.

### 10. SID sound

Use the native SID chip.

Implement:
- Card selection sound.
- Card movement sound.
- Card dealing sound.
- Card drawing sound.
- Card discard sound.
- Meld confirmation.
- Invalid move feedback.
- Victory and defeat sounds.
- Optional background music.

Keep the audio pleasant and unobtrusive.

Allow sound effects and music to be disabled independently.

### 11. Save and load

Support saving and loading game state.

Consider:
- Saving the current game.
- Saving player preferences.
- Saving controller mappings.
- Saving selected rules configuration.
- Saving high scores.

Use standard C64-compatible storage mechanisms.

Support disk images and the Ultimate's virtual drives where practical.

Do not require an internet connection.

### 12. Project architecture

Keep the implementation modular.

Suggested source structure:

src/
  main.c

  game/
    game.c
    game.h
    game_state.c
    game_state.h
    rules.c
    rules.h
    scoring.c
    scoring.h

  cards/
    cards.c
    cards.h
    deck.c
    deck.h
    combinations.c
    combinations.h

  ai/
    ai.c
    ai.h
    strategy.c
    strategy.h

  input/
    input.c
    input.h
    keyboard.c
    keyboard.h
    controller.c
    controller.h

  graphics/
    render.c
    render.h
    cards_render.c
    cards_render.h
    sprites.c
    sprites.h
    ui.c
    ui.h

  audio/
    sound.c
    sound.h

  storage/
    save.c
    save.h

  system/
    memory.c
    memory.h
    hardware.c
    hardware.h

assets/
  cards/
  fonts/
  sprites/
  sound/

tests/
  rules/
  cards/
  combinations/
  scoring/
  ai/

build/

Use compact data structures.

Represent each card using a compact integer identifier.

Avoid strings and large objects in game-state structures.

Avoid dynamic allocation during gameplay.

Keep hardware-specific code isolated behind interfaces.

### 13. Memory management

The original C64 has only 64 KB of RAM.

Memory management is a first-class design requirement.

Plan the memory layout before implementing graphics.

Account for:
- BASIC ROM and KERNAL usage.
- Screen RAM.
- Character memory.
- Bitmap memory.
- Sprite memory.
- Program code.
- Game state.
- Player hands.
- AI working memory.
- Stack.
- Temporary buffers.

Do not assume all 64 KB is available.

Avoid unnecessary copying of large buffers.

Prefer static arrays and compact representations.

Document the final memory map.

Do not introduce REU dependencies into the core game.

### 14. Development milestones

Develop incrementally. Each milestone must compile and produce a runnable PRG.

#### Milestone 0 – Hardware and input investigation

Before implementing the game:

1. Inspect C64 Ultimate documentation.
2. Verify Oscar64 toolchain.
3. Verify VICE execution.
4. Investigate Xbox wireless dongle compatibility.
5. Determine how controller input can be accessed.
6. Create a small controller diagnostic application.
7. Verify keyboard fallback.

Deliver:
- Technical design document.
- Build environment.
- Working input diagnostic PRG.
- Documented hardware limitations.

Do not proceed with an assumed controller API.

#### Milestone 1 – Card rendering

Implement:
- Game startup.
- Card table.
- Card graphics.
- Complete deck display.
- Card selection.
- Controller and keyboard navigation.

Deliver a visually convincing playable card-table prototype.

#### Milestone 2 – Basic gameplay

Implement:
- Shuffle.
- Deal.
- Draw.
- Discard.
- Human hand.
- Turn management.

#### Milestone 3 – Rules engine

Implement:
- Valid sequences.
- Valid groups.
- Joker substitution.
- Combination validation.
- Meld management.

Add automated tests for all rules.

#### Milestone 4 – Complete game

Implement:
- Computer opponents.
- End-of-round conditions.
- Scoring.
- Multiple rounds.
- Configurable rules.

#### Milestone 5 – Presentation

Implement:
- Animations.
- SID sound.
- Menus.
- Help.
- Settings.
- Polished interface.

#### Milestone 6 – Persistence and testing

Implement:
- Save/load.
- High scores.
- Configuration persistence.
- Full VICE testing.
- Real C64 Ultimate testing.
- Memory and performance profiling.

### 15. Testing strategy

Automate as much as possible.

Use desktop-side unit tests for:
- Deck creation.
- Shuffling.
- Dealing.
- Valid combinations.
- Joker handling.
- Scoring.
- Game progression.
- AI decisions.

Test the actual C64 build in VICE.

Test controller input on the actual C64 Ultimate.

Test PAL timing.

Verify:
- No crashes.
- No memory corruption.
- No invalid game states.
- No stuck input.
- No excessive flickering.
- Reliable save/load.

### 16. Deliverables

Produce:

1. Complete source code.
2. Oscar64 build configuration.
3. Makefile.
4. Runnable PRG.
5. Optional D64 image.
6. README.
7. Technical architecture document.
8. Memory map documentation.
9. Controller compatibility report.
10. Controller mapping documentation.
11. Rules configuration documentation.
12. Automated tests.

### 17. Development philosophy

Do not attempt to build everything simultaneously.

Prioritise a working, enjoyable game over architectural perfection.

Use AI assistance to generate and review code, but verify every hardware assumption.

Keep the code understandable and maintainable.

Prefer small, independently testable modules.

Do not use modern C64 Ultimate features unless they provide a clear benefit.

The game must remain recognisably a native Commodore 64 game.

### First task

Do not start implementing the entire game.

First produce a technical feasibility assessment covering:

1. Oscar64 suitability.
2. Graphics mode and card rendering strategy.
3. Memory budget.
4. Xbox wireless dongle and controller compatibility.
5. Input architecture.
6. Recommended game-state representation.
7. Estimated performance constraints.
8. Development and testing workflow.

Then implement Milestone 0.

The immediate goal is to establish a reliable build and input pipeline before developing the game itself.