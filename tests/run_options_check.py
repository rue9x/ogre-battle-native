#!/usr/bin/env python3
"""The world-map OPTIONS screen by mouse only (OGRE-150). Usage: run_options_check.py <ogre-exe> <install-dir>

Needs a real install (never the ROM); CTest registers it only when OGRE_TEST_INSTALL is set. From a world-map state the
scroll menu opens OPTIONS, every value box of the five rows is chosen at least once, and the screen is left. The flow runs
once with clicks and once with the pad: the five option bytes agree after every change, and the whole WRAM and the picture
agree after leaving. A right click on each of the five rows, and after the last change, leaves the same WRAM and picture
as B. The WRAM bytes left out are listed in mouse_pad.py.
"""
import sys
import tempfile

import mouse_pad
from mouse_pad import HAND, PAD, SOUND, check, compare_cancel, mouse, pad, run, same, world_state

# the setting byte of rows 0-4 (as ROW in src/game/options_screen.c)
SETTINGS = (0x165D, 0x1659, 0x165A, 0x165B, 0x165C)


def row_y(r):
    return 57 + 22 * r + 8


def box(r, v):
    """Centre of value box `v` of row `r` (rows 0-2: ON, OFF; rows 3-4: three levels)."""
    return ((134 + 18 * v) if r < 3 else (128 + 16 * v)), row_y(r)


OPEN = [
    (10, "X", [(10,) + HAND + ("r",)]),              # world map: the scroll menu
    (100, "RIGHT", [(100, 127, 105, "h")]),          # OPTIONS
    (130, "A", [(130, 127, 105, "")]),
]

# (row, value) in the order chosen; each value is one pad step from the one before it
CHANGES = [(0, 1), (1, 1), (2, 1), (3, 0), (4, 2),   # every row leaves its default
           (4, 1), (4, 0), (3, 1), (3, 2),           # the other levels
           (2, 0), (1, 0), (0, 0),                   # back to ON
           (0, 1), (1, 1), (2, 1)]                   # leave with every row changed


def flow():
    """The steps of OPEN and CHANGES, and for each change the number of steps up to and including its click."""
    steps, ends, values, row, t = list(OPEN), [], [0, 0, 0, 1, 1], 0, 250
    for r, v in CHANGES:
        while row != r:                              # the pad steps over the rows; the pointer hovers the same ones
            key = "DOWN" if r > row else "UP"
            row += 1 if r > row else -1
            steps.append((t, key, [(t, 94, row_y(row), "h")]))
            t += 30
        steps.append((t, "RIGHT" if v > values[r] else "LEFT", [(t,) + box(r, v) + ("",)]))
        values[r] = v
        ends.append((len(steps), list(values)))
        t += 30
    steps.append((t, "B", [(t,) + HAND + ("r",)]))   # leave
    return steps, ends, t + 150


def settings(w):
    return [w[a] for a in SETTINGS]


with tempfile.TemporaryDirectory() as out:
    world = world_state(out)
    steps, ends, end = flow()
    kw = dict(out=out, state=world)

    start = settings(run(frames=240, clicks=mouse(OPEN), **kw)[0])
    check("OPTIONS opens with the default settings %s" % start, start == [0, 0, 0, 1, 1])
    for n, want in ends:
        frames = steps[n - 1][0] + 20
        m = settings(run(frames=frames, clicks=mouse(steps[:n]), **kw)[0])
        p = settings(run(frames=frames, script=pad(steps[:n]), **kw)[0])
        r, v = CHANGES[ends.index((n, want))]
        check("row %d value %d: clicks %s, pad %s" % (r, v, m, p), m == want and p == want)

    m = run(frames=end, clicks=mouse(steps), **kw)
    p = run(frames=end, script=pad(steps), **kw)
    same("leave: clicks and pad end with the same WRAM and picture", m, p, SOUND + PAD)
    check("leave: the changed settings are kept", settings(m[0]) == ends[-1][1])
    idle = run(frames=end, clicks=mouse(steps[:-1]), **kw)
    check("leave: the right click leaves the OPTIONS screen", m[2] != idle[2])

    # right click against B on each of the five rows and after the last change (the menu steps are in save_mouse)
    for i in [n - 1 for n, _ in ends[:5]] + [len(steps) - 1]:
        compare_cancel("options", steps[:i + 1], steps[i][0] + 150, at=HAND, first=i, **kw)
sys.exit(mouse_pad.status())
