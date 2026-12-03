#!/usr/bin/env python3
"""Dialogue window raster split (OGRE-122). Usage: run_dialogue_split_check.py <ogre-exe> <install-dir> <ogre.state>

Needs a real install and the repo-root save state ogre.state, so CTest registers it only when OGRE_TEST_INSTALL and
OGRE_TEST_STATE are set. While a dialogue box is open on the stage map, the game hides the sprite layer for the lines
at the top of the box with a scanline IRQ (V = 136, H = 184; handler 00:9FE3 writes TM, 00:A003 restores it). The handler
has about 150 dots of work and must write TM before the PPU takes the next line's registers. An IRQ that was taken late
(the interpreter and the recompiler sample IRQ only between blocks) or a line drawn at its very first dot let the box's
stale sprite row show as black dashes on scanline 137 (row 136) for a frame now and then. The run opens the boss
dialogue (the event check's route) and takes every frame for a while: row 136 must never change after the box is open.
"""
import struct
import subprocess
import sys
import tempfile
import zlib

exe, inst, state = sys.argv[1:4]
fail = 0


def check(name, ok):
    global fail
    print("%-72s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def png_pixels(path):
    """Decode a small 8-bit RGB/RGBA PNG (the format --shot writes) into rows of tuples; None if unsupported."""
    d = open(path, "rb").read()
    if d[:8] != b"\x89PNG\r\n\x1a\n":
        return None
    pos, idat, w = 8, b"", 0
    while pos < len(d):
        n, kind = struct.unpack(">I4s", d[pos:pos + 8])
        body = d[pos + 8:pos + 8 + n]
        if kind == b"IHDR":
            w, h, depth, ctype = struct.unpack(">IIBB", body[:10])
            if depth != 8 or ctype not in (2, 6):
                return None
        elif kind == b"IDAT":
            idat += body
        pos += 12 + n
    bpp = 3 if ctype == 2 else 4
    raw = zlib.decompress(idat)
    stride = w * bpp
    rows, prev = [], bytearray(stride)
    for y in range(h):
        f = raw[y * (stride + 1)]
        line = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append([tuple(line[x * bpp:x * bpp + 3]) for x in range(w)])
        prev = line
    return rows



FIRST, LAST, ROW = 56, 118, 136
with tempfile.TemporaryDirectory() as d:
    cmd = [exe, "--data", inst, "--user", d, "--no-sram", "--no-mods", "--interp", "--headless", str(LAST + 2),
           "--load-state", state, "--auto-dismiss", "--poke16", "1:8F1C=1"]
    for f in range(FIRST, LAST + 1):
        cmd += ["--shot", "%d:%s/s%d.png" % (f, d, f)]
    subprocess.run(cmd, capture_output=True, timeout=600)
    rows = {f: png_pixels("%s/s%d.png" % (d, f))[ROW] for f in range(FIRST, LAST + 1)}
bad = [f for f in range(FIRST, LAST + 1) if rows[f] != rows[LAST]]
check("dialogue open: scanline 137 (row 136) the same in all %d frames (bad: %s)" % (LAST - FIRST + 1, bad[:8]), not bad)
sys.exit(1 if fail else 0)
