/*
 * Scripted VICE test build: drives the real UI with injected input events so
 * screenshots and disk I/O can be tested headlessly. Not part of the shipped PRG.
 *
 * Build with -DSCRIPT_STEP=n to choose a scenario (see script()).
 */
#include <c64/vic.h>
#include <c64/cia.h>
#include <c64/sid.h>

#include "../../src/game/cards.h"
#include "../../src/c64/gfx.h"
#include "../../src/c64/input.h"
#include "../../src/c64/sound.h"
#include "../../src/c64/storage.h"
#include "../../src/c64/ui.h"

#pragma heapsize(0)
#pragma stacksize(1024)
/* the scripted builds carry test-only code, so they borrow the start of the
 * AI region (ai_ram only uses ~7.3 KB of its 8 KB): 0x380 bytes for the hook
 * builds, 0x200 bytes for plain scripted builds */
#ifdef VICE_HOOKS
#pragma region( main, 0x0880, 0xa380, , , {code, data, bss, stack} )
#else
#pragma region( main, 0x0880, 0xa200, , , {code, data, bss, stack} )
#endif
#pragma section( bss_high, 0, , , bss )
#pragma region( bss_high, 0xC000, 0xCC00, , , {bss_high} )
#pragma section( bss_ai, 0, , , bss )
#ifdef VICE_HOOKS
#pragma region( bss_ai, 0xA380, 0xC000, , , {bss_ai} )
#else
#pragma region( bss_ai, 0xA200, 0xC000, , , {bss_ai} )
#endif

#ifndef SCRIPT_STEP
#define SCRIPT_STEP 0
#endif

/* when SCRIPT_FREEZE > 0, stop injecting input once the frame counter reaches it,
 * so the screen stays frozen at that state and a late screenshot is deterministic */
#ifndef SCRIPT_FREEZE
#define SCRIPT_FREEZE 0
#endif

extern uint16_t rng_mix(uint16_t a, uint16_t b);
extern void input_inject(uint16_t ev);

#define EV(a) ((uint16_t)(1u << (a)))

#ifdef VICE_HOOKS
extern void ui_hook_game_over(uint8_t won, int8_t score);
extern void ui_hook_meld_demo(uint8_t opened);
extern uint8_t ui_hook_screen(void);
extern uint16_t sound_hook_get_ticks(void);
#endif

static uint8_t rti_opcode = 0x40;

static void enter_kernal_ram_mode(void)
{
    uint16_t addr = (uint16_t)&rti_opcode;
    __asm { sei };
    *((volatile uint8_t *)0x01) = 0x35;
    *((volatile uint8_t *)0xFFFA) = (uint8_t)(addr & 0xFF);
    *((volatile uint8_t *)0xFFFB) = (uint8_t)(addr >> 8);
    *((volatile uint8_t *)0xFFFC) = (uint8_t)(addr & 0xFF);
    *((volatile uint8_t *)0xFFFD) = (uint8_t)(addr >> 8);
    *((volatile uint8_t *)0xFFFE) = (uint8_t)(addr & 0xFF);
    *((volatile uint8_t *)0xFFFF) = (uint8_t)(addr >> 8);
}

static void script(uint16_t f)
{
#if SCRIPT_STEP == 7
    /* autoplay: discard, then every turn draw / select first card / discard */
    if (f == 40) { input_inject(EV(IN_FIRE)); return; }
    if (f >= 100) {
        uint16_t ph = (uint16_t)((f - 100) % 60);
        if (ph == 10) input_inject(EV(IN_DRAW));
        else if (ph == 24) input_inject(EV(IN_FIRE));
        else if (ph == 32) input_inject(EV(IN_DISCARD));
    }
    return;
#elif SCRIPT_STEP == 13
    /* meld UI driven through the real input handlers (requires -DVICE_HOOKS):
     *   f76-80   select 2d,3s,4s and try to meld -> INVALID MELD message
     *   f116-120 select 9-10-J-Q-K clubs and meld -> opens the human
     *   f164-168 select 8c and add it to the table set of 8s
     *   f220-224 select 6h and swap the joker out of the table run
     * freeze at 80, 120, 168 or 224 for the four screenshots */
    switch (f) {
    case 40:  ui_hook_meld_demo(0); break;
    case 50: case 52: case 54: case 56: case 58: case 60: case 62:
              input_inject(EV(IN_RIGHT)); break;      /* focus -> 7 (2d) */
    case 64:  input_inject(EV(IN_FIRE)); break;       /* select 2d */
    case 66:  input_inject(EV(IN_RIGHT)); break;      /* 8 (3s) */
    case 68:  input_inject(EV(IN_FIRE)); break;
    case 70:  input_inject(EV(IN_RIGHT)); break;      /* 9 (4s) */
    case 72:  input_inject(EV(IN_FIRE)); break;
    case 76:  input_inject(EV(IN_MELD)); break;       /* invalid meld! */
    case 84:  input_inject(EV(IN_CANCEL)); break;     /* deselect all */
    case 90: case 92: case 94: input_inject(EV(IN_LEFT)); break; /* focus 9 -> 6 (Kc) */
    case 96:  input_inject(EV(IN_FIRE)); break;       /* select Kc */
    case 98:  input_inject(EV(IN_LEFT)); break;
    case 100: input_inject(EV(IN_FIRE)); break;       /* Qc */
    case 102: input_inject(EV(IN_LEFT)); break;
    case 104: input_inject(EV(IN_FIRE)); break;       /* Jc */
    case 106: input_inject(EV(IN_LEFT)); break;
    case 108: input_inject(EV(IN_FIRE)); break;       /* 10c */
    case 110: input_inject(EV(IN_LEFT)); break;
    case 112: input_inject(EV(IN_FIRE)); break;       /* 9c */
    case 116: input_inject(EV(IN_MELD)); break;       /* open with the pure run */
    case 130: case 132: case 134: case 136: case 138: case 140: case 142: case 144:
              input_inject(EV(IN_LEFT)); break;       /* focus -> 0 (6h) */
    case 148: input_inject(EV(IN_RIGHT)); break;      /* focus 1 (8c) */
    case 150: input_inject(EV(IN_FIRE)); break;       /* select 8c */
    case 154: input_inject(EV(IN_UP)); break;         /* hand -> actions */
    case 158: input_inject(EV(IN_UP)); break;         /* actions -> table (meld 0) */
    case 164: input_inject(EV(IN_FIRE)); break;       /* add 8c to the set */
    case 180: input_inject(EV(IN_DOWN)); break;       /* table -> actions */
    case 184: input_inject(EV(IN_DOWN)); break;       /* actions -> hand */
    case 186: case 188: case 190: case 192: case 194: case 196: case 198: case 200:
              input_inject(EV(IN_LEFT)); break;       /* focus -> 0 (6h) */
    case 204: input_inject(EV(IN_FIRE)); break;       /* select 6h */
    case 208: input_inject(EV(IN_UP)); break;         /* hand -> actions */
    case 212: input_inject(EV(IN_UP)); break;         /* actions -> table (meld 0) */
    case 216: input_inject(EV(IN_RIGHT)); break;      /* meld 1 */
    case 220: input_inject(EV(IN_FIRE)); break;       /* swap joker out */
    default: break;
    }
    return;
#elif SCRIPT_STEP == 14
    /* joker swap on an already-opened position (requires -DVICE_HOOKS):
     * focus starts on 6h, select it, go to table meld 1 (the joker run) and
     * fire -> the joker is swapped for 6h. Freeze at 84 for the screenshot. */
    switch (f) {
    case 40:  ui_hook_meld_demo(1); break;
    case 60:  input_inject(EV(IN_FIRE)); break;       /* select 6h */
    case 64:  input_inject(EV(IN_UP)); break;         /* hand -> actions */
    case 68:  input_inject(EV(IN_UP)); break;         /* actions -> table (meld 0) */
    case 72:  input_inject(EV(IN_RIGHT)); break;      /* meld 1 (joker run) */
    case 76:  input_inject(EV(IN_FIRE)); break;       /* swap joker out */
    case 100: input_inject(EV(IN_MELD)); break;       /* try to meld the loose joker alone: invalid */
    default: break;
    }
    return;
#elif SCRIPT_STEP == 11
    /* round-over screen: start a game, then jump straight to a human win
     * (requires -DVICE_HOOKS). Compile with -DSCRIPT_FREEZE=n to stop there. */
    if (f == 40) { input_inject(EV(IN_FIRE)); return; }
    if (f == 120) { ui_hook_game_over(1, -7); return; }
    return;
#elif SCRIPT_STEP == 12
    /* round-over screen: CPU wins (requires -DVICE_HOOKS) */
    if (f == 40) { input_inject(EV(IN_FIRE)); return; }
    if (f == 120) { ui_hook_game_over(0, -9); return; }
    return;
#elif SCRIPT_STEP == 15
    /* hand focus wrap-around: new game starts on card 0, LEFT wraps to the
     * last card (arrow sits over the rightmost card when frozen at 130) */
    if (f == 40) input_inject(EV(IN_FIRE));
    else if (f == 120) input_inject(EV(IN_LEFT));
    return;
#elif SCRIPT_STEP == 16
    /* pause -> SETTINGS -> toggle TABLE -> BACK -> RESUME must return to the
     * game (blue table; requires -DVICE_HOOKS). The table toggle writes
     * ZOLIKY.CFG while the sound IRQ keeps running during KERNAL I/O. */
    switch (f) {
    case 40:  input_inject(EV(IN_FIRE)); break;   /* NEW GAME */
    case 120: input_inject(EV(IN_MENU)); break;   /* pause menu */
    case 130: case 136: case 142: case 148:
              input_inject(EV(IN_DOWN)); break;   /* focus SETTINGS */
    case 154: input_inject(EV(IN_FIRE)); break;   /* enter SETTINGS */
    case 164: case 170:
              input_inject(EV(IN_DOWN)); break;   /* focus TABLE */
    case 176: input_inject(EV(IN_FIRE)); break;   /* toggle TABLE -> BLUE */
    case 190: input_inject(EV(IN_DOWN)); break;   /* focus BACK */
    case 196: input_inject(EV(IN_FIRE)); break;   /* back to pause menu */
    case 210: case 216: case 222: case 228:
              input_inject(EV(IN_UP)); break;     /* focus RESUME */
    case 234: input_inject(EV(IN_FIRE)); break;   /* resume -> game */
    case 245:
        if (ui_hook_screen() != SCR_GAME) {
            gfx_clear(COL_BLACK);
            for (;;) gfx_wait_frame();
        }
        break;
    default: break;
    }
    return;
#elif SCRIPT_STEP == 17
    /* direct pause -> RESUME must return to the game, not the title */
    if (f == 40) input_inject(EV(IN_FIRE));
    else if (f == 120) input_inject(EV(IN_MENU));
    else if (f == 132) input_inject(EV(IN_FIRE)); /* RESUME */
    else if (f == 145) {
        if (ui_hook_screen() != SCR_GAME) {
            gfx_clear(COL_BLACK);
            for (;;) gfx_wait_frame();
        }
    }
    return;
#elif SCRIPT_STEP == 18
    /* sound raster IRQ must keep ticking while KERNAL disk I/O blocks the
     * main loop: save settings, check the IRQ tick counter advanced. */
    if (f == 40) {
        uint16_t before = sound_hook_get_ticks();
        storage_save_settings();
        if (sound_hook_get_ticks() == before) {
            gfx_clear(COL_BLACK);
            for (;;) gfx_wait_frame();
        }
    }
    return;
#elif SCRIPT_STEP == 10
    /* slow, well-aligned autoplay: one full human turn every 200 frames, always
     * drawing from the stock and discarding the drawn card, so the CPU turn
     * always completes before the next cycle. Used to exercise CPU melding. */
    if (f == 40) { input_inject(EV(IN_FIRE)); return; }
    if (f >= 100) {
        uint16_t ph = (uint16_t)((f - 100) % 200);
        if (ph == 10) input_inject(EV(IN_DRAW));
        else if (ph == 30) input_inject(EV(IN_FIRE));
        else if (ph == 40) input_inject(EV(IN_DISCARD));
    }
    return;
#endif
    switch (f) {
#if SCRIPT_STEP == 0
    /* title -> new game -> select card 1 -> discard -> CPU turn */
    case 40:  input_inject(EV(IN_FIRE)); break;
    case 120: input_inject(EV(IN_RIGHT)); break;
    case 126: input_inject(EV(IN_FIRE)); break;
    case 140: input_inject(EV(IN_DISCARD)); break;
#elif SCRIPT_STEP == 1
    /* pause menu after new game */
    case 40:  input_inject(EV(IN_FIRE)); break;
    case 120: input_inject(EV(IN_MENU)); break;
#elif SCRIPT_STEP == 2
    /* help screen after new game */
    case 40:  input_inject(EV(IN_FIRE)); break;
    case 120: input_inject(EV(IN_HELP)); break;
#elif SCRIPT_STEP == 3
    /* settings: from title go to SETTINGS, toggle SFX off/on, MUSIC off, TABLE blue */
    case 40:  input_inject(EV(IN_DOWN)); break;    /* row 1 */
    case 46:  input_inject(EV(IN_DOWN)); break;    /* row 2 */
    case 52:  input_inject(EV(IN_RIGHT)); break;   /* right column row 2 = SETTINGS */
    case 58:  input_inject(EV(IN_FIRE)); break;    /* enter settings */
    case 80:  input_inject(EV(IN_FIRE)); break;    /* SOUND FX -> OFF */
    case 96:  input_inject(EV(IN_FIRE)); break;    /* SOUND FX -> ON */
    case 104: input_inject(EV(IN_DOWN)); break;
    case 110: input_inject(EV(IN_FIRE)); break;    /* MUSIC -> OFF */
    case 118: input_inject(EV(IN_DOWN)); break;
    case 124: input_inject(EV(IN_FIRE)); break;    /* TABLE -> BLUE */
#elif SCRIPT_STEP == 4
    /* new game, discard, wait for round 2 human draw phase, then SAVE GAME,
     * quit to title and CONTINUE the saved game */
    case 40:  input_inject(EV(IN_FIRE)); break;    /* NEW GAME */
    case 110: input_inject(EV(IN_RIGHT)); break;
    case 116: input_inject(EV(IN_FIRE)); break;
    case 130: input_inject(EV(IN_DISCARD)); break; /* CPU plays (~90 frames) */
    case 290: input_inject(EV(IN_DRAW)); break;    /* round 2: draw a card */
    case 320: input_inject(EV(IN_MENU)); break;    /* pause menu */
    case 350: input_inject(EV(IN_DOWN)); break;    /* SAVE GAME */
    case 358: input_inject(EV(IN_FIRE)); break;    /* save (disk I/O) */
    case 500: input_inject(EV(IN_DOWN)); break;
    case 508: input_inject(EV(IN_DOWN)); break;
    case 516: input_inject(EV(IN_DOWN)); break;
    case 524: input_inject(EV(IN_DOWN)); break;    /* QUIT TO TITLE */
    case 532: input_inject(EV(IN_FIRE)); break;    /* back to title */
    case 580: input_inject(EV(IN_DOWN)); break;    /* DIFFICULTY row */
    case 588: input_inject(EV(IN_DOWN)); break;    /* CONTINUE row */
    case 596: input_inject(EV(IN_FIRE)); break;    /* load saved game */
#elif SCRIPT_STEP == 5
    /* title -> INPUT TEST -> screenshot, then back -> HALL OF FAME */
    case 40:  input_inject(EV(IN_DOWN)); break;    /* row 1: DIFFICULTY */
    case 46:  input_inject(EV(IN_DOWN)); break;    /* row 2: CONTINUE */
    case 52:  input_inject(EV(IN_RIGHT)); break;   /* right column row 2: SETTINGS */
    case 58:  input_inject(EV(IN_UP)); break;      /* row 1: INPUT TEST */
    case 64:  input_inject(EV(IN_FIRE)); break;    /* open INPUT TEST */
    case 150: input_inject(EV(IN_MENU)); break;    /* back to title */
    case 190: input_inject(EV(IN_LEFT)); break;    /* col 0 row 1 */
    case 196: input_inject(EV(IN_DOWN)); break;
    case 202: input_inject(EV(IN_DOWN)); break;    /* HIGH SCORES */
    case 208: input_inject(EV(IN_FIRE)); break;
#elif SCRIPT_STEP == 6
    /* play several turns: discard, draw, discard ... to reach round 3+ */
    case 40:  input_inject(EV(IN_FIRE)); break;    /* new game */
    case 120: input_inject(EV(IN_FIRE)); break;    /* select card 0 */
    case 130: input_inject(EV(IN_DISCARD)); break; /* discard */
    case 260: input_inject(EV(IN_DRAW)); break;    /* round 2 draw */
    case 280: input_inject(EV(IN_FIRE)); break;    /* select card 0 */
    case 286: input_inject(EV(IN_DISCARD)); break;
    case 420: input_inject(EV(IN_DRAW)); break;    /* round 3 draw */
    case 440: input_inject(EV(IN_FIRE)); break;
    case 446: input_inject(EV(IN_FIRE)); break;
    case 452: input_inject(EV(IN_FIRE)); break;
    case 458: input_inject(EV(IN_MELD)); break;    /* try melding 3 cards */
#elif SCRIPT_STEP == 8
    /* deterministic human turn: new game, draw, select, discard, CPU turn.
     * compile with -DSCRIPT_FREEZE=n to stop at a given frame */
    case 40:  input_inject(EV(IN_FIRE)); break;    /* new game */
    case 150: input_inject(EV(IN_DRAW)); break;    /* draw from stock */
    case 190: input_inject(EV(IN_FIRE)); break;    /* select focused card */
    case 205: input_inject(EV(IN_DISCARD)); break; /* discard -> CPU turn */
#elif SCRIPT_STEP == 9
    /* deterministic CPU turn only: discard the first card, then let CPU play */
    case 40:  input_inject(EV(IN_FIRE)); break;    /* new game */
    case 150: input_inject(EV(IN_FIRE)); break;    /* select card 0 */
    case 160: input_inject(EV(IN_DISCARD)); break; /* discard -> CPU plays */
#endif
    default: break;
    }
}

int main(void)
{
    uint16_t seed, f = 0;

    enter_kernal_ram_mode();
    gfx_init();
    sound_irq_init();
    seed = rng_mix((uint16_t)((sid.random << 8) | vic.raster),
                   (uint16_t)(cia1.tb ^ (uint16_t)(cia1.todt << 8)));
    rng_seed(seed);
#ifdef FIXED_SEED
    rng_seed((uint16_t)FIXED_SEED);
#endif
    storage_defaults();
    storage_load_settings();
    snd_sfx_on = cfg.sfx_on ? true : false;
    snd_music_on = cfg.music_on ? true : false;
    sound_init();
    input_init();
    storage_probe_save();
    ui_init();
    for (;;) {
        gfx_wait_frame();
        input_poll();
        script(f++);
        ui_frame();
#if SCRIPT_FREEZE > 0
        /* stop the world right after the target frame has been fully drawn, so a
         * late screenshot shows exactly that frame no matter how slow the host is */
        if (f > SCRIPT_FREEZE) {
            for (;;) gfx_wait_frame();
        }
#endif
    }
    return 0;
}
