#!/usr/bin/env python3
"""Portrait bust added by a mod on screen (OGRE-70). Usage: run_bust_check.py <ogre-exe> <install-dir> <state-dir> [recompiled-ogre-exe]

Needs a real install and the user's save state ogre.state in <state-dir> (not in the repo), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. The mod is examples/mods/new-class-art (its gen.py draws the PNGs); its
[bust] section adds bust 80 (picture 50 in the scripts). The only reader of a bust id in the game is the picture opcodes of
the event scripts (05:BB24; see docs/GRAPHICS.md 3.10): the dialogue, recruit and town scenes all show their busts that way.

ogre.state is stage 0 just before the first battle; with event flag 214 set (poke) the boss-meeting script S88E4 runs, which
the mod replaces by a script that shows the picture and a line of text. Cases:

 1. the new bust is on screen in each of the four slots, pixel for pixel the PNG with the game's palette (the game mirrors
    the left, centre and right slots, not the framed one)
 2. original pictures are the same with and without the bust in the mod (same script, same frame)
 3. --check-mods lists the bust; an unknown bust id and a PNG of the wrong size are errors that name mod.ini and the line
 4. with a recompiled build (optional 4th argument) the per-frame hashes equal those of --interp
"""
import os, shutil, struct, subprocess, sys, tempfile, zlib

exe, inst, sdir = sys.argv[1:4]
recomp = sys.argv[4] if len(sys.argv) > 4 and sys.argv[4] else None
here = os.path.dirname(os.path.abspath(__file__))
art = os.path.join(here, "..", "examples", "mods", "new-class-art")
fail = 0
tmp = tempfile.mkdtemp()


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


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


def make_mod(root, script, bust=True, extra_ini=""):
    """A mod dir: the example's class and art, the events file `script` (the body of S88E4), the [bust] section when asked."""
    os.makedirs(os.path.join(root, "mods"))
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(root, "data"))
    dst = os.path.join(root, "mods", "art")
    os.makedirs(dst)
    shutil.copy(os.path.join(art, "classes.tsv"), dst)
    subprocess.run([sys.executable, "-I", os.path.join(art, "gen.py"), dst], check=True)
    ini = open(os.path.join(art, "mod.ini")).read()
    if not bust:
        ini = ini.replace("[bust]\nid = 80\nfile = bust.png\n", "")
    open(os.path.join(dst, "mod.ini"), "w").write(ini + extra_ini)
    open(os.path.join(dst, "events.txt"), "w").write("script S88E4\n    if_not_flag 214 done\n" + script + "done:\n    end\n")
    return dst


def game(root, frames, shot=None, extra=()):
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", str(frames),
         "--load-state", os.path.join(sdir, "ogre.state"), "--auto-dismiss", "--poke16", "1:8F1C=1"] + list(extra)
    png = os.path.join(root, "s.png")
    if shot is not None:
        a += ["--shot", "%d:%s" % (shot, png)]
    r = subprocess.run(a, capture_output=True, text=True, timeout=600)
    return r, (read_png(png) if shot is not None else None)


def close(p, q, tol=10):
    return all(abs(a - b) <= tol for a, b in zip(p, q))


def match(shot, bust, ox, oy, mirrored):
    """Fraction of the bust's pixels (not the backdrop colour 0) that are on screen at (ox, oy), mirrored or not."""
    _, _, rows = shot
    _, _, b = bust
    bg = b[0][0]
    tot = ok = 0
    for y in range(64):
        for x in range(64):
            v = b[y][63 - x if mirrored else x]
            if v != bg:
                tot += 1
                ok += close(rows[oy + y][ox + x], v)
    return ok / tot


# 1. the new bust in each slot (centre y 64, left x 32, centre x 96, right x 160; framed is drawn 16 px higher, not mirrored)
root = os.path.join(tmp, "b0")
dst = make_mod(root, "    show_picture 50\n    say 5\n")
bust = read_png(os.path.join(dst, "bust.png"))
for op, ox, oy, mir in (("show_picture_left", 32, 64, True), ("show_picture", 96, 64, True), ("show_picture_right", 160, 64, True),
                        ("show_picture_framed", 96, 48, False)):
    root = os.path.join(tmp, op)
    make_mod(root, "    %s 50\n    say 5\n" % op)
    r, shot = game(root, 100, 90)
    m = match(shot, bust, ox, oy, mir)
    check(m > 0.98, "%s: the new bust is on screen at (%d,%d) with its own palette (%.0f%% of its pixels)" % (op, ox, oy, 100 * m))

# 2. original pictures unchanged with the bust installed
for pic in ("2F", "10", "05"):
    shots = []
    for with_bust in (True, False):
        root = os.path.join(tmp, "o%s%d" % (pic, with_bust))
        make_mod(root, "    show_picture %s\n    say 5\n" % pic, bust=with_bust)
        r, shot = game(root, 100, 90)
        shots.append(shot)
    check(shots[0][2] == shots[1][2], "original picture %s is the same with and without the new bust in the mod" % pic)
# and the same bust shown first, then an original one (the palette row of the original must not be touched)
shots = []
for with_bust in (True, False):
    root = os.path.join(tmp, "seq%d" % with_bust)
    make_mod(root, "    show_picture_left %s\n    show_picture_right 2F\n    say 5\n" % ("50" if with_bust else "2F"), bust=True)
    r, shot = game(root, 140, 130)
    shots.append(shot)
check(match(shots[0], bust, 32, 64, True) > 0.98, "bust 80 in the left slot while an original picture is shown right")
rows0, rows1 = shots[0][2], shots[1][2]
check(all(rows0[y][x] == rows1[y][x] for y in range(64, 130) for x in range(160, 224)),
      "the original picture beside it has the same pixels as in the run without the bust")

# 3. --check-mods lists the bust; errors name mod.ini and the line
root = os.path.join(tmp, "cm")
make_mod(root, "    say 5\n")
r = subprocess.run([exe, "--data", root, "--check-mods"], capture_output=True, text=True)
check(r.returncode == 0 and "bust: 1 item: bust 80" in r.stdout + r.stderr, "--check-mods lists bust 80")
for name, ini, want in (("id", "\n[bust]\nid = 200\nfile = bust.png\n", "mod.ini:"),
                        ("low", "\n[bust]\nid = 30\nfile = bust.png\n", "unknown bust id 30"),
                        ("size", "\n[bust]\nid = 81\nfile = sheet.png\n", "image is 128x64, a portrait bust is 64x64")):
    root = os.path.join(tmp, "e" + name)
    make_mod(root, "    say 5\n", extra_ini=ini)
    r = subprocess.run([exe, "--data", root, "--check-mods"], capture_output=True, text=True)
    out = r.stdout + r.stderr
    lines = open(os.path.join(root, "mods", "art", "mod.ini")).read().split("\n")
    line = len(lines) - lines[::-1].index("[bust]")   # the line of the last [bust] section, the one the test appended
    msg = [l for l in out.split("\n") if l.startswith("error:")]
    check(r.returncode != 0 and want in out and "mod.ini:%d" % line in out, "error for the [bust] section (%s): %s" % (name, msg[0][:150] if msg else out))

# 4. recompiled == interpreter
if recomp:
    root = os.path.join(tmp, "h")
    make_mod(root, "    show_picture 50\n    say 5\n")
    logs = []
    for e, flag in ((exe, "--interp"), (recomp, None), (recomp, "--interp")):
        a = [e, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", "600", "--load-state",
             os.path.join(sdir, "ogre.state"), "--auto-dismiss", "--poke16", "1:8F1C=1", "--hash"] + ([flag] if flag else [])
        logs.append(subprocess.run(a, capture_output=True, text=True, timeout=900).stdout)
    check(logs[0].count("\n") >= 600 and logs[0] == logs[1] == logs[2], "recompiled and --interp hashes are identical with the bust (600 frames)")
else:
    print("skipped: recompiled build not given")

shutil.rmtree(tmp, ignore_errors=True)
sys.exit(1 if fail else 0)
