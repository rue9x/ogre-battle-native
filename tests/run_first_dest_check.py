#!/usr/bin/env python3
"""The first marching unit's destination click on stage 4, by mouse against the pad (OGRE-182, docs/UI.md).
Usage: run_first_dest_check.py <ogre-exe> <install-dir> <stage4-world-map-state>

The state is the world map before stage 4 (CTest fixture stage4_map). With --click only, the script starts the stage,
deploys LANS's unit (stage_route.STAGE4_POKES, own units only), picks MOVE and scrolls to the enemy headquarters, then
saves a state just before the destination is chosen. From that state one run clicks the destination and closes the menu
row with a right click, and one moves the pad's cursor there, presses A and presses B. At every checked frame both runs
give the same screenshot, and the same WRAM apart from the pad registers, stack, scratch bytes and the sound count.
"""
import os
import sys
import tempfile

from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

state = sys.argv[3]
IGNORE = SOUND + PAD + (0x00AB, 0x18B3, 0x18DD) + STAGE_BUSY
SAVE = 3880           # base frame of the branch state: MOVE is open, the map shows the enemy headquarters

# The pad's cursor starts at (128,112) ($14DE, $14E0) and moves about 1.85 px a frame in x and 3 px in y while held: 14
# frames of RIGHT and 15 of UP end at (152,85), where the mouse clicks. The march is sensitive to the frame of the last two
# inputs: A held at frames 99 to 101 and B at 333 to 334, the mouse's right click at 333 (found by trying every frame near
# them; one frame off gave other WRAM). The right click is placed on the cursor so no pointer move differs between runs.
DEST = (152, 85)
steps = [
    (100, "A", [(60,) + DEST + ("h",), (100,) + DEST + ("",)]),     # the destination of the first unit
    (334, "B", [(333,) + DEST + ("r",)]),                           # the menu row comes back: close it, the unit marches
]
script = ["10 23 RIGHT", "10 24 UP", "99 101 A", "333 334 B"]
shots = [(5, "MOVE open"), (90, "the destination cursor"), (200, "destination set"), (320, "the menu row again"),
         (600, "marching"), (1500, "marching, later"), (2000, "the march"), (2990, "the march, much later")]
# Which frame a WRAM dump is taken at matters: the two runs differ in a few scratch bytes at most frames and agree at these.
# After 2000 two frame counts, $0A and $14E9, end one or two apart; the screens are equal.
points = [("destination set", 300), ("marching", 2000), ("later", 3000)]
COUNTS = (0x000A, 0x14E9)

base_clicks = [c for c in stage_route.expand(stage_route.ROUTE4) if int(c.split(":")[0]) < SAVE]

with tempfile.TemporaryDirectory() as out:
    branch = os.path.join(out, "first.state")
    check("the world-map state exists (run stage3_clear_mouse first)", os.path.exists(state))
    base = run(out, SAVE + 1, state=state, clicks=base_clicks, pokes=stage_route.STAGE4_POKES,
               extra=["--save-state", "%d:%s" % (SAVE, branch)])
    check("MOVE is open at the enemy headquarters by --click only", os.path.exists(branch))
    if os.path.exists(branch):
        got = {}
        for how, kw in (("mouse", {"clicks": mouse(steps)}), ("pad", {"script": script})):
            for name, end in points:
                shot = []
                if end == points[-1][1]:
                    for f, _ in shots:
                        shot += ["--shot", "%d:%s" % (f, os.path.join(out, "%s%d.png" % (how, f)))]
                got[how, name] = run(out, end, state=branch, extra=shot, **kw)
        pictures = set()
        for f, name in shots:
            m, p = (read(os.path.join(out, "%s%d.png" % (how, f))) for how in ("mouse", "pad"))
            check("screen \"%s\": mouse and pad the same" % name, m is not None and m == p)
            pictures.add(m)
        check("the screens differ from each other (%d of %d)" % (len(pictures), len(shots)),
              len(pictures) >= len(shots) - 2)
        for name, end in points:
            diff = wram_diff(got["mouse", name][0], got["pad", name][0], IGNORE + (COUNTS if end > 300 else ()))
            check("%s: same WRAM%s" % (name, " (%s)" % " ".join(diff[:8]) if diff else ""), not diff)
        # the unit tables change when the destination is set and while the unit marches; at the end they have settled
        w = [base[0]] + [got["mouse", n][0] for n, _ in points[:2]]
        for (a, na), (b, nb) in zip(zip(w, ["the branch"] + [n for n, _ in points[:2]]), zip(w[1:], [n for n, _ in points[:2]])):
            n = len(wram_diff(a[0x100:0x400], b[0x100:0x400], IGNORE))
            check("unit tables $0100-$03FF change from %s to %s (%d bytes)" % (na, nb, n), n > 0)
sys.exit(status())
