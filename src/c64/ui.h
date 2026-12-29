/*
 * ui.h - screen state machine, game screen, overlays and CPU turn pacing
 */
#ifndef ZOLIKY_UI_H
#define ZOLIKY_UI_H

#include <stdint.h>
#include <stdbool.h>

enum {
    SCR_TITLE = 0, SCR_GAME, SCR_HELP, SCR_MENU, SCR_SETTINGS, SCR_HOF, SCR_DIAG, SCR_OVER
};

void ui_init(void);
void ui_frame(void);        /* call once per frame after input_poll() and sound_frame() */
bool ui_busy(void);         /* true while a multi-frame render job is pending */

#endif
