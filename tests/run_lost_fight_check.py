#!/usr/bin/env python3
"""A marching unit loses its first fight on stage 4 and its leader falls, mouse against pad (OGRE-190, docs/UI.md).
Usage: run_lost_fight_check.py <ogre-exe> <install-dir> <stage4-world-map-state>

As run_stage4_fight_check.py, but nothing is written to memory: the army of stage 3 is not strengthened, so LANS's unit
(roster ids 5-9) loses to the first enemy unit by itself. The march and the second unit's deployment are by --click only,
a state saved at frame 1400 of that run is the branch. From it one run uses the mouse and one the pad: the page "has met
with the enemy!", the command bar, TACTICS, STRONG, the bar closed, and the fight until its leader (id 5) is dead, its
end, and the page after it with the map under it. At every step both runs give the same screenshot, and at the fight
start, with the plan set, after the leader's fall and with the map back they have the same WRAM apart from the pad
registers, stack, scratch bytes and the sound count. The test checks that the leader is dead in WRAM then (HP 0, status
bit 0).
"""
import os
import sys
import tempfile

from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

state = sys.argv[3]
# $F0CE-$F0D2 and the bytes at $903C, $B03C, $92B0, $B2B0 differ at the leader's fall and later while the screens and the fight
# are the same: scratch of the fight's animation and the page waits, not identified further.
SCRATCH = (0xF0CE, 0xF0CF, 0xF0D0, 0xF0D1, 0xF0D2, 0x903C, 0xB03C, 0x92B0, 0x92B1, 0xB2B0, 0xB2B1, 0xB2B5)
IGNORE = SOUND + PAD + (0x00AB,) + STAGE_BUSY + SCRATCH
FALL, END = 13000, 13600   # the leader is dead at FALL (it falls at about 12850), the fight is over and the map back at END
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
]
PAGES = (5700, 9700, 13450)
LEADER_HP, LEADER_STATUS = 0x09A4, 0x08FF   # id 5: HP (16 bit) and status byte, which is 128 alive and 129 dead
# the "has met with the enemy!" pages of the next fights, which wait for a button (the fight itself needs none; in the pad
# run a button in a fight would open the command bar)
steps += [(f, "A", [(f, 128, 100, "")]) for f in PAGES]
script = pad(steps)
shots = [(1090, "met the enemy"), (1390, "the fight starts"), (1650, "command bar"), (1790, "TACTICS"),
         (2050, "the plan list"), (2200, "plan set"), (2290, "the bar again"), (2400, "the fight"),
         (FALL, "the leader has fallen"), (13200, "the fight ends"), (13400, "the page after it"), (END - 1, "the map")]
points = [("fight start", 1390), ("plan set", 2200), ("leader fallen", FALL), ("map back", END - 1)]

base_clicks = ([c for c in stage_route.expand(stage_route.ROUTE4) if int(c.split(":")[0]) < 3600]
               + ["3678:253,100,h", "3718:128,2,h", "3748:128,112,h", "3860:160,114", "4150:200,200,r"])

with tempfile.TemporaryDirectory() as out:
    check("the world-map state exists (run stage3_clear_mouse first)", os.path.exists(state))
    base, branch = (os.path.join(out, n) for n in ("base.state", "fight.state"))
    run(out, SAVE + 1, state=state, clicks=base_clicks,
        extra=["--save-state", "%d:%s" % (SAVE, base)])
    if os.path.exists(base):
        run(out, BRANCH + 1, state=base, clicks=mouse(DEPLOY), extra=["--save-state", "%d:%s" % (BRANCH, branch)])
    check("both units march and the fight is about to start (state saved)", os.path.exists(branch))
    if os.path.exists(branch):
        got = {}
        for how, kw in (("mouse", {"clicks": mouse(steps)}), ("pad", {"script": script})):
            for name, end in points:
                shot = []
                if end == END - 1:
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
        for how in ("mouse", "pad"):
            for name in ("fight start", "plan set"):
                w = got[how, name][0]
                check("%s, %s: the leader (id 5) is alive, HP %d" % (how, name, w[LEADER_HP] | w[LEADER_HP + 1] << 8),
                      w[LEADER_STATUS] == 128 and w[LEADER_HP] | w[LEADER_HP + 1] << 8 > 0)
            for name in ("leader fallen", "map back"):
                w = got[how, name][0]
                check("%s, %s: the leader (id 5) is dead, HP 0, status %d" % (how, name, w[LEADER_STATUS]),
                      w[LEADER_STATUS] == 129 and w[LEADER_HP] | w[LEADER_HP + 1] << 8 == 0)
            w = got[how, "map back"][0]
            check("%s: the fight is over at the end ($F92A = 1)" % how, w[0xF92A] == 1)
sys.exit(status())
