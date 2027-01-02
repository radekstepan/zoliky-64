#!/usr/bin/env python3
"""Check that a VICE screenshot is a real screen and not a blank frame.

usage: check_shot.py <png> [min_colours] [min_ink_percent]

A blank or crash frame is a single flat colour (VICE still writes a ~6 KB
PNG), so byte size alone cannot tell a rendered screen from an empty one.
This decodes the PNG (8-bit RGB/RGBA/grey, no external modules) and requires
at least `min_colours` distinct colours (default 4) and at least
`min_ink_percent` percent of pixels differing from the dominant colour
(default 2.0). Exits 0 and prints "colours=N ink=P%" on success, exits 1 with
a reason otherwise.
"""
import struct
import sys
import zlib


def decode_png(path):
    data = open(path, 'rb').read()
    if data[:8] != b'\x89PNG\r\n\x1a\n':
        raise ValueError('not a PNG')
    pos = 8
    idat = b''
    width = height = depth = ctype = None
    while pos < len(data):
        (length,) = struct.unpack('>I', data[pos:pos + 4])
        kind = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b'IHDR':
            width, height, depth, ctype, _, _, interlace = struct.unpack('>IIBBBBB', body)
            if depth != 8 or interlace != 0:
                raise ValueError('unsupported PNG depth/interlace')
        elif kind == b'IDAT':
            idat += body
        elif kind == b'IEND':
            break
    if width is None or ctype not in (0, 2, 4, 6):
        raise ValueError('unsupported PNG colour type')
    channels = {0: 1, 2: 3, 4: 2, 6: 4}[ctype]
    raw = zlib.decompress(idat)
    stride = width * channels
    out = bytearray(stride * height)
    prev = bytearray(stride)
    p = 0
    for y in range(height):
        ftype = raw[p]
        p += 1
        line = bytearray(raw[p:p + stride])
        p += stride
        if ftype == 1:  # Sub
            for i in range(channels, stride):
                line[i] = (line[i] + line[i - channels]) & 0xFF
        elif ftype == 2:  # Up
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 0xFF
        elif ftype == 3:  # Average
            for i in range(stride):
                a = line[i - channels] if i >= channels else 0
                line[i] = (line[i] + ((a + prev[i]) >> 1)) & 0xFF
        elif ftype == 4:  # Paeth
            for i in range(stride):
                a = line[i - channels] if i >= channels else 0
                b = prev[i]
                c = prev[i - channels] if i >= channels else 0
                pa = abs(b - c)
                pb = abs(a - c)
                pc = abs(a + b - 2 * c)
                pr = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[i] = (line[i] + pr) & 0xFF
        elif ftype != 0:
            raise ValueError('bad PNG filter %d' % ftype)
        out[y * stride:(y + 1) * stride] = line
        prev = line
    return width, height, channels, bytes(out)


def main(argv):
    if len(argv) < 2:
        sys.stderr.write(__doc__)
        return 2
    min_colours = int(argv[2]) if len(argv) > 2 else 4
    min_ink = float(argv[3]) if len(argv) > 3 else 2.0
    try:
        width, height, channels, pixels = decode_png(argv[1])
    except (OSError, ValueError, struct.error, zlib.error) as exc:
        print('unreadable screenshot: %s' % exc)
        return 1
    counts = {}
    total = width * height
    # Sampling every third pixel is plenty to tell a rendered screen from a
    # flat frame and keeps the pure-Python decode well under 0.1 s.
    sampled = 0
    for off in range(0, total * channels, channels * 3):
        counts[pixels[off:off + channels]] = counts.get(pixels[off:off + channels], 0) + 1
        sampled += 1
    colours = len(counts)
    ink = 100.0 * (1.0 - max(counts.values()) / float(sampled))
    if colours < min_colours or ink < min_ink:
        print('blank or flat frame (%dx%d, colours=%d, ink=%.2f%%)' % (width, height, colours, ink))
        return 1
    print('colours=%d ink=%.2f%%' % (colours, ink))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
