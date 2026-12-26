"""
artlib.py - pixel-art helpers and C64 hires-bitmap screen mock for Zoliky/64.

Each 8x8 cell has exactly two VIC-II colours (foreground for bit=1, background
for bit=0), matching the C64 hires bitmap mode ($D011 BMM=1, MCM=0).
"""
import struct, zlib

# VIC-II 16 colour palette (Pepto)
PALETTE = [
    (0x00, 0x00, 0x00),  # 0 black
    (0xFF, 0xFF, 0xFF),  # 1 white
    (0x88, 0x39, 0x32),  # 2 red
    (0x67, 0xB6, 0xBD),  # 3 cyan
    (0x8B, 0x3F, 0x96),  # 4 purple
    (0x55, 0xA0, 0x49),  # 5 green
    (0x40, 0x31, 0x8D),  # 6 blue
    (0xBF, 0xCE, 0x72),  # 7 yellow
    (0x8B, 0x54, 0x29),  # 8 orange
    (0x57, 0x42, 0x00),  # 9 brown
    (0xB8, 0x69, 0x62),  # 10 light red
    (0x50, 0x50, 0x50),  # 11 dark grey
    (0x78, 0x78, 0x78),  # 12 grey
    (0x94, 0xE0, 0x89),  # 13 light green
    (0x78, 0x69, 0xC4),  # 14 light blue
    (0x9F, 0x9F, 0x9F),  # 15 light grey
]

BLACK, WHITE, RED, CYAN, PURPLE, GREEN, BLUE, YELLOW = range(8)
ORANGE, BROWN, LTRED, DKGREY, GREY, LTGREEN, LTBLUE, LTGREY = range(8, 16)

ZERO = [0] * 8
SOLID = [0xFF] * 8


def write_png(path, pixels):
    h = len(pixels)
    w = len(pixels[0])
    raw = bytearray()
    for row in pixels:
        raw.append(0)
        for (r, g, b) in row:
            raw += bytes((r, g, b))

    def chunk(tag, data):
        c = struct.pack(">I", len(data)) + tag + data
        return c + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    with open(path, "wb") as f:
        f.write(png)


def rows_bits(rows):
    out = []
    for r in rows:
        r = r.replace(" ", ".")
        assert len(r) == 8, r
        v = 0
        for ch in r:
            v = (v << 1) | (1 if ch == "#" else 0)
        out.append(v)
    return out


def bits_rows(bits):
    return ["".join("#" if (b >> (7 - x)) & 1 else "." for x in range(8)) for b in bits]


class Screen:
    """40x25 cell grid; each cell = 8 bitmap bytes + fg/bg colours."""

    def __init__(self):
        self.pat = [list(ZERO) for _ in range(1000)]
        self.col = [0] * 1000  # fg<<4 | bg

    def cell(self, c, r, pattern, fg, bg):
        if 0 <= c < 40 and 0 <= r < 25:
            i = r * 40 + c
            self.pat[i] = list(pattern)
            self.col[i] = (fg << 4) | bg

    def cell_colors(self, c, r, fg, bg):
        if 0 <= c < 40 and 0 <= r < 25:
            self.col[r * 40 + c] = (fg << 4) | bg

    def fill(self, fg, bg, pattern=None):
        p = pattern if pattern is not None else ZERO
        c = (fg << 4) | bg
        for i in range(1000):
            self.pat[i] = list(p)
            self.col[i] = c

    def pattern(self, c, r, w, h, pattern, fg, bg):
        """fill a w x h cell rectangle with an 8-byte pattern"""
        for yy in range(h):
            for xx in range(w):
                self.cell(c + xx, r + yy, pattern, fg, bg)

    def put(self, c, r, rows, fg, bg):
        """put an 8x8 glyph pattern (list of 8 ints) at cell c,r"""
        for i in range(8):
            self.cell(c, r + i, [rows[i]] * 8, fg, bg)

    def text(self, c, r, s, fg, bg):
        from fontdata import FONT
        for ch in s:
            self.cell(c, r, FONT.get(ch, FONT["?"]), fg, bg)
            c += 1
        return c

    def text_center(self, r, s, fg, bg):
        return self.text((40 - len(s)) // 2, r, s, fg, bg)

    def to_pixels(self, scale=1):
        W, H = 320 * scale, 200 * scale
        px = [[(0, 0, 0)] * W for _ in range(H)]
        for r in range(25):
            for c in range(40):
                i = r * 40 + c
                p = self.pat[i]
                col = self.col[i]
                fg = PALETTE[col >> 4]
                bg = PALETTE[col & 15]
                for y in range(8):
                    byte = p[y]
                    for x in range(8):
                        rgb = fg if (byte >> (7 - x)) & 1 else bg
                        if scale == 1:
                            px[r * 8 + y][c * 8 + x] = rgb
                        else:
                            yy = (r * 8 + y) * scale
                            xx = (c * 8 + x) * scale
                            for sy in range(scale):
                                row = px[yy + sy]
                                for sx in range(scale):
                                    row[xx + sx] = rgb
        return px

    def save(self, path, scale=2):
        write_png(path, self.to_pixels(scale))
