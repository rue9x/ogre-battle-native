#!/usr/bin/env python3
"""Shop and item flows of the army by mouse, mouse against pad (OGRE-198, docs/UI.md).
Usage: run_shop_items_check.py <ogre-exe> <install-dir> <variant>

No state is needed: tools/army_route.py plays a cold boot with --click only (name FIRESEAL, stage 29) and saves the stage map
(300000 Goth, a shop on each of its five towns owned by the player: the one preparation of that route). The unit of the Lord
stands on town 0. A variant starts from that state, or from the item icon row of the map's X menu with an item list set by
a test-only poke (build_item_state), and is played once by mouse and once by pad. Both runs give the same screenshot at every
step and the same WRAM at the end apart from the pad registers, stack and scratch bytes and the sound count. The mouse runs send
no pad input.
  buy_heal3   BUY ITEM, the second item of the list (HEAL), amount 3 with the wheel (pad: DOWN twice)
  buy_shop7   the shop of town 0 is set to shop 7 (poke at the start of the run, setup only): other stock, its last item
  buy_shop28  the same with shop 28
  sell_cure2  SELL ITEM, CURE (3 held), amount 2: Goth +2 x 200
  sell_sonic  SELL ITEM, SONIC (equipment), amount 1
  equip_sonic EQUIP ITEM, SONIC, the unit, its leader, the status page, "Are you sure?" Yes
  equip_durandal  the same with DURANDAL, the second item of the list
"""
import os
import sys
import tempfile

from mouse_pad import exe, inst, PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import army_route    # tools/, on the path through mouse_pad

variant = sys.argv[3]
SCRATCH = tuple(range(0x20)) + (0x006F, 0x0073, 0x0106, 0x011A, 0x011B, 0x011E, 0x011F, 0x165F)
IGNORE = SOUND + PAD + (0x00AB,) + STAGE_BUSY + SCRATCH
GOTH, ITEMS, EQUIP, SHOP = 0x1578, 0x157E, 0xF5BC, 0x1C25
CURE, SONIC, DURANDAL, HEAL = 165, 1, 2, 166
HELD = ((SONIC, 2), (DURANDAL, 2), (CURE, 3))     # item list of the item variants (test-only setup)


def goth(w):
    return w[GOTH] | w[GOTH + 1] << 8 | w[GOTH + 2] << 16


def items(w):
    return {w[ITEMS + 2 * i]: w[ITEMS + 1 + 2 * i] for i in range(62) if w[ITEMS + 2 * i]}


def step(t, key, x, y, kind=""):
    # a hover first, as a list takes a click only when the pointer was over it for a frame
    return (t, key, [(t - 20, x, y, "h"), (t, x, y, kind)] if kind != "h" else [(t, x, y, "h")])


S = 60       # frames the item row needs after a state load
# The shop, from the stage map: the unit (the pad's cursor rests on 128,112), its icon, the window's icon bar (the hand rests on
# the first icon), BUY ITEM (the third icon), then the list (rows 16 apart from y=40), the amount, "OK?" Yes, the message.
SHOP_HEAD = [step(50, "A", 128, 112), step(150, "A", 118, 121), step(250, "RIGHT", 119, 118, "h"),
             step(350, "RIGHT", 135, 118, "h"), step(450, "A", 135, 118)]


def buy(row, more, t=700):
    s = []
    for i in range(1, row):                                   # the pad walks down the list, the pointer visits the rows
        s.append(step(t - 40 * (row - i), "DOWN", 128, 24 + 16 * (i + 1), "h"))
    s.append(step(t, "A", 128, 24 + 16 * row))                # the list row
    for i in range(more):                                     # amount: the wheel (pointer off the digits) / DOWN
        s.append((t + 100 + 30 * i, "DOWN", [(t + 100 + 30 * i, 128, 100, "u")]))
    t += 150 + 30 * more
    return s + [step(t, "A", 66, 176), step(t + 150, "A", 64, 190), step(t + 350, "A", 128, 100)]


def sell(row, more):
    s = [step(S, "RIGHT", 119, 118, "h"), step(S + 30, "A", 119, 118)]
    t = S + 150
    for i in range(row - 1):
        s.append(step(t, "DOWN", 110, 28 + 16 * (i + 1), "h"))
        t += 20
    s.append(step(t, "A", 110, 28 + 16 * (row - 1)))
    t += 100
    for i in range(more):
        s.append((t, "DOWN", [(t, 128, 100, "u")]))
        t += 40
    return s + [step(t, "A", 66, 176), step(t + 90, "A", 128, 100), step(t + 170, "A", 64, 176)]


def equip(row, t=S):
    # the unit window's hand appears with the first click in it, the second picks the leader (right column, where the pad's hand rests)
    head = [(t, "A", [(t, 103, 118, "h"), (t + 20, 103, 118, "")])]
    head += [(t + 100, "DOWN", [(t + 100, 110, 12 + 16 * row, "h")])] * (row - 1)     # the pad walks to the row
    return head + [
            (t + 150, "A", [(t + 140, 110, 12 + 16 * row, "h"), (t + 150, 110, 12 + 16 * row, "")]),
            (t + 240, "A", [(t + 240, 128, 60, "")]),
            (t + 300, "A", [(t + 290, 128, 112, "h"), (t + 300, 128, 112, "")]),
            (t + 400, "A", [(t + 400, 104, 63, "")]),
            (t + 450, "A", [(t + 430, 140, 70, "h"), (t + 450, 140, 70, "")]),
            (t + 520, "A", [(t + 520, 128, 100, "")]),
            (t + 570, "A", [(t + 570, 128, 100, "")]),
            (t + 660, "A", [(t + 650, 64, 176, "h"), (t + 660, 64, 176, "")]),
            (t + 740, "A", [(t + 740, 128, 100, "")])]


POKES, KIND = [], "map"
if variant == "buy_heal3":
    STEPS = SHOP_HEAD + buy(2, 2)
elif variant in ("buy_shop7", "buy_shop28"):
    POKES = ["5:%04X=%s" % (SHOP + 2 * t, variant[8:]) for t in range(5)]
    STEPS = SHOP_HEAD + buy(5, 0)
elif variant == "sell_cure2":
    KIND, STEPS = "items", sell(3, 1)
elif variant == "sell_sonic":
    KIND, STEPS = "items", sell(1, 0)
elif variant == "equip_sonic":
    KIND, STEPS = "items", equip(1)
elif variant == "equip_durandal":
    KIND, STEPS = "items", equip(2)
else:
    sys.exit("unknown variant " + variant)
END = STEPS[-1][0] + 150
SHOTS = [t - 10 for t, _, _ in STEPS] + [END - 1]

with tempfile.TemporaryDirectory() as out:
    start = army_route.build_start(exe, inst, out)
    check("the stage map is reached by --click only", os.path.exists(start))
    if KIND == "items":
        army_route.ITEM_LIST = HELD
        start = army_route.build_item_state(exe, inst, out, start)
    got = {}
    for how, kw in (("mouse", {"clicks": mouse(STEPS)}), ("pad", {"script": pad(STEPS)})):
        shots = []
        for f in SHOTS:
            shots += ["--shot", "%d:%s" % (f, os.path.join(out, "%s%d.png" % (how, f)))]
        got[how] = run(out, END + 1, state=start, pokes=POKES, extra=shots, **kw)
    base = run(out, 6, state=start, pokes=POKES)[0]
    pictures = set()
    for f in SHOTS:
        m, p = (read(os.path.join(out, "%s%d.png" % (how, f))) for how in ("mouse", "pad"))
        check("screen at frame %d: mouse and pad the same" % f, m is not None and m == p)
        pictures.add(m)
    check("the screens differ from each other (%d of %d)" % (len(pictures), len(SHOTS)), len(pictures) >= len(SHOTS) // 2)
    m, p = got["mouse"][0], got["pad"][0]
    diff = wram_diff(m, p, IGNORE)
    check("end: same WRAM%s" % (" (%s)" % " ".join(diff[:8]) if diff else ""), not diff)
    w0 = base
    # what each variant must do to the game's own state (the same in the pad run, as the WRAM is equal)
    gain = {"buy_heal3": (-3 * 700, {HEAL: 3}), "buy_shop7": (-82000, {136: 1}), "buy_shop28": (-36000, {182: 1}),
            "sell_cure2": (400, {CURE: -2}), "sell_sonic": (66000, {SONIC: -1}),
            "equip_sonic": (0, {SONIC: -1}), "equip_durandal": (0, {DURANDAL: -1})}[variant]
    want = dict(items(w0))
    for k, d in gain[1].items():
        want[k] = want.get(k, 0) + d
    check("%s: Goth %d -> %d (%+d)" % (variant, goth(w0), goth(m), gain[0]), goth(m) == goth(w0) + gain[0])
    check("%s: item list %s" % (variant, items(m)), items(m) == {k: v for k, v in want.items() if v})
    if variant.startswith("equip"):
        want_id = SONIC if variant == "equip_sonic" else DURANDAL
        check("%s: item %d is in the leader's equipment list" % (variant, want_id), m[EQUIP] == want_id)
sys.exit(status())
