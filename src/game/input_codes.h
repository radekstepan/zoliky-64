/*
 * input_codes.h - logical input actions shared by the input driver and the
 * platform-neutral session (src/game/session.c).
 *
 * The numbers are part of the session API: src/c64/input.h includes this
 * header so the keyboard/joystick driver, the scripted VICE scenarios and the
 * host harness all speak the same IN_* codes.
 */
#ifndef ZOLIKY_INPUT_CODES_H
#define ZOLIKY_INPUT_CODES_H

enum {
    IN_UP = 0, IN_DOWN, IN_LEFT, IN_RIGHT, IN_FIRE,
    IN_DRAW, IN_TAKE, IN_MELD, IN_DISCARD, IN_JOLLY, IN_UNDO, IN_SORT,
    IN_HELP, IN_MENU, IN_CANCEL,
    IN_COUNT
};

#endif
