#!/usr/bin/env python3
"""An item bought at a stage-5 shop, mouse against pad (OGRE-185, docs/UI.md).
Usage: run_shop_check.py <ogre-exe> <install-dir> <stage5-world-map-state>

The state is the world map before stage 5 (CTest fixture stage5_map). With --click only, the script starts the stage,
sends LANS's unit to the Trade City ROSEANHELS (town 3, shop 5: CURE, HEAL, BELL, REVIVE, SUNSHINE), plays the liberation
(card question YES, card, rumour pages), the fight that the enemy brings to the headquarters, scrolls west and clicks the
unit on the town. A state is saved with the "unit / town" choice box open. From it one run uses the mouse and one the pad:
the unit window, a character's info page, BUY ITEM, CURE, amount 01, "OK?" Yes, "You got a CURE!", then the shop list and the
unit window are closed again (the map). At every step both runs give the same screenshot; at the shop list, after
the purchase and at the end they have the same WRAM apart from the pad registers, stack and scratch bytes and the sound count.
The Goth ($1578, 24 bit) drops by the price (400) and the item list ($157E, id and count) gains one CURE (id 165).
"""
import os
import sys
import tempfile

from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

state = sys.argv[3]
# The map loop is live, so a frame ends at a different instruction in the two runs: the direct-page scratch bytes $00..$1F,
# $6F, $73 and the frame flag $165F then differ (never the Goth, the item list or any other state).
SCRATCH = tuple(range(0x20)) + (0x006F, 0x0073, 0x165F)
IGNORE = SOUND + PAD + (0x00AB,) + STAGE_BUSY + SCRATCH    # $AB: high byte of the held buttons
PRICE, CURE = 400, 165


def goth(w):
    return w[0x1578] | w[0x1579] << 8 | w[0x157A] << 16


def items(w):
    return {w[0x157E + 2 * i]: w[0x157F + 2 * i] for i in range(62) if w[0x157E + 2 * i]}


def deploy(route, before):
    return [c for c in stage_route.expand(route) if int(c.split(":")[0]) < before]


def shift(clicks, d):
    return ["%d:%s" % (int(c.split(":")[0]) + d, c.split(":", 1)[1]) for c in clicks]


# From the deployment of ROUTE5 (with STAGE4_POKES, own units only): scroll west (the pointer at the left edge), the click on
# ROSEANHELS, the liberation as in the stage-5 town test (relative frames from the page), the unit's click on the town.
LIBERATION = ["300:128,100", "800:64,175", "1200:128,100", "1500:128,100", "2000:64,175"] + \
             ["%d:128,100" % t for t in range(2300, 3201, 300)] + ["3500:90,175"]
LIBERATED = 6400      # frame of the dest click's page (relative frame 0 of LIBERATION)
CLICKS = deploy(stage_route.ROUTE5, 3600) + ["3650:2,112,h", "3750:128,112,h", "3790:85,198", "4000:200,200,r"] + \
         shift(LIBERATION, LIBERATED) + ["11700:2,112,h", "11800:128,112,h", "11900:75,197"]
SAVE = 11950
TOWN = 3


def step(t, key, x, y, kind=""):
    return (t, key, [(t, x, y, kind)])


# One step: (frame after the saved state, pad button, mouse events). The pad's DOWN, DOWN, RIGHT x3 walk to the icon BUY ITEM
# (the fourth of five); the pointer visits the same places first.
STEPS = [
    step(50, "A", 118, 121),          # 0 the unit icon of the choice box: the unit window
    step(150, "UP", 103, 75, "h"),    # 1 the pad moves to the leader LANS (first character)
    step(250, "A", 103, 75),          # 2 the character: its info page
    step(350, "A", 103, 75),          # 3 the page closes (the pointer rests on the character, as the pad's hand does)
    step(450, "DOWN", 103, 91, "h"),    # 4
    step(550, "DOWN", 94, 118, "h"),     # 5 the icon bar, first icon
    step(650, "RIGHT", 112, 118, "h"),   # 6
    step(750, "RIGHT", 128, 118, "h"),   # 7
    step(850, "RIGHT", 143, 118, "h"),   # 8 BUY ITEM
    step(950, "A", 143, 118),            # 9 the shop list
    step(1100, "A", 128, 40),            # 10 CURE: amount 01
    step(1250, "A", 66, 176),            # 11 the amount
    step(1400, "A", 64, 190),            # 12 "That comes to a total of 400 Goth, OK?" Yes
    step(1650, "A", 128, 100),           # 13 "You got a CURE!"
    step(1800, "B", 128, 100, "r"),      # 14 the shop list closes
    step(1950, "B", 128, 100, "r"),      # 15 the unit window closes
]
SHOTS = [(200, "unit window"), (300, "info page"), (400, "page closed"), (900, "BUY ITEM selected"),
         (1050, "shop list"), (1200, "amount"), (1350, "OK?"), (1600, "You got a CURE"), (1750, "shop list again"),
         (1900, "unit window again"), (2050, "the map")]
POINTS = [("shop list", 1050), ("bought", 1700), ("map", 2050)]

with tempfile.TemporaryDirectory() as out:
    branch = os.path.join(out, "shop.state")
    check("the world-map state exists (run the clear test of stage 4 first)", os.path.exists(state))
    base = run(out, SAVE + 1, state=state, clicks=CLICKS, pokes=stage_route.STAGE4_POKES,
               extra=["--save-state", "%d:%s" % (SAVE, branch)])
    check("the town %d is liberated by --click only (flag 1 -> 0)" % TOWN, base[0][0x1C4D + 2 * TOWN] == 0)
    if os.path.exists(branch):
        got = {}
        for how, kw in (("mouse", {"clicks": mouse(STEPS)}), ("pad", {"script": pad(STEPS)})):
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
            diff = wram_diff(m, p, IGNORE)
            check("%s: same WRAM%s" % (name, " (%s)" % " ".join(diff[:8]) if diff else ""), not diff)
        w0 = base[0]
        for how in ("mouse", "pad"):
            w = got[how, "bought"][0]
            check("%s: Goth %d -> %d, down by the price %d" % (how, goth(w0), goth(w), PRICE),
                  goth(w) == goth(w0) - PRICE)
            check("%s: one CURE more in the item list (%d -> %d)" % (how, items(w0).get(CURE, 0), items(w).get(CURE, 0)),
                  items(w).get(CURE, 0) == items(w0).get(CURE, 0) + 1 and
                  {k: v for k, v in items(w).items() if k != CURE} == {k: v for k, v in items(w0).items() if k != CURE})
        end = got["mouse", "map"][0]
        check("leaving the shop keeps the purchase (Goth %d)" % goth(end), goth(end) == goth(w0) - PRICE)
sys.exit(status())
