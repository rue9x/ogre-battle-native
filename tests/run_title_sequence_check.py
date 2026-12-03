#!/usr/bin/env python3
"""Title sequence and attract screens by mouse only (OGRE-117, src/game/title_screen.c).
Usage: run_title_sequence_check.py <ogre-exe> <install-dir>

Needs a real install (never the ROM); CTest registers it only when OGRE_TEST_INSTALL is set. From a cold boot, with
--click events only (no --script, no --poke16), a click ends each screen the way a pressed button does:
  * publisher text (bank 10, fixed 300 frame hold, no button in the game): the click ends the hold;
  * copyright text (07:8166) and logo scenes (05:B17F): the click takes the exit of a pressed button (05:AD4F);
  * the title menu is reached (red "New Game" / "Continue" text) long before the screens end by themselves
    (without clicks 05:AD4F is not reached in 3000 frames);
  * the story scroll the title starts when idle (07:E0E9): a click returns to the title;
  * a click on "New Game" confirms it (05:B296 with X = 0) and leaves the title.
Clicks outside the title words do nothing on the title itself.
"""
import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib

exe, inst = sys.argv[1:3]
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


def red_text(path):
    """Count red pixels in the title menu band (y 118..136): the words New Game / Continue."""
    rows = png_pixels(path)
    return sum(1 for y in range(118, 137) for (r, g, b) in rows[y] if r > 150 and g < 100 and b < 100)


def run(frames, clicks, shots, trace=()):
    with tempfile.TemporaryDirectory() as d:
        os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(d, "data"))
        cmd = [exe, "--data", d, "--user", os.path.join(d, "u"), "--no-sram", "--no-mods", "--interp",
               "--headless", str(frames)]
        for c in clicks:
            cmd += ["--click", c]
        for f in shots:
            cmd += ["--shot", "%d:%s" % (f, os.path.join(d, "s%d.png" % f))]
        for t in trace:
            cmd += ["--trace-call", t]
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
        return p.stderr + p.stdout, {f: red_text(os.path.join(d, "s%d.png" % f)) for f in shots}


intro = ["%d:128,100" % f for f in range(130, 800, 25)]  # off the title words

# without any click the intro screens are still running at frame 600
out, _ = run(600, [], [], ["05:AD4F"])
check("no click: the logo scenes are not skipped by frame 600", "call 05:AD4F" not in out)

# clicks only: the title is reached, an off-word click does nothing, New Game starts the game
out, red = run(2400, intro + ["1000:128,100", "1100:90,127", "1130:90,127"], [900, 1090, 2300],
               ["05:AD4F", "05:B296"])
m = re.search(r"call 05:AD4F frame (\d+)", out)
check("clicks skip the intro: title setup 05:AD4F by frame 600", bool(m) and int(m.group(1)) < 600)
check("title menu on screen (red words) at frame 900", red[900] > 40)
m = re.search(r"call 05:B296 frame (\d+) A=\w+ X=0000", out)
check("click on New Game confirms it (05:B296, X = 0), the click away from the words did not", bool(m) and int(m.group(1)) >= 1100)
check("the title is gone after the new game starts", red[2300] < 10)

# story scroll after idle on the title, skipped by a click: find the first frame it is on screen, then click there
probe = list(range(1500, 5001, 100))
_, red = run(5010, intro, probe)
story = next((f for f in probe if red[f] < 10), None)
check("idle title starts the story scroll (no title words on screen)", story is not None)
if story is not None:
    _, red = run(story + 520, intro + ["%d:128,100" % (story + 200)], [story + 190, story + 500])
    check("the story scroll is still running before the click", red[story + 190] < 10)
    check("a click during the story scroll returns to the title", red[story + 500] > 40)
sys.exit(1 if fail else 0)
