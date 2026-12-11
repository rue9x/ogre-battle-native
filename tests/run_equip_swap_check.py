"""Equip swap of the army by mouse, mouse against pad (OGRE-201, docs/UI.md).
Usage: run_equip_swap_check.py <ogre-exe> <install-dir>

Start: tools/army_route.py cold boot (--click only), item list SONIC 2, DURANDAL 2, CURE 3 set by a test-only poke. The Lord
gets SONIC (EQUIP ITEM, first row), then DURANDAL (second row): the game swaps ("A SONIC was removed, and a DURANDAL equipped"),
SONIC returns to the item list. Played once by mouse, once by pad; same screenshots and WRAM apart from pad registers, stack
and scratch bytes.
"""
import os
import sys
import tempfile

from mouse_pad import exe, inst, PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import army_route    # tools/, on the path through mouse_pad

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

# After the first equip the game shows the unit's info page (it waits for A or B; a click closes it) and then the item list
# again, the hand back on the first row (the pad's cursor; the pointer of the closing click must not rest on a row, or the hover
# moves the hand there, which was the divergence seen in OGRE-198). The second equip picks the second row from there: no icon click.
T2 = S + 800
STEPS = equip(1) + [(T2, "A", [(T2, 128, 100, "")])]
STEPS += equip(2, T2 + 150)[1:]     # drops its icon click: the list is already open
# The old item goes back to the item list only when the info page is closed (checked below): one more click, off the rows.
STEPS.append((STEPS[-1][0] + 100, "A", [(STEPS[-1][0] + 100, 128, 100, "")]))
END = STEPS[-1][0] + 150
SHOTS = [t - 10 for t, _, _ in STEPS] + [END - 1]

with tempfile.TemporaryDirectory() as out:
    start = army_route.build_start(exe, inst, out)
    check("the stage map is reached by --click only", os.path.exists(start))
    army_route.ITEM_LIST = HELD
    start = army_route.build_item_state(exe, inst, out, start)
    got = {}
    for how, kw in (("mouse", {"clicks": mouse(STEPS)}), ("pad", {"script": pad(STEPS)})):
        shots = []
        for f in SHOTS:
            shots += ["--shot", "%d:%s" % (f, os.path.join(out, "%s%d.png" % (how, f)))]
        got[how] = run(out, END + 1, state=start, extra=shots, **kw)
    base = run(out, 6, state=start)[0]
    pictures = set()
    for f in SHOTS:
        m, p = (read(os.path.join(out, "%s%d.png" % (how, f))) for how in ("mouse", "pad"))
        check("screen at frame %d: mouse and pad the same" % f, m is not None and m == p)
        pictures.add(m)
    check("the screens differ from each other (%d of %d)" % (len(pictures), len(SHOTS)), len(pictures) >= len(SHOTS) // 2)
    m, p = got["mouse"][0], got["pad"][0]
    diff = wram_diff(m, p, IGNORE)
    check("end: same WRAM%s" % (" (%s)" % " ".join(diff[:8]) if diff else ""), not diff)
    check("Goth unchanged", goth(m) == goth(base))
    check("DURANDAL is equipped, SONIC is not: %02X" % m[EQUIP], m[EQUIP] == DURANDAL)
    want = dict(items(base))
    want[DURANDAL] -= 1
    check("item list %s: DURANDAL -1, the removed SONIC back (as held: 2)" % items(m), items(m) == want)
    check("the pad run gives the same item list", items(p) == items(m))
sys.exit(status())
