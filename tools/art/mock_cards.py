import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from artlib import Screen, rows_bits, BLACK, WHITE, RED, CYAN, PURPLE, GREEN, BLUE, YELLOW, ORANGE, BROWN, LTRED, DKGREY, GREY, LTGREEN, LTBLUE, LTGREY
from tiles import draw_card, stamp_scaled

OUT = "/private/var/folders/bg/b63cs5lj109dtpgb4fd6_hp80000gn/T/opencode/cards_preview.png"

s = Screen()
# felt green dither
felt = rows_bits(["#.......", "........", "....#...", "........", "..#.....", "........", ".......#", "........"])
for i in range(1000):
    s.cell(i % 40, i // 40, felt, GREEN, BLACK)

cards = [
    dict(r=12, s=0),          # A hearts
    dict(r=10, s=1),          # Q spades
    dict(r=10, s=2),          # Q diamonds
    dict(r=9, s=3),           # J clubs
    dict(r=0, s=1),           # 2 spades
    dict(r=8, s=0),           # 10 hearts
    dict(r=12, s=3),          # A clubs
    dict(r=5, s=2),           # 7 diamonds
    dict(r=4, s=1),           # 6 spades
]
# full cards
for i, cd in enumerate(cards[:5]):
    draw_card(s, 1 + i * 5, 1, cd)
# outline highlight variants
draw_card(s, 1, 8, cards[0], outline=YELLOW)
draw_card(s, 6, 8, cards[1], outline=CYAN)
draw_card(s, 11, 8, dict(joker=True))
draw_card(s, 16, 8, dict(joker=True, rep=(2, 5)), ghost=True)
# card back
draw_card(s, 21, 8, None, face_down=True)
# overlapped hand sample (pitch 3)
hand = [dict(r=12, s=0), dict(r=0, s=1), dict(r=3, s=0), dict(r=5, s=0), dict(r=6, s=2), dict(r=8, s=1), dict(r=9, s=3), dict(r=10, s=1), dict(r=11, s=3), dict(joker=True)]
for i, cd in enumerate(hand):
    draw_card(s, 5 + i * 2, 14, cd, outline=(YELLOW if i == 3 else CYAN if i == 6 else BLACK))
draw_card(s, 13, 12, hand[4], outline=CYAN)   # focused card pops up
# mini cards row
minis = [dict(r=3, s=0), dict(r=4, s=0), dict(r=5, s=0), dict(r=6, s=0), dict(joker=True, rep=(0, 7)), dict(joker=True)]
for i, cd in enumerate(minis):
    draw_card(s, 1 + i * 4, 20, cd, mini=True)
for i, cd in enumerate(minis[:3]):
    draw_card(s, 26 + i * 2, 20, cd, mini=True)  # overlapped pitch 2
s.save(OUT, scale=3)
print("saved", OUT)
