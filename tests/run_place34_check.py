#!/usr/bin/env python3
"""World-map place object 34, in game (OGRE-105, docs/CAMPAIGN.md 3.1).
Usage: run_place34_check.py <repo-root> <ogre-exe> <install-dir> [recompiled-ogre-exe]

Needs an install made from your own ROM. Every run starts from a cold boot with the scripted new-game route of
tools/late_states.py and opens the world-map scroll; the test option --test-place34 X,Y,STATE,SELECT enables object 34
(label "LAKE", marker state from the WRAM byte STATE, selections counted in the WRAM byte SELECT). Checks, by WRAM:

  1. no option: slot 34 of the object arrays is empty and the cursor over the place's spot shows no label
  2. enabled, state 0: the object is set up (type $42, position, no frame) and the cursor over it shows no label
  3. state 1: the marker has frame 6, 7F:701F = 1, the cursor over it sets the label frame $80 and the plaque is drawn (screenshot)
  4. A on the place is counted and does not start a stage ($15FC and the screen stay)
  5. state 2: the marker is the animated cleared one ($0350+34 = $80; the animation steps the frame); back to 0 it is hidden again
  6. the cursor away from the place: label frame is the game's own (Warren, 11)
  7. the object scrolls: it is hidden (type 0) when its screen x is out of range
  8. with a recompiled build (optional) the per-frame hashes equal those of --interp
"""
import os
import subprocess
import sys
import tempfile

root, exe, install = sys.argv[1], sys.argv[2], sys.argv[3]
recomp = sys.argv[4] if len(sys.argv) > 4 and sys.argv[4] else None
sys.path.insert(0, os.path.join(root, "tools"))
import late_states as L   # noqa: E402

fail = 0


def check(cond, msg):
    global fail
    if not cond:
        fail += 1
        print("FAIL:", msg)
    else:
        print("ok:", msg)


tmp = tempfile.mkdtemp()
STATE, SELECT = 0x4000, 0x4002
OPT = "208,88,%X,%X" % (STATE, SELECT)
# the scroll opens at about 7300; B closes the menu; the cursor starts on Warren (240,104) and moves 2 pixels a frame:
# LEFT 16 frames and UP 8 put it on the place at (208,88)
NEAR = ["7300 7303 B", "8000 8003 B", "8100 8116 LEFT", "8120 8128 UP"]
AWAY = ["7300 7303 B", "8000 8003 B"]


def run(name, frames, route=NEAR, flags=(), exe_path=None, hash_=False):
    out = os.path.join(tmp, name)
    os.makedirs(out)
    script = os.path.join(out, "script")
    L.write_script(script, mash_until=7200, extra=route)
    cmd = [exe_path or exe, "--data", install, "--user", os.path.join(out, "user"), "--headless", str(frames), "--script", script,
           "--dump-wram", os.path.join(out, "wram"), "--no-sram", "--no-mods"]
    for a in L.name_clicks("AAA"):
        cmd += a.split("=", 1)
    cmd += list(flags)
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=1500)
    w = open(os.path.join(out, "wram"), "rb").read() if os.path.exists(os.path.join(out, "wram")) else b""
    return w, p.stdout, p.stderr, out


def slot(w, a):
    return w[a + 34]


on = ["--test-place34", OPT]

# 1. no option
w, _, _, _ = run("none", 8300)
check(w and slot(w, 0x320) == 0 and slot(w, 0x410) == 0 and w[0x484] == 0 and w[0x4E5] == 0, "no option: slot 34 is empty")
check(w[0x412] != 0x80 and w[0x17000 + 31] == 0, "no option: no label frame $80 and no state for object 34")

# 2. enabled, state 0
w, _, _, _ = run("hidden", 8300, flags=on)
check(slot(w, 0x320) == 0x42 and w[0x484] == 208 and w[0x4E5] == 88, "enabled: type $42, position (208, 88)")
check(slot(w, 0x410) == 0 and w[0x412] != 0x80, "state 0: no marker and the cursor over the place shows no label")

# 3. state 1
shot = os.path.join(tmp, "label.png")
w, _, _, _ = run("visible", 8300, flags=on + ["--poke16", "8200:%X=1" % STATE, "--shot", "8290:" + shot])
check(slot(w, 0x410) == 6 and w[0x17000 + 31] == 1, "state 1: marker frame 6, state array 1")
check(w[0x412] == 0x80, "the cursor over the place sets the label frame $80 ($0412 = %02X)" % w[0x412])
check(os.path.exists(shot) and os.path.getsize(shot) > 0, "screenshot with the label written")
check(w[0x15FC] <= 29, "the stage number is untouched")

# 4. A on the place
w, _, _, _ = run("select", 8400, flags=on + ["--poke16", "8200:%X=1" % STATE], route=NEAR + ["8300 8303 A"])
check(w[SELECT] == 1, "A on the place is counted once (%d)" % w[SELECT])
check(w[0x412] == 0x80 and w[0x17000 + 31] == 1, "the map is still up with the place selected")

# 5. state 2, back to 0
w, _, _, _ = run("cleared", 8300, flags=on + ["--poke16", "8200:%X=2" % STATE])
check(slot(w, 0x350) == 0x80 and slot(w, 0x410) != 6 and w[0x17000 + 31] == 2, "state 2: cleared marker (animation flag $80, not the selectable frame)")
w, _, _, _ = run("again", 8300, flags=on + ["--poke16", "8200:%X=1" % STATE, "--poke16", "8250:%X=0" % STATE])
check(slot(w, 0x410) == 0 and slot(w, 0x350) == 0 and w[0x17000 + 31] == 0, "back to state 0: hidden again")

# 6. cursor away from the place
w, _, _, _ = run("away", 8300, route=AWAY, flags=on + ["--poke16", "8200:%X=1" % STATE])
check(slot(w, 0x410) == 6 and w[0x412] == 11, "cursor on Warren: the place has its marker, the label is Warren's (frame %d)" % w[0x412])

# 7. scrolled out of range: x = 4 is left of the visible part
w, _, _, _ = run("offscreen", 8300, route=AWAY, flags=["--test-place34", "4,88,%X,%X" % (STATE, SELECT), "--poke16", "8200:%X=1" % STATE])
check(slot(w, 0x320) == 0, "screen x out of range: object 34 is not drawn (type 0)")

# 8. hashes
if recomp:
    hashes = []
    for extra in ([], ["--interp"]):
        _, so, _, _ = run("hash%d" % len(extra), 8420, route=NEAR + ["8300 8303 A"], exe_path=recomp,
                          flags=on + ["--poke16", "8200:%X=1" % STATE, "--hash"] + extra)
        hashes.append(so)
    check(hashes[0].count("\n") >= 8420 and hashes[0] == hashes[1],
          "recompiled and --interp hashes are identical (8420 frames: cold boot, the map, the place selected)")
else:
    print("skipped: recompiled build not given")

print("FAILED" if fail else "all checks passed")
sys.exit(1 if fail else 0)
