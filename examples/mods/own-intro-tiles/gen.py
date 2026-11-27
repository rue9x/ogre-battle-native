#!/usr/bin/env python3
"""Write tiles.png: an 8-bit indexed 128x64 image drawn from scratch (diagonal colour bands
with a border), the size of the Mode 7 block intro_mode7_tiles. No game data. No dependencies.
Usage: gen.py [out.png]"""
import struct, sys, zlib

W, H = 128, 64
out = sys.argv[1] if len(sys.argv) > 1 else "tiles.png"
rows = []
for y in range(H):
    row = bytearray()
    for x in range(W):
        border = x in (0, W - 1) or y in (0, H - 1)
        row.append(255 if border else 1 + ((x + y) // 4) % 60)
    rows.append(b"\x00" + bytes(row))
pal = bytes(c for i in range(256) for c in (i, i, i))

def chunk(t, d):
    c = struct.pack(">I", len(d)) + t + d
    return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", W, H, 8, 3, 0, 0, 0)) \
    + chunk(b"PLTE", pal) + chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b"")
open(out, "wb").write(png)
