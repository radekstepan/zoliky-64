/*
 * ui_menu.c - pause menu overlay
 */
#include "ui_internal.h"
#include "gfx.h"
#include "assets.h"
#include "input.h"
#include "sound.h"
#include "storage.h"
#include "../game/engine.h"
#include "../game/text.h"

#pragma section( bss_ai, 0, , , bss )
#pragma bss( bss_ai )
static uint8_t m_sel;
#pragma bss( bss )

#define MENU_ITEMS 6
static const char *const menu_labels[MENU_ITEMS] = {
    "RESUME", "SAVE GAME", "LOAD GAME", howto_play_msg, settings_msg, "QUIT TO TITLE"
};

static uint8_t menu_enabled(uint8_t i)
{
    if (i == 2) return save_exists ? 1 : 0;
    if (i == 1) return (game.turn == TURN_HUMAN && game.lastWinner == WIN_NONE) ? 1 : 0;
    return 1;
}

static void menu_draw_item(uint8_t i)
{
    uint8_t row = (uint8_t)(7 + i * 2);
    if (i == m_sel) {
        draw_highlight(9, row, 22, menu_labels[i]);
    } else {
        gfx_bar(9, row, 22, 1, COL_BLUE, COL_BLUE);
        gfx_text_c6(11, row, menu_labels[i],
                    menu_enabled(i) ? COL_CYAN : COL_GREY, COL_BLUE);
    }
}

void menu_draw_message(void)
{
    gfx_bar(1, 21, 38, 1, COL_BLUE, COL_BLUE);
    if (tm_msg[0]) gfx_text_center(21, tm_msg, tm_msgColor, COL_BLUE);
}

void menu_draw(void)
{
    uint8_t i;
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, "PAUSED", COL_YELLOW, COL_BLUE);
    hline(2, line_bot);
    gfx_text_center(4, "THE TABLE WAITS...", COL_CYAN, COL_BLUE);
    for (i = 0; i < MENU_ITEMS; i++) menu_draw_item(i);
    menu_draw_message();
    hline(22, line_top);
    gfx_text_center(23, "FIRE: SELECT   DEL / RUN-STOP: RESUME", COL_LTGREY, COL_BLUE);
}

void ui_enter_menu(void)
{
    screen = SCR_MENU;
    return_scr = SCR_GAME;
    m_sel = 0;
    tm_msg[0] = 0;
    tm_msgColor = COL_YELLOW;
    sprites_off();
    menu_draw();
    input_flush();
}

static void menu_activate(void)
{
    switch (m_sel) {
    case 0:
        ui_leave_overlay();
        break;
    case 1:
        if (game.turn != TURN_HUMAN || game.lastWinner != WIN_NONE) {
            ui_temp_msg("YOU CAN ONLY SAVE ON YOUR OWN TURN", COL_LTRED);
            sfx_play(SFX_INVALID);
            menu_draw_message();
        } else {
            ui_temp_msg("SAVING GAME TO DISK...", COL_YELLOW);
            menu_draw_message();
            if (storage_save_game(&game, (uint16_t)sizeof(game))) {
                ui_temp_msg("GAME SAVED TO DISK", COL_LTGREEN);
                sfx_play(SFX_MELD);
                menu_draw_item(2);
            } else {
                ui_temp_msg("SAVE FAILED - DISK OR DRIVE?", COL_LTRED);
                sfx_play(SFX_INVALID);
            }
            menu_draw_message();
        }
        break;
    case 2:
        if (!save_exists) {
            ui_temp_msg(no_save_msg, COL_LTRED);
            sfx_play(SFX_INVALID);
            menu_draw_message();
        } else {
            ui_temp_msg(loading_msg, COL_YELLOW);
            menu_draw_message();
            if (storage_load_game(&game)) {
                sfx_play(SFX_MELD);
                ui_enter_game_loaded();
            } else {
                ui_temp_msg(load_fail_msg, COL_LTRED);
                sfx_play(SFX_INVALID);
                menu_draw_message();
            }
        }
        break;
    case 3:
        ui_enter_help(SCR_MENU, 0);
        break;
    case 4:
        ui_enter_settings(SCR_MENU);
        break;
    case 5:
        ui_enter_title();
        break;
    }
}

void ui_menu_frame(void)
{
    uint8_t old = m_sel;
    if (input_event(IN_UP)) {
        if (m_sel > 0) m_sel--; else m_sel = MENU_ITEMS - 1;
    } else if (input_event(IN_DOWN)) {
        m_sel = (uint8_t)((m_sel + 1) % MENU_ITEMS);
    } else if (input_event(IN_FIRE)) {
        menu_activate();
        return;
    } else if (input_event(IN_CANCEL) || input_event(IN_MENU)) {
        ui_leave_overlay();
        return;
    } else {
        return;
    }
    if (tm_msg[0]) { tm_msg[0] = 0; menu_draw_message(); }
    sfx_play(SFX_SELECT);
    menu_draw_item(old);
    menu_draw_item(m_sel);
}
