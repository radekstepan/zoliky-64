/*
 * input.h - keyboard matrix + joystick port 2 with debounce and key repeat
 */
#ifndef ZOLIKY_INPUT_H
#define ZOLIKY_INPUT_H

#include <stdint.h>
#include <stdbool.h>

enum {
    IN_UP = 0, IN_DOWN, IN_LEFT, IN_RIGHT, IN_FIRE,
    IN_DRAW, IN_TAKE, IN_MELD, IN_DISCARD, IN_JOLLY, IN_UNDO, IN_SORT,
    IN_HELP, IN_MENU, IN_CANCEL,
    IN_COUNT
};

extern uint8_t input_joy_raw;       /* CIA1 PRA ($DC00) & $1F, active-low: bit0 up, 1 down, 2 left, 3 right, 4 fire */
extern uint8_t input_key_cols[8];   /* keyboard matrix columns (bit clear = pressed, active joystick rows masked high) */
extern uint8_t input_held[IN_COUNT];

void input_init(void);
void input_start_irq(void);
void input_irq_sample(void);
void input_poll(void);
bool input_event(uint8_t action);
void input_flush(void);

#endif
