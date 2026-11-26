#!/usr/bin/env python3
"""Find which palettes the game uses for each graphics sheet (reverse engineering aid, docs/GRAPHICS.md 3.6).

Input: the ROM (read locally, never distributed) and one or more PPU dumps from the game
(`ogre --headless N --dump-ppu F:file`). For each dump, tiles in VRAM are matched against the
decompressed graphics blocks listed in src/res/gfx.c; the BG tilemaps and OAM say which palette
each VRAM tile is drawn with; each CGRAM palette row used is then searched for in the ROM.

    palmap.py ogre.sfc dump1.ppu [dump2.ppu ...]

Output per sheet: palette rows used (layer, CGRAM row, how many tiles) and where that row's colours
1..15 (or 1..3 for 2bpp) are stored in the ROM, if they are stored as one run.
"""
import os, re, sys
from collections import defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gfxdump import lz_block, master_ptr  # noqa: E402

VRAM, CGRAM, OAM = 0, 0x10000, 0x10200
REG = OAM + 544                     # inidisp, obsel, bgmode, mosaic, bgsc[4], bgnba[2]
OBJ_SIZES = [(8, 16), (8, 32), (8, 64), (16, 32), (16, 64), (32, 64), (16, 32), (16, 32)]


def sheets():
    src = open(os.path.join(os.path.dirname(__file__), "..", "src", "res", "gfx.c")).read()
    rx = re.compile(r'\{ "(\w+)", (-?\d+), (0x[0-9A-Fa-f]+), GFX_(\w+), (\d+),')
    return [(m[0], int(m[1]), int(m[2], 16), m[3], int(m[4])) for m in rx.findall(src)]


def tile_index(rom):
    """tile bytes -> [(sheet, tile number)] for 2bpp and 4bpp sheets (uniform tiles skipped)."""
    idx = {16: defaultdict(list), 32: defaultdict(list)}
    for name, master, off, fmt, size in sheets():
        if fmt not in ("2BPP", "4BPP"):
            continue
        r = lz_block(rom, master_ptr(rom, master) if master >= 0 else off)
        if not r:
            print(f"warning: {name}: cannot decode", file=sys.stderr)
            continue
        data, tb = r[0], 16 if fmt == "2BPP" else 32
        for t in range(len(data) // tb):
            b = data[t * tb:(t + 1) * tb]
            if len(set(b)) > 1:
                idx[tb][b].append((name, t))
    return idx


def uses(d):
    """Yield (vram byte address, bytes per tile, layer, first CGRAM colour of the palette)."""
    obsel, bgmode = d[REG + 1], d[REG + 2] & 7
    bgsc, bgnba = d[REG + 4:REG + 8], d[REG + 8:REG + 10]
    bpp = {0: [2, 2, 2, 2], 1: [4, 4, 2, 0], 2: [4, 4, 0, 0], 3: [8, 4, 0, 0]}.get(bgmode, [0, 0, 0, 0])
    for n in range(4):
        if not bpp[n] or bpp[n] == 8:
            continue
        tb = 8 * bpp[n]
        chr_base = ((bgnba[n >> 1] >> (4 * (n & 1))) & 0xF) * 0x2000
        map_base = (bgsc[n] >> 2) * 0x800
        screens = (1, 2, 2, 4)[bgsc[n] & 3]
        for e in range(1024 * screens):
            a = (map_base + 2 * e) & 0xFFFF
            v = d[VRAM + a] | d[VRAM + a + 1] << 8
            pal = (v >> 10) & 7
            cg = pal * 4 + (n * 32 if bgmode == 0 else 0) if bpp[n] == 2 else pal * 16
            yield (chr_base + (v & 0x3FF) * tb) & 0xFFFF, tb, f"bg{n + 1}", cg
    base = (obsel & 7) * 0x4000
    gap = (((obsel >> 3) & 3) + 1) * 0x2000
    small, big = OBJ_SIZES[obsel >> 5]
    for i in range(128):
        y = d[OAM + 4 * i + 1]
        if 224 <= y < 240:
            continue
        t = d[OAM + 4 * i + 2] | (d[OAM + 4 * i + 3] & 1) << 8
        pal = (d[OAM + 4 * i + 3] >> 1) & 7
        hi = (d[OAM + 0x200 + (i >> 2)] >> ((i & 3) * 2)) & 3
        sz = big if hi & 2 else small
        for r in range(sz // 8):
            for c in range(sz // 8):
                tt = (t & 0x100) | (((t >> 4) + r) & 0xF) << 4 | ((t + c) & 0xF)
                a = base + (tt & 0xFF) * 32 + (gap if tt & 0x100 else 0)
                yield a & 0xFFFF, 32, "obj", 128 + pal * 16


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    rom = open(sys.argv[1], "rb").read()
    idx = tile_index(rom)
    for path in sys.argv[2:]:
        d = open(path, "rb").read()
        found = defaultdict(lambda: defaultdict(set))   # sheet -> (layer, cg) -> tiles
        seen = set()
        for a, tb, layer, cg in uses(d):
            if (a, layer, cg) in seen:
                continue
            seen.add((a, layer, cg))
            for name, t in idx[tb].get(bytes(d[VRAM + a:VRAM + a + tb]), []):
                found[name][(layer, cg, tb)].add(t)
        print(f"== {path}")
        for name in sorted(found):
            for (layer, cg, tb), ts in sorted(found[name].items(), key=lambda kv: -len(kv[1])):
                n = 3 if tb == 16 else 15
                row = d[CGRAM + 2 * (cg + 1):CGRAM + 2 * (cg + 1 + n)]
                hits = []
                p = rom.find(row)
                while p >= 0 and len(hits) < 4:
                    hits.append(f"0x{p:X}")
                    p = rom.find(row, p + 1)
                print(f"  {name:24} {layer:4} cg {cg:3} ({cg // 16}:{cg % 16:2}) tiles {len(ts):4}  rom {' '.join(hits) or '-'}")


if __name__ == "__main__":
    main()
