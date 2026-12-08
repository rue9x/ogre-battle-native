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
  4. ANIMATION, the fourth icon: $D8 (0 = ON, 1 = OFF), copied to $165D. In this fight $7E:F93E is $19 and the game
     leaves the setting alone; with F93E poked to 0 the icon turns it OFF. From RIGHT x3 in both runs, a click equals A
     (screenshots, hashes outside the input and the banner, WRAM). The pointer alone (hover, click) gives the same
     setting, screenshots and WRAM apart from the sound count (a hover is silent, the pad beeps) and unused stack bytes
  5. right click equals B with ANIMATION selected (the bar closes) and while the "ANIMATION OFF" banner is up
"""
import hashlib
import os
import subprocess
import sys
import tempfile
import zlib

from mouse_pad import PAD, SOUND, check, status, wram_diff

exe, inst, state = sys.argv[1:4]
FRAMES = 1300
PADS = PAD + (0x00AB,)    # also the high byte of the held buttons (A, B)
STACK = tuple(range(0x1F9B, 0x1FA0))    # leftovers below the stack pointer: a hook skips the pad branch's calls


def pixels(path):
    d = open(path, "rb").read()
    pos, idat = 8, b""
    while pos < len(d):
        n = int.from_bytes(d[pos:pos + 4], "big")
        if d[pos + 4:pos + 8] == b"IDAT":
            idat += d[pos + 8:pos + 8 + n]
        pos += 12 + n
    return hashlib.md5(zlib.decompress(idat)).hexdigest()


def run(tmp, tag, script=(), clicks=(), pokes=()):
    cmd = [exe, "--data", inst, "--user", os.path.join(tmp, "u"), "--no-sram", "--no-mods", "--headless", str(FRAMES),
           "--load-state", state, "--auto-dismiss", "--hash"]
    if script:
        path = os.path.join(tmp, tag + ".scr")
        with open(path, "w") as f:
            f.write("".join("%d %d %s\n" % (t, t + 3, b) for t, b in script))
        cmd += ["--script", path]
    for t, xy in clicks:
        cmd += ["--click", "%d:%s" % (t, xy)]
    for p in pokes:
        cmd += ["--poke16", p]
    dump = os.path.join(tmp, tag + ".bin")
    cmd += ["--dump-wram", dump]
    shots = {f: "%s_%d.png" % (tag, f) for f in (960, 1100, FRAMES - 1)}
    for f, n in shots.items():
        cmd += ["--shot", "%d:%s" % (f, os.path.join(tmp, n))]
    err = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    err = err.stdout + err.stderr
    hashes = {}
    for line in err.splitlines():
        p = line.split()
        if len(p) > 2 and p[0].isdigit() and p[2].startswith("pc="):
            hashes[int(p[0])] = p[1]
    with open(dump, "rb") as fh:
        wram = fh.read()
    return {f: pixels(os.path.join(tmp, n)) for f, n in shots.items()}, hashes, wram


def setting(result):
    return result[2][0xD8], result[2][0x165D]


def same(name, mouse, pad, ignore=()):
    """Screenshots and the WRAM at the end."""
    diff = wram_diff(mouse[2], pad[2], PADS + ignore)
    check(name + (" (WRAM %s)" % " ".join(diff[:8]) if diff else ""), mouse[0] == pad[0] and not diff)


def same_hashes(a, b, skip):
    bad = [f for f in range(100, FRAMES) if f not in skip and a.get(f) != b.get(f)]
    return not bad and len(a) > FRAMES - 10


with tempfile.TemporaryDirectory() as tmp:
    none, _, _ = run(tmp, "none")
    pad, ph, _ = run(tmp, "pad", script=[(850, "A"), (1000, "A")])
    mouse, mh, _ = run(tmp, "mouse", clicks=[(850, "128,100,r"), (1000, "105,119")])
    check("no input: no command bar at frame 960", none[960] != pad[960])
    check("right click opens the bar: screenshot equals the pad's", mouse[960] == pad[960])
    check("click on the first icon: Tarot list, screenshot equals the pad's", mouse[1100] == pad[1100])
    check("click on the first icon: frame hashes equal the pad's", same_hashes(ph, mh, [f for s in (850, 1000) for f in range(s, s + 8)]))

    # ANIMATION: slot 3, centre (152, 119). The game sees a pad button a frame late, so the pad presses one frame early.
    nav = [(850, "A"), (980, "RIGHT"), (1000, "RIGHT"), (1020, "RIGHT")]
    hover = [(850, "128,100,r"), (980, "120,119,h"), (1000, "136,119,h"), (1020, "152,119,h")]
    free = ["1055:f93e=0"]
    busy = range(1059, 1130)    # the input, then the banner wait, in which the game does not re-read the pad
    for name, pokes, want in (("this fight", [], (0, 0)), ("F93E = 0", free, (1, 1))):
        tag = "free" if pokes else "forced"
        a = run(tmp, tag + "p", script=nav + [(1059, "A")], pokes=pokes)
        m = run(tmp, tag + "m", script=nav, clicks=[(1060, "152,119")], pokes=pokes)
        check("ANIMATION, %s: A sets $D8/$165D to %s" % (name, want), setting(a) == want)
        same("ANIMATION, %s: click equals A" % name, m, a)
        check("ANIMATION, %s: click equals A, frame hashes" % name, same_hashes(a[1], m[1], busy))
        h = run(tmp, tag + "h", clicks=hover + [(1060, "152,119")], pokes=pokes)
        same("ANIMATION, %s: hover and click equal the pad" % name, h, a, SOUND + STACK)
        one = run(tmp, tag + "o", clicks=[(850, "128,100,r"), (1060, "152,119")], pokes=pokes)
        check("ANIMATION, %s: one click without hover, same setting" % name, setting(one) == want)

    b = run(tmp, "bp", script=nav + [(1059, "B")], pokes=free)
    r = run(tmp, "bm", script=nav, clicks=[(1060, "20,20,r")], pokes=free)
    idle = run(tmp, "idle", script=nav, pokes=free)
    same("right click with ANIMATION selected equals B", r, b)
    check("B with ANIMATION selected closes the bar, setting unchanged", b[0][1100] != idle[0][1100] and setting(b) == (0, 0))
    b = run(tmp, "cp", script=nav + [(1059, "A"), (1089, "B")], pokes=free)
    r = run(tmp, "cm", script=nav, clicks=[(1060, "152,119"), (1090, "20,20,r")], pokes=free)
    same("right click during the banner equals B", r, b)
    check("right click during the banner equals B, frame hashes", same_hashes(b[1], r[1], busy))


sys.exit(status())
