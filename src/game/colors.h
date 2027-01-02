/*
 * colors.h - the 16-entry C64 colour palette as platform-neutral indices.
 *
 * The session and view modules pick colours by name; the C64 renderer
 * (src/c64/gfx.h) includes this header so the bitmap routines take the same
 * numbers, and the host text harness maps them to ANSI attributes.
 */
#ifndef ZOLIKY_COLORS_H
#define ZOLIKY_COLORS_H

enum {
    COL_BLACK = 0, COL_WHITE, COL_RED, COL_CYAN, COL_PURPLE, COL_GREEN, COL_BLUE, COL_YELLOW,
    COL_ORANGE, COL_BROWN, COL_LTRED, COL_DKGREY, COL_GREY, COL_LTGREEN, COL_LTBLUE, COL_LTGREY
};

#endif
