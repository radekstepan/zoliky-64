#include "input.h"

#define PRA  (*(volatile uint8_t *)0xDC00u)
#define PRB  (*(volatile uint8_t *)0xDC01u)
#define DDRA (*(volatile uint8_t *)0xDC02u)
#define DDRB (*(volatile uint8_t *)0xDC03u)

#define REPEAT_INITIAL 13
#define REPEAT_PERIOD  3

/* input state lives in the AI region; input_init() initializes every field
 * before the first poll (bss_ai is not cleared by startup) */
#pragma section( bss_ai, 0, , , bss )
#pragma bss(bss_ai)
uint8_t input_joy_raw;
uint8_t input_key_cols[8];
uint8_t input_held[IN_COUNT];
static uint16_t input_events;
static uint16_t input_prev;
static uint16_t input_irq_events;
static uint8_t repeat_timer[4];
static uint8_t input_irq_active;
#pragma bss(bss)

void input_init(void)
{
    uint8_t i;
    DDRB = 0x00;
    PRA = 0xFF;
    DDRA = 0xE0;        /* PA0-PA4 inputs so port 2 lines can be pulled low */
    input_joy_raw = 0x1F;
    for (i = 0; i < 8; i++) input_key_cols[i] = 0xFF;
    for (i = 0; i < IN_COUNT; i++) input_held[i] = 0;
    input_events = 0;
    input_prev = 0;
    input_irq_events = 0;
    input_irq_active = 0;
    for (i = 0; i < 4; i++) repeat_timer[i] = 0;
}

static void raw_scan(void)
{
    uint8_t c, row_mask;
    /* input_init() and the end of this routine leave PRA=$FF, DDRA=$E0
     * (PA0-PA4 inputs) and DDRB=0, so the keyboard columns are released and
     * joystick port 2 on CIA1 PRA ($DC00) can be sampled directly. */
    input_joy_raw = (uint8_t)(PRA & 0x1F);
    /* PRB bits 0-4 low while columns are released are port-1/joystick
     * rows; the upper bits read high (timer outputs off), so ~PRB is
     * already a low-5-bit row mask with bits 5-7 clear */
    row_mask = (uint8_t)~PRB;
    DDRA = 0xFF;
    for (c = 0; c < 8; c++) {
        PRA = (uint8_t)~(1u << c);
        input_key_cols[c] = (uint8_t)(PRB | row_mask);
    }
    PRA = 0xFF;
    DDRA = 0xE0;
}

static bool kdown(uint8_t col, uint8_t row)
{
    return (input_key_cols[col] & (uint8_t)(1u << row)) == 0;
}

static void input_step(void)
{
    uint16_t now = 0;       /* bitmask over IN_* */
    uint8_t i;
    bool shift, ku, kd, kl, kr;
    uint8_t joy;

    raw_scan();

    shift = kdown(1, 7) || kdown(6, 4);
    joy = input_joy_raw;

    /* cursor keys: the CRSR <-> key is right unshifted / left shifted,
     * the CRSR ^v key is down unshifted / up shifted (standard C64) */
    ku = (kdown(0, 7) && shift) || ((joy & 0x01) == 0);
    kd = (kdown(0, 7) && !shift) || ((joy & 0x02) == 0);
    kl = (kdown(0, 2) && shift) || ((joy & 0x04) == 0);
    kr = (kdown(0, 2) && !shift) || ((joy & 0x08) == 0);

    if (ku) now |= (1u << IN_UP);
    if (kd) now |= (1u << IN_DOWN);
    if (kl) now |= (1u << IN_LEFT);
    if (kr) now |= (1u << IN_RIGHT);

    /* fire: SPACE, RETURN or joystick button */
    if (kdown(7, 4) || kdown(0, 1) || ((joy & 0x10) == 0)) now |= (1u << IN_FIRE);

    /* hotkeys (keyboard) */
    if (kdown(2, 2)) now |= (1u << IN_DRAW);        /* D */
    if (kdown(5, 1)) now |= (1u << IN_TAKE);        /* P */
    if (kdown(4, 4)) now |= (1u << IN_MELD);        /* M */
    if (kdown(2, 7)) now |= (1u << IN_DISCARD);     /* X */
    if (kdown(4, 2)) now |= (1u << IN_JOLLY);       /* J */
    if (kdown(3, 6)) now |= (1u << IN_UNDO);        /* U */
    if (kdown(1, 5)) now |= (1u << IN_SORT);        /* S */
    if (kdown(3, 5) || kdown(0, 4)) now |= (1u << IN_HELP);   /* H or F1 */
    if (kdown(7, 7) || kdown(7, 6)) now |= (1u << IN_MENU);   /* RUN/STOP or Q */
    if (kdown(0, 0)) now |= (1u << IN_CANCEL);      /* DEL / backspace */

    /* navigation repeat (edge, then initial delay, then steady repeat) */
    for (i = 0; i < 4; i++) {
        uint16_t bit = (uint16_t)(1u << i);
        if (now & bit) {
            if (!(input_prev & bit)) {
                input_events |= bit;
                repeat_timer[i] = REPEAT_INITIAL;
            } else if (repeat_timer[i] == 0) {
                input_events |= bit;
                repeat_timer[i] = REPEAT_PERIOD;
            } else {
                repeat_timer[i]--;
            }
        }
    }

    /* edge-triggered actions (fire + hotkeys; direction edges are harmless repeats) */
    input_events |= (uint16_t)(now & (uint16_t)~input_prev);

    input_prev = now;
    for (i = 0; i < IN_COUNT; i++) input_held[i] = (now & (uint16_t)(1u << i)) ? 1 : 0;
}

void input_start_irq(void)
{
    input_irq_events = 0;
    input_irq_active = 1;
}

void input_irq_sample(void)
{
    if (input_irq_active) {
        input_events = 0;
        input_step();
        input_irq_events |= input_events;
    }
}

void input_poll(void)
{
    if (!input_irq_active) {
        input_events = 0;
        input_step();
        return;
    }
    __asm { sei }
    input_events = input_irq_events;
    input_irq_events = 0;
    __asm { cli }
}

bool input_event(uint8_t action)
{
    return (input_events & (uint16_t)(1u << action)) != 0;
}

uint16_t input_pending(void)
{
    return input_events;
}

void input_flush(void)
{
    __asm { sei }
    input_events = 0;
    input_irq_events = 0;
    __asm { cli }
}

/* test hook: inject logical action events (used by scripted VICE tests only) */
void input_inject(uint16_t ev)
{
    input_events |= ev;
}
