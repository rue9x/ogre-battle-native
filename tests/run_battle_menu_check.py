#!/usr/bin/env python3
"""Right click opens the battle command bar during a fight (OGRE-118, docs/UI.md).
Usage: run_battle_menu_check.py <ogre-exe> <install-dir> <ogre.state>

Needs a real install and the repo-root save state (the user's own files), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. The state starts a stage-0 fight; with --auto-dismiss the fight
runs on its own and the game waits for A for a while (03:86F4). A on the pad sets the request $0420 = 2; the
mouse writes the same request (src/game/battle_menu.c). Every mouse run is compared with the same run on the
pad, frame by frame (--hash), leaving out the frames in which the input itself is visible (the pad registers).
  1. no input: no bar at frame 960
  2. A / right click at 850: same screenshot (bar open) and the same frame hashes
  3. then A on the first icon / left click on it: same screenshot (the Tarot card list) and hashes
"""
import hashlib
import os
import subprocess
import sys
import tempfile
import zlib

exe, inst, state = sys.argv[1:4]
fail = 0
FRAMES = 1300


def check(name, ok):
    global fail
    print("%-70s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def pixels(path):
    d = open(path, "rb").read()
    pos, idat = 8, b""
    while pos < len(d):
        n = int.from_bytes(d[pos:pos + 4], "big")
        if d[pos + 4:pos + 8] == b"IDAT":
            idat += d[pos + 8:pos + 8 + n]
        pos += 12 + n
    return hashlib.md5(zlib.decompress(idat)).hexdigest()


def run(tmp, tag, script=(), clicks=()):
    cmd = [exe, "--data", inst, "--user", os.path.join(tmp, "u"), "--no-sram", "--no-mods", "--headless", str(FRAMES),
           "--load-state", state, "--auto-dismiss", "--hash"]
    if script:
        path = os.path.join(tmp, tag + ".scr")
        with open(path, "w") as f:
            f.write("".join("%d %d %s\n" % (t, t + 3, b) for t, b in script))
        cmd += ["--script", path]
    for t, xy in clicks:
        cmd += ["--click", "%d:%s" % (t, xy)]
    shots = {960: tag + "_960.png", 1100: tag + "_1100.png"}
    for f, n in shots.items():
        cmd += ["--shot", "%d:%s" % (f, os.path.join(tmp, n))]
    err = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    err = err.stdout + err.stderr
    hashes = {}
    for line in err.splitlines():
        p = line.split()
        if len(p) > 2 and p[0].isdigit() and p[2].startswith("pc="):
            hashes[int(p[0])] = p[1]
    return {f: pixels(os.path.join(tmp, n)) for f, n in shots.items()}, hashes


def same_hashes(a, b, skip):
    bad = [f for f in range(100, FRAMES) if not any(s <= f < s + 8 for s in skip) and a.get(f) != b.get(f)]
    return not bad and len(a) > FRAMES - 10


with tempfile.TemporaryDirectory() as tmp:
    none, _ = run(tmp, "none")
    pad, ph = run(tmp, "pad", script=[(850, "A"), (1000, "A")])
    mouse, mh = run(tmp, "mouse", clicks=[(850, "128,100,r"), (1000, "105,119")])
    check("no input: no command bar at frame 960", none[960] != pad[960])
    check("right click opens the bar: screenshot equals the pad's", mouse[960] == pad[960])
    check("click on the first icon: Tarot list, screenshot equals the pad's", mouse[1100] == pad[1100])
    check("click on the first icon: frame hashes equal the pad's", same_hashes(ph, mh, (850, 1000)))


sys.exit(1 if fail else 0)
