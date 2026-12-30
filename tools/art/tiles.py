"""tiles.py - card faces, suit pips, card backs and UI tiles for Zoliky/64 (8x8 cell art)."""
from artlib import rows_bits, Screen, BLACK, WHITE, RED, CYAN, PURPLE, GREEN, BLUE, YELLOW, ORANGE, BROWN, LTRED, DKGREY, GREY, LTGREEN, LTBLUE, LTGREY
from fontdata import FONT

FULL_W, FULL_H = 4, 5     # 32 x 40 px (narrow portrait card)
MINI_W, MINI_H = 4, 4     # 32 x 32 px


def bmp(rows):
    return rows_bits(rows)


def _pack_stock_hdr():
    """Pack STOCK into the 4-cell (32px) width above the stock deck: the 5x7
    font glyphs use a 6px pitch and the compact 6px-high row set (row 5 of the
    7-row glyphs is dropped, matching gfx_text_c6), centred with 1px inset."""
    rows = [0] * 8
    src_rows = (0, 1, 2, 3, 4, 6)
    for ci, ch in enumerate("STOCK"):
        g = FONT[ch]
        for dy, gy in enumerate(src_rows):
            bits = (g[gy] >> 3) & 0x1F
            x = 1 + ci * 6
            rows[dy + 1] |= bits << (32 - (x + 5))
    return [[(row >> (24 - 8 * c)) & 0xFF for row in rows] for c in range(4)]


STOCK_HDR = _pack_stock_hdr()


# ---------------- small suit pips 8x8 (ink on card white) ----------------
SMALL_PIP = {
    0: bmp([  # hearts (7px wide, cols 0..6, so shifting 1px right never clips)
        "........",
        ".##.##..",
        "#######.",
        "#######.",
        ".#####..",
        "..###...",
        "...#....",
        "........",
    ]),
    1: bmp([  # spades
        "...#....",
        "..###...",
        ".#####..",
        "#######.",
        "#######.",
        ".##.##..",
        "...#....",
        "..###...",
    ]),
    2: bmp([  # diamonds
        "........",
        "...#....",
        "..###...",
        ".#####..",
        "#######.",
        ".#####..",
        "..###...",
        "...#....",
    ]),
    3: bmp([  # clubs
        "..###...",
        "..###...",
        "..###...",
        ".#.#.#..",
        "#######.",
        "#######.",
        "#######.",
        "...#....",
    ]),
}

# bottom pip of the full card: sits one row lower than SMALL_PIP so it does
# not touch the 16x16 centre pip; spades and clubs are one row shorter to stay
# inside the bottom cell (their stems still end on the card's bottom pip row).
PIP_BOTTOM = {
    0: bmp([  # hearts
        "........",
        "........",
        ".##.##..",
        "#######.",
        "#######.",
        ".#####..",
        "..###...",
        "...#....",
    ]),
    1: bmp([  # spades
        "........",
        "...#....",
        "..###...",
        ".#####..",
        "#######.",
        ".##.##..",
        "...#....",
        "..###...",
    ]),
    2: bmp([  # diamonds
        "........",
        "...#....",
        "..###...",
        ".#####..",
        "#######.",
        ".#####..",
        "..###...",
        "...#....",
    ]),
    3: bmp([  # clubs
        "........",
        "..###...",
        "..###...",
        ".#.#.#..",
        "#######.",
        "#######.",
        "#######.",
        "...#....",
    ]),
}


def shift1(pat):
    """shift an 8px row pattern 1px right (left column becomes blank)"""
    return [b >> 1 for b in pat]


# ---------------- big suit pips 16x16, split into 2x2 cells ----------------
BIG16 = {
    0: [  # hearts
        "..###....###....",
        ".#####..#####...",
        "##############..",
        "##############..",
        "##############..",
        "##############..",
        ".############...",
        "..##########....",
        "...########.....",
        "....######......",
        ".....####.......",
        "......##........",
        "................",
        "................",
        "................",
        "................",
    ],
    1: [  # spades
        ".......##.......",
        "......####......",
        ".....######.....",
        "....########....",
        "...##########...",
        "..############..",
        ".##############.",
        "################",
        "################",
        ".##############.",
        "..####.##.####..",
        "...##..##..##...",
        "......####......",
        "......####......",
        ".....######.....",
        "....########....",
    ],
    2: [  # diamonds
        ".......##.......",
        "......####......",
        ".....######.....",
        "....########....",
        "...##########...",
        "..############..",
        ".##############.",
        "################",
        "################",
        ".##############.",
        "..############..",
        "...##########...",
        "....########....",
        ".....######.....",
        "......####......",
        ".......##.......",
    ],
    3: [  # clubs
        "......####......",
        ".....######.....",
        ".....######.....",
        ".....######.....",
        "......####......",
        "...###.##.###...",
        "..############..",
        ".##############.",
        ".##############.",
        ".##############.",
        "..############..",
        "...###.##.###...",
        "......####......",
        "......####......",
        ".....######.....",
        "....########....",
    ],
}


def big16_cells(art):
    """split 16x16 art into [TL, TR, BL, BR] 8x8 byte lists"""
    cells = []
    for (ox, oy) in ((0, 0), (8, 0), (0, 8), (8, 8)):
        rows = [art[oy + y][ox:ox + 8] for y in range(8)]
        cells.append(bmp(rows))
    return cells


BIG_PIP = {s: big16_cells(BIG16[s]) for s in BIG16}

STAR16_ART = [
    ".......##.......",
    ".......##.......",
    "......####......",
    "......####......",
    ".....######.....",
    "....########....",
    "...##########...",
    ".##############.",
    ".##############.",
    "...##########...",
    "....########....",
    ".....######.....",
    "......####......",
    "......####......",
    ".......##.......",
    ".......##.......",
]
STAR_BIG = big16_cells(STAR16_ART)
STAR_SMALL = FONT['\x0a']


# full-card centre pips: 8px wide, 11-12px high. The previous art halved the
# 16x16 pips horizontally into narrow 8x16 slivers; these keep the full cell
# width so the suit reads as a proper symbol next to the corner index.
TALL_SUIT_ART = {
    0: [  # hearts
        ".##..##.",
        ".##..##.",
        "########",
        "########",
        "########",
        "########",
        "########",
        ".######.",
        "..####..",
        "..####..",
        "...##...",
        "...##...",
    ],
    1: [  # spades
        "...##...",
        "..####..",
        ".######.",
        "########",
        "########",
        "########",
        ".######.",
        "..####..",
        ".#.##.#.",
        "...##...",
        "..####..",
    ],
    2: [  # diamonds
        "...##...",
        "...##...",
        "..####..",
        ".######.",
        ".######.",
        "########",
        "########",
        "########",
        ".######.",
        "..####..",
        "..####..",
        "...##...",
    ],
    3: [  # clubs
        "..####..",
        "..####..",
        "..####..",
        "...##...",
        ".##..##.",
        "########",
        "########",
        "########",
        ".######.",
        "...##...",
        "...##...",
        "..####..",
    ],
}
TALL_STAR_ART = [
    "...##...",
    "...##...",
    "..####..",
    "..####..",
    ".######.",
    "########",
    "########",
    ".######.",
    "..####..",
    "..####..",
    "...##...",
    "...##...",
]


def tall_cells(rows, top=2):
    """pack an 8px-wide pictogram into two stacked 8x8 cells for a full card;
    the art is centred vertically with 2px top/bottom padding."""
    assert all(len(r) == 8 for r in rows) and len(rows) <= 16 - top
    canvas = ["........"] * top + list(rows)
    canvas += ["........"] * (16 - len(canvas))
    bits = [rows_bits([row])[0] for row in canvas[:16]]
    return [bits[0:8], bits[8:16]]


PIP_TALL = {s: tall_cells(TALL_SUIT_ART[s]) for s in TALL_SUIT_ART}
STAR_TALL = tall_cells(TALL_STAR_ART)

# ---------------- card frame cells (white card on black outline) ----------------
# '#' = card white, '.' = outline / shadow
FRAME = {
    'tl': bmp([
        "........",
        "..######",
        ".#######",
        ".#######",
        ".#######",
        ".#######",
        ".#######",
        ".#######",
    ]),
    't': bmp([
        "........",
        "########",
        "########",
        "########",
        "########",
        "########",
        "########",
        "########",
    ]),
    'tr': bmp([
        "........",
        "######..",
        "#######.",
        "#######.",
        "#######.",
        "#######.",
        "#######.",
        "#######.",
    ]),
    'r': bmp([
        "#######.",
        "#######.",
        "#######.",
        "#######.",
        "#######.",
        "#######.",
        "#######.",
        "#######.",
    ]),
    'r2': bmp([
        "######..",
        "######..",
        "######..",
        "######..",
        "######..",
        "######..",
        "######..",
        "######..",
    ]),
    'br': bmp([
        "#######.",
        "#######.",
        "#######.",
        "#######.",
        "#######.",
        "#######.",
        "######..",
        "........",
    ]),
    'b': bmp([
        "########",
        "########",
        "########",
        "########",
        "########",
        "########",
        "########",
        "........",
    ]),
    'bl': bmp([
        ".#######",
        ".#######",
        ".#######",
        ".#######",
        ".#######",
        ".#######",
        "..######",
        "........",
    ]),
    'l': bmp([
        ".#######",
        ".#######",
        ".#######",
        ".#######",
        ".#######",
        ".#######",
        ".#######",
        ".#######",
    ]),
}

# title-screen card corner cells: rounded white corners on blue background
# (only two colours fit in a hires cell, so the outer corner silhouette is
# rounded and sits directly on the blue backdrop instead of filling a black
# square); order TL, TR, BL, BR
TITLE_CORNERS = {
    'tl': bmp([
        "........",
        "...#####",
        "..######",
        ".#######",
        ".#######",
        ".#######",
        ".#######",
        ".#######",
    ]),
    'tr': bmp([
        "........",
        "#####...",
        "######..",
        "#######.",
        "#######.",
        "#######.",
        "#######.",
        "#######.",
    ]),
    'bl': bmp([
        ".#######",
        ".#######",
        ".#######",
        ".#######",
        ".#######",
        "..######",
        "...#####",
        "........",
    ]),
    'br': bmp([
        "#######.",
        "#######.",
        "#######.",
        "#######.",
        "#######.",
        "######..",
        "#####...",
        "........",
    ]),
}

# card back pattern (4x5 cells, 8x8 each) - white/ltblue lattice on blue
def _back_cells():
    # diagonal weave with a small diamond in the middle
    lat = bmp([
        "#.....#.",
        ".#...#..",
        "..#.#...",
        "...#....",
        "..#.#...",
        ".#...#..",
        "#.....#.",
        ".#...#..",
    ])
    return lat


BACK_LAT = _back_cells()


def draw_card(s, c, r, card, scale=1, outline=BLACK, lift_highlight=None, mini=False, face_down=False, ghost=False, inset=False):
    """card: None (empty), ('back',) or dict(r=rank_idx, s=suit, joker=bool, rep=(suit,rank) or None)
    Draws a 4x5 (or 4x4 mini) cell card. outline = colour used for the frame/shadow.
    inset shifts the corner index 1px right (used by the 3x3 title-card face).
    """
    if face_down:
        _draw_back(s, c, r)
        return

    w = MINI_W if mini else FULL_W
    h = MINI_H if mini else FULL_H

    if mini:
        _draw_mini(s, c, r, card, outline, ghost)
        return

    # ---- full card 4x5 (pure frame columns 0 and 3, face in cols 1..2) ----
    frame_fg = WHITE if not ghost else LTGREY
    for yy in range(h):
        for xx in range(w):
            cc, rr = c + xx, r + yy
            if yy == 0:
                pat = FRAME['tl'] if xx == 0 else FRAME['tr'] if xx == 3 else FRAME['t']
                s.cell(cc, rr, pat, frame_fg, outline)
            elif yy == 4:
                pat = FRAME['bl'] if xx == 0 else FRAME['br'] if xx == 3 else FRAME['b']
                s.cell(cc, rr, pat, frame_fg, outline)
            elif xx == 0:
                s.cell(cc, rr, FRAME['l'], frame_fg, outline)
            elif xx == 3:
                s.cell(cc, rr, FRAME['r'], frame_fg, outline)
            else:
                # white interior cells, no outline
                s.cell(cc, rr, [0] * 8, frame_fg, frame_fg)

    white = WHITE if not ghost else LTGREY
    if card.get('joker'):
        ink = PURPLE if not ghost else GREY
        ink2 = ORANGE if not ghost else GREY
        # corner sparkle in the interior index column
        s.cell(c + 1, r + 1, shift1(STAR_SMALL) if inset else STAR_SMALL, ink, white)
        s.cell(c + 1, r + 2, shift1(STAR_SMALL) if inset else STAR_SMALL, ink2, white)
        # tall star centre pip in column 2, bottom sparkle
        s.cell(c + 2, r + 1, STAR_TALL[0], ink, white)
        s.cell(c + 2, r + 2, STAR_TALL[1], ink2, white)
        s.cell(c + 2, r + 3, STAR_SMALL, ink2, white)
        return

    suit = card['s']
    rank = card['r']
    red = suit in (0, 2)
    ink = GREY if ghost else (RED if red else BLACK)

    rank_ch = '\x01' if rank == 8 else "23456789JQKA"[rank if rank < 8 else rank - 1]
    # corner index: rank at (1,1), suit pip at (1,2)
    rank_pat = FONT[rank_ch]
    suit_pat = SMALL_PIP[suit]
    if inset:
        rank_pat = shift1(rank_pat)
        suit_pat = shift1(suit_pat)
    s.cell(c + 1, r + 1, rank_pat, ink, white)
    s.cell(c + 1, r + 2, suit_pat, ink, white)
    # tall centre pip in column 2, small pip bottom (1px lower)
    s.cell(c + 2, r + 1, PIP_TALL[suit][0], ink, white)
    s.cell(c + 2, r + 2, PIP_TALL[suit][1], ink, white)
    s.cell(c + 2, r + 3, PIP_BOTTOM[suit], ink, white)


def _draw_mini(s, c, r, card, outline, ghost):
    """4x4 cell card (32x32 px) for table melds"""
    white = WHITE if not ghost else LTGREY
    # pure frame columns 0 and 3; face lives in cells 1..2, rows 1..2
    for yy in range(MINI_H):
        for xx in range(MINI_W):
            cc, rr = c + xx, r + yy
            if yy == 0:
                pat = FRAME['tl'] if xx == 0 else FRAME['tr'] if xx == 3 else FRAME['t']
                s.cell(cc, rr, pat, white, outline)
            elif yy == 3:
                pat = FRAME['bl'] if xx == 0 else FRAME['br'] if xx == 3 else FRAME['b']
                s.cell(cc, rr, pat, white, outline)
            elif xx == 0:
                s.cell(cc, rr, FRAME['l'], white, outline)
            elif xx == 3:
                s.cell(cc, rr, FRAME['r'], white, outline)
            else:
                s.cell(cc, rr, [0] * 8, white, white)

    if card.get('joker'):
        ink = PURPLE if not ghost else GREY
        ink2 = ORANGE if not ghost else GREY
        if ghost and card.get('rep') is not None:
            rs, rr_ = card['rep']
            rank_ch = '\x01' if rr_ == 8 else "23456789JQKA"[rr_ if rr_ < 8 else rr_ - 1]
            s.cell(c + 1, r + 1, FONT[rank_ch], GREY, white)
            s.cell(c + 2, r + 1, SMALL_PIP[rs], GREY, white)
            s.cell(c + 1, r + 2, FONT['\x0a'], ink, white)
            s.cell(c + 2, r + 2, FONT['\x0a'], ink2, white)
        else:
            s.cell(c + 1, r + 1, FONT['\x0a'], ink, white)
            s.cell(c + 2, r + 1, FONT['\x0a'], ink2, white)
            s.cell(c + 1, r + 2, FONT['\x0a'], ink2, white)
            s.cell(c + 2, r + 2, FONT['\x0a'], ink, white)
        return

    suit = card['s']
    rank = card['r']
    red = suit in (0, 2)
    ink = (RED if red else BLACK) if not ghost else GREY
    rank_ch = '\x01' if rank == 8 else "23456789JQKA"[rank if rank < 8 else rank - 1]
    s.cell(c + 1, r + 1, FONT[rank_ch], ink, white)
    s.cell(c + 1, r + 2, SMALL_PIP[suit], ink, white)
    s.cell(c + 2, r + 1, [0] * 8, white, white)
    s.cell(c + 2, r + 2, SMALL_PIP[suit], ink, white)


def _draw_back(s, c, r):
    """card back stamp 4x5 cells"""
    for yy in range(5):
        for xx in range(4):
            cc, rr = c + xx, r + yy
            if yy == 0 and xx == 0:
                s.cell(cc, rr, FRAME['tl'], LTBLUE, BLACK)
            elif yy == 0 and xx == 3:
                s.cell(cc, rr, FRAME['tr'], LTBLUE, BLACK)
            elif yy == 4 and xx == 0:
                s.cell(cc, rr, FRAME['bl'], LTBLUE, BLACK)
            elif yy == 4 and xx == 3:
                s.cell(cc, rr, FRAME['br'], LTBLUE, BLACK)
            elif yy == 0:
                s.cell(cc, rr, FRAME['t'], LTBLUE, BLACK)
            elif yy == 4:
                s.cell(cc, rr, FRAME['b'], LTBLUE, BLACK)
            elif xx == 0:
                s.cell(cc, rr, FRAME['l'], LTBLUE, BLACK)
            elif xx == 3:
                s.cell(cc, rr, FRAME['r'], LTBLUE, BLACK)
            else:
                s.cell(cc, rr, BACK_LAT, CYAN, BLUE)


def stamp_scaled(s, c, r, card, scale=2, outline=BLACK):
    """draw a card at integer cell scale (scale=2 -> 10x10 cells)"""
    tmp = Screen()
    draw_card(tmp, 0, 0, card, outline=outline)
    for yy in range(FULL_H):
        for xx in range(FULL_W):
            pat = tmp.pat[yy * 40 + xx]
            col = tmp.col[yy * 40 + xx]
            fg, bg = col >> 4, col & 15
            for sy in range(scale):
                for sx in range(scale):
                    s.cell(c + xx * scale + sx, r + yy * scale + sy, pat, fg, bg)
