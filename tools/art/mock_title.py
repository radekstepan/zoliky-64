"""mock_title.py - title screen mock for Zoliky/64."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from artlib import Screen, rows_bits, ZERO, BLACK, WHITE, RED, CYAN, PURPLE, GREEN, BLUE, YELLOW, ORANGE, BROWN, LTRED, DKGREY, GREY, LTGREEN, LTBLUE, LTGREY
from tiles import draw_card, FRAME, TITLE_CORNERS, SMALL_PIP, BIG_PIP, PIP_BOTTOM, STAR_SMALL, STAR_BIG, shift1
from fontdata import FONT, _G5

OUT = "/private/var/folders/bg/b63cs5lj109dtpgb4fd6_hp80000gn/T/opencode/title_mock.png"


def build_logo(text="ZOLIKY/64", scale=4, col0=6, row0=1, colors=None):
    """returns list of (col, row, pattern[8], fg, bg) cells for the big logo"""
    if colors is None:
        colors = [WHITE, YELLOW, YELLOW, ORANGE]
    # make pixel grid
    glyphs = []
    for ch in text:
        g = _G5[ch]
        rows = []
        for r in g:
            row = []
            for c in r:
                for _ in range(scale):
                    row.append(1 if c == '#' else 0)
            for _ in range(scale):
                rows.append(row)
        # trailing spacing
        sp = ['0'] * (scale)
        for i in range(len(rows)):
            rows[i] = rows[i] + [0] * scale
        glyphs.append(rows)
    H = len(glyphs[0])
    W = sum(len(g[0]) for g in glyphs) - scale
    cells = {}
    x = 0
    for gi, g in enumerate(glyphs):
        gw = len(g[0]) - scale
        for yy in range(H):
            for xx in range(gw):
                if g[yy][xx]:
                    px = x + xx
                    py = yy
                    cx = col0 + px // 8
                    cy = row0 + py // 8
                    bx = px % 8
                    by = py % 8
                    key = (cx, cy)
                    if key not in cells:
                        cells[key] = [0] * 8
                    cells[key][by] |= (0x80 >> bx)
        x += gw + scale
    out = []
    slash_x = None
    # slash starts after ZOLIKY (6 glyphs)
    slash_col = col0 + (sum(len(g[0]) for g in glyphs[:6])) // 8
    for (cx, cy), pat in sorted(cells.items(), key=lambda kv: (kv[0][1], kv[0][0])):
        band = cy - row0
        if cx >= slash_col:
            fg = [LTRED, LTRED, RED, RED][min(band, 3)]
        else:
            fg = colors[min(band, len(colors) - 1)]
        out.append((cx - col0, cy - row0, pat, fg, BLUE))
    return out, W, H


def bg_texture(s):
    # blue background with a subtle 3-pixel dot pattern and an inner frame
    pat = rows_bits([
        "........",
        "........",
        "........",
        "........",
        ".....#..",
        "........",
        "........",
        "........",
    ])
    for r in range(25):
        for c in range(40):
            s.cell(c, r, pat, LTBLUE if (r + c) % 3 == 0 else BLUE, BLUE)
    # inner frame line
    line_h = rows_bits(["########"] * 8)
    for c in range(1, 39):
        s.cell(c, 0, rows_bits(["........"] * 7 + ["########"]), PURPLE, BLUE)
        s.cell(c, 24, rows_bits(["########"] + ["........"] * 7), PURPLE, BLUE)
    for r in range(1, 24):
        s.cell(0, r, rows_bits([".......#"] * 8), PURPLE, BLUE)
        s.cell(39, r, rows_bits(["#......."] * 8), PURPLE, BLUE)


def _expand_nibble(n):
    x = n & 15
    x = (x | (x << 2)) & 0x33
    x = (x | (x << 1)) & 0x55
    return ((x << 1) | x) & 0xFF


def draw_title_card(s, col, row, card):
    """8x9-cell title card: rounded white corners on blue + frame + doubled 3x3 face."""
    for y in range(9):
        for x in range(8):
            if y == 0 and x == 0:
                s.cell(col + x, row + y, TITLE_CORNERS['tl'], WHITE, BLUE)
            elif y == 0 and x == 7:
                s.cell(col + x, row + y, TITLE_CORNERS['tr'], WHITE, BLUE)
            elif y == 8 and x == 0:
                s.cell(col + x, row + y, TITLE_CORNERS['bl'], WHITE, BLUE)
            elif y == 8 and x == 7:
                s.cell(col + x, row + y, TITLE_CORNERS['br'], WHITE, BLUE)
            elif y == 0:
                s.cell(col + x, row + y, FRAME['t'], WHITE, BLACK)
            elif y == 8:
                s.cell(col + x, row + y, FRAME['b'], WHITE, BLACK)
            elif x == 0:
                s.cell(col + x, row + y, FRAME['l'], WHITE, BLACK)
            elif x == 7:
                s.cell(col + x, row + y, FRAME['r'], WHITE, BLACK)
            else:
                s.cell(col + x, row + y, [0] * 8, WHITE, WHITE)
    tmp = Screen()
    draw_card(tmp, 0, 0, card, inset=True)
    for sy in range(1, 4):
        for sx in range(1, 4):
            pat = tmp.pat[sy * 40 + sx]
            cb = tmp.col[sy * 40 + sx]
            ox = 1 + (sx - 1) * 2
            for dy in range(2):
                for dx in range(2):
                    out = []
                    for rr in range(8):
                        src = pat[dy * 4 + (rr >> 1)]
                        nib = (src >> 4) if dx == 0 else (src & 0x0F)
                        out.append(_expand_nibble(nib))
                    s.cell(col + ox + dx, row + sy * 2 + dy, out, cb >> 4, cb & 15)


def main():
    s = Screen()
    s.fill(BLUE, BLUE)
    bg_texture(s)
    cells, W, H = build_logo(col0=6, row0=1)
    for (dc, dr, pat, fg, bg) in cells:
        s.cell(6 + dc, 1 + dr, pat, fg, bg)
    s.text_center(5, "CZECH RUMMY - THE LOST DISKETTE", CYAN, BLUE)
    # card fan: 5 title cards, pitch 7 cols (1 col overlap), 8x9 cells
    fan = [dict(r=12, s=0), dict(r=11, s=1), dict(joker=True), dict(r=10, s=2), dict(r=9, s=3)]
    dys = [1, 0, 0, 0, 1]
    for i, cd in enumerate(fan):
        draw_title_card(s, 2 + i * 7, 7 + dys[i], cd)
    # menu in two columns
    left_items = ["NEW GAME", "DIFF NORMAL", "CONTINUE", "HIGH SCORES"]
    right_items = ["HOW TO PLAY", "INPUT TEST", "SETTINGS"]
    sel = 0
    idx = 0
    for c0, items in ((2, left_items), (21, right_items)):
        for k, it in enumerate(items):
            row = 18 + k
            if idx == sel:
                for c in range(c0, c0 + 16):
                    s.cell(c, row, ZERO, BLACK, YELLOW)
                s.cell(c0, row, FONT['\x02'], BLACK, YELLOW)
                s.text(c0 + 2, row, it, BLACK, YELLOW)
            else:
                s.text(c0 + 2, row, it, WHITE if idx == 0 else CYAN, BLUE)
            idx += 1
    s.text_center(23, "FIRE: SELECT  LEFT/RIGHT: DIFFICULTY", LTGREY, BLUE)
    s.save(OUT, scale=3)
    print("saved", OUT, W, H)


if __name__ == "__main__":
    main()
