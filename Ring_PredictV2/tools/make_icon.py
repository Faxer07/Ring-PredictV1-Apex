#!/usr/bin/env python3
"""Writes resources/app.ico: the logo, a black square on a red tile with rounded corners, at the sizes Windows asks for.

Windows shows this file for Ring_PredictV2.exe in Explorer (resources/app.rc puts it into the program).
The windows of the running app get the same picture from Theme::appIcon() in src/Theme.cpp; the two must
agree, and tests/tst_theme.cpp checks that they do.

    python3 tools/make_icon.py            # run from the Ring_PredictV2 folder
"""
import pathlib
import struct
import zlib

RED = (0xFF, 0x00, 0x00)             # red, green, blue
BLACK = (0x00, 0x00, 0x00)
SIDES = [16, 24, 32, 48, 64, 256]
FINE = 8                             # looks at 8 x 8 points of every pixel on a rounded corner


def cover(side, x, y):
    """How much of a pixel lies on the tile, 0 to 255. The corners are rounded by 7/32 of the tile."""
    r = side * 7 / 32.0
    if r <= x < side - r - 1 or r <= y < side - r - 1:
        return 255
    hits = 0
    for j in range(FINE):
        for i in range(FINE):
            px, py = x + (i + 0.5) / FINE, y + (j + 0.5) / FINE
            dx, dy = max(r - px, px - (side - r), 0.0), max(r - py, py - (side - r), 0.0)
            hits += dx * dx + dy * dy <= r * r
    return round(hits * 255 / (FINE * FINE))


def pixels(side):
    """Rows of (r, g, b, a), top row first: the red tile, with a black square 3/8 as wide in the middle."""
    inset = int(side * 5 / 16.0 + 0.5)
    inside = range(inset, side - inset)
    return [[(BLACK if x in inside and y in inside else RED) + (cover(side, x, y),) for x in range(side)] for y in range(side)]


def png(rows):
    side = len(rows)
    raw = b"".join(b"\x00" + b"".join(bytes(p) for p in row) for row in rows)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    header = struct.pack(">IIBBBBB", side, side, 8, 6, 0, 0, 0)     # 8 bits a channel, RGBA
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


def bmp(rows):
    """A 32-bit bitmap the way an icon holds one: bottom row first, BGRA, then a mask with a 1 for every see-through pixel."""
    side = len(rows)
    color = b"".join(bytes((b, g, r, a)) for row in reversed(rows) for (r, g, b, a) in row)
    stride = (side + 31) // 32 * 4
    mask = b""
    for row in reversed(rows):
        bits = bytearray(stride)
        for x, (_, _, _, a) in enumerate(row):
            if a < 128:
                bits[x // 8] |= 0x80 >> (x % 8)
        mask += bytes(bits)
    header = struct.pack("<IiiHHIIiiII", 40, side, side * 2, 1, 32, 0, len(color) + len(mask), 0, 0, 0, 0)
    return header + color + mask


def ico(sides):
    # Small sizes as bitmaps, which every Windows tool reads; 256 as PNG, as Windows expects it
    images = [png(pixels(side)) if side >= 256 else bmp(pixels(side)) for side in sides]
    out = struct.pack("<HHH", 0, 1, len(sides))
    offset = 6 + 16 * len(sides)
    for side, image in zip(sides, images):
        out += struct.pack("<BBBBHHII", side % 256, side % 256, 0, 0, 1, 32, len(image), offset)
        offset += len(image)
    return out + b"".join(images)


if __name__ == "__main__":
    target = pathlib.Path(__file__).resolve().parent.parent / "resources" / "app.ico"
    target.write_bytes(ico(SIDES))
    print(f"{target}: {target.stat().st_size} bytes, {len(SIDES)} sizes")
