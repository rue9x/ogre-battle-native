#!/usr/bin/env python3
"""Terrain contact sheet: for every terrain value 0..26, the stage map tiles that use it (docs/GRAPHICS.md 3.9).

usage: terrain_sheet.py ROM out.png [--per N] [--scale S]
       terrain_sheet.py ROM out.png --overlay STAGE   (stage map next to the same map coloured by terrain value)

Reads your own ROM and writes a picture; nothing is stored in the repo. Each sheet row: the terrain value, the number
of map cells that use it (summed over the 30 stages, quarters / 4), then sample 8x8 pool tiles (Mode 7 palette set 0,
0A:E000) with the 4x4 quarter that has the value outlined in red. Samples are the most used tiles on the stage maps;
the small number under a sample is the stage it is used on most.
"""
import argparse, collections, os, struct, sys, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gfxdump as g

FONT = {'0': "111101101101111", '1': "010110010010111", '2': "111001111100111", '3': "111001111001111",
        '4': "101101111001001", '5': "111100111001111", '6': "111100111101111", '7': "111001001001001",
        '8': "111101111101111", '9': "111101111001111"}
POOL_OFF, TERRAIN_OFF, MODE7_PAL = 0x1022D5, 0x10811F, 0x56000


def png_rgb(path, w, h, px):
    raw = b''.join(b'\0' + bytes(px[y * w * 3:(y + 1) * w * 3]) for y in range(h))
    def ch(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xFFFFFFFF)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                           + ch(b'IDAT', zlib.compress(raw, 9)) + ch(b'IEND', b''))


class Img:
    def __init__(s, w, h, bg=(24, 24, 28)):
        s.w, s.h, s.px = w, h, bytearray(bytes(bg) * (w * h))
    def dot(s, x, y, c):
        if 0 <= x < s.w and 0 <= y < s.h: s.px[(y * s.w + x) * 3:(y * s.w + x) * 3 + 3] = bytes(c)
    def rect(s, x, y, w, h, c):
        for j in range(h):
            for i in range(w): s.dot(x + i, y + j, c)
    def frame(s, x, y, w, h, c, t=1):
        s.rect(x, y, w, t, c); s.rect(x, y + h - t, w, t, c); s.rect(x, y, t, h, c); s.rect(x + w - t, y, t, h, c)
    def text(s, x, y, txt, c=(230, 230, 230), z=3):
        for ch in str(txt):
            for k, b in enumerate(FONT.get(ch, "0" * 15)):
                if b == '1': s.rect(x + (k % 3) * z, y + (k // 3) * z, z, z, c)
            x += 4 * z


def load(rom):
    pool = g.lz_block(rom, POOL_OFF)[0]            # 768 tiles x 64 (8bpp)
    terr = g.lz_block(rom, TERRAIN_OFF)[0]         # 768 tiles x 4 quarters
    pal = []
    for i in range(256):
        c = rom[MODE7_PAL + 2 * i] | rom[MODE7_PAL + 2 * i + 1] << 8
        r, gg, b = c & 31, c >> 5 & 31, c >> 10 & 31
        pal.append((r << 3 | r >> 2, gg << 3 | gg >> 2, b << 3 | b >> 2))
    return pool, terr, pal


def stages(rom, only=None):
    out = []
    for s in range(30):
        q = 0x52B7 + 4 * s
        w, h, word = rom[q], rom[q + 1], rom[q + 2] | rom[q + 3] << 8
        m0 = (word - 0xFB50) // 3
        cols, rows = (w + 1) // 2, (h + 1) // 2
        ro = 0x5017 + 32 * rom[0x4FF9 + s]
        rec = rom[ro:ro + 32]
        grid = [[0] * (32 * w) for _ in range(32 * h)]
        if only is None or only == s:
            for i in range(cols * rows):
                blk = g.lz_block(rom, g.master_ptr(rom, m0 + i))[0]
                bx, by = i % cols, i // cols
                for y in range(64):
                    for x in range(64):
                        if by * 64 + y < 32 * h and bx * 64 + x < 32 * w:
                            grid[by * 64 + y][bx * 64 + x] = blk[y * 64 + x]
        out.append((w, h, rec, grid))
    return out


def tile_px(pool, pal, pt):
    return [[pal[pool[pt * 64 + y * 8 + x]] for x in range(8)] for y in range(8)]


def sheet(rom, path, per, z):
    pool, terr, pal = load(rom)
    use = collections.defaultdict(collections.Counter)      # value -> (pt, q) -> count
    where = collections.defaultdict(collections.Counter)    # (pt, q) -> stage -> count
    total = collections.Counter()
    for s, (w, h, rec, grid) in enumerate(stages(rom)):
        for row in grid:
            for t in row:
                pt = rec[t // 8] * 8 + t % 8
                if pt >= 768: continue
                for q in range(4):
                    v = terr[pt * 4 + q]
                    total[v] += 1
                    use[v][(pt, q)] += 1
                    where[(pt, q)][s] += 1
    cell = 8 * z + 8
    rowh = 8 * z + 22
    im = Img(60 + per * cell, 27 * rowh + 10)
    for v in range(27):
        y0 = 8 + v * rowh
        im.text(6, y0 + 4, v, z=4)
        im.text(6, y0 + 8 * z - 6, total[v] // 4, (150, 150, 150), z=2)
        pick, seen = [], set()
        for (pt, q), n in use[v].most_common():
            if pt in seen: continue
            seen.add(pt); pick.append((pt, q))
            if len(pick) == per: break
        for k, (pt, q) in enumerate(pick):
            x0 = 60 + k * cell
            px = tile_px(pool, pal, pt)
            for y in range(8):
                for x in range(8): im.rect(x0 + x * z, y0 + y * z, z, z, px[y][x])
            im.frame(x0 + (q & 1) * 4 * z, y0 + (q >> 1) * 4 * z, 4 * z, 4 * z, (255, 40, 40), 2)
            im.text(x0, y0 + 8 * z + 3, where[(pt, q)].most_common(1)[0][0], (160, 200, 255), z=2)
    png_rgb(path, im.w, im.h, im.px)
    for v in range(27): print(v, total[v] // 4)


COL = [(0, 90, 255), (0, 30, 140), (120, 200, 255), (130, 220, 60), (240, 240, 255), (0, 130, 0), (150, 220, 190),
       (150, 100, 60), (110, 120, 30), (150, 150, 150), (100, 100, 100), (200, 200, 220), (255, 90, 0), (90, 60, 30),
       (240, 220, 100), (200, 170, 120), (230, 230, 200), (255, 0, 255), (60, 60, 60), (255, 0, 0),
       (255, 255, 0), (255, 200, 0), (0, 255, 255), (0, 200, 200), (255, 120, 255), (200, 80, 200), (255, 255, 255)]


def overlay(rom, path, stage):
    pool, terr, pal = load(rom)
    w, h, rec, grid = stages(rom, stage)[stage]
    W, H = 32 * w * 8, 32 * h * 8
    big = Img(W * 2 + 20, H)
    for y, row in enumerate(grid):
        for x, t in enumerate(row):
            pt = rec[t // 8] * 8 + t % 8
            if pt >= 768: continue
            px = tile_px(pool, pal, pt)
            for yy in range(8):
                for xx in range(8): big.dot(x * 8 + xx, y * 8 + yy, px[yy][xx])
            for q in range(4):
                big.rect(W + 20 + x * 8 + (q & 1) * 4, y * 8 + (q >> 1) * 4, 4, 4, COL[min(terr[pt * 4 + q], 26)])
    png_rgb(path, big.w, big.h, big.px)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("rom"); ap.add_argument("out")
    ap.add_argument("--per", type=int, default=12); ap.add_argument("--scale", type=int, default=6)
    ap.add_argument("--overlay", type=int)
    a = ap.parse_args()
    rom = open(a.rom, 'rb').read()
    if a.overlay is not None: overlay(rom, a.out, a.overlay)
    else: sheet(rom, a.out, a.per, a.scale)
