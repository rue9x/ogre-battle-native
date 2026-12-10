#!/usr/bin/env python3
"""Stage 7: deploy the first unit and click its march destination, by mouse against the pad (OGRE-193, docs/UI.md).
Usage: run_stage7_deploy_check.py <ogre-exe> <install-dir> <stage7-world-map-state>

The state is the world map after stage 6 (CTest fixture stage7_map). Two branch states are cut from the ROUTE7 clicks
(no pokes beyond those of the route: none): DEPLOY branch, the stage-7 map with the menu row not yet opened; DEST branch,
the first unit deployed, MOVE open and the map scrolled to the castle. From each, one run uses the mouse and one the pad.
Both give the same screenshots and, apart from the pad registers, stack, scratch bytes and the sound count, the same WRAM.
"""
import os
import sys
import tempfile

from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

state = sys.argv[3]
IGNORE = SOUND + PAD + (0x00AB, 0x011A, 0x011B, 0x011E, 0x011F, 0x165F, 0x18B3, 0x18DD) + STAGE_BUSY
SAVE_DEPLOY = 2400    # stage-7 map, quiet; ROUTE7 opens the menu row at 2503
SAVE_DEST = 4000      # deployed, MOVE open, map scrolled to the castle, the mouse at 128,112 or the pad cursor there
COUNTS = (0x000A, 0x14E9, 0x0053, 0x022E)   # frame counts and scratch that end one or a few apart
DEST = (170, 33)     # where the pad cursor ends after RIGHT (19 frames) and UP (30 frames) from 128,112

deploy_steps = [
    (100, "X", [(100, 200, 200, "r")]),                      # the map menu row
    (250, "A", [(220, 86, 118, "h"), (250, 86, 118, "")]),   # DEPLOY UNIT
    (450, "A", [(450, 110, 28, "")]),                        # the first unit of the list
    (650, "A", [(650, 128, 100, "")]),                       # the cost page
    (850, "A", [(850, 64, 175, "")]),                        # YES
]
deploy_script = pad(deploy_steps)
deploy_shots = [(90, "map"), (180, "the menu row"), (400, "the unit list"), (600, "the cost"), (800, "deploy?"),
                (1000, "deployed")]
deploy_points = [("deployed", 1050), ("deployed, later", 1300)]

dest_steps = [
    (100, "A", [(60,) + DEST + ("h",), (100,) + DEST + ("",)]),   # the destination: the castle
    (334, "B", [(333,) + DEST + ("r",)]),                          # the menu row comes back: close it, the unit marches
]
dest_script = ["10 29 RIGHT", "10 40 UP", "99 101 A", "333 334 B"]
dest_shots = [(5, "MOVE open"), (90, "the destination cursor"), (200, "destination set"), (320, "the menu row again"),
              (600, "marching"), (1200, "marching, later")]
dest_points = [("destination set", 280), ("marching", 600), ("screens only", 1200)]


def branch(out, name, at, clicks):
    path = os.path.join(out, name)
    run(out, at + 1, state=state, clicks=clicks, extra=["--save-state", "%d:%s" % (at, path)])
    return path if os.path.exists(path) else None


def compare(out, tag, start, steps, script, shots, points, ignore_counts=False):
    got = {}
    for how, kw in (("mouse", {"clicks": mouse(steps)}), ("pad", {"script": script})):
        for name, end in points:
            shot = []
            if end == points[-1][1]:
                for f, _ in shots:
                    shot += ["--shot", "%d:%s" % (f, os.path.join(out, "%s%s%d.png" % (tag, how, f)))]
            got[how, name] = run(out, end + 1, state=start, extra=shot, **kw)
    pictures = set()
    for f, name in shots:
        m, p = (read(os.path.join(out, "%s%s%d.png" % (tag, how, f))) for how in ("mouse", "pad"))
        check("screen \"%s\": mouse and pad the same" % name, m is not None and m == p)
        pictures.add(m)
    check("the screens differ from each other (%d of %d)" % (len(pictures), len(shots)), len(pictures) >= len(shots) - 2)
    for name, end in points:
        if name == "screens only":
            continue
        diff = wram_diff(got["mouse", name][0], got["pad", name][0], IGNORE + (COUNTS if ignore_counts and end > 250 else ()))
        check("%s: same WRAM%s" % (name, " (%s)" % " ".join(diff[:8]) if diff else ""), not diff)
    return got


r7 = stage_route.expand(stage_route.ROUTE7)
with tempfile.TemporaryDirectory() as out:
    check("the world-map state exists (run stage6_clear_mouse first)", os.path.exists(state))
    d0 = branch(out, "deploy.state", SAVE_DEPLOY, [c for c in r7 if int(c.split(":")[0]) < SAVE_DEPLOY])
    check("the stage-7 map state is cut by --click only", d0 is not None)
    if d0:
        got = compare(out, "d", d0, deploy_steps, deploy_script, deploy_shots, deploy_points)
        base = run(out, SAVE_DEPLOY + 1, state=d0)[0]
        n = len(wram_diff(base[0x100:0x400], got["mouse", "deployed"][0][0x100:0x400], IGNORE))
        check("unit tables $0100-$03FF change at the deployment (%d bytes)" % n, n > 0)
    d1 = branch(out, "dest.state", SAVE_DEST, [c for c in r7 if int(c.split(":")[0]) < SAVE_DEST])
    check("MOVE is open at the castle by --click only", d1 is not None)
    if d1:
        got = compare(out, "m", d1, dest_steps, dest_script, dest_shots, dest_points, True)
        base = run(out, SAVE_DEST + 1, state=d1)[0]
        n = len(wram_diff(base[0x100:0x400], got["mouse", "destination set"][0][0x100:0x400], IGNORE))
        check("unit tables $0100-$03FF change when the destination is set (%d bytes)" % n, n > 0)
sys.exit(status())
