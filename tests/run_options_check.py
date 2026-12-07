#!/usr/bin/env python3
"""The two OPTIONS screens by mouse only. Usage: run_options_check.py <ogre-exe> <install-dir> [stage]

Needs a real install (never the ROM); CTest registers it only when OGRE_TEST_INSTALL is set. Without "stage" it checks the
world-map screen (04:AE41, scroll menu, OGRE-150); with "stage" the panel of the stage map's X menu (06:BBF7, OGRE-151).
The screen is opened from a state built from a cold boot with clicks, every value box of the five rows is chosen at least
once, and the screen is left. The flow runs once with clicks and once with the pad: the five option bytes agree after every
change, hovering a row gives the same WRAM and picture as UP/DOWN, and the whole WRAM and the picture agree after leaving.
A right click on each of the five rows, and after the last change, leaves the same WRAM and picture as B. The WRAM bytes
left out are listed in mouse_pad.py.
"""
import os
import sys
import tempfile

import mouse_pad
from mouse_pad import HAND, PAD, SOUND, STAGE_BUSY, check, compare_cancel, mouse, pad, run, same, world_state
import stage_route

STAGE = sys.argv[3:] == ["stage"]
IGNORE = STAGE_BUSY if STAGE else ()
# the setting byte of rows 0-4 (as ROW in src/game/options_screen.c)
SETTINGS = (0x165D, 0x1659, 0x165A, 0x165B, 0x165C)
STAGE_MAP = 12150    # frame of stage_route on the stage-0 map, before the first order
CURSOR = (198, 108)  # on the stage-map cursor as it rests there, as HAND on the world map

if STAGE:
    AT, FIRST_ROW_Y, ROW_PITCH = CURSOR, 18, 24      # map_row_y in options_screen.c
    # stage map: the X menu, on ITEMS. The map answers a click SETTLE_FRAMES (world_map.c) later, so it comes 3 frames early
    OPEN = [(10, "X", [(7,) + AT + ("r",)])]
    OPEN += [(100 + 30 * i, "RIGHT", [(100 + 30 * i, 112 + 16 * i, 119, "h")]) for i in range(4)]
    OPEN += [(220, "A", [(220, 160, 119, "")])]      # OPTIONS, the fifth icon
else:
    AT, FIRST_ROW_Y, ROW_PITCH = HAND, 57, 22        # row_y in options_screen.c
    OPEN = [
        (10, "X", [(10,) + AT + ("r",)]),            # world map: the scroll menu
        (100, "RIGHT", [(100, 127, 105, "h")]),      # OPTIONS
        (130, "A", [(130, 127, 105, "")]),
    ]


def row_y(r):
    return FIRST_ROW_Y + ROW_PITCH * r + 8


def box(r, v):
    """Centre of value box `v` of row `r` (rows 0-2: ON, OFF; rows 3-4: three levels)."""
    return ((134 + 18 * v) if r < 3 else (128 + 16 * v)), row_y(r)


def stage_state(out):
    """A stage-0 map state built from a cold boot with the clicks of tools/stage_route.py."""
    state = os.path.join(out, "map.state")
    boot = [c for c in stage_route.expand() if int(c.split(":")[0]) < STAGE_MAP]
    run(out, STAGE_MAP + 5, clicks=boot, extra=["--save-state", "%d:%s" % (STAGE_MAP, state)])
    check("stage-map state was built", os.path.exists(state))
    return state


# (row, value) in the order chosen; one click each, one pad step per level of difference
CHANGES = [(0, 1), (1, 1), (2, 1), (3, 0), (4, 2),   # every row leaves its default
           (4, 1), (4, 0), (3, 1), (3, 2),           # the other levels
           (3, 0), (4, 2),                           # two levels with one click
           (2, 0), (1, 0), (0, 0),                   # back to ON
           (0, 1), (1, 1), (2, 1)]                   # leave with every row changed


def flow():
    """The steps of OPEN and CHANGES; for each change and each row hover the number of steps up to and including it."""
    steps, ends, hovers, values, row, t = list(OPEN), [], [], [0, 0, 0, 1, 1], 0, OPEN[-1][0] + 120
    for r, v in CHANGES:
        while row != r:                              # the pad steps over the rows; the pointer hovers the same ones
            key = "DOWN" if r > row else "UP"
            row += 1 if r > row else -1
            steps.append((t, key, [(t, 94, row_y(row), "h")]))
            hovers.append((len(steps), row))
            t += 30
        key = "RIGHT" if v > values[r] else "LEFT"
        for _ in range(abs(v - values[r]) - 1):      # the pad alone; the click comes with the last press
            steps.append((t, key, []))
            t += 30
        steps.append((t, key, [(t,) + box(r, v) + ("",)]))
        values[r] = v
        ends.append((len(steps), list(values)))
        t += 30
    steps.append((t, "B", [(t,) + AT + ("r",)]))     # leave
    return steps, ends, hovers, t + 150


def settings(w):
    return [w[a] for a in SETTINGS]


with tempfile.TemporaryDirectory() as out:
    state = stage_state(out) if STAGE else world_state(out)
    steps, ends, hovers, end = flow()
    kw = dict(out=out, state=state)

    start = settings(run(frames=OPEN[-1][0] + 110, clicks=mouse(OPEN), **kw)[0])
    check("OPTIONS opens with the default settings %s" % start, start == [0, 0, 0, 1, 1])
    for n, want in ends:
        frames = steps[n - 1][0] + 20
        m = settings(run(frames=frames, clicks=mouse(steps[:n]), **kw)[0])
        p = settings(run(frames=frames, script=pad(steps[:n]), **kw)[0])
        r, v = CHANGES[ends.index((n, want))]
        check("row %d value %d: clicks %s, pad %s" % (r, v, m, p), m == want and p == want)

    row_byte = 0x0474 if STAGE else 0x00CC           # highlighted row (the direct page of 04:AE41 is 0)
    for n, row in hovers[:4] + [next(h for h in hovers if h[1] == 0)]:     # down to row 4, and back up to row 0
        frames = steps[n - 1][0] + 20
        m = run(frames=frames, clicks=mouse(steps[:n]), **kw)
        p = run(frames=frames, script=pad(steps[:n]), **kw)
        check("hover highlights row %d" % row, m[0][row_byte] == row)
        same("hover on row %d is the same as UP/DOWN" % row, m, p, SOUND + PAD + IGNORE)

    m = run(frames=end, clicks=mouse(steps), **kw)
    p = run(frames=end, script=pad(steps), **kw)
    same("leave: clicks and pad end with the same WRAM and picture", m, p, SOUND + PAD + IGNORE)
    check("leave: the changed settings are kept", settings(m[0]) == ends[-1][1])
    idle = run(frames=end, clicks=mouse(steps[:-1]), **kw)
    check("leave: the right click leaves the OPTIONS screen", m[2] != idle[2])

    # right click against B on each of the five rows and after the last change (the menu steps are in save_mouse)
    for i in [n - 1 for n, _ in ends[:5]] + [len(steps) - 1]:
        compare_cancel("options", steps[:i + 1], steps[i][0] + 150, at=AT, first=i, ignore=IGNORE, **kw)
sys.exit(mouse_pad.status())
