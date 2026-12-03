#!/usr/bin/env python3
"""Optional HD font (OGRE-123). Usage: run_hd_font_check.py <ogre-exe> <install-dir>

Needs a real install (never the ROM); CTest registers it only when OGRE_TEST_INSTALL is set. A new game is
started to the unit info window of the army screen (about 20 s interpreted; its text is system font tiles),
the state is saved, and then from that state:

  off     the per-frame state hashes are the same with and without --hd-font, and --no-hd-font overrides
          hd_font = 1 in <user>/ogre.ini
  size    the --hd-font screenshot is (256 * scale) x (224 * scale); without the option it is 256 x 224
  look    the original text (white digits "00000000" under the unit icon) is the same pixels as the original
          screenshot at the cells it does not draw over; the HD digits cover the same area as the original ones
          (each edge of the ink bounding box within 1.5 game pixels of the original one), and the HD picture has smooth
          (not only two-colour) edges there
  punct   punctuation of the same window ('/' of "99/ 99", ':' of "MOVE:" and of ": OK", OGRE-125): each cell shows HD ink
          (smooth edges) within 1.5 game pixels of the original ink on every edge
  ini     hd_font = 1 in <user>/ogre.ini turns it on
"""
import os
import struct
import subprocess
import sys
import tempfile
import zlib

exe, inst = sys.argv[1:3]
fail = 0
SCALE = 4


def check(name, ok):
    global fail
    print("%-70s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def run(args, user):
    r = subprocess.run([exe, "--data", inst, "--user", user, "--no-sram"] + args, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stderr[-500:])
    return r


def read_png(path):
    """8-bit PNG (indexed, RGB or RGBA) -> (w, h, rows of (r, g, b) tuples)."""
    d = open(path, "rb").read()
    pos, idat, pal = 8, b"", []
    while pos < len(d):
        n = struct.unpack(">I", d[pos:pos + 4])[0]
        t = d[pos + 4:pos + 8]
        if t == b"IHDR":
            w, h, _, ct = struct.unpack(">IIBB", d[pos + 8:pos + 18])
        if t == b"PLTE":
            pal = [tuple(d[pos + 8 + i:pos + 11 + i]) for i in range(0, n, 3)]
        if t == b"IDAT":
            idat += d[pos + 8:pos + 8 + n]
        pos += 12 + n
    raw, bpp = zlib.decompress(idat), {2: 3, 3: 1, 6: 4}[ct]
    stride, rows, prev, p = w * bpp, [], bytearray(w * bpp), 0
    for _ in range(h):
        f, line = raw[p], bytearray(raw[p + 1:p + 1 + stride])
        p += 1 + stride
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + (a + b) // 2) & 255
            elif f == 4:
                pp = a + b - c
                pa, pb, pc = abs(pp - a), abs(pp - b), abs(pp - c)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else (b if pb <= pc else c))) & 255
        rows.append(bytes(line))
        prev = line
    if ct == 3:
        return w, h, [[pal[v] for v in r] for r in rows]
    return w, h, [[tuple(r[x * bpp:x * bpp + 3]) for x in range(w)] for r in rows]


def bbox(rows, scale, x0, y0, x1, y1, pred):
    """Bounding box (edges in game pixels, float) of the pixels in the game rectangle that satisfy pred."""
    xs, ys = [], []
    for y in range(y0 * scale, y1 * scale):
        for x in range(x0 * scale, x1 * scale):
            if pred(rows[y][x]):
                xs.append(x)
                ys.append(y)
    return (min(xs) / scale, min(ys) / scale, (max(xs) + 1) / scale, (max(ys) + 1) / scale) if xs else None


tmp = tempfile.mkdtemp()
user = os.path.join(tmp, "user")
os.makedirs(user)
script = os.path.join(tmp, "route.txt")
with open(script, "w") as f:
    f.write("1200 1205 START\n")
    for fr in range(1400, 9400, 30):
        f.write("%d %d A\n" % (fr, fr + 5))
state = os.path.join(tmp, "info.state")
run(["--headless", "9396", "--script", script, "--save-state", "9390:" + state], user)
check("unit info window state saved", os.path.exists(state))
if not os.path.exists(state):
    sys.exit(1)

base = ["--headless", "12", "--load-state", state, "--hash"]
plain = run(base + ["--shot", "6:" + os.path.join(tmp, "plain.png")], user)
hd = run(base + ["--hd-font", "--scale", str(SCALE), "--shot", "6:" + os.path.join(tmp, "hd.png")], user)
hashes = lambda r: [l for l in r.stdout.splitlines() if l.strip()]
check("state hashes of 12 frames are the same with --hd-font", len(hashes(plain)) >= 12 and hashes(plain) == hashes(hd))

pw, ph, prow = read_png(os.path.join(tmp, "plain.png"))
hw, hh, hrow = read_png(os.path.join(tmp, "hd.png"))
check("without the option the screenshot is 256x224", (pw, ph) == (256, 224))
check("with --hd-font --scale %d the screenshot is %dx%d" % (SCALE, 256 * SCALE, 224 * SCALE),
      (hw, hh) == (256 * SCALE, 224 * SCALE))

# the original picture, scaled by repetition, differs from the HD one only where the text is
white = lambda p: p[0] > 200 and p[1] > 200 and p[2] > 200
region = (152, 30, 218, 44)            # "00000000" next to the unit icon
ob = bbox(prow, 1, *region, white)
hb = bbox(hrow, SCALE, *region, white)
check("original text found", ob is not None)
check("HD text found", hb is not None)
if ob and hb:
    near = all(abs(a - b) <= 1.5 for a, b in zip(ob, hb))   # every edge within 1.5 game pixels (the HD glyph is narrower than its cell)
    check("HD text lies where the original text is: HD %s, original %s" % (hb, ob), near)
grays = set()
for y in range(region[1] * SCALE, region[3] * SCALE):
    for x in range(region[0] * SCALE, region[2] * SCALE):
        grays.add(hrow[y][x])
check("HD edges are smooth (many colours in the text area)", len(grays) > 8)
same = 0
tot = 0
for y in range(0, 224 * SCALE, 3):
    for x in range(0, 256 * SCALE, 3):
        tot += 1
        same += hrow[y][x] == prow[y // SCALE][x // SCALE]
check("the rest of the picture is the original (>= 90%% of sampled pixels equal, %d%%)" % (100 * same // tot), same * 10 >= tot * 9)

# punctuation (OGRE-125): cells whose ink differs from the cell's corner pixel colour
def cell_ink(rows, scale, x0, y0):
    bg = rows[y0 * scale][x0 * scale]
    return bbox(rows, scale, x0, y0, x0 + 8, y0 + 8, lambda p: p != bg)

for name, cx, cy in (("/", 200, 64), (":", 192, 208), (":", 128, 144)):
    ob = cell_ink(prow, 1, cx, cy)
    hb = cell_ink(hrow, SCALE, cx, cy)
    check("punctuation '%s' at (%d,%d): original and HD ink found" % (name, cx, cy), ob is not None and hb is not None)
    if ob and hb:
        check("  HD '%s' lies where the original is: HD %s, original %s" % (name, hb, ob),
              all(abs(a - b) <= 1.5 for a, b in zip(ob, hb)))
        cols = set(hrow[y][x] for y in range(cy * SCALE, (cy + 8) * SCALE) for x in range(cx * SCALE, (cx + 8) * SCALE))
        check("  HD '%s' has smooth edges (%d colours)" % (name, len(cols)), len(cols) > 4)

# settings file
with open(os.path.join(user, "ogre.ini"), "w") as f:
    f.write("hd_font = 1\n")
run(base + ["--scale", str(SCALE), "--shot", "6:" + os.path.join(tmp, "ini.png")], user)
iw, ih, _ = read_png(os.path.join(tmp, "ini.png"))
check("hd_font = 1 in <user>/ogre.ini turns it on", (iw, ih) == (256 * SCALE, 224 * SCALE))
run(base + ["--no-hd-font", "--scale", str(SCALE), "--shot", "6:" + os.path.join(tmp, "ini2.png")], user)
iw, ih, _ = read_png(os.path.join(tmp, "ini2.png"))
check("--no-hd-font overrides the settings file", (iw, ih) == (256, 224))

sys.exit(1 if fail else 0)
