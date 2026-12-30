/*
 * ui_help.c - help screen
 */
#include "ui_internal.h"
#include "gfx.h"
#include "assets.h"
#include "input.h"
#include "sound.h"

#define HELP_PAGES    4
#define HELP_LINES_MAX 12

#pragma section( bss_ai, 0, , , bss )
#pragma bss( bss_ai )
static uint8_t help_page;
#pragma bss( bss )

#pragma section( ro_gap_ai, 0 )
#pragma data( ro_gap_ai )
static const char *const help_lines[HELP_PAGES][12] = {
    {
        "ZOLIKY (JOLLY) IS CZECH RUMMY FOR ONE",
        "PLAYER AGAINST THE COMPUTER: TWO DECKS",
        "AND FOUR JOKERS.",
        "ROUNDS 1-2: DRAW AND DISCARD ONLY - NO",
        "MELDING. FROM ROUND 3: MELD AND TRY TO",
        "GO OUT.",
        "TURN: DRAW A CARD, MELD OR ADD TO A",
        "MELD, THEN DISCARD ONE CARD TO END",
        "YOUR TURN.",
        "WIN: DISCARD YOUR LAST CARD AFTER",
        "OPENING. SCORE: + RIVAL CARDS LEFT ON",
        "A WIN, - YOUR OWN ON A LOSS.",
    },
    {
        "RUN: 3+ CONSECUTIVE CARDS OF ONE SUIT",
        "(A-2-3 LOW OR Q-K-A HIGH, NEVER",
        "AROUND).",
        "SET: 3 OR 4 CARDS OF THE SAME RANK,",
        "ALL DIFFERENT SUITS.",
        "JOKERS REPLACE ANY CARD BUT NEVER SIT",
        "NEXT TO EACH OTHER IN A RUN. A JOKER",
        "SCORES AS THE CARD IT REPLACES. ACE: 1",
        "POINT LOW, 10 OTHERWISE.",
        "SWAP (ONCE OPENED): PLAY THE REAL CARD",
        "ON A MELD JOKER. SETS NEED 4 CARDS TO",
        "SWAP. MELD A SWAPPED JOKER AT ONCE.",
    },
    {
        "OPENING: NEW MELDS IN ONE TURN MUST",
        "TOTAL 36+ POINTS AND INCLUDE A PURE",
        "RUN (NO JOKER).",
        "FROM THE PILE (ROUND 3+): YOU MUST",
        "MELD THE CARD YOU TOOK. U UNDOES THE",
        "DRAW.",
        "JOLLY HAND (ROUND 3+, NOT OPENED, 12",
        "CARDS): TAKE THE FACE-UP JOLLY CARD,",
        "MELD ALL BUT ONE, THEN DISCARD THE",
        "LAST CARD TO WIN AT ONCE!",
        "OPENED PLAYERS MAY ADD CARDS TO ANY",
        "MELD ON THE TABLE.",
    },
    {
        "KEYBOARD: CURSOR KEYS + SHIFT = MOVE,",
        "SPACE/RETURN = SELECT, D = DRAW, P =",
        "TAKE PILE, M = MELD, X = DISCARD, J =",
        "JOLLY, U = UNDO, S = SORT, H/F1 =",
        "HELP, Q OR RUN/STOP = MENU, DEL =",
        "BACK.",
        "JOYSTICK PORT 2: STICK MOVES, FIRE",
        "SELECTS. UP/DOWN SWITCH BETWEEN TABLE,",
        "ACTION BAR AND HAND.",
        "THE WHOLE GAME IS PLAYABLE WITH A",
        "ONE-BUTTON JOYSTICK.",
        "",
    },
};
#pragma data( data )

static void help_draw_page(void)
{
    uint8_t r;
    gfx_bar(1, 5, 38, 12, COL_BLUE, COL_BLUE);
    for (r = 0; r < HELP_LINES_MAX; r++) {
        const char *ln = help_lines[help_page][r];
        if (ln[0]) {
            uint8_t len = gfx_strlen(ln);
            gfx_text((uint8_t)((40 - len) >> 1), (uint8_t)(5 + r), ln, (r == 0) ? COL_WHITE : COL_LTBLUE, COL_BLUE);
        }
    }
    text_reset(&sbuf);
    text_app(&sbuf, "PAGE ");
    text_appu(&sbuf, (uint8_t)(help_page + 1));
    text_app(&sbuf, txt_slash);
    text_appu(&sbuf, HELP_PAGES);
    gfx_bar(1, 20, 38, 1, COL_BLUE, COL_BLUE);
    gfx_text_center(20, sbuf.data, COL_CYAN, COL_BLUE);
    for (r = 0; r < HELP_PAGES; r++) {
        gfx_cell((uint8_t)(18 + r * 2), 21, font_glyphs[63 + ((r == help_page) ? CH_BIGDOT : CH_DOT)],
                 (r == help_page) ? COL_YELLOW : COL_GREY, COL_BLUE);
    }
}

static void help_draw(void)
{
    gfx_box(0, 0, 40, 25, COL_BLUE, COL_CYAN);
    gfx_text_center(1, howto_play_msg, COL_YELLOW, COL_BLUE);
    hline(2, line_bot);
    help_draw_page();
    gfx_text_center(23, "LEFT/RIGHT: PAGE  FIRE: NEXT  DEL: BACK", COL_LTGREY, COL_BLUE);
}

void ui_enter_help(uint8_t from, uint8_t page)
{
    return_scr = from;
    help_page = page;
    screen = SCR_HELP;
    sprites_off();
    help_draw();
    input_flush();
}

void ui_help_frame(void)
{
    if (input_event(IN_LEFT) || input_event(IN_UP)) {
        if (help_page > 0) help_page--; else help_page = HELP_PAGES - 1;
        sfx_play(SFX_SELECT);
        help_draw_page();
    } else if (input_event(IN_RIGHT) || input_event(IN_DOWN)) {
        help_page = (uint8_t)((help_page + 1) % HELP_PAGES);
        sfx_play(SFX_SELECT);
        help_draw_page();
    } else if (input_event(IN_FIRE)) {
        if (help_page + 1 < HELP_PAGES) {
            help_page++;
            sfx_play(SFX_SELECT);
            help_draw_page();
        } else {
            ui_leave_overlay();
        }
    } else if (input_event(IN_CANCEL) || input_event(IN_MENU) || input_event(IN_HELP)) {
        ui_leave_overlay();
    }
}
