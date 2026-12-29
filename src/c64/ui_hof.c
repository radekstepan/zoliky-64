/*
 * ui_hof.c - Hall of Fame screen
 */
#include "ui_internal.h"
#include "gfx.h"
#include "assets.h"
#include "input.h"
#include "storage.h"

static void hof_draw(void)
{
    uint8_t i;
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, "HALL OF FAME", COL_YELLOW, COL_BLUE);
    hline(2, line_bot);
    gfx_text(4, 4, "RANK  SCORE LEVEL   ROUNDS RESULT", COL_CYAN, COL_BLUE);
    if (cfg.hofCount == 0) {
        gfx_text_center(9, "NO SCORES YET.", COL_LTGREY, COL_BLUE);
        gfx_text_center(10, "WIN A GAME TO GET LISTED!", COL_LTGREY, COL_BLUE);
    }
    for (i = 0; i < cfg.hofCount && i < HOF_MAX; i++) {
        const HofEntry *e = &cfg.hof[i];
        uint8_t row = (uint8_t)(6 + i * 2);
        text_reset(&sbuf);
        text_app(&sbuf, "#");
        text_appu(&sbuf, (uint8_t)(i + 1));
        text_app(&sbuf, "    ");
        text_appi(&sbuf, e->score);
        gfx_text(4, row, sbuf.data, (i == 0) ? COL_YELLOW : COL_WHITE, COL_BLUE);
        gfx_text(16, row, diff_names[e->difficulty <= 2 ? e->difficulty : 1], COL_CYAN, COL_BLUE);
        text_reset(&sbuf);
        text_app(&sbuf, "R");
        text_appu(&sbuf, e->rounds);
        gfx_text(24, row, sbuf.data, COL_LTBLUE, COL_BLUE);
        gfx_text(31, row, e->won ? "WIN" : "LOSS", e->won ? COL_LTGREEN : COL_LTRED, COL_BLUE);
    }
    hline(21, line_top);
    gfx_text_center(23, "FIRE / DEL: BACK", COL_LTGREY, COL_BLUE);
}

void ui_enter_hof(void)
{
    return_scr = SCR_TITLE;
    screen = SCR_HOF;
    sprites_off();
    hof_draw();
    input_flush();
}

void ui_hof_frame(void)
{
    if (input_event(IN_FIRE) || input_event(IN_CANCEL) || input_event(IN_MENU)) {
        ui_leave_overlay();
    }
}
