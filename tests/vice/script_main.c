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
#include "../../src/c64/assets.h"
#include "../../src/c64/gfx.h"
#include "../../src/c64/input.h"
#include "../../src/c64/sound.h"
#include "../../src/c64/storage.h"
#include "../../src/c64/iec.h"
#include "../../src/c64/ui.h"

#pragma heapsize(0)
#pragma stacksize(683)
/* scripted builds carry test-only code in main; the region layout matches
 * production (ro_gap_ai/bss_ai share $A51B-$BA00, ro_gap_hi/bss_high share
 * $C01D-$C622) and tools/check_map.py validates each scripted map/asm pair
 * after compilation */
#pragma section( iec_code, 0 )
#pragma region( main, 0x0880, 0xA50C, , , {iec_code, code, data, bss, stack} )
#pragma section( bss_high, 0, , , bss )
#pragma section( bss_ai, 0, , , bss )
#pragma section( ai_code, 0 )
/* small read-only tables packed at the start of the working-state regions */
#pragma section( ro_gap_low, 0 )
#pragma section( ro_gap_mid, 0 )
#pragma section( ro_gap_ai, 0 )
#pragma section( ro_gap_hi, 0 )
/* relocated BAL8TRO music blob (see tools/music/gen_music.py) */
#pragma section( mus_boot, 0 )
#pragma section( mus_r1, 0 )
#pragma section( mus_r2, 0 )
#pragma region( ro_gap_low, 0xA50C, 0xA51B, , , {ro_gap_low} )
#pragma region( bss_ai, 0xA51B, 0xBA00, , , {ro_gap_ai, bss_ai, ai_code} )
#pragma region( ro_gap_mid, 0xC000, 0xC01D, , , {ro_gap_mid} )
#pragma region( bss_high, 0xC01D, 0xC622, , , {ro_gap_hi, bss_high} )
#pragma region( mus_boot, 0xCC00, 0xD000, , , {mus_boot} )
#pragma region( mus_r1, 0xBA00, 0xC000, , , {mus_r1} )
#pragma region( mus_r2, 0xC622, 0xCC00, , , {mus_r2} )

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
extern uint8_t ui_hook_joker_add_ok(void);
extern void ui_hook_sort_demo(void);
extern uint8_t ui_hook_sort_ok(void);
extern uint8_t ui_hook_ghost_suit_ok(void);
extern uint8_t ui_hook_select_step(uint8_t phase);
extern void ui_hook_focus_jump_demo(void);
extern uint8_t ui_hook_focus_jump_ok(uint8_t phase);
extern void ui_hook_nav_demo(void);
extern uint8_t ui_hook_nav_check(uint8_t phase);
extern void ui_hook_nav_nomeld(void);
extern void game_start_new(void);
extern uint8_t ui_hook_screen(void);
extern uint16_t sound_hook_get_ticks(void);
extern void ui_hook_cpu_ai_setup(void);
extern uint8_t ui_hook_cpu_ai_ok(void);
extern void ui_hook_cpu_budget_test(void);
extern void ui_hook_frame_budget(void);
extern void ui_hook_keyedge_setup(void);
extern uint8_t ui_hook_keyedge_ok(void);
extern void ui_hook_wide_meld(void);
extern void ui_hook_win_demo(void);
extern uint8_t ui_hook_win_ok(void);
extern uint8_t ui_hook_wrap_test(void);
extern uint8_t ui_hook_corrupt_save(void);
extern uint8_t ui_hook_meld_focus_test(void);
extern uint8_t sound_hook_music_state(void);
extern uint8_t sound_hook_music_ticks_get(void);
#endif

static uint8_t rti_opcode = 0x40;

#if SCRIPT_STEP == 49
/* the top-right ROUND counter's one-digit cell (row 0 col 38, compact glyph) */
static uint8_t script49_digit_ok(uint8_t digit)
{
    volatile uint8_t *scr = (volatile uint8_t *)0xCC00u;
    volatile uint8_t *cell = (volatile uint8_t *)0xE000u + (uint16_t)(38u * 8u);
    const uint8_t *g = font_glyphs[digit - 32];
    if (scr[38] != (uint8_t)((COL_YELLOW << 4) | COL_BLUE)) return 0;
    if (cell[0] != 0 || cell[1] != g[0] || cell[2] != g[1] ||
        cell[3] != g[2] || cell[4] != g[3] || cell[5] != g[4] ||
        cell[6] != g[6] || cell[7] != 0) return 0;
    return 1;
}
#endif

#if SCRIPT_STEP == 28
static void script28_fail(void)
{
    gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
    for (;;) gfx_wait_frame();
}

static uint8_t script28_on(void)
{
    return (ui_hook_screen() == SCR_TITLE && sound_hook_music_state()) ? 1 : 0;
}

static uint8_t script28_off(void)
{
    return (ui_hook_screen() == SCR_TITLE && !sound_hook_music_state() && !snd_music_on) ? 1 : 0;
}
#endif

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
#if SCRIPT_STEP == 4
    /* new game, discard, wait for round 2 human draw phase, then SAVE GAME,
     * quit to title and CONTINUE the saved game */
    {
        static const uint16_t frames[] = {
            40, 110, 116, 130, 290, 320, 350, 358,
            500, 508, 516, 524, 532, 580, 588, 596
        };
        static const uint8_t acts[] = {
            IN_FIRE, IN_RIGHT, IN_FIRE, IN_DISCARD, IN_DRAW, IN_MENU,
            IN_DOWN, IN_FIRE, IN_DOWN, IN_DOWN, IN_DOWN, IN_DOWN,
            IN_FIRE, IN_DOWN, IN_DOWN, IN_FIRE
        };
        uint8_t i;
        for (i = 0; i < sizeof(acts); i++) {
            if (f == frames[i]) { input_inject(EV(acts[i])); return; }
        }
    }
    return;
#elif SCRIPT_STEP == 7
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
     * compact byte stream: ((frame_delta / 2) << 4) | IN_* action */
    {
        static const uint8_t s13_tab[] = { 83, 19, 19, 19, 19, 19, 19, 20, 19, 20, 19, 20, 39, 78, 50, 18, 18, 20, 18, 20, 18, 20, 18, 20, 18, 20, 39, 114, 18, 18, 18, 18, 18, 18, 18, 35, 20, 32, 32, 52 };
        uint8_t i, fr = 40;
        if (f == 40) { ui_hook_meld_demo(0); return; }
        for (i = 0; i < sizeof(s13_tab); i++) {
            fr = (uint8_t)(fr + ((s13_tab[i] >> 4) << 1));
            if (fr == f) { input_inject(EV(s13_tab[i] & 15)); return; }
            if (fr > f) return;
        }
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
    case 68:  input_inject(EV(IN_UP)); break;         /* actions -> table (jumps to meld 1) */
    case 76:  input_inject(EV(IN_FIRE)); break;       /* swap joker out */
    case 100: input_inject(EV(IN_MELD)); break;       /* try to meld the loose joker alone: invalid */
    default: break;
    }
    return;
#elif SCRIPT_STEP == 11
    /* round-over screen: start a game, jump straight to a human win and
     * toggle the choice (requires -DVICE_HOOKS). */
    if (f == 40) input_inject(EV(IN_FIRE));
    else if (f == 120) ui_hook_game_over(1, -7);
    else if (f == 150) input_inject(EV(IN_RIGHT));
    else if (f == 160) input_inject(EV(IN_LEFT));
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
#elif SCRIPT_STEP == 19
    /* settings: MUSIC OFF (silences all music voices), wait silent, MUSIC ON
     * (restarts the track cleanly), then back to title with music playing */
    switch (f) {
    case 40:  input_inject(EV(IN_DOWN)); break;
    case 46:  input_inject(EV(IN_DOWN)); break;
    case 52:  input_inject(EV(IN_RIGHT)); break;
    case 58:  input_inject(EV(IN_FIRE)); break;    /* enter SETTINGS */
    case 80:  input_inject(EV(IN_DOWN)); break;    /* focus MUSIC */
    case 90:  input_inject(EV(IN_FIRE)); break;    /* MUSIC -> OFF */
    case 200: input_inject(EV(IN_FIRE)); break;    /* MUSIC -> ON */
    case 240: input_inject(EV(IN_DOWN)); break;    /* TABLE */
    case 250: input_inject(EV(IN_DOWN)); break;    /* BACK */
    case 260: input_inject(EV(IN_FIRE)); break;    /* return to title */
    default: break;
    }
    return;
#elif SCRIPT_STEP == 16
    /* pause -> SETTINGS -> toggle TABLE -> BACK -> RESUME must return to the
     * game (blue table; requires -DVICE_HOOKS). The table toggle writes
     * ZOLIKY.CFG while the sound IRQ keeps running during KERNAL I/O.
     * Compact byte stream from frame 120: ((delta / 2) << 4) | IN_* action. */
    {
        static const uint8_t s16_tab[] = {
            13, 81, 49, 49, 49, 52, 81, 49, 52, 113, 52, 112, 48, 48, 48, 52
        };
        uint8_t i, fr = 120;
        if (f == 40) { input_inject(EV(IN_FIRE)); return; }
        if (f == 245) {
            if (ui_hook_screen() != SCR_GAME) {
                gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
                for (;;) gfx_wait_frame();
            }
            return;
        }
        for (i = 0; i < sizeof(s16_tab); i++) {
            fr = (uint8_t)(fr + ((s16_tab[i] >> 4) << 1));
            if (fr == f) { input_inject(EV(s16_tab[i] & 15)); return; }
            if (fr > f) return;
        }
    }
    return;
#elif SCRIPT_STEP == 17
    /* direct pause -> RESUME must return to the game, not the title */
    if (f == 40) input_inject(EV(IN_FIRE));
    else if (f == 120) input_inject(EV(IN_MENU));
    else if (f == 132) input_inject(EV(IN_FIRE)); /* RESUME */
    else if (f == 145) {
        if (ui_hook_screen() != SCR_GAME) {
            gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
            for (;;) gfx_wait_frame();
        }
    }
    return;
#elif SCRIPT_STEP == 18
    /* The raster sound IRQ must keep ticking at 50 Hz during disk I/O: the
     * settings write takes ~137 PAL frames, so require at least 64 ticks
     * while inside storage_save_settings() (blocking KERNAL routines would
     * advance the counter by only a handful). */
    if (f == 40) {
        uint16_t before = sound_hook_get_ticks();
        uint16_t after;
        storage_save_settings();
        after = sound_hook_get_ticks();
        if ((uint16_t)(after - before) < 64u) {
            gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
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
#elif SCRIPT_STEP == 20
    /* round-3 CPU AI through the real UI loop (requires -DVICE_HOOKS): a
     * 13-card hard hand exercises the deepest recursive DP stack path */
    if (f == 40) { ui_hook_cpu_ai_setup(); return; }
    if (f >= 600 && !ui_hook_cpu_ai_ok()) {
        gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
        for (;;) gfx_wait_frame();
    }
    return;
#elif SCRIPT_STEP == 23
    /* failed settings write: title -> SETTINGS -> toggle SFX; the background
     * idle save job must fail and surface SAVE FAILED on the settings screen */
    switch (f) {
    case 40: input_inject(EV(IN_DOWN)); break;
    case 46: input_inject(EV(IN_DOWN)); break;
    case 52: input_inject(EV(IN_RIGHT)); break;
    case 58: input_inject(EV(IN_FIRE)); break;
    case 80: input_inject(EV(IN_FIRE)); break;
    case 420:
        if (storage_status() != STOR_FAILED) {
            gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
            for (;;) gfx_wait_frame();
        }
        break;
    default: break;
    }
    return;
#elif SCRIPT_STEP == 22
    /* worst-case AI work budget (requires -DVICE_HOOKS); the scenario uses
     * VICE monitor cycle counts between the two marker stores */
    if (f == 40) ui_hook_cpu_budget_test();
    return;
#elif SCRIPT_STEP == 25
    /* worst-case scheduler pass for VICE cycle measurement (requires -DVICE_HOOKS) */
    if (f == 40) ui_hook_frame_budget();
    return;
#elif SCRIPT_STEP == 26
    /* key edge injected by VICE during the heaviest redraw must survive the
     * busy scheduler and select the focused hand card once it completes */
    if (f == 40) { ui_hook_keyedge_setup(); return; }
    if (f == 45 && !ui_hook_keyedge_ok()) {
        gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
        for (;;) gfx_wait_frame();
    }
    return;
#elif SCRIPT_STEP == 27
    /* 14-card run rendering clamp (requires -DVICE_HOOKS): validates that the
     * clipped meld writes nothing past the meld area, then repaints the game
     * screen for the screenshot */
    if (f == 40) ui_hook_wide_meld();
    return;
#elif SCRIPT_STEP == 28
    /* title music must restart after a finished game when enabled and stay
     * silent when MUSIC is OFF (requires -DVICE_HOOKS) */
    {
        static const uint8_t tab[] = {
            0x04, 0xEE, 0xF1, 0x11, 0x13, 0x14, 0x31, 0x14,
            0x21, 0x11, 0x14, 0xB2, 0x10, 0x10, 0x14, 0xEE
        };
        static uint8_t base;
        uint8_t i, fr = 40;
        if (f == 64 || f == 172) { ui_hook_game_over(1, -7); return; }
        if (f == 68) base = sound_hook_music_ticks_get();
        if (f == 92 && (!script28_on() ||
                        (uint8_t)(sound_hook_music_ticks_get() - base) < 15))
            script28_fail();
        if (f == 138) {
            if (!script28_off()) script28_fail();
            base = sound_hook_music_ticks_get();
        }
        if (f == 198 && (!script28_off() || sound_hook_music_ticks_get() != base))
            script28_fail();
        for (i = 0; i < sizeof(tab); i++) {
            fr = (uint8_t)(fr + ((tab[i] >> 4) << 1));
            if (fr == f) { input_inject(EV(tab[i] & 15)); return; }
            if (fr > f) return;
        }
    }
    return;
#elif SCRIPT_STEP == 24
    /* verify the DOS error channel check rejects a non-00 status: OPEN a
     * missing file leaves status 62, which iec_disk_status_ok() must reject */
    if (f == 40) {
        if (!iec_disk_open("@0:NOFILE,P,R") || iec_disk_status_ok()) {
            gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
            for (;;) gfx_wait_frame();
        }
        iec_disk_close();
    }
    return;
#elif SCRIPT_STEP == 29
    /* melding the whole hand through real inputs must open the round-over
     * screen (task 3 regression; requires -DVICE_HOOKS) */
    switch (f) {
    case 40: ui_hook_win_demo(); break;
    case 50: input_inject(EV(IN_FIRE)); break;
    case 54: input_inject(EV(IN_RIGHT)); break;
    case 58: input_inject(EV(IN_FIRE)); break;
    case 62: input_inject(EV(IN_RIGHT)); break;
    case 66: input_inject(EV(IN_FIRE)); break;
    case 70: input_inject(EV(IN_MELD)); break;
    case 110:
        if (!ui_hook_win_ok()) {
            gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
            for (;;) gfx_wait_frame();
        }
        break;
    default: break;
    }
    return;
#elif SCRIPT_STEP == 30
    /* hand focus wrap must redraw both disjoint ranges in four scheduler
     * jobs (task 18 regression; requires -DVICE_HOOKS) */
    if (f == 40 && !ui_hook_wrap_test()) {
        gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
        for (;;) gfx_wait_frame();
    }
    return;
#elif SCRIPT_STEP == 31
    /* background settings save must not block the UI: while the job is in
     * its drive-busy wait, MENU must leave settings for the title screen
     * immediately while the status is still STOR_SAVING (requires VICE_HOOKS) */
    {
        static uint8_t ph;
        switch (f) {
        case 40: input_inject(EV(IN_DOWN)); return;
        case 46: input_inject(EV(IN_DOWN)); return;
        case 52: input_inject(EV(IN_RIGHT)); return;
        case 58: input_inject(EV(IN_FIRE)); return;
        case 80: input_inject(EV(IN_FIRE)); return;
        default: break;
        }
        if (ph == 0 && f > 80 && storage_status() == STOR_SAVING &&
            ui_hook_screen() == SCR_SETTINGS && !iec_data_ready()) {
            input_inject(EV(IN_MENU));
            ph = 1;
            return;
        }
        if (ph == 1) {
            ph = 2;
            if (ui_hook_screen() != SCR_TITLE || storage_status() != STOR_SAVING) {
                gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
                for (;;) gfx_wait_frame();
            }
            return;
        }
        if (ph == 2 && storage_status() == STOR_SAVED) {
            ph = 3;
            return;
        }
        if (f == 480 && ph != 3) {
            gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
            for (;;) gfx_wait_frame();
        }
    }
    return;
#elif SCRIPT_STEP == 32
    /* semantic-invalid save with valid header/checksum must be rejected
     * transactionally by storage_load_game() (requires -DVICE_HOOKS) */
    if (f == 40 && !ui_hook_corrupt_save()) {
        gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
        for (;;) gfx_wait_frame();
    }
    return;
#elif SCRIPT_STEP == 33
    /* meld focus move must recolour only the old/new meld borders in one job
     * without repainting card faces (requires -DVICE_HOOKS) */
    if (f == 40 && !ui_hook_meld_focus_test()) {
        gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
        for (;;) gfx_wait_frame();
    }
    return;
#elif SCRIPT_STEP == 34
    /* title menu focus moves must repaint only the old/new items: three
     * moves (down, down, right) let the scenario trace title_draw_menu once,
     * title_draw_hint once and title_draw_item 7 + 3*2 = 13 times */
    switch (f) {
    case 40: input_inject(EV(IN_DOWN)); break;
    case 46: input_inject(EV(IN_DOWN)); break;
    case 52: input_inject(EV(IN_RIGHT)); break;
    default: break;
    }
    return;
#elif SCRIPT_STEP == 45
    /* sorting H,D,C must alternate colours as H,C,D with jokers first */
    switch (f) {
    case 40: ui_hook_sort_demo(); break;
    case 60: input_inject(EV(IN_SORT)); break;
    case 110:
        if (!ui_hook_sort_ok()) {
            gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
            for (;;) gfx_wait_frame();
        }
        break;
    default: break;
    }
    return;
#elif SCRIPT_STEP == 46
    /* ghost joker mini cards must show the represented suit in the visible
     * left half of an overlapped table meld card */
    if (f == 40 && !ui_hook_ghost_suit_ok()) {
        gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
        for (;;) gfx_wait_frame();
    }
    return;
#elif SCRIPT_STEP == 44
    /* adding the card represented by a table joker during the unopened
     * opening turn returns the joker to hand with the must-meld obligation */
    switch (f) {
    case 40: ui_hook_meld_demo(2); break;
    case 60: input_inject(EV(IN_FIRE)); break;  /* select 6H */
    case 64: input_inject(EV(IN_UP)); break;    /* hand -> actions */
    case 68: input_inject(EV(IN_UP)); break;    /* actions -> table (jumps to meld 1) */
    case 76: input_inject(EV(IN_FIRE)); break;  /* add 6H, returns joker */
    case 110:
        if (!ui_hook_joker_add_ok()) {
            gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
            for (;;) gfx_wait_frame();
        }
        break;
    default: break;
    }
    return;
#elif SCRIPT_STEP == 47
    /* selecting/deselecting the focused hand card must recolour only its
     * outline/mark in colour RAM without clearing/redrawing the card face */
    switch (f) {
    case 40: game_start_new(); break;
    case 60: if (!ui_hook_select_step(0)) goto fail47; break;
    case 61: input_inject(EV(IN_FIRE)); break;
    case 70: if (!ui_hook_select_step(1)) goto fail47; break;
    case 71: input_inject(EV(IN_FIRE)); break;
    case 80: if (!ui_hook_select_step(2)) goto fail47; break;
    default: return;
    }
    return;
fail47:
    gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
    for (;;) gfx_wait_frame();
#elif SCRIPT_STEP == 48
    /* selecting 7H and navigating up from the action bar must focus the
     * first meld that can take it (meld 1, skipping the set of 8s) */
    switch (f) {
    case 40: ui_hook_focus_jump_demo(); break;
    case 60: input_inject(EV(IN_FIRE)); break;  /* select 7H */
    case 64: input_inject(EV(IN_UP)); break;    /* hand -> actions */
    case 68: input_inject(EV(IN_UP)); break;    /* actions -> table -> meld 1 */
    case 80: if (!ui_hook_focus_jump_ok(0)) goto fail48; break;
    case 90: input_inject(EV(IN_FIRE)); break;  /* add 7H to meld 1 */
    case 120: if (!ui_hook_focus_jump_ok(1)) goto fail48; break;
    default: return;
    }
    return;
fail48:
    gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
    for (;;) gfx_wait_frame();
#elif SCRIPT_STEP == 49
    /* the top-right ROUND counter must repaint when the CPU discards and
     * advances the round: play through rounds 1 -> 2 -> 3 via real inputs
     * (same timings as scenario 06; fail by blanking the screen) */
    switch (f) {
    case 40:  input_inject(EV(IN_FIRE)); break;    /* new game */
    case 100: if (!script49_digit_ok('1')) goto fail49; break;
    case 120: input_inject(EV(IN_FIRE)); break;    /* select card 0 */
    case 130: input_inject(EV(IN_DISCARD)); break; /* CPU -> round 2 */
    case 260: if (!script49_digit_ok('2')) goto fail49; break;
    case 270: input_inject(EV(IN_DRAW)); break;    /* round 2 draw */
    case 292: input_inject(EV(IN_FIRE)); break;    /* select drawn card */
    case 300: input_inject(EV(IN_DISCARD)); break; /* CPU -> round 3 */
    case 440: if (!script49_digit_ok('3')) goto fail49; break;
    default: return;
    }
    return;
fail49:
    gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
    for (;;) gfx_wait_frame();
#elif SCRIPT_STEP == 50
    /* hand -> action bar -> table must focus table melds only: with stock,
     * discard and a face-up Jolly Card present, Up twice lands on meld 0,
     * Right/Left cycle only the two melds, Down returns to the action bar,
     * and Up with no melds stays on the action bar (fail blanks the screen) */
    switch (f) {
    case 40: ui_hook_nav_demo(); break;
    case 60: input_inject(EV(IN_UP)); break;      /* hand -> actions */
    case 70: if (!ui_hook_nav_check(0)) goto fail50; break;
    case 72: input_inject(EV(IN_UP)); break;      /* actions -> meld 0 */
    case 82: if (!ui_hook_nav_check(1)) goto fail50; break;
    case 84: input_inject(EV(IN_RIGHT)); break;   /* meld 0 -> meld 1 */
    case 94: if (!ui_hook_nav_check(2)) goto fail50; break;
    case 96: input_inject(EV(IN_RIGHT)); break;   /* wrap -> meld 0 */
    case 106: if (!ui_hook_nav_check(1)) goto fail50; break;
    case 108: input_inject(EV(IN_LEFT)); break;   /* wrap -> meld 1 */
    case 118: if (!ui_hook_nav_check(2)) goto fail50; break;
    case 120: input_inject(EV(IN_DOWN)); break;   /* table -> actions */
    case 130: if (!ui_hook_nav_check(0)) goto fail50; break;
    case 132: ui_hook_nav_nomeld(); break;
    case 134: input_inject(EV(IN_UP)); break;     /* no melds: stay actions */
    case 144: if (!ui_hook_nav_check(3)) goto fail50; break;
    default: return;
    }
    return;
fail50:
    gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
    for (;;) gfx_wait_frame();
#endif
    switch (f) {
#if SCRIPT_STEP == 0
    /* title -> new game -> select card 1 -> discard -> CPU turn */
    case 40:  input_inject(EV(IN_FIRE)); break;
    case 120: input_inject(EV(IN_RIGHT)); break;
    case 126: input_inject(EV(IN_FIRE)); break;
    case 140: input_inject(EV(IN_DISCARD)); break;
#elif SCRIPT_STEP == 1
    /* pause menu after new game, then two focus moves */
    case 40:  input_inject(EV(IN_FIRE)); break;
    case 120: input_inject(EV(IN_MENU)); break;
    case 130: input_inject(EV(IN_UP)); break;
    case 136: input_inject(EV(IN_DOWN)); break;
#elif SCRIPT_STEP == 2
    /* help screen after new game, then three page changes */
    case 40:  input_inject(EV(IN_FIRE)); break;
    case 120: input_inject(EV(IN_HELP)); break;
    case 126: input_inject(EV(IN_RIGHT)); break;
    case 132: input_inject(EV(IN_RIGHT)); break;
    case 138: input_inject(EV(IN_LEFT)); break;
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
    music_boot_copy();
    gfx_init();
    sound_irq_init();
    seed = rng_mix((uint16_t)((sid.random << 8) | vic.raster),
                   (uint16_t)(cia1.tb ^ (uint16_t)(cia1.todt << 8)));
    rng_seed(seed);
#ifdef FIXED_SEED
    rng_seed((uint16_t)FIXED_SEED);
#endif
    storage_defaults();
#if SCRIPT_STEP == 99
    /* read-wedge recovery exercises the real boot config/save probes */
    storage_load_settings();
    snd_sfx_on = cfg.sfx_on ? true : false;
    snd_music_on = cfg.music_on ? true : false;
#else
    /* scripted scenarios start from default settings and no save */
    snd_sfx_on = true;
    snd_music_on = true;
#endif
    sound_init();
    input_init();
#if SCRIPT_STEP == 99
    storage_probe_save();
#endif
    ui_init();
#if SCRIPT_STEP == 21
    /* real port-2 joystick lines are injected by the VICE I/O simulation
     * (jpdb) before main and changed by watchpoints on CFF0-CFF5; verify
     * active-low CIA1 PRA input-mode sampling, action decode, edge events
     * and keyboard ghost masking for each direction, fire, all, release */
    {
        static const uint8_t vals[6] = { 0x1E, 0x1D, 0x1B, 0x17, 0x0F, 0x00 };
        uint8_t i, a, k, raw, prev = 0x1F;
        for (i = 0; i < 6; i++) {
            input_poll();
            raw = input_joy_raw;
            if (raw != vals[i]) goto fail;
            for (a = 0; a < IN_COUNT; a++) {
                uint8_t bit = (uint8_t)(1u << a);
                uint8_t want = (a < 5 && (raw & bit) == 0) ? 1 : 0;
                uint8_t ev = (want && (prev & bit)) ? 1 : 0;
                if (input_held[a] != want || input_event(a) != ev) goto fail;
            }
            for (k = 0; k < 8; k++) {
                if (input_key_cols[k] != 0xFF) goto fail;
            }
            prev = raw;
            *((volatile uint8_t *)(0xCFF0 + (i < 5 ? i : 5))) = 0;
        }
        input_poll();
        if (input_joy_raw != 0x1F) goto fail;
        for (a = 0; a < IN_COUNT; a++) {
            if (input_held[a] || input_event(a)) goto fail;
        }
        for (k = 0; k < 8; k++) {
            if (input_key_cols[k] != 0xFF) goto fail;
        }
        for (;;) gfx_wait_frame();
    }
fail:
    gfx_box(0, 0, 40, 25, COL_BLACK, COL_BLACK);
    for (;;) gfx_wait_frame();
#endif
    input_start_irq();
    for (;;) {
        gfx_wait_frame();
        if (!ui_busy()) {
            input_poll();
            script(f++);
        }
        ui_frame();
        storage_tick();
#if SCRIPT_FREEZE > 0
        /* stop the world right after the target frame has been fully drawn, so a
         * late screenshot shows exactly that frame no matter how slow the host is */
        if (f > SCRIPT_FREEZE && !ui_busy()) {
            for (;;) gfx_wait_frame();
        }
#endif
    }
    return 0;
}
