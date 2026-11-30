#!/usr/bin/env python3
"""Write backdrop.tsv and floor.tsv: tilemap cells drawn from scratch (stripes of two tile numbers, a checkerboard of two others).
No game data, no dependencies. Usage: gen.py [backdrop.tsv [floor.tsv]]"""
import sys

def write(path, cells, cols=32):
    with open(path, "w") as f:
        f.write("# own tilemap: %d cells\n" % len(cells))
        for i in range(0, len(cells), cols):
            f.write("\t".join("%04X" % c for c in cells[i:i + cols]) + "\n")

backdrop = sys.argv[1] if len(sys.argv) > 1 else "backdrop.tsv"
floor = sys.argv[2] if len(sys.argv) > 2 else "floor.tsv"
# tilemap_021: the 32 x 32 battle screen layout. Diagonal stripes of tile 0x0030 / 0x0031, palette 1.
write(backdrop, [0x0400 | (0x30 + ((x + y) // 2) % 2) for y in range(32) for x in range(32)])
# tilemap_019: the battle floor of stage 19 (351 cells). A checkerboard of tiles 0x0001 / 0x0002, palette 4.
write(floor, [0x1000 | (1 + (i + i // 32) % 2) for i in range(351)])
