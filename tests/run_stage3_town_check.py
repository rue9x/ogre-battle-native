#!/usr/bin/env python3
"""A stage-3 town liberated and a tarot card used there, mouse against pad (OGRE-164, docs/UI.md).
Usage: run_stage3_town_check.py <ogre-exe> <install-dir> <stage3-state>

The state is the world map after stage 2 (CTest fixture stage3_map). With --click only, the script starts stage 3 and
deploys TINKER's unit as tools/stage_route.py ROUTE3 does, but sends it to the town south of the headquarters (the Trade
City, town 3) and saves a state when the march starts. From that state one run uses the mouse and one the pad:
  - the town: "You liberated", "pull a card?" Yes, the card pages, "keep this card?" Yes, the rumour, "finished moving"
  - the next fight of stage 3 (the Lord's unit): command bar, TAROT CARD, the third card of the list, use it
At every screen both runs give the same screenshot. After the liberation, with the card kept, and after the card is used
they have the same WRAM apart from the pad registers, stack and scratch bytes and the sound count, the town's flag
$1C4D + 2 * 3 is clear (1 before) and the card stock $0DBE (15 ids, $FF = empty) is the same: one card more after the
town, one fewer after the fight.
"""
import os
import sys
import tempfile
from collections import Counter

from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

state = sys.argv[3]
# The deployment of ROUTE3 up to the destination choice, then: scroll south, click the town, close the menu row.
DEPLOY = [c for c in stage_route.expand(stage_route.ROUTE3) if int(c.split(":")[0]) < 4700]
TO_TOWN = ["4760:128,222,h", "4860:128,112,h", "4890:148,120", "5150:200,200,r"]
MARCH = 5250    # the march has started; the frames below count from the state saved here
FLAG = 0x1C4D + 2 * 3                 # 1 until the town is liberated
STOCK = slice(0x0DBE, 0x0DBE + 15)    # tarot cards held, as ids


def step(t, key, x, y, kind=""):
    return (t, key, [(t, x, y, kind)])


STEPS = [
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
PAD_SCRIPT = pad(STEPS)
# The rumour page (step 5) is closed by the pad two frames before the click, not one: with one, the march that follows
# starts a frame apart and the enemy units on the map end a few pixels apart.
PAD_SCRIPT[5] = "%d %d A" % (STEPS[5][0] - 2, STEPS[5][0])
SHOTS = [(2450, "liberated"), (3050, "pull a card?"), (3450, "the card"), (3750, "its effect"), (4400, "keep it?"),
         (4850, "the rumour"), (5150, "finished moving"), (6050, "met the enemy"), (6640, "command bar"),
         (6770, "card list"), (6850, "third card selected"), (6990, "the card picked"), (7100, "the card in use"),
         (7500, "after the card")]
# (name, frame): WRAM, flag and stock are compared there, while the stage map stands still
POINTS = [("liberated page", 2450), ("card kept", 6050), ("card used", 7800)]
IGNORE = SOUND + PAD + (0x00AB,) + STAGE_BUSY    # $AB: high byte of the held buttons


with tempfile.TemporaryDirectory() as out:
    march = os.path.join(out, "march.state")
    check("the stage-3 world-map state exists (run stage2_clear_mouse first)", os.path.exists(state))
    base = run(out, MARCH + 1, state=state, clicks=DEPLOY + TO_TOWN, extra=["--save-state", "%d:%s" % (MARCH, march)])
    check("the march to the town starts, by --click only", os.path.exists(march) and base[0][FLAG] == 1)
    if os.path.exists(march):
        got = {}
        for how, kw in (("mouse", {"clicks": mouse(STEPS)}), ("pad", {"script": PAD_SCRIPT})):
            for name, end in POINTS:
                shots = []
                if end == POINTS[-1][1]:
                    for f, _ in SHOTS:
                        shots += ["--shot", "%d:%s" % (f, os.path.join(out, "%s%d.png" % (how, f)))]
                got[how, name] = run(out, end, state=march, extra=shots, **kw)
        pictures = set()
        for f, name in SHOTS:
            m, p = (read(os.path.join(out, "%s%d.png" % (how, f))) for how in ("mouse", "pad"))
            check("screen \"%s\": mouse and pad the same" % name, m is not None and m == p)
            pictures.add(m)
        check("the screens differ from each other (%d of %d)" % (len(pictures), len(SHOTS)), len(pictures) >= 12)
        for name, _ in POINTS:
            m, p = got["mouse", name][0], got["pad", name][0]
            diff = wram_diff(m, p, IGNORE)
            check("%s: same WRAM%s" % (name, " (%s)" % " ".join(diff[:8]) if diff else ""), not diff)
            check("%s: same town flag and card stock" % name, m[FLAG] == p[FLAG] and m[STOCK] == p[STOCK])
        cards = [[c for c in w[STOCK] if c != 0xFF] for w in [base[0]] + [got["mouse", n][0] for n, _ in POINTS[1:]]]
        check("the town is liberated (flag 1 -> 0)", got["mouse", "card kept"][0][FLAG] == 0)
        check("the town's card is kept (stock %s -> %s)" % (cards[0], cards[1]),
              len(cards[1]) == len(cards[0]) + 1 and not Counter(cards[0]) - Counter(cards[1]))
        check("the third card is used up (stock %s -> %s)" % (cards[1], cards[2]),
              cards[2] == cards[1][:2] + cards[1][3:])
sys.exit(status())
