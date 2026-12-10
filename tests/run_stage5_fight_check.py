#!/usr/bin/env python3
"""A stage-5 fight of the marching unit played by mouse, against the pad (OGRE-188, docs/UI.md).
Usage: run_stage5_fight_check.py <ogre-exe> <install-dir> <stage5-world-map-state>

The state is the world map before stage 5 (CTest fixture stage5_map). With --click only, the script starts the stage,
deploys LANS's unit and marches it to the enemy headquarters as ROUTE5 of tools/stage_route.py does (units strengthened by
stage_route.STAGE4_POKES, own units only), up to the page just before its first fight, and saves a state. From that state
one run uses the mouse and one the pad: the command bar, TACTICS, the LEADER plan, the bar closed again, and the fight
runs to its end. At every step both runs give the same screenshot. At the start of the fight, with the bar open, after
the plan and after the fight result they have the same WRAM apart from the pad registers, stack, scratch bytes and
the sound count.
"""
import os
import sys
import tempfile

from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

state = sys.argv[3]
IGNORE = SOUND + PAD + (0x00AB,) + STAGE_BUSY
SAVE = 6400           # ROUTE5 frame of the branch state: after the page "FIGHT IT OUT!", before the fight at 6515
PLAN = 0xF902         # the plan byte of the unit (F901 + unit id 1): 2 = LEADER, 3 = WEAK

# (frame, pad button, click events). The mouse asks for the bar at frame 200 and the fight opens it at its next wait, at
# about 330; the pad too is read at that wait (A at 199 to 201). TACTICS is the second icon of the bar; its list starts on
# the plan the fight has, LEADER (2), so the pick is WEAK (3), one line below.
steps = [
    (200, "A", [(200, 200, 200, "r")]),                         # the command bar
    (400, "A", [(380, 120, 118, "h"), (400, 120, 118, "")]),    # TACTICS: the plan list
    (500, "A", [(480, 48, 72, "h"), (500, 48, 72, "")]),        # WEAK
    (600, "B", [(600, 200, 200, "r")]),                         # the bar closes
]
script = pad(steps[:1]) + ["375 377 RIGHT"] + pad(steps[1:2]) + ["450 452 DOWN"] + pad(steps[2:])
shots = [(300, "the fight"), (360, "the command bar"), (450, "the plan list"), (560, "the bar, WEAK picked"),
         (700, "the fight goes on"), (1500, "the fight, later")]
END = 3500
points = [("the fight start", 150), ("the bar", 370), ("the plan", 560), ("the result", END)]

base_clicks = [c for c in stage_route.expand(stage_route.ROUTE5) if int(c.split(":")[0]) < SAVE]

with tempfile.TemporaryDirectory() as out:
    branch = os.path.join(out, "fight.state")
    check("the world-map state exists (run stage4_clear_mouse first)", os.path.exists(state))
    run(out, SAVE + 1, state=state, clicks=base_clicks, pokes=stage_route.STAGE4_POKES,
        extra=["--save-state", "%d:%s" % (SAVE, branch)])
    check("the unit marches to its first fight by --click only", os.path.exists(branch))
    if os.path.exists(branch):
        got = {}
        for how, kw in (("mouse", {"clicks": mouse(steps)}), ("pad", {"script": script})):
            for name, end in points:
                shot = []
                if end == END:
                    for f, _ in shots:
                        shot += ["--shot", "%d:%s" % (f, os.path.join(out, "%s%d.png" % (how, f)))]
                got[how, name] = run(out, end + 1, state=branch, extra=shot, **kw)
        pictures = set()
        for f, name in shots:
            m, p = (read(os.path.join(out, "%s%d.png" % (how, f))) for how in ("mouse", "pad"))
            check("screen \"%s\": mouse and pad the same" % name, m is not None and m == p)
            pictures.add(m)
        check("the screens differ from each other (%d of %d)" % (len(pictures), len(shots)), len(pictures) == len(shots))
        for name, _ in points:
            diff = wram_diff(got["mouse", name][0], got["pad", name][0], IGNORE)
            check("%s: same WRAM%s" % (name, " (%s)" % " ".join(diff[:8]) if diff else ""), not diff)
        check("the plan byte is WEAK (3) in both runs", all(got[h, "the plan"][0][PLAN] == 3 for h in ("mouse", "pad")))
        # $F92A = 1: the fight is over (set by the exit of 03:DE20), at the end and not yet at the plan
        check("the fight is over at the end in both runs and still on at the plan",
              all(got[h, "the result"][0][0xF92A] == 1 and got[h, "the plan"][0][0xF92A] == 0 for h in ("mouse", "pad")))
sys.exit(status())
