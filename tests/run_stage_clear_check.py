#!/usr/bin/env python3
"""Stages 0 and 1 cleared with the mouse only (OGRE-66, OGRE-148, OGRE-149). Usage: run_stage_clear_check.py <ogre-exe> <install-dir>

Needs a real install (never the ROM); CTest registers it only when OGRE_TEST_INSTALL is set. Plays the new game from a
cold boot with tools/stage_route.py: only --click events (no --script pad input, no --auto-dismiss), through the title,
name entry, tarot questions and card, the world map, stage 0 to its clear, DATA SAVE, stage 1 (unit deployment, marches,
battles, boss) to its clear, DATA SAVE and the stage-2 selection. Checks:
  * every checkpoint routine of the route is reached (town scripts, boss meetings, battle rounds, two stage clears
    05:A4D5) and both stage-clear screens are on screenshots (bright text);
  * the stage-1 unit window is on a screenshot;
  * at the end of the run the stage number $15FC is 2 and the clear flags $1723 (stage 0) and $1724 (stage 1) are set;
  * the command line carries clicks only (no --script, --auto-dismiss, --poke16 or --hold16).
About 6 minutes interpreted.
"""
import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib

exe, inst = sys.argv[1:3]
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import stage_route

fail = 0


def check(name, ok):
    global fail
    print("%-62s %s" % (name, "ok" if ok else "FAIL"))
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


with tempfile.TemporaryDirectory() as out:
    clears = ["clear%d.png" % i for i in range(len(stage_route.CLEAR_FRAMES))]
    window, dump = "window.png", os.path.join(out, "wram.bin")
    err = stage_route.run(exe, inst, out, extra=["--dump-wram", dump],
                          shots=[(f + 700, n) for f, n in zip(stage_route.CLEAR_FRAMES, clears)]
                          + [(stage_route.WINDOW_FRAME, window)])
    for what, addr, need in stage_route.CHECKPOINTS:
        n = len(re.findall(r"call %s frame" % re.escape(addr), err))
        check("%s (%s): %d, need %d" % (what, addr, n, need), n >= need)
    for stage, name in enumerate(clears):
        path = os.path.join(out, name)
        rows = png_pixels(path) if os.path.exists(path) else None
        check("stage-%d clear screenshot was written" % stage, rows is not None)
        if rows:
            # "YOU COMPLETED THIS MAP." / "BONUS MONEY": orange-yellow text (red and green high, blue low) on a dark map
            text = sum(1 for row in rows for (r, g, b) in row if r > 200 and g > 140 and b < 90)
            check("stage-%d clear screen shows the Congratulations text (%d orange pixels)" % (stage, text), text > 150)
    wram = open(dump, "rb").read() if os.path.exists(dump) else b""
    check("stage 2 is being played ($15FC = 2) after stages 0 and 1 were cleared ($1723, $1724)",
          len(wram) > 0x1724 and wram[0x15FC] == 2 and wram[0x1723] == 1 and wram[0x1724] == 1)
    path = os.path.join(out, window)
    rows = png_pixels(path) if os.path.exists(path) else None
    check("stage-1 screenshot was written", rows is not None)
    if rows:
        # the unit window's panel is a flat dark blue, a colour the map itself does not use
        panel = sum(row.count((41, 66, 165)) for row in rows)
        check("stage-1 map shows the unit window (%d panel pixels)" % panel, panel > 1500)
    cmd = stage_route.command(exe, inst, out)
    check("only --click input: no --script, no --auto-dismiss, no --poke", not any(
        a in cmd for a in ("--script", "--auto-dismiss", "--poke16", "--hold16")))
    check("every click fits the --click limit (4096)", cmd.count("--click") <= 4096)
sys.exit(1 if fail else 0)
