/*
 * ui_diag.c - input diagnostic screen
 */
#include "ui_internal.h"
#include "gfx.h"
#include "assets.h"
#include "input.h"

#pragma section( bss_high, 0, , , bss )
#pragma bss( bss_high )
static uint8_t diag_cols[8];
#pragma bss( bss )

#pragma section( bss_ai, 0, , , bss )
#pragma bss( bss_ai )
static uint8_t diag_joy, diag_valid;
#pragma bss( bss )

static void diag_indicator(uint8_t col, uint8_t row, const char *label, uint8_t on)
{
    uint8_t len = gfx_strlen(label);
    gfx_text(col, row, label, on ? COL_YELLOW : COL_CYAN, COL_BLUE);
    col = (uint8_t)(col + len + 1);
    gfx_cell_zero(col, row, on ? COL_LTGREEN : COL_DKGREY, on ? COL_LTGREEN : COL_DKGREY);
    gfx_cell_zero((uint8_t)(col + 1), row, on ? COL_LTGREEN : COL_DKGREY, on ? COL_LTGREEN : COL_DKGREY);
}

static void diag_draw_static(void)
{
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, "INPUT DIAGNOSTIC", COL_YELLOW, COL_BLUE);
    hline(2, line_bot);
    gfx_text_center(3, "JOYSTICK / GAMEPAD ON PORT 2 - LIVE", COL_CYAN, COL_BLUE);
    gfx_text(4, 14, "MOVE THE STICK AND PRESS BUTTONS.", COL_LTBLUE, COL_BLUE);
    gfx_text(4, 15, "KEYBOARD KEYS ARE TESTED TOO.", COL_LTBLUE, COL_BLUE);
    gfx_text(3, 17, "XBOX PAD NEEDS A USB-TO-DB9 BRIDGE", COL_LTGREY, COL_BLUE);
    gfx_text(3, 18, "(MOUSTER CLASS) ON PORT 2.", COL_LTGREY, COL_BLUE);
    gfx_text(3, 19, "ANY DB9 PAD OR THE KEYBOARD WORKS.", COL_LTGREY, COL_BLUE);
    gfx_text(3, 21, "KEY MATRIX:", COL_LTGREY, COL_BLUE);
    hline(22, line_top);
    gfx_text_center(23, "RUN/STOP OR DEL: BACK", COL_LTGREY, COL_BLUE);
}

static void diag_draw_dynamic(void)
{
    static const char *const joy_labels[5] = { txt_up, txt_down, txt_left, txt_right, txt_fire };
    static const uint8_t joy_pos[10] = { 3, 5, 13, 5, 25, 5, 3, 6, 13, 6 };
    uint8_t j = input_joy_raw;
    uint8_t i;

    for (i = 0; i < 5; i++) {
        diag_indicator(joy_pos[i * 2], joy_pos[i * 2 + 1], joy_labels[i], (j & (1u << i)) == 0);
    }

    text_reset(&sbuf);
    text_app(&sbuf, "RAW JOY $DC00/01: ");
    text_apphex(&sbuf, (uint8_t)(0xE0 | (j >> 4)));
    text_apphex(&sbuf, j);
    text_app(&sbuf, "  SENSE: ");
    text_apphex(&sbuf, (uint8_t)(0xF0 | (j >> 4)));
    text_apphex(&sbuf, j);
    gfx_text(3, 8, sbuf.data, COL_WHITE, COL_BLUE);

    gfx_text(4, 10, "KEYBOARD / JOYSTICK ACTIONS:", COL_CYAN, COL_BLUE);
    {
        static const char *const held_names[IN_COUNT] = {
            txt_up, txt_down, txt_left, txt_right, txt_fire, "D", "P", "M",
            "X", "J", "U", "S", "HELP", txt_menu, "DEL"
        };
        text_reset(&sbuf);
        for (i = 0; i < IN_COUNT; i++) {
            if (input_held[i]) { text_app(&sbuf, held_names[i]); text_app(&sbuf, txt_space); }
        }
        if (sbuf.len == 0) text_app(&sbuf, "(NONE)");
    }
    gfx_bar(4, 11, 32, 1, COL_BLACK, COL_BLACK);
    gfx_text(4, 11, sbuf.data, COL_YELLOW, COL_BLACK);

    /* keyboard columns hex dump (8 bytes) */
    text_reset(&sbuf);
    for (i = 0; i < 8; i++) {
        if (i) text_app(&sbuf, txt_space);
        text_apphex(&sbuf, input_key_cols[i]);
    }
    gfx_bar(15, 21, 23, 1, COL_BLUE, COL_BLUE);
    gfx_text(15, 21, sbuf.data, COL_LTGREY, COL_BLUE);
}

void ui_enter_diag(void)
{
    return_scr = SCR_TITLE;
    screen = SCR_DIAG;
    sprites_off();
    diag_draw_static();
    diag_valid = 0;
    diag_draw_dynamic();
    diag_joy = input_joy_raw;
    for (uint8_t i = 0; i < 8; i++) diag_cols[i] = input_key_cols[i];
    diag_valid = 1;
    input_flush();
}

void ui_diag_frame(void)
{
    if (input_event(IN_CANCEL) || input_event(IN_MENU)) {
        ui_leave_overlay();
        return;
    }
    {
        uint8_t changed = (!diag_valid || input_joy_raw != diag_joy), i;
        for (i = 0; i < 8 && !changed; i++) {
            if (input_key_cols[i] != diag_cols[i]) changed = 1;
        }
        if (changed) {
            diag_joy = input_joy_raw;
            for (i = 0; i < 8; i++) diag_cols[i] = input_key_cols[i];
            diag_valid = 1;
            diag_draw_dynamic();
        }
    }
}
