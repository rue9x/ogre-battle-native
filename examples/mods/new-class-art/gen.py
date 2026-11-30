#!/usr/bin/env python3
"""Write sheet.png (128x64, the new battle sheet), map.png (16x16, the new map sprite) and bust.png (64x64, a portrait bust
with its own 16 colour palette) for the mod, drawn from scratch as shapes: a hooded staff bearer. Indexed 8-bit PNGs; in
sheet.png and map.png the pixel is a colour index of the class palette (0 transparent, 1 outline, 2..6 and 7..11 the two
colour ramps, 12..14 the colour set, 15 highlight); bust.png carries the palette of the bust itself. No game data, no
dependencies.
Usage: gen.py [out-dir]"""
import math, os, struct, sys, zlib


def canvas(w, h):
    return [[0] * w for _ in range(h)]


def put(c, x, y, v):
    if 0 <= y < len(c) and 0 <= x < len(c[0]):
        c[y][x] = v


def disc(c, cx, cy, r, v):
    for y in range(int(cy - r) - 1, int(cy + r) + 2):
        for x in range(int(cx - r) - 1, int(cx + r) + 2):
            if (x + 0.5 - cx) ** 2 + (y + 0.5 - cy) ** 2 <= r * r:
                put(c, x, y, v)


def outline(c, v=1):
    h, w = len(c), len(c[0])
    edge = [(x, y) for y in range(h) for x in range(w) if c[y][x] == 0 and any(
        0 <= x + dx < w and 0 <= y + dy < h and c[y + dy][x + dx] not in (0, v)
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))]
    for x, y in edge:
        c[y][x] = v


def figure(size, bob, lean, staff_up):
    """A hooded figure with a staff on a size x size canvas (size 32 or 16)."""
    k = size / 32.0
    c = canvas(size, size)
    top, bottom = 5 * k + bob * k, 28 * k + bob * k
    # robe: a trapezoid, darker at the left edge, lighter at the right
    for y in range(int(top + 9 * k), int(bottom)):
        half = (4 + (y - top - 9 * k) * 0.55 / k) * k
        mid = 15 * k + lean * k * (1 - (y - top) / (bottom - top))
        for x in range(int(mid - half), int(mid + half) + 1):
            t = (x - (mid - half)) / (2 * half)
            put(c, x, y, 3 if t < 0.3 else (4 if t < 0.65 else (5 if t < 0.9 else 6)))
    # belt and hem
    for x in range(int(11 * k), int(21 * k)):
        put(c, x + int(lean * k * 0.4), int(top + 16 * k), 13)
    # hood and face
    disc(c, 15 * k + lean * k * 0.9, top + 5 * k, 5.2 * k, 3)
    disc(c, 15.5 * k + lean * k * 0.9, top + 6 * k, 3.2 * k, 9)
    for ex in (14, 17):
        put(c, int(ex * k + lean * k * 0.9), int(top + 5.5 * k), 1)
    # staff in the right hand with an orb
    sx = int(23 * k + lean * k * 0.5)
    for y in range(int(top + (0 if staff_up else 3) * k), int(bottom)):
        put(c, sx, y, 13)
        if k >= 1:
            put(c, sx + 1, y, 12)
    disc(c, sx + (0.5 if k >= 1 else 0), top - 1 * k + (0 if staff_up else 3 * k), 2.4 * k, 15)
    disc(c, sx + (0.5 if k >= 1 else 0), top - 1 * k + (0 if staff_up else 3 * k), 1.2 * k, 11)
    # arm
    for i in range(int(7 * k)):
        put(c, int(19 * k + i * 0.55 + lean * k * 0.6), int(top + (11 + i * 0.5) * k), 7)
    outline(c)
    return c


# battle sheet: frames of 32x32 pixels; a 16x16 chunk is one OBJ, a frame is four chunks in a row of the sheet in the order
# lower left, upper left, lower right, upper right (the game's order for a unit of 4 OBJs)
FRAMES = [(0, 0, True), (1, 1, True), (0, 0, False), (1, 1, False), (0, -1, True), (1, 2, True), (0, 2, False), (1, 0, False)]
sheet = canvas(128, 64)
for n, (bob, lean, staff_up) in enumerate(FRAMES):
    fig = figure(32, bob, lean, staff_up)
    row, half = n // 2, n % 2
    for k, (qx, qy) in enumerate(((0, 1), (0, 0), (1, 1), (1, 0))):   # LL, UL, LR, UR
        cx0, cy0 = (half * 4 + k) * 16, row * 16
        for y in range(16):
            for x in range(16):
                sheet[cy0 + y][cx0 + x] = fig[qy * 16 + y][qx * 16 + x]

mapsprite = figure(16, 0, 0, True)


BUST_PALETTE = [(40, 40, 72), (16, 16, 40), (24, 40, 104), (40, 72, 168), (72, 112, 216), (136, 168, 248), (96, 56, 40),
                (216, 160, 120), (248, 208, 168), (136, 96, 16), (216, 168, 32), (248, 232, 120), (24, 24, 24),
                (248, 248, 248), (200, 48, 48), (96, 200, 96)]


def bust():
    """64x64 head and shoulders of the hooded figure; index 0 is the backdrop, 1 the outline."""
    c = canvas(64, 64)
    # shoulders / robe
    for y in range(42, 64):
        half = 14 + (y - 42) * 1.1
        for x in range(int(32 - half), int(32 + half) + 1):
            t = (x - (32 - half)) / (2 * half)
            put(c, x, y, 2 if t < 0.35 else (3 if t < 0.7 else 4))
    # hood
    disc(c, 32, 24, 19, 3)
    disc(c, 32, 24, 15, 2)
    # face
    disc(c, 32, 28, 11, 8)
    disc(c, 34, 30, 8, 7)
    for ex in (27, 37):   # eyes
        disc(c, ex, 27, 2.2, 13)
        disc(c, ex + 0.5, 27.5, 1.1, 12)
    for x in range(29, 36):   # mouth
        put(c, x, 36, 6)
    # gold clasp at the collar
    disc(c, 32, 44, 3.2, 10)
    disc(c, 32, 44, 1.6, 11)
    # staff orb in the corner
    disc(c, 54, 12, 6, 9)
    disc(c, 54, 12, 4, 15)
    disc(c, 53, 11, 1.5, 13)
    outline(c)
    # the game shows a bust in the left, centre and right slots mirrored (only the framed slot is not): draw it mirrored
    # so that the figure looks as drawn above in game
    return [row[::-1] for row in c]


def write_png(path, c, palette=None):
    h, w = len(c), len(c[0])
    rows = b"".join(b"\x00" + bytes(r) for r in c)
    pal = bytes(v for i in range(256) for v in (i, i, i))
    if palette:
        pal = bytes(v for rgb in palette for v in rgb)

    def chunk(t, d):
        b = struct.pack(">I", len(d)) + t + d
        return b + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0)) + chunk(b"PLTE", pal) \
        + chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")
    open(path, "wb").write(png)


out = sys.argv[1] if len(sys.argv) > 1 else "."
write_png(os.path.join(out, "sheet.png"), sheet)
write_png(os.path.join(out, "map.png"), mapsprite)
write_png(os.path.join(out, "bust.png"), bust(), BUST_PALETTE)
