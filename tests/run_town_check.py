#!/usr/bin/env python3
"""A town liberated and a tarot card used there, mouse against pad (OGRE-164, OGRE-168, docs/UI.md).
Usage: run_town_check.py <ogre-exe> <install-dir> <world-map-state> <stage3|stage4|stage5> [nopull|nokeep|dest]

The state is the world map before the stage (CTest fixtures stage3_map, stage4_map). With --click only, the script starts
the stage, sends one unit to a town as tools/stage_route.py deploys it and saves a state shortly before the town screens.
From that state one run uses the mouse and one the pad:
  stage3: TINKER's unit and the Trade City LOLAIMA (town 3). "You liberated", the card, the rumour, then the card is used
          in the next fight (the Lord's unit): the third card of the list.
  stage4: LANS's unit and the Free City ANTALYA (town 5), after the fights of the march. "You liberated", the card, the
          talk with Sirius, then the pulled card is used in the next fight of that unit at the town. The unit is
          strengthened first (stage_route.STAGE4_POKES), as in the stage-4 clear.
  stage5: LANS's unit and the Self-Ruled City TALKA (town 2), clicked in the view the deployment leaves (no scroll). The
          steps are those of stage 4 (card DEVIL, rumour pages, "finished moving"); an enemy unit then comes to the town by
          itself, and the second card of the list is used in that fight. STAGE4_POKES strengthen the unit, as in the clear.
At every screen both runs give the same screenshot. After the liberation, with the card kept, and after the card is used
they have the same WRAM apart from the pad registers, stack and scratch bytes and the sound count, the town's flag
$1C4D + 2 * town is clear (1 before) and the card stock $0DBE (15 ids, $FF = empty) is the same: one card more after the
town, one fewer after the fight.
With nopull or nokeep (stage 3 only, OGRE-170) the flow ends after "finished moving": nopull answers NO to "pull a card?",
nokeep pulls and answers NO to "keep this card?" (the pad moves RIGHT to NO, as the mouse hovers it first). The card
stock is the same as before the town, and the flag is clear.
With dest (stage 3 only, OGRE-181) the state is saved before the destination is chosen (map scrolled south), and the
branch picks LOLAIMA itself: the mouse clicks 149,121, the pad holds RIGHT and DOWN to the same place and presses A. Then the
flow of the plain stage 3 test runs. WRAM may differ in the widget focus bytes and two frame counts (IGNORE_DEST).
"""
import os
import sys
import tempfile
from collections import Counter

from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

state, stage = sys.argv[3:5]
variant = sys.argv[5] if len(sys.argv) > 5 else ""
STOCK = slice(0x0DBE, 0x0DBE + 15)    # tarot cards held, as ids
IGNORE = SOUND + PAD + (0x00AB,) + STAGE_BUSY    # $AB: high byte of the held buttons
# dest: the menu row closed by a right click leaves the widget focus ($0474/$0476/$04F0 and its table $0500..$0507)
# elsewhere than after the pad's B, and the frame counts $0A and $14E9 one off on the liberation page, until the next fight
# rebuilds them (OGRE-181; no pad timing tried made them equal)
IGNORE_DEST = (0x000A, 0x0474, 0x0476, 0x04F0, 0x14E9) + tuple(range(0x0500, 0x0508))


def step(t, key, x, y, kind=""):
    return (t, key, [(t, x, y, kind)])


def deploy(route, before):
    return [c for c in stage_route.expand(route) if int(c.split(":")[0]) < before]


def stage3_no(which):
    # Same march as stage3(). NO is the right-hand entry of the list at x 90: the pad goes RIGHT, A.
    clicks = deploy(stage_route.ROUTE3, 4700) + ["4760:128,222,h", "4860:128,112,h", "4890:148,120", "5150:200,200,r"]
    steps = [step(2500, "A", 128, 100)]    # "You liberated the Trade City"
    shots = [(2450, "liberated")]
    if which == "nopull":
        steps += [step(3050, "RIGHT", 90, 175, "h"), step(3100, "A", 90, 175)]    # "pull a card?" No
        shots += [(3040, "pull a card?"), (3090, "No selected")]
    else:
        steps += [step(3100, "A", 64, 175), step(3500, "A", 128, 100), step(3800, "A", 128, 100),
                  step(4450, "RIGHT", 90, 175, "h"), step(4500, "A", 90, 175)]    # Yes, the card, its effect, No
        shots += [(3050, "pull a card?"), (3450, "the card"), (3750, "its effect"), (4400, "keep it?"),
                  (4490, "No selected")]
    rumour = len(steps)
    steps += [step(4900, "A", 128, 100), step(5200, "A", 128, 100)]    # the rumour, "finished moving"
    shots += [(4850, "the rumour"), (5150, "finished moving"), (5500, "after the town")]
    script = pad(steps)
    script[rumour] = "%d %d A" % (steps[rumour][0] - 2, steps[rumour][0])    # as in stage3()
    return dict(clicks=clicks, pokes=(), save=5250, town=3, steps=steps, script=script, shots=shots,
                points=[("liberated page", 2450), ("town done", 5500)], used=None)


DEST_OFF = 365                  # the branch is saved 365 frames before the march of stage3_map starts
DEST_AT, DEST_CLOSE = 25, 265   # frames of the destination A and of the close of the menu row after it
DEST_XY = (149, 121)


def stage3(dest=False):
    # The deployment of ROUTE3 up to the destination choice, then: scroll south, click the town, close the menu row.
    # With dest the state is saved with the map scrolled and the destination still to be chosen (frame 4885), and the
    # branch makes that choice and closes the menu row (OGRE-181); every later frame is that much further on.
    clicks = deploy(stage_route.ROUTE3, 4700) + ["4760:128,222,h", "4860:128,112,h", "4890:148,120", "5150:200,200,r"]
    off = DEST_OFF if dest else 0
    steps = [
        step(2500, "A", 128, 100),    # 0 "You liberated the Trade City"
        step(3100, "A", 64, 175),     # 1 "Do you wish to pull a card?" Yes
        step(3500, "A", 128, 100),    # 2 the card
        step(3800, "A", 128, 100),    # 3 what it does to the unit
        step(4500, "A", 64, 175),     # 4 "Do you wish to keep this card?" Yes
        step(4900, "A", 128, 100),    # 5 the rumour of the town
        step(5200, "A", 128, 100),    # 6 "TINKER's Unit has finished moving"
        step(6100, "A", 90, 175),     # 7 "A's unit has met with the enemy!"
        step(6480, "A", 200, 200, "r"),    # 8 the command bar
        step(6650, "A", 104, 118),    # 9 TAROT CARD
        step(6780, "DOWN", 80, 48, "h"),   # 10 down the card list
        step(6820, "DOWN", 80, 60, "h"),   # 11 the third card
        step(6860, "A", 80, 60),      # 12 pick it
        step(7000, "A", 80, 60),      # 13 use it
    ]
    steps = [(t + off, k, [(f + off, x, y, c) for f, x, y, c in cl]) for t, k, cl in steps]
    script = pad(steps)
    # The rumour page (step 5) is closed by the pad two frames before the click, not one: with one, the march that
    # follows starts a frame apart and the enemy units on the map end a few pixels apart.
    script[5] = "%d %d A" % (steps[5][0] - 2, steps[5][0])
    shots = [(2450, "liberated"), (3050, "pull a card?"), (3450, "the card"), (3750, "its effect"), (4400, "keep it?"),
             (4850, "the rumour"), (5150, "finished moving"), (6050, "met the enemy"), (6640, "command bar"),
             (6770, "card list"), (6850, "third card selected"), (6990, "the card picked"), (7100, "the card in use"),
             (7500, "after the card")]
    # (name, frame): WRAM, flag and stock are compared there, while the stage map stands still
    points = [("liberated page", 2450), ("card kept", 6050), ("card used", 7800)]
    shots = [(f + off, n) for f, n in shots]
    points = [(n, f + off) for n, f in points]
    save = 5250
    if dest:
        # The march starts at frame 5250 of the mouse run; here the destination is picked in the branch. The pad holds
        # RIGHT for 12 frames and DOWN for 6, from frame 4, from the map cursor's rest (128,112): it ends at 149,121, where
        # the mouse clicks. The start frame of the pad moves and the frames of its B are frame-sensitive: found by search.
        clicks, save = clicks[:-2], 4885
        go = [step(DEST_AT, "A", *DEST_XY), step(DEST_CLOSE, "B", *DEST_XY, "r")]
        steps = go + steps
        script = ["4 16 RIGHT", "4 10 DOWN"] + ["%d %d A" % (DEST_AT - 1, DEST_AT + 1)] + ["%d %d B" % (DEST_CLOSE, DEST_CLOSE + 1)] + script
        shots = [(DEST_AT + 60, "destination set")] + shots
        points = [("destination set", DEST_AT + 60)] + points
    # the march starts at frame 5250; the used card is the third of the list
    return dict(clicks=clicks, pokes=(), save=save, town=3, steps=steps, script=script, shots=shots, points=points,
                used=2)


def stage4():
    # LANS's unit as in ROUTE4, then: scroll east and a little north, click the town, close the menu row, and close the
    # message pages of the march and its fights (a click on nothing does nothing).
    clicks = (deploy(stage_route.ROUTE4, 3600)
              + ["3678:253,100,h", "3718:128,2,h", "3748:128,112,h", "3860:160,114", "4150:200,200,r"]
              + ["%d:90,175" % f for f in range(5700, 13700, 400)])
    steps = [
        step(400, "A", 128, 100),     # 0 "You liberated the Free City ANTALYA"
        step(1000, "A", 64, 175),     # 1 "Do you wish to pull a card?" Yes
        step(1700, "A", 128, 100),    # 2 the card (DEATH)
        step(2100, "A", 128, 100),    # 3 what it does to the reputation
        step(2600, "A", 64, 175),     # 4 "Do you wish to keep this card?" Yes
    ] + [step(t, "A", 128, 100) for t in range(3100, 6101, 500)] + [    # 5-11 the pages of Sirius
        step(6600, "A", 128, 100),    # 12 "LANS's Unit has finished moving"
        step(7600, "A", 128, 100),    # 13 "LANS's unit has met with the enemy!"
        step(7980, "A", 200, 200, "r"),    # 14 the command bar
        step(8200, "A", 104, 118),    # 15 TAROT CARD
        step(8400, "DOWN", 80, 48, "h"),   # 16 the second card
        step(8500, "A", 80, 48),      # 17 pick it
        step(8700, "A", 80, 48),      # 18 use it
    ]
    script = pad(steps)
    # The pad moves down the card list (step 16) three frames before the click's hover, not one: with one, the bytes
    # $0A, $14E9 and $165F (frame counts) end apart on the map after the fight, with the same screens.
    script[16] = "%d %d DOWN" % (steps[16][0] - 3, steps[16][0] - 1)
    shots = [(350, "liberated"), (950, "pull a card?"), (1600, "the card"), (2050, "its effect"), (2500, "keep it?")]
    shots += [(3050 + 500 * i, "Sirius, page %d" % (i + 1)) for i in range(7)]
    shots += [(6550, "finished moving"), (7500, "met the enemy"), (8100, "command bar"), (8300, "card list"),
              (8450, "second card selected"), (8600, "the card picked"), (9000, "the card in use"),
              (9800, "after the card"), (12600, "the map after the fight")]
    points = [("liberated page", 350), ("card kept", 7500), ("card used", 12600)]
    return dict(clicks=clicks, pokes=stage_route.STAGE4_POKES, save=13700, town=5, steps=steps, script=script,
                shots=shots, points=points, used=1)


def stage5():
    # LANS's unit as in ROUTE5 (with STAGE4_POKES, own units only), then: the destination click on TALKA (town 2) in the
    # view the deployment leaves, no scroll; close the menu row; the march meets no enemy before the town.
    clicks = deploy(stage_route.ROUTE5, 3600) + ["3700:10,152", "4000:200,200,r"]
    steps = [
        step(300, "A", 128, 100),     # 0 "You liberated the Self-Ruled City TALKA"
        step(800, "A", 64, 175),      # 1 "Do you wish to pull a card?" Yes
        step(1200, "A", 128, 100),    # 2 the card (DEVIL)
        step(1500, "A", 128, 100),    # 3 what it does to the reputation
        step(2000, "A", 64, 175),     # 4 "Do you wish to keep this card?" Yes
    ] + [step(t, "A", 128, 100) for t in range(2300, 3201, 300)] + [    # 5-8 the rumour, "finished moving"
        step(6000, "A", 90, 175),     # 9 "A's unit has met with the enemy!" (it comes to the town by itself)
        step(6400, "A", 200, 200, "r"),    # 10 the command bar
        step(6600, "A", 104, 118),    # 11 TAROT CARD
        step(6800, "DOWN", 80, 48, "h"),   # 12 the second card
        step(6900, "A", 80, 48),      # 13 pick it
        step(7100, "A", 80, 48),      # 14 use it
    ]
    script = pad(steps)
    # The page before "finished moving" (step 7) is closed by the pad two frames before the click, not one: with one, the
    # enemy unit that comes to the town ends a few pixels apart ($18C7.., $18F1..), with the same screens.
    script[7] = "%d %d A" % (steps[7][0] - 2, steps[7][0])
    shots = [(250, "liberated"), (750, "pull a card?"), (1100, "the card"), (1450, "its effect"), (2000, "keep it?"),
             (2250, "the rumour"), (3150, "finished moving"), (5900, "met the enemy"),
             (6350, "command bar"), (6550, "card list"), (6750, "card list, 2nd"), (6850, "second card selected"),
             (7050, "the card picked"), (7200, "the card in use"), (7800, "after the card")]
    points = [("liberated page", 250), ("card kept", 5900), ("card used", 7800)]
    return dict(clicks=clicks, pokes=stage_route.STAGE4_POKES, save=4660, town=2, steps=steps, script=script,
                shots=shots, points=points, used=1)


s = stage3_no(variant) if variant not in ("", "dest") else stage3(variant == "dest") if stage == "stage3" else stage4() if stage == "stage4" else stage5()
flag = 0x1C4D + 2 * s["town"]     # 1 until the town is liberated
SHOTS, POINTS = s["shots"], s["points"]

with tempfile.TemporaryDirectory() as out:
    branch = os.path.join(out, "town.state")
    check("the world-map state exists (run the clear test of the stage before first)", os.path.exists(state))
    base = run(out, s["save"] + 1, state=state, clicks=s["clicks"], pokes=s["pokes"],
               extra=["--save-state", "%d:%s" % (s["save"], branch)])
    check("the march to the town is played by --click only", os.path.exists(branch) and base[0][flag] == 1)
    if os.path.exists(branch):
        got = {}
        for how, kw in (("mouse", {"clicks": mouse(s["steps"])}), ("pad", {"script": s["script"]})):
            for name, end in POINTS:
                shots = []
                if end == POINTS[-1][1]:
                    for f, _ in SHOTS:
                        shots += ["--shot", "%d:%s" % (f, os.path.join(out, "%s%d.png" % (how, f)))]
                got[how, name] = run(out, end + 1, state=branch, extra=shots, **kw)
        pictures = set()
        for f, name in SHOTS:
            m, p = (read(os.path.join(out, "%s%d.png" % (how, f))) for how in ("mouse", "pad"))
            check("screen \"%s\": mouse and pad the same" % name, m is not None and m == p)
            pictures.add(m)
        check("the screens differ from each other (%d of %d)" % (len(pictures), len(SHOTS)),
              len(pictures) >= len(SHOTS) - 2)
        for name, _ in POINTS:
            m, p = got["mouse", name][0], got["pad", name][0]
            diff = wram_diff(m, p, IGNORE + (IGNORE_DEST if variant == "dest" and name != POINTS[-1][0] else ()))
            check("%s: same WRAM%s" % (name, " (%s)" % " ".join(diff[:8]) if diff else ""), not diff)
            check("%s: same town flag and card stock" % name, m[flag] == p[flag] and m[STOCK] == p[STOCK])
        if variant not in ("", "dest"):
            end = got["mouse", "town done"][0]
            check("the town is liberated (flag 1 -> 0)", end[flag] == 0)
            check("the card stock is unchanged: %s" % [c for c in base[0][STOCK] if c != 0xFF],
                  end[STOCK] == base[0][STOCK])
            sys.exit(status())
        cards = [[c for c in w[STOCK] if c != 0xFF] for w in [base[0]] + [got["mouse", n][0] for n, _ in POINTS[-2:]]]
        check("the town is liberated (flag 1 -> 0)", got["mouse", "card kept"][0][flag] == 0)
        check("the town's card is kept (stock %s -> %s)" % (cards[0], cards[1]),
              len(cards[1]) == len(cards[0]) + 1 and not Counter(cards[0]) - Counter(cards[1]))
        i = s["used"]
        check("the card picked from the list is used up (stock %s -> %s)" % (cards[1], cards[2]),
              cards[2] == cards[1][:i] + cards[1][i + 1:])
        if stage != "stage3":
            check("the used card is the one pulled at the town", list(Counter(cards[1]) - Counter(cards[0]))
                  == [cards[1][i]])
sys.exit(status())
