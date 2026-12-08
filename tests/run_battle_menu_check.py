#!/usr/bin/env python3
"""The battle command bar by mouse during a fight (OGRE-118, OGRE-154, OGRE-155, docs/UI.md).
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
  6. TACTICS, the second icon: for each plan (BEST, STRONG, LEADER, WEAK; plan byte $7E:F901) a click on the line equals
     A (byte, screenshots, WRAM; hashes outside the input for STRONG
     and LEADER: after BEST and WEAK unused stack bytes stay different), and the pointer alone gives the same plan. Before BEST, which
     is the plan the fight starts with, F901 is poked to 3. Right click equals B with the list open and on the bar after it
  7. RETREAT, the third icon: no prompt, the unit leaves the fight at once. A click equals A (screenshots and WRAM during
     the retreat and on the stage map), and so does the pointer alone. Right click equals B with RETREAT selected (the bar
     closes) and during the retreat (neither stops it)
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
LIST_STACK = tuple(range(0x1F90, 0x1FA8))    # the same, after a plan list or the bar's B
MAP_STACK = tuple(range(0x1E00, 0x2000))    # the stack, on the way back to the stage map


def pixels(path):
    d = open(path, "rb").read()
    pos, idat = 8, b""
    while pos < len(d):
        n = int.from_bytes(d[pos:pos + 4], "big")
        if d[pos + 4:pos + 8] == b"IDAT":
            idat += d[pos + 8:pos + 8 + n]
        pos += 12 + n
    return hashlib.md5(zlib.decompress(idat)).hexdigest()


def run(tmp, tag, script=(), clicks=(), pokes=(), frames=FRAMES, at=(960, 1100)):
    cmd = [exe, "--data", inst, "--user", os.path.join(tmp, "u"), "--no-sram", "--no-mods", "--headless", str(frames),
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
    shots = {f: "%s_%d.png" % (tag, f) for f in at + (frames - 1,)}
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

    # TACTICS: slot 1, centre (120, 119). The list has one line per plan, 12 pixels apart from y = 36; a pick goes back
    # to the bar.
    open_list = [(850, "A"), (980, "RIGHT"), (999, "A")]
    tac_hover = [(850, "128,100,r"), (980, "120,119,h"), (1000, "120,119")]
    picked = range(1099, 1115)    # the input; the game does not re-read the pad until the list has closed
    for k, plan in enumerate(("BEST", "STRONG", "LEADER", "WEAK")):
        line = "48,%d" % (36 + 12 * k)
        nav = open_list + [(1030 + 20 * i, "DOWN") for i in range(k)]
        pokes = ["1090:f900=768"] if k == 0 else []    # F900 stays 0, F901 = 3
        kw = {"pokes": pokes, "at": (1096, 1130)}
        a = run(tmp, "t%dp" % k, script=nav + [(1099, "A")], **kw)
        m = run(tmp, "t%dm" % k, script=nav, clicks=[(1100, line)], **kw)
        h = run(tmp, "t%dh" % k, clicks=tac_hover + [(1070, line + ",h"), (1100, line)], **kw)
        check("TACTICS %s: A sets the plan byte to %d" % (plan, k), a[2][0xF901] == k)
        same("TACTICS %s: click equals A" % plan, m, a, LIST_STACK)
        if plan in ("STRONG", "LEADER"):
            check("TACTICS %s: click equals A, frame hashes" % plan, same_hashes(a[1], m[1], picked))
        check("TACTICS %s: pointer alone sets the same plan" % plan, h[2][0xF901] == k)
        same("TACTICS %s: pointer alone equals the pad" % plan, h, a, SOUND + LIST_STACK)

    for name, script, clicks, at in (
            ("with the plan list open", [(1099, "B")], [(1100, "20,20,r")], (1096, 1130)),
            ("on the bar after a pick", [(1099, "A"), (1149, "B")], [(1100, "48,36"), (1150, "20,20,r")], (1130, 1180))):
        b = run(tmp, "tbp", script=open_list + script, at=at)
        r = run(tmp, "tbm", script=open_list, clicks=clicks, at=at)
        idle = run(tmp, "tbi", script=open_list + script[:-1], at=at)
        same("TACTICS: right click %s equals B" % name, r, b, LIST_STACK)
        check("TACTICS: B %s leaves that screen, plan unchanged" % name,
              b[0][at[1]] != idle[0][at[1]] and b[2][0xF901] == idle[2][0xF901])

    # RETREAT: slot 2, centre (136, 119). 1060 is the retreat in the fight, 2399 the stage map after it.
    nav = [(850, "A"), (980, "RIGHT"), (1000, "RIGHT")]
    kw = {"frames": 2400, "at": (1060, 1200)}
    idle = run(tmp, "ri", script=nav, **kw)
    a = run(tmp, "rp", script=nav + [(1029, "A")], **kw)
    check("RETREAT: A changes the fight and the stage map", all(a[0][f] != idle[0][f] for f in a[0]))
    same("RETREAT: click equals A", run(tmp, "rm", script=nav, clicks=[(1030, "136,119")], **kw), a, MAP_STACK)
    h = run(tmp, "rh", clicks=[(850, "128,100,r"), (980, "120,119,h"), (1000, "136,119,h"), (1030, "136,119")], **kw)
    same("RETREAT: pointer alone equals the pad", h, a, SOUND + MAP_STACK)
    b = run(tmp, "rbp", script=nav + [(1029, "B")], **kw)
    r = run(tmp, "rbm", script=nav, clicks=[(1030, "20,20,r")], **kw)
    same("RETREAT: right click with the icon selected equals B", r, b, MAP_STACK)
    check("RETREAT: B closes the bar, no retreat", b[0][1060] != idle[0][1060] and b[0][2399] != a[0][2399])
    b = run(tmp, "rlp", script=nav + [(1029, "A"), (1059, "B")], **kw)
    r = run(tmp, "rlm", script=nav, clicks=[(1030, "136,119"), (1060, "20,20,r")], **kw)
    same("RETREAT: right click during the retreat equals B", r, b, MAP_STACK)
    check("RETREAT: B does not stop the retreat", b[0] == a[0])


sys.exit(status())
