#!/usr/bin/env python3
"""A marching unit's first fight on stage 4, the tactic set from the fight command bar, mouse against pad (OGRE-187, docs/UI.md).
Usage: run_stage4_fight_check.py <ogre-exe> <install-dir> <stage4-world-map-state>

Starts as run_two_units_check.py: the stage-4 world-map state (CTest fixture stage4_map), LANS's unit deployed and sent
to ANTALYA by --click only (stage_route.STAGE4_POKES, own units only), then the second unit deployed and sent out by
mouse. A state saved at frame 1400 of that run is the branch: both units march and LANS's unit is about to meet an enemy.
From it one run uses the mouse and one the pad: the page "has met with the enemy!", the command bar, TACTICS, the plan
STRONG (the fight starts on LEADER), the bar closed, and the fight to its result page. At every step both runs give the
same screenshot, and at the fight start, with the plan set and at the result page they have the same WRAM apart from
the pad registers, stack, scratch bytes and the sound count.
"""
import os
import sys
import tempfile

from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

state = sys.argv[3]
IGNORE = SOUND + PAD + (0x00AB,) + STAGE_BUSY
SAVE = 4300           # base frame: LANS's unit marches to ANTALYA, the map is quiet
BRANCH = 1400         # frame of the second run that is saved: both units have orders and march

# the first part of run_two_units_check.py: the second unit's deployment and destination (by mouse), then the menu row closed
DEPLOY = [(100, "X", [(100, 200, 200, "r")]),
          (250, "A", [(220, 86, 118, "h"), (250, 86, 118, "")]),
          (450, "A", [(450, 110, 28, "")]),
          (650, "A", [(650, 128, 100, "")]),
          (850, "A", [(850, 64, 175, "")]),
          (1105, "A", [(1060, 155, 154, "h"), (1100, 155, 154, "")]),
          (1300, "B", [(1300, 200, 200, "r")])]

# (frame, pad button, click events) from the branch state
steps = [
    (1100, "A", [(1100, 128, 100, "")]),               # "LANS's unit has met with the enemy!"
    (1500, "A", [(1500, 200, 200, "r")]),              # the command bar
    (1700, "RIGHT", [(1690, 120, 118, "h")]),          # the pointer reaches TACTICS
    (1800, "A", [(1800, 120, 118, "")]),               # TACTICS: the plan list
    (2000, "UP", [(1990, 48, 48, "h")]),               # the pointer reaches STRONG
    (2100, "A", [(2100, 48, 48, "")]),                 # STRONG
    (2300, "B", [(2300, 200, 200, "r")]),              # the bar closed, the fight goes on
    (4200, "A", [(4200, 128, 100, "")]),               # "You found a "AGI." in the enemy Unit!": the result page
]
script = pad(steps)
shots = [(1090, "met the enemy"), (1390, "the fight starts"), (1650, "command bar"), (1790, "TACTICS"),
         (2050, "the plan list"), (2200, "plan set"), (2290, "the bar again"), (2400, "the fight"), (3500, "WINNERS"), (4100, "the result page"), (4600, "the map after")]
points = [("fight start", 1390), ("plan set", 2200), ("WINNERS", 3500), ("result page", 4100), ("after the fight", 4600)]

base_clicks = ([c for c in stage_route.expand(stage_route.ROUTE4) if int(c.split(":")[0]) < 3600]
               + ["3678:253,100,h", "3718:128,2,h", "3748:128,112,h", "3860:160,114", "4150:200,200,r"])

with tempfile.TemporaryDirectory() as out:
    check("the world-map state exists (run stage3_clear_mouse first)", os.path.exists(state))
    base, branch = (os.path.join(out, n) for n in ("base.state", "fight.state"))
    run(out, SAVE + 1, state=state, clicks=base_clicks, pokes=stage_route.STAGE4_POKES,
        extra=["--save-state", "%d:%s" % (SAVE, base)])
    if os.path.exists(base):
        run(out, BRANCH + 1, state=base, clicks=mouse(DEPLOY), extra=["--save-state", "%d:%s" % (BRANCH, branch)])
    check("both units march and the fight is about to start (state saved)", os.path.exists(branch))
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
        # the plan bytes $7E:F901 + unit id: LANS's unit (id 1) goes from LEADER (2) to STRONG (1)
        a, b = (got["mouse", n][0][0xF900:0xFA00] for n in ("fight start", "plan set"))
        ch = [(i, a[i], b[i]) for i in range(len(a)) if a[i] != b[i]]
        check("the plan bytes $F900-$F9FF change at the pick: %s" % " ".join("%X:%d>%d" % c for c in ch[:4]),
              (2, 2, 1) in ch)
sys.exit(status())
