#!/usr/bin/env python3
"""A second unit deployed and two units marched to different destinations by mouse, against the pad (OGRE-186, docs/UI.md).
Usage: run_stage5_two_units_check.py <ogre-exe> <install-dir> <stage5-world-map-state>

The state is the world map before stage 5 (CTest fixture stage5_map). With --click only, the script starts the stage,
deploys LANS's unit and sends it to the Self-Ruled City TALKA as run_town_check.py does (units strengthened by
stage_route.STAGE4_POKES, own units only), lets it march and saves a state. From that state one run uses the mouse and one
the pad: the map menu row, DEPLOY UNIT, the first unit of the list (WARREN), the cost page, YES, then a destination
for the second unit, and the march of both. At every step both runs give the same screenshot. After the destination, in
the march and at its end they have the same WRAM apart from the pad registers, stack, scratch bytes and the sound count,
and the unit table has changed: the second unit is out and the units' positions moved.
"""
import os
import sys
import tempfile

from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

state = sys.argv[3]
# $18B3, $18DD and $151B: bytes that swing with the march; the runs differ by one or two, the screens are equal
IGNORE = SOUND + PAD + (0x00AB, 0x151B, 0x18B3, 0x18DD) + STAGE_BUSY
SAVE = 4200           # base frame of the branch state: LANS's unit marches to TALKA, the map is quiet

# (frame, pad button, click events) as in mouse_pad; the pad press is a frame before the click
DEST = (155, 154)     # where the pad's cursor ends after UP and LEFT are held for 20 frames from its start
steps = [
    (100, "X", [(100, 200, 200, "r")]),                # the map menu row
    (250, "A", [(220, 86, 118, "h"), (250, 86, 118, "")]),   # DEPLOY UNIT
    (450, "A", [(450, 110, 28, "")]),                  # the first unit of the list
    (650, "A", [(650, 128, 100, "")]),                 # "It will cost N Goth to deploy this Unit."
    (850, "A", [(850, 64, 175, "")]),                  # YES
    (1105, "A", [(1060,) + DEST + ("h",), (1100,) + DEST + ("",)]),     # the destination of the second unit
    (1300, "B", [(1300, 200, 200, "r")]),              # the menu row comes back: close it
]
# The game polls the pad every few frames, so the two last presses are tuned (the march is sensitive to the frame the
# destination and the closing of the menu row are taken; one frame off ends with other WRAM and, later, other screens).
script = pad(steps[:5])
script[0] = "103 105 X"      # the menu row: a press at 99 to 101 opens it a frame off the click and the marching unit sprite ends in another frame
script += ["1000 1020 UP", "1000 1020 LEFT", "1104 1106 A", "1299 1300 B"]
shots = [(90, "map"), (180, "the menu row"), (400, "the unit list"), (600, "the cost"), (800, "deploy?"),
         (1090, "the destination cursor"), (1200, "destination set"), (1290, "the menu row again"), (2200, "marching"), (2990, "marching, later")]
points = [("destination set", 1250), ("marching", 2200), ("later", 3000)]

base_clicks = ([c for c in stage_route.expand(stage_route.ROUTE5) if int(c.split(":")[0]) < 3600]
               + ["3700:10,152", "4000:200,200,r"])

with tempfile.TemporaryDirectory() as out:
    branch = os.path.join(out, "two.state")
    check("the world-map state exists (run stage4_clear_mouse first)", os.path.exists(state))
    base = run(out, SAVE + 1, state=state, clicks=base_clicks, pokes=stage_route.STAGE4_POKES,
               extra=["--save-state", "%d:%s" % (SAVE, branch)])
    check("the first unit is deployed and marching by --click only", os.path.exists(branch))
    if os.path.exists(branch):
        got = {}
        for how, kw in (("mouse", {"clicks": mouse(steps)}), ("pad", {"script": script})):
            for name, end in points:
                shot = []
                if end == points[-1][1]:
                    for f, _ in shots:
                        shot += ["--shot", "%d:%s" % (f, os.path.join(out, "%s%d.png" % (how, f)))]
                got[how, name] = run(out, end + 1, state=branch, extra=shot, **kw)
        pictures = set()
        for f, name in shots:
            m, p = (read(os.path.join(out, "%s%d.png" % (how, f))) for how in ("mouse", "pad"))
            check("screen \"%s\": mouse and pad the same" % name, m is not None and m == p)
            pictures.add(m)
        check("the screens differ from each other (%d of %d)" % (len(pictures), len(shots)),
              len(pictures) >= len(shots) - 2)
        for name, _ in points:
            diff = wram_diff(got["mouse", name][0], got["pad", name][0], IGNORE)
            check("%s: same WRAM%s" % (name, " (%s)" % " ".join(diff[:8]) if diff else ""), not diff)
        # the army and unit tables sit in $0100-$03FF (orders, positions, the new unit's entry): they change at the deployment
        # and again while the units march; the other WRAM is compared whole above
        w = [base[0]] + [got["mouse", n][0] for n, _ in points]
        # the march stops at the liberation page of TALKA before frame 3000, so only the first two steps must move
        for (a, na), (b, nb) in list(zip(zip(w, ["the branch"] + [n for n, _ in points]), zip(w[1:], [n for n, _ in points])))[:2]:
            n = len(wram_diff(a[0x100:0x400], b[0x100:0x400], IGNORE))
            check("unit tables $0100-$03FF change from %s to %s (%d bytes)" % (na, nb, n), n > 0)
sys.exit(status())
