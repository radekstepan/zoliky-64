/*
 * ui.c - screen dispatcher, shared UI state/strings and common helpers
 *
 * The screen implementations live in one module each:
 * ui_title.c, ui_game.c + ui_game_render.c, ui_help.c, ui_menu.c,
 * ui_settings.c, ui_hof.c, ui_diag.c and ui_over.c. Shared art primitives are
 * in ui_art.c and all bounded string building is in src/game/text.c.
 */
#include "ui_internal.h"
#include "gfx.h"
#include "input.h"
#include "sound.h"
#include "storage.h"
#include "../game/text.h"

/* shared strings (placed in data/ro_gap sections to fit the memory map) */
#pragma data( data )
const char *const diff_names[3] = { "EASY", "NORMAL", "HARD" };
const char *const disk_fail_msg = "SAVE FAILED - CHECK DRIVE 8!";
const char logo_text[] = "ZOLIKY/64";
const char howto_play_msg[] = "HOW TO PLAY";
const char no_save_msg[] = "NO SAVED GAME ON DISK";
const char load_fail_msg[] = "CANNOT LOAD SAVED GAME";
/* shared strings: keep one copy of repeated literals in the main data region */
const char txt_diff[] = "DIFF ";
const char txt_jolly[] = "JOLLY";
const char txt_up[] = "UP";
const char txt_down[] = "DOWN";
const char txt_left[] = "LEFT";
const char txt_right[] = "RIGHT";
const char txt_fire[] = "FIRE";
const char txt_menu[] = "MENU";
const char txt_on[] = "ON";
const char txt_off[] = "OFF";
const char txt_cards_left[] = " CARDS LEFT.";
const char txt_space[] = " ";
const char txt_slash[] = "/";
#pragma data( ro_gap_ai )
const char settings_msg[] = "SETTINGS";
#pragma data( ro_gap_hi )
const char loading_msg[] = "LOADING SAVED GAME...";
#pragma data( data )

/* game state and UI buffers live in the always-visible $C000-$CBFF region (bss_high) */
#pragma section( bss_high, 0, , , bss )
#pragma bss( bss_high )
GameState game;
TextBuf sbuf;
#pragma bss( bss )

/* shared screen state and message buffers live in the AI region */
#pragma section( bss_ai, 0 , , , bss )
#pragma bss( bss_ai )
uint8_t screen;
uint8_t return_scr;
uint8_t table_color;
char tm_msg[UI_MSG_CAP];
uint8_t tm_msgColor;
static uint8_t ui_status_seen;
#pragma bss( bss )

UI_STATIC_ASSERT(sbuf_cap, sizeof(sbuf.data) == TEXT_CAP);
UI_STATIC_ASSERT(sbuf_len_u8, sizeof(sbuf.len) == 1);
UI_STATIC_ASSERT(tm_msg_cap, sizeof(tm_msg) == UI_MSG_CAP);

void ui_temp_msg(const char *s, uint8_t color)
{
    text_copy(tm_msg, UI_MSG_CAP, s);
    tm_msgColor = color;
}

/* saving/saved/failure status row (also used by the round-over screen) */
bool disk_status_row(uint8_t row)
{
    uint8_t st = storage_status();
    ui_status_seen = st;
    /* clear only the box interior so the left/right borders stay intact */
    gfx_bar(1, row, 38, 1, COL_BLUE, COL_BLUE);
    if (st == STOR_FAILED) {
        gfx_text_center(row, disk_fail_msg, COL_LTRED, COL_BLUE);
    } else if (st == STOR_SAVING) {
        gfx_text_center(row, "SAVING TO DISK...", COL_YELLOW, COL_BLUE);
    } else {
        return false;
    }
    return true;
}

void ui_leave_overlay(void)
{
    if (screen == SCR_SETTINGS) storage_flush_settings();
    if (return_scr == SCR_MENU) {
        screen = SCR_MENU;
        return_scr = SCR_GAME;
        tm_msg[0] = 0;
        menu_draw();
        input_flush();
    } else if (return_scr == SCR_TITLE) {
        screen = SCR_TITLE;
        input_flush();
        title_draw_backdrop();
    } else {
        screen = SCR_GAME;
        game_schedule_full();
        input_flush();
    }
}

void ui_init(void)
{
    table_color = cfg.table_color;
    snd_sfx_on = cfg.sfx_on ? true : false;
    snd_music_on = cfg.music_on ? true : false;
    g_zone = ZONE_NONE;
    g_dirty = 0;
    g_dirty2 = 0;
    g_msg[0] = 0;
    g_msgTimer = 0;
    g_cpuState = 0;
    g_cpuTimer = 0;
    g_cpuFlashTimer = 0;
    ui_status_seen = storage_status();
    ui_enter_title();
}

void ui_frame(void)
{
    uint8_t st = storage_status();
    if (st != ui_status_seen) {
        ui_status_seen = st;
        if (screen == SCR_SETTINGS) settings_draw_status();
        else if (screen == SCR_OVER) over_draw_status();
        else if (st == STOR_FAILED) {
            if (screen == SCR_TITLE) {
                ui_temp_msg(disk_fail_msg, COL_LTRED);
                title_draw_hint();
            } else if (screen == SCR_MENU) {
                ui_temp_msg(disk_fail_msg, COL_LTRED);
                menu_draw_message();
            } else if (screen == SCR_GAME) {
                g_set_msg(disk_fail_msg, COL_LTRED, 120);
            }
        }
    }
    switch (screen) {
    case SCR_TITLE: ui_title_frame(); break;
    case SCR_GAME: ui_game_frame(); break;
    case SCR_HELP: ui_help_frame(); break;
    case SCR_MENU: ui_menu_frame(); break;
    case SCR_SETTINGS: ui_settings_frame(); break;
    case SCR_HOF: ui_hof_frame(); break;
    case SCR_DIAG: ui_diag_frame(); break;
    case SCR_OVER: ui_over_frame(); break;
    default: break;
    }
}

#if defined(VICE_HOOKS) && (!defined(SCRIPT_STEP) || SCRIPT_STEP == 16 || SCRIPT_STEP == 17 || SCRIPT_STEP == 28 || SCRIPT_STEP == 31)
/* test-build-only hook used by tests/vice/script_main.c (never compiled into
 * the shipped PRG): inspect the current screen */
uint8_t ui_hook_screen(void)
{
    return screen;
}
#endif
