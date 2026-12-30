"""mock_game.py - full-screen mock of the Zoliky/64 game screen (design reference for the C renderer)."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from artlib import Screen, rows_bits, ZERO, SOLID, BLACK, WHITE, RED, CYAN, PURPLE, GREEN, BLUE, YELLOW, ORANGE, BROWN, LTRED, DKGREY, GREY, LTGREEN, LTBLUE, LTGREY
from tiles import draw_card, _draw_back, FULL_W, FULL_H, MINI_W, MINI_H, FRAME, STOCK_HDR
from fontdata import FONT

OUT = "/private/var/folders/bg/b63cs5lj109dtpgb4fd6_hp80000gn/T/opencode/game_mock.png"

FELT_PAT = rows_bits([
    "#.......",
    "........",
    "....#...",
    "........",
    "..#.....",
    "........",
    ".......#",
    "........",
])
FELT_DARK = rows_bits([
    "#.......",
    "........",
    "........",
    "........",
    "........",
    "........",
    "........",
    "........",
])

# layout constants (must match src/c64/ui_game_render.c)
COLS, ROWS = 40, 25
PILE_X0, PILE_X1 = 0, 5   # stock 0..3, discard 5..8 (4x5 cards)
MELD_X, MELD_Y = 11, 4
MELD_AREA_W = 29
ACT_ROW, STATUS_ROW = 16, 17
HAND_BASE_ROW = 20   # cards at rows 20..24; pop-ups rows 18..19


def bar(s, c, r, n, bg):
    for i in range(n):
        s.cell(c + i, r, ZERO, bg, bg)


def felt(s):
    for r in range(3, 16):
        for c in range(40):
            s.cell(c, r, FELT_PAT, GREEN, BLACK)


def draw_top(s, cpu_name="CPU", diff="NORMAL", cards=11, opened=True, round_no=4, status="CPU IS THINKING...", status_style="cpu", open_pts=0, open_pure=False, round3=True):
    # rows 0..1: blue info panel, row 2: status banner
    for r in (0, 1):
        for c in range(40):
            bar(s, c, r, 1, BLUE)
    s.text(1, 0, "ZOLIKY/64", YELLOW, BLUE)
    s.text(13, 0, "CPU " + cpu_name, WHITE, BLUE)
    s.text(13 + 4 + len(cpu_name) + 1, 0, "(" + diff + ")", CYAN, BLUE)
    rt = "ROUND " + str(round_no)
    s.text(40 - len(rt) - 1, 0, rt, YELLOW, BLUE)
    # row 1: cards count + status
    s.text(1, 1, "CARDS " + str(cards), WHITE, BLUE)
    # small card back pips
    for k in range(min(cards, 12)):
        col = 9 + k
        if col < 20:
            s.cell(col, 1, rows_bits(["#####...", "#####...", "#####...", "#####...", "#####...", "#####...", "#####...", "........"]), LTBLUE, BLUE)
    if opened:
        s.text(24, 1, "OPENED", LTGREEN, BLUE)
    elif round3:
        txt = "OPEN %d/36 %s" % (open_pts, "PURE" if open_pure else "NO PURE")
        s.text(40 - len(txt) - 1, 1, txt, YELLOW if open_pts < 36 or not open_pure else LTGREEN, BLUE)
    else:
        s.text(24, 1, "NO MELDS YET", GREY, BLUE)
    # row 2: status banner
    if status_style == "human":
        for c in range(40):
            s.cell(c, 2, ZERO, BLACK, YELLOW)
        s.text_center(2, status, BLACK, YELLOW)
    else:
        for c in range(40):
            s.cell(c, 2, ZERO, CYAN, DKGREY)
        s.text_center(2, status, CYAN, DKGREY)


def draw_piles(s, deck_count=86, discard=None, bottom=None, round_no=4):
    # packed 4-cell STOCK label, no deck count and no JOLLY label
    for c in range(4):
        s.cell(c, 3, STOCK_HDR[c], LTGREEN, BLACK)
    s.text(5, 3, "PILE", LTGREEN, BLACK)
    # the Jolly Card peeks out from under the stock pile (its hidden top row
    # is covered by the stock back drawn afterwards)
    if bottom is not None:
        draw_card(s, 0, 8, bottom)
    _draw_back(s, 0, 4)
    if discard is not None:
        draw_card(s, 5, 4, discard)
    else:
        for yy in range(5):
            for xx in range(4):
                s.cell(5 + xx, 4 + yy, ZERO, DKGREY, DKGREY)


def meld_width(n, pitch=2):
    return (n - 1) * pitch + MINI_W


def draw_melds(s, melds, focus=None, pending=None, page=0):
    """melds: list of dict(cards=[...], type='RUN'/'SET', pts=30)"""
    s.text(MELD_X, 3, "MELDS", LTGREEN, BLACK)
    if not melds:
        s.text(MELD_X + 4, 8, "EMPTY TABLE", GREY, BLACK)
        s.text(MELD_X + 1, 9, "ROUND 3+ MELDS OPEN", GREY, BLACK)
        return
    # pack into rows
    rows = [[]]
    x = 0
    for idx, m in enumerate(melds):
        w = meld_width(len(m['cards']))
        if x > 0:
            if x + 1 + w <= MELD_AREA_W:
                x += 1
            elif x + w > MELD_AREA_W:
                rows.append([])
                x = 0
        rows[-1].append((idx, x, w))
        x += w
    # show up to 3 rows
    for ri, row in enumerate(rows[:3]):
        y = MELD_Y + ri * 4
        for (idx, off, w) in row:
            m = melds[idx]
            outline = CYAN if focus == idx else BLACK
            for ci, cd in enumerate(m['cards']):
                draw_card(s, MELD_X + off + ci * 2, y, cd, outline=outline, mini=True)
    # page / count indicator
    cnt = "%d MELD%s" % (len(melds), "" if len(melds) == 1 else "S")
    s.text(40 - len(cnt), 3, cnt, YELLOW, BLACK)


def draw_action_bar(s, items, focus=None):
    """items: list of (label, enabled)"""
    for c in range(40):
        s.cell(c, ACT_ROW, ZERO, BLACK, BLACK)
    col = 1
    for i, (label, enabled) in enumerate(items):
        txt = " " + label + " "
        if i == focus:
            for k in range(len(txt)):
                s.cell(col + k, ACT_ROW, ZERO, BLACK, YELLOW)
            s.text(col, ACT_ROW, txt, BLACK, YELLOW)
        else:
            for k in range(len(txt)):
                bar(s, col + k, ACT_ROW, 1, BLUE if enabled else DKGREY)
            s.text(col, ACT_ROW, txt, WHITE if enabled else GREY, BLUE if enabled else DKGREY)
        col += len(txt) + 1


def draw_status(s, msg, color=WHITE):
    bar(s, 0, STATUS_ROW, 40, BLACK)
    s.text(1, STATUS_ROW, msg, color, BLACK)


def draw_hand(s, hand, focus_idx=0, selected=None):
    """hand: list of card dicts; focus_idx: index or -1; selected: set of indices"""
    selected = selected or set()
    n = len(hand)
    pitch = 3 if n <= 13 else 2
    total = FULL_W + (n - 1) * pitch if n else 0
    x0 = (COLS - total) // 2
    # draw order: normal, selected, focused last
    order = [i for i in range(n) if i not in selected and i != focus_idx]
    order += [i for i in range(n) if i in selected and i != focus_idx]
    if 0 <= focus_idx < n:
        order.append(focus_idx)
    for i in order:
        cd = hand[i]
        c = x0 + i * pitch
        sel = i in selected
        foc = (i == focus_idx)
        if foc:
            draw_card(s, max(0, c - 0), HAND_BASE_ROW - 2, cd, outline=CYAN)
        elif sel:
            # lift 1 row, yellow outline; draw yellow tab above
            for k in range(2):
                s.cell(c + k, HAND_BASE_ROW - 1, ZERO, YELLOW, YELLOW)
            draw_card(s, c, HAND_BASE_ROW - 1, cd, outline=YELLOW)
        else:
            draw_card(s, c, HAND_BASE_ROW, cd)


def main():
    s = Screen()
    s.fill(BLACK, BLACK)
    draw_top(s, cpu_name="CPU", diff="HARD", cards=11, opened=False, round_no=6,
             status="YOUR TURN: MELD, EXTEND OR DISCARD", status_style="human",
             open_pts=30, open_pure=False)
    felt(s)
    draw_piles(s, deck_count=86,
               discard=dict(r=5, s=0),
               bottom=dict(r=2, s=2),
               round_no=6)
    melds = [
        dict(cards=[dict(r=8, s=1), dict(r=9, s=1), dict(r=10, s=1)], type='RUN', pts=30),
        dict(cards=[dict(r=11, s=0), dict(r=11, s=1), dict(r=11, s=2), dict(r=11, s=3)], type='SET', pts=40),
        dict(cards=[dict(r=2, s=0), dict(r=3, s=0), dict(joker=True, rep=(0, 4)), dict(r=5, s=0)], type='RUN', pts=18),
        dict(cards=[dict(r=7, s=3), dict(r=7, s=2), dict(r=7, s=1)], type='SET', pts=30),
        dict(cards=[dict(r=0, s=3), dict(r=1, s=3), dict(r=2, s=3), dict(r=3, s=3), dict(r=4, s=3)], type='RUN', pts=14),
    ]
    draw_melds(s, melds, focus=2)
    draw_action_bar(s, [("MELD", True), ("DISCARD", True), ("UNDO", False), ("SORT", True), ("MENU", True)], focus=0)
    draw_status(s, "SELECT CARDS, THEN MELD OR ADD TO A MELD", LTGREEN)
    hand = [
        dict(r=12, s=0), dict(r=0, s=3), dict(r=4, s=0), dict(r=6, s=0),
        dict(r=8, s=2), dict(r=8, s=3), dict(joker=True), dict(r=9, s=2),
        dict(r=10, s=2), dict(r=10, s=1), dict(r=11, s=2), dict(r=5, s=3), dict(r=3, s=0),
    ]
    draw_hand(s, hand, focus_idx=6, selected={7, 8})
    s.save(OUT, scale=3)
    print("saved", OUT)


if __name__ == "__main__":
    main()
