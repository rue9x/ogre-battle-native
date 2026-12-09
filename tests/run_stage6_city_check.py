#!/usr/bin/env python3
"""Stage 6, the walled city: a flyer is let in, a walker is not, mouse against pad (OGRE-175, docs/UI.md).
Usage: run_stage6_city_check.py <ogre-exe> <install-dir> <stage6-state>

The state is the world map after stage 5 (CTest fixture stage6_map). The DEPLOY clicks of tools/stage_route.py ROUTE5 (stage
click at 131,138) leave the game asking for the destination of LANS's unit. Two such states are saved: one as it is (walker,
movement type $19A7 = 2) and one where the movement type of the unit is held at 0 (a flyer) while the order is made, the only
poke of the test. From each, a click on the castle in the city centre (after the map scrolls NW) is made. Then the same
destination is chosen with the pad (held d-pad, then A). The unit stands at X = 2 of the unit tables: $1905 / $192D is its destination
position (x, y in 1/256 of a cell), $19A8 the length of its route (the order handler 00:AE0D); the refusal 00:AE12 clears $1905 to 0.
Walker: mouse and pad are refused ($1905 = 0), and its flood fill (7E:8F28) reaches no cell of the city. Flyer: mouse and pad
are accepted with the same destination and a route, and the unit sets out. Not covered: its arrival (it meets enemy
units near cell 30,30 and fights, see docs/UI.md).
"""
import os
import struct
import subprocess
import sys
import tempfile

exe, inst, state = sys.argv[1:4]
fail = 0
DEPLOY = ["20:131,138,h", "100:131,138", "2503:128,100,r", "2879:86,118,h", "2909:86,118", "3079:110,28", "3279:128,100",
          "3479:64,175"]
HOVER = ["20:128,2,h", "120:128,112,h", "240:2,100,h"]    # scroll NW: the castle is then at 122,124
CASTLE = "400:122,124"


def check(name, ok):
    global fail
    print("%-78s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def run(out, frames, load, clicks=(), script=(), extra=()):
    cmd = [exe, "--data", inst, "--user", os.path.join(out, "user"), "--no-sram", "--no-mods", "--headless", str(frames),
           "--load-state", load, "--dump-wram", os.path.join(out, "w.bin")]
    for c in clicks:
        cmd += ["--click", c]
    if script:
        with open(os.path.join(out, "pad.txt"), "w") as fh:
            fh.write("\n".join(script) + "\n")
        cmd += ["--script", os.path.join(out, "pad.txt")]
    subprocess.run(cmd + list(extra), capture_output=True, text=True, timeout=1500)
    with open(os.path.join(out, "w.bin"), "rb") as fh:
        return fh.read()


def word(w, a):
    return w[a] | w[a + 1] << 8


def cursor(w):
    return word(w, 0x14E2), word(w, 0x14E4)


def order(w):    # destination (cell column, cell row; the words hold the position in 1/256), route length of the unit at X = 2
    x, y = word(w, 0x1905 + 2), word(w, 0x192D + 2)
    return (x >> 8, y >> 8) if x != 0 else 0, w[0x19A8]


def pad_to(out, dep, cx, cy, start):
    """Pad script that brings the cursor to the cell of (cx, cy), A at the end; held d-pad runs, corrected by measuring."""
    tx, ty = cx // 16 * 16 + 8, cy // 16 * 16 + 8
    left, up = (start[0] - tx) / 3.2, (start[1] - ty) / 3.6
    for _ in range(5):
        script = ["5 %d %s" % (5 + abs(int(n)), b) for n, b in ((left, "LEFT" if left > 0 else "RIGHT"),
                                                               (up, "UP" if up > 0 else "DOWN")) if abs(int(n)) > 0]
        end = 12 + max(abs(int(left)), abs(int(up)))
        w = run(out, end + 20, dep, script=script)
        x, y = cursor(w)
        if (x // 16, y // 16) == (cx // 16, cy // 16):
            return script + ["%d %d A" % (end + 20, end + 22)], end + 20
        left += (x - tx) / 3.4
        up += (y - ty) / 3.6
    return None, 0


with tempfile.TemporaryDirectory() as out:
    check("the stage-6 world-map state exists (run stage5_clear_mouse first)", os.path.exists(state))
    if os.path.exists(state):
        deps = {}
        for name, extra in (("walker", []), ("flyer", ["--hold16", "3400-3690:19A7=0"])):
            deps[name] = os.path.join(out, name + ".state")
            run(out, 3701, state, DEPLOY, extra=extra + ["--save-state", "3699:" + deps[name]])
        got = {}
        for name in deps:
            w = run(out, 5, deps[name])
            check("%s: the game asks for the destination, cursor on the unit" % name, cursor(w) == (620, 559))
            wm = run(out, 800, deps[name], HOVER + [CASTLE])
            got[name, "mouse"] = (order(wm), cursor(wm))
            script, a = pad_to(out, deps[name], cursor(wm)[0], cursor(wm)[1], (620, 559))
            check("%s: the pad reaches the cell the mouse chose" % name, script is not None)
            if script:
                wp = run(out, a + 400, deps[name], script=script)
                got[name, "pad"] = (order(wp), cursor(wp))
                if name == "walker":
                    dist = struct.unpack("<4096H", wm[0x8F28:0x8F28 + 0x2000])
                    cell = cursor(wm)[1] // 16 * 64 + cursor(wm)[0] // 16
                    check("walker: its flood fill reaches the open land but not the castle cell",
                          sum(v != 0x7FFF for v in dist) > 1500 and dist[cell] == 0x7FFF)
        for name in deps:
            m, p = got.get((name, "mouse")), got.get((name, "pad"))
            if not (m and p):
                continue
            (md, ml), (pd, pl) = m[0], p[0]
            if name == "walker":
                check("walker: mouse and pad are both refused (destination cleared, no route)", md == 0 and pd == 0 and ml == 0 and pl == 0)
            else:
                check("flyer: mouse and pad are both accepted, a route is made", md != 0 and ml > 0 and pl > 0)
                check("flyer: mouse and pad chose the same destination cell", md == pd)
                # the menu row is closed by a right click and the unit marches NW from its start (9920, 8960 in 1/16 cursor units)
                wm = run(out, 1500, deps[name], HOVER + [CASTLE, "600:200,200,r"])
                check("flyer: the unit marches towards the city", word(wm, 0x18AF + 2) < 9920 - 500 and word(wm, 0x18D9 + 2) < 8960 - 500)
sys.exit(1 if fail else 0)
