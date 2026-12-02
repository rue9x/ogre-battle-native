#!/usr/bin/env python3
"""terrain_speed names and movement types, in game (OGRE-98). Usage: run_terrain_speed_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and the user's save state ogre.state in <state-dir> (not in the repo), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. The speed lookup 00:D4BD takes the movement type in A (kept at $04), X / Y =
pixel position, shifts both right by 4 and goes on at 00:D4CB: terrain = the byte `00:D32F` returns (X, Y in quarter-tile
units), speed = the u16 at 07:D661 + 40 * type + 2 * terrain. `--call` enters with 8-bit A, which cuts the shifted position,
so the check pokes the type into $04 and calls 00:D4CB with the quarter position itself. On the loaded stage:
 1. no mod: for cells of at least three terrain values and the movement types 0, 2, 3, 5, 7, 8, 9 the speed equals the
    installed terrain_speed table entry.
 2. a mod that edits one cell of the table by names (row `human`, column `plains`) and a mod that gives the same edit by numbers
    (row 3, column t3) read the new speed in game and have identical per-frame hashes; no mod reads the original entry.
"""
import os, re, subprocess, sys, tempfile, csv

exe, inst, sdir = sys.argv[1:4]
fail = 0
tmp = tempfile.mkdtemp()
n = 0
TYPES = [0, 2, 3, 5, 7, 8, 9]


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def run(extra, frames=303, mod=None):
    global n
    n += 1
    root = os.path.join(tmp, "c%d" % n)
    os.makedirs(os.path.join(root, "mods", "m"))
    os.symlink(os.path.join(inst, "data"), os.path.join(root, "data"))
    if mod:
        open(os.path.join(root, "mods", "m", "mod.ini"), "w").write("[mod]\nname = m\npriority = 10\n[table]\nfile = s.tsv\nschema = terrain_speed\n")
        open(os.path.join(root, "mods", "m", "s.tsv"), "w").write(mod)
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", str(frames), "--load-state",
         os.path.join(sdir, "ogre.state")]
    r = subprocess.run(a + extra, capture_output=True, text=True, timeout=600)
    return r


def rets(r):
    out = []
    for l in r.stderr.splitlines() + r.stdout.splitlines():
        if l.startswith("call-ret"):
            out.append(int(l.split("A=")[1][:4], 16))
    return out


def cell_calls(x, y):
    """terrain at cell (x, y), then the speed of every type there."""
    c = ["--call", "300:00:D32F:0:%X:%X" % (x, y)]
    for i, t in enumerate(TYPES):
        c += ["--poke16", "%d:4=%d" % (301 + i, t), "--call", "%d:00:D4CB:0:%X:%X" % (301 + i, x, y)]
    return c


table = {}
with open(os.path.join(inst, "data", "base", "tables", "terrain_speed.tsv")) as f:
    for row in csv.DictReader(f, delimiter="\t"):
        table[int(row["id"])] = [int(row["t%d" % k]) for k in range(20)]

# scan the map 8 cells per run for the terrain values, then read the speeds at one cell of each value
cells = [(x, y) for y in range(1, 256, 9) for x in range(1, 256, 9)]
first = {}
for i in range(0, len(cells), 8):
    chunk = cells[i:i + 8]
    c = []
    for k, (x, y) in enumerate(chunk):
        c += ["--call", "%d:00:D32F:0:%X:%X" % (300 + k, x, y)]
    v = rets(run(c, frames=310))
    for (x, y), a in zip(chunk, v):
        if a & 0xFF < 20 and not (a >> 8) and (a & 0xFF) not in first:
            first[a & 0xFF] = (x, y)
    if len(first) >= 4:
        break
seen = {}
for t, (x, y) in sorted(first.items())[:4]:
    seen[t] = (x, y, rets(run(cell_calls(x, y), frames=310))[1:])
check(len(seen) >= 3, "found cells of %d terrain values: %s" % (len(seen), sorted(seen)))
for t, (x, y, sp) in sorted(seen.items()):
    want = [table[ty + 1][t] for ty in TYPES]
    check(sp == want, "terrain %d at cell %d,%d: types %s read %s, table %s" % (t, x, y, TYPES, sp, want))

# names and numbers give the same image and the same speed in game
if seen:
    t = 3 if 3 in seen else sorted(seen)[0]
    x, y, _ = seen[t]
    names = ["light_water", "dark_water", "shoals", "plains", "snowfield", "forest", "snowy_forest", "ruins", "marsh", "mountain",
             "mountain_base", "snowy_mountain", "volcano", "cliff", "desert", "road", "snowy_road", "sky", "wall", "town"]
    calls = ["--poke16", "300:4=2", "--call", "300:00:D4CB:0:%X:%X" % (x, y), "--hash"]
    rn = run(calls, mod="id\t%s\nhuman\t700\n" % names[t])
    rd = run(calls, mod="id\tt%d\n3\t700\n" % t)
    r0 = run(calls)
    check(rets(rn) == [700] and rets(rd) == [700], "names and numbers read speed %s / %s in game (terrain %d)" % (rets(rn), rets(rd), t))
    def hashes(r):
        return [l for l in (r.stdout + r.stderr).splitlines() if re.match(r"\d+ [0-9A-F]{8} pc=", l)]
    hn, hd, h0 = hashes(rn), hashes(rd), hashes(r0)
    check(bool(hn) and hn == hd, "names and numbers give identical per-frame hashes (%d lines)" % len(hn))
    check(rets(r0) == [table[3][t]] and table[3][t] != 700, "no mod reads the table entry %s" % rets(r0))

print("terrain_speed check: %s" % ("FAIL" if fail else "ok"))
sys.exit(1 if fail else 0)
