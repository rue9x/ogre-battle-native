#!/usr/bin/env python3
"""New battle sprite sheet and map sprite of a new class on screen (OGRE-69). Usage: run_class_art_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and the user's save states ogre.state and stage0-start.state in <state-dir> (not in the repo), so CTest
registers it only when OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. The mod is examples/mods/new-class-art (its gen.py
draws the PNGs). Each case runs the same frames twice, with the class's own art (sprite 50, map_sprite 52) and without the
columns (the base class's art), writes screenshots and compares them pixel by pixel:

 1. battle (ogre.state, first battle): fighter slot 1 is class 126. The picture differs where that unit stands. With the mod
    installed but no unit of the class, the picture is the same as without any mod (the other classes keep their art).
 2. map (stage0-start.state, stage 0): the Lord's unit slot is class 126 (base 1). The picture differs around the Lord only
    (one 16x16 sprite); without a unit of the class it is the same as without any mod.
"""
import os, shutil, struct, subprocess, sys, tempfile, zlib

exe, inst, sdir = sys.argv[1:4]
here = os.path.dirname(os.path.abspath(__file__))
art = os.path.join(here, "..", "examples", "mods", "new-class-art")
fail = 0
tmp = tempfile.mkdtemp()


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def read_png(path):
    """RGB(A) 8-bit PNG -> (w, h, list of rows of pixel tuples)."""
    d = open(path, "rb").read()
    pos, idat = 8, b""
    while pos < len(d):
        n = struct.unpack(">I", d[pos:pos + 4])[0]
        t = d[pos + 4:pos + 8]
        if t == b"IHDR":
            w, h, _, ct = struct.unpack(">IIBB", d[pos + 8:pos + 18])
        if t == b"IDAT":
            idat += d[pos + 8:pos + 8 + n]
        pos += 12 + n
    raw, bpp = zlib.decompress(idat), {2: 3, 6: 4}[ct]
    stride, rows, prev, p = w * bpp, [], bytearray(w * bpp), 0
    for _ in range(h):
        f, line = raw[p], bytearray(raw[p + 1:p + 1 + w * bpp])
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
    return w, h, [[tuple(r[x * bpp:x * bpp + 3]) for x in range(w)] for r in rows]


def differs(a, b, x0, y0, x1, y1):
    """Do the pictures differ in the rectangle (inclusive)?"""
    return any(a[2][y][x] != b[2][y][x] for y in range(y0, y1 + 1) for x in range(x0, x1 + 1))


def diff_box(a, b):
    """Bounding box (x0, y0, x1, y1) of the differing pixels of two pictures, or None."""
    _, h, pa = a
    _, _, pb = b
    xs, ys = [], []
    for y in range(h):
        for x, (p, q) in enumerate(zip(pa[y], pb[y])):
            if p != q:
                xs.append(x)
                ys.append(y)
    return (min(xs), min(ys), max(xs), max(ys)) if xs else None


def make_mod(root, own):
    os.makedirs(os.path.join(root, "mods"))
    os.symlink(os.path.join(inst, "data"), os.path.join(root, "data"))
    if own is None:   # no mod at all
        return
    os.makedirs(os.path.join(root, "mods", "art"))
    dst = os.path.join(root, "mods", "art")
    for f in ("mod.ini", "classes.tsv"):
        shutil.copy(os.path.join(art, f), dst)
    # the example's [events] (it replaces the stage 0 boss-meeting script to show the bust, see run_bust_check.py) is left out:
    # the original script does more than the example's, and these screens must be those of the unchanged game
    ini = open(os.path.join(dst, "mod.ini")).read().replace("[events]\nfile = events.txt\n", "")
    open(os.path.join(dst, "mod.ini"), "w").write(ini)
    subprocess.run([sys.executable, "-I", os.path.join(art, "gen.py"), dst], check=True)
    if not own:   # same class without its own art: drop the sprite and map_sprite columns
        rows = [l.rstrip("\n").split("\t") for l in open(os.path.join(dst, "classes.tsv")) if not l.startswith("#")]
        keep = [i for i, c in enumerate(rows[0]) if c not in ("sprite", "map_sprite")]
        open(os.path.join(dst, "classes.tsv"), "w").write("\n".join("\t".join(r[i] for i in keep) for r in rows) + "\n")


def run(name, own, state, frames, shot, pokes, script=None, auto=False):
    root = os.path.join(tmp, name)
    make_mod(root, own)
    png = os.path.join(root, "s.png")
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", str(frames),
         "--shot", "%d:%s" % (shot, png)] + pokes
    if state:
        a += ["--load-state", os.path.join(sdir, state)]
    if auto:
        a.append("--auto-dismiss")
    if script:
        a += ["--script", script]
    r = subprocess.run(a, capture_output=True, text=True, timeout=600)
    if own is not None and "applied" not in r.stderr + r.stdout:
        print(r.stdout, r.stderr)
    return read_png(png)


# 1. battle: slot 1 (a Fighter) becomes class 126 (base 1)
p_player = ["--poke16", "1:7BA=%d" % (0x4E + (126 << 8)), "--poke16", "1:85A=%d" % (0x4E + (1 << 8))]
b0 = run("b0", False, "ogre.state", 2500, 1500, p_player, auto=True)
b1 = run("b1", True, "ogre.state", 2500, 1500, p_player, auto=True)
# the new unit stands at about x 205..235, y 120..170 (the figure is blue in the run with the art); the enemy Wizard at x 50..90,
# y 55..100 and the two Fighters at x 120..200 keep their art
check(differs(b0, b1, 205, 120, 235, 170), "battle: the own sprite sheet changes the picture of the new unit")
# the mod's sheet and sprite are only loaded for a unit of the class: without such a unit the picture is the unchanged game's
n0 = run("n0", None, "ogre.state", 2500, 1500, [], auto=True)
n1 = run("n1", True, "ogre.state", 2500, 1500, [], auto=True)
check(not differs(n0, n1, 0, 0, 255, 223), "battle: the original classes keep their art with the mod installed")

# 2. map: a script enters stage 0; the Lord's slot (0) becomes class 126
scr = os.path.join(tmp, "a.scr")
open(scr, "w").write("20 22 A\n" + "".join("%d %d A\n" % (f, f + 2) for f in range(80, 2000, 40)))
p_lord = ["--poke16", "1:7BA=%d" % (126 + (11 << 8)), "--poke16", "1:85A=%d" % (1 + (11 << 8))]
m0 = run("m0", False, "stage0-start.state", 700, 695, p_lord, scr)
m1 = run("m1", True, "stage0-start.state", 700, 695, p_lord, scr)
box = diff_box(m0, m1)
check(box is not None and box[2] - box[0] <= 20 and box[3] - box[1] <= 20,
      "map: the own map sprite changes only the Lord's 16x16 sprite (box %s)" % (box,))
n0 = run("mn0", None, "stage0-start.state", 700, 695, [], scr)
n1 = run("mn1", True, "stage0-start.state", 700, 695, [], scr)
check(not differs(n0, n1, 0, 0, 255, 223), "map: the original classes keep their art with the mod installed")

# 3. status screen and unit list (OGRE-70, the points left open in OGRE-69): a new game from a cold boot (START, then A every 30
# frames) reaches the organise screen at about frame 9300 with the unit of slot 0 forced to class 126 (--force-class). The
# status screen shows its map sprite at the top left (x 120..140, y 28..52) and the formation box on the left lists it too
# (x 15..95, y 35..95); only those two places change with the own art, the text and everything else is the same.
nw = os.path.join(tmp, "nw.scr")
open(nw, "w").write("1200 1203 START\n" + "".join("%d %d A\n" % (f, f + 2) for f in range(1240, 9400, 30)))
l0 = run("l0", False, None, 9400, 9300, ["--force-class", "0=126"], nw)
l1 = run("l1", True, None, 9400, 9300, ["--force-class", "0=126"], nw)
check(differs(l0, l1, 118, 26, 140, 54), "status screen: the new class's own map sprite is drawn (instead of the base class's)")
check(differs(l0, l1, 15, 35, 95, 95), "unit list: the own map sprite is drawn in the formation box")
check(not differs(l0, l1, 150, 20, 255, 223), "status screen: nothing else changes (name, stats and text are the same)")
sys.exit(1 if fail else 0)
