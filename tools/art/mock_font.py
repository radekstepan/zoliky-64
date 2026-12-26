import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from artlib import Screen, BLACK, WHITE, CYAN, YELLOW, BLUE, GREEN, LTGREEN
from fontdata import FONT, FONT_ORDER
s = Screen()
s.text(1, 1, "ABCDEFGHIJKLMNOPQRSTUVWXYZ", YELLOW, BLUE)
s.text(1, 2, "0123456789 .,:;!?-+/()[]<>=*'\"%#&_", YELLOW, BLUE)
s.text(1, 4, "THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG 0123456789", CYAN, BLUE)
s.text(1, 5, "ZOLIKY/64 CZECH RUMMY - PRESS SPACE TO SELECT A CARD", WHITE, BLUE)
s.text(1, 6, "ROUND 3  PTS 36  PURE RUN OK  NOT OPENED  OPENED  CARDS 12", LTGREEN, BLUE)
s.text(1, 8, "SCORE: 36+ POINTS AND ONE PURE RUN (STRAIGHT FLUSH, NO JOKER)", YELLOW, BLUE)
# specials row
specials = ''.join(FONT_ORDER[64:])
s.text(1, 10, "SPECIALS: " + specials, WHITE, BLUE)
# font sample in cards
s.text(1, 12, "SCORE: 36+ POINTS AND ONE PURE RUN (STRAIGHT FLUSH, NO JOKER)", WHITE, BLACK)
s.text(1, 13, "SCORE: 36+ POINTS AND ONE PURE RUN (STRAIGHT FLUSH, NO JOKER)", CYAN, BLACK)
s.text(1, 14, "SCORE: 36+ POINTS AND ONE PURE RUN (STRAIGHT FLUSH, NO JOKER)", YELLOW, BLACK)
s.save("/private/var/folders/bg/b63cs5lj109dtpgb4fd6_hp80000gn/T/opencode/font_sheet.png", scale=3)
print("ok", len(FONT))
