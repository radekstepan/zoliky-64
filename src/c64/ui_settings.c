/*
 * ui_settings.c - settings overlay
 */
#include "ui_internal.h"
#include "gfx.h"
#include "assets.h"
#include "input.h"
#include "sound.h"
#include "storage.h"
#include "../game/text.h"

#define SET_ITEMS 4

#pragma section( bss_ai, 0, , , bss )
#pragma bss( bss_ai )
static uint8_t s_sel;
#pragma bss( bss )

void settings_draw_status(void)
{
    if (!disk_status_row(4))
        gfx_text_center(4, "CHANGES SAVE TO DISK AUTOMATICALLY", COL_CYAN, COL_BLUE);
}

static void settings_draw_item(uint8_t i)
{
    uint8_t row = (uint8_t)(7 + i * 2);
    text_reset(&sbuf);
    if (i == 0) { text_app(&sbuf, "SOUND FX:  "); text_app(&sbuf, cfg.sfx_on ? txt_on : txt_off); }
    else if (i == 1) { text_app(&sbuf, "MUSIC:     "); text_app(&sbuf, cfg.music_on ? txt_on : txt_off); }
    else if (i == 2) { text_app(&sbuf, "TABLE:     "); text_app(&sbuf, cfg.table_color ? "BLUE" : "GREEN"); }
    else { text_app(&sbuf, "BACK"); }
    if (i == s_sel) {
        draw_highlight(9, row, 22, sbuf.data);
    } else {
        gfx_bar(9, row, 22, 1, COL_BLUE, COL_BLUE);
        gfx_text_c6(11, row, sbuf.data, COL_CYAN, COL_BLUE);
    }
}

void settings_draw(void)
{
    uint8_t i;
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, settings_msg, COL_YELLOW, COL_BLUE);
    hline(2, line_bot);
    settings_draw_status();
    for (i = 0; i < SET_ITEMS; i++) settings_draw_item(i);
    hline(21, line_top);
    gfx_text_center(23, "UP/DOWN: CHOOSE  FIRE: CHANGE", COL_LTGREY, COL_BLUE);
}

void ui_enter_settings(uint8_t from)
{
    return_scr = from;
    screen = SCR_SETTINGS;
    s_sel = 0;
    sprites_off();
    settings_draw();
    input_flush();
}

static void settings_toggle(uint8_t item)
{
    if (item == 0) {
        cfg.sfx_on = cfg.sfx_on ? 0 : 1;
        snd_sfx_on = cfg.sfx_on ? true : false;
    } else if (item == 1) {
        cfg.music_on = cfg.music_on ? 0 : 1;
        snd_music_on = cfg.music_on ? true : false;
        if (cfg.music_on && screen == SCR_SETTINGS) music_start();
        else if (!cfg.music_on) music_stop();
    } else if (item == 2) {
        cfg.table_color = cfg.table_color ? 0 : 1;
        table_color = cfg.table_color;
    }
    storage_settings_touch();
    sfx_play(SFX_SELECT);
    settings_draw_item(item);
}

void ui_settings_frame(void)
{
    uint8_t old = s_sel;
    if (input_event(IN_UP)) {
        if (s_sel > 0) s_sel--; else s_sel = SET_ITEMS - 1;
    } else if (input_event(IN_DOWN)) {
        s_sel = (uint8_t)((s_sel + 1) % SET_ITEMS);
    } else if (input_event(IN_FIRE) || input_event(IN_LEFT) || input_event(IN_RIGHT)) {
        if (s_sel == SET_ITEMS - 1) {
            ui_leave_overlay();
        } else {
            settings_toggle(s_sel);
        }
        return;
    } else if (input_event(IN_CANCEL) || input_event(IN_MENU)) {
        ui_leave_overlay();
        return;
    } else {
        return;
    }
    sfx_play(SFX_SELECT);
    settings_draw_item(old);
    settings_draw_item(s_sel);
}
