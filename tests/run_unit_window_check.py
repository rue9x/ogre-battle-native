#!/usr/bin/env python3
"""The unit windows of the stage map by mouse only (docs/UI.md). Usage: run_unit_window_check.py <ogre-exe> <install-dir> [enemy|large|boss]

Needs a real install (never the ROM); CTest registers it only when OGRE_TEST_INSTALL is set. The window of the Lord's unit
is opened on the stage-0 map from a cold boot with the clicks of tools/stage_route.py. MOVE is covered by the stage
routes; every other widget is worked here: TACTICS (all four plans), EDIT with FORMATION, ERASE CHARACTER and CHANGE
CLASS, the character status cards and the header. Each flow runs with clicks and with the pad from the same state:
after every step the WRAM and the picture agree, and a right click at any step equals B there. The WRAM bytes left out
are listed in mouse_pad.py; the stage map is live, so STAGE_BUSY is left out too. About 2 minutes on 16 cores.

With `enemy` (OGRE-163) it checks the window of an enemy unit instead, the same way: on the stage-29 map (the cold boot of
tools/army_route.py, no pokes) the window is opened on an enemy unit, the status card of each of its four members is
opened and closed, and the window is closed again.

`large` and `boss` (OGRE-165) do the same for two other kinds of enemy unit, also without pokes: `large` is a stage-29
unit of three witches and a COCKATRIS (a two-slot monster), `boss` is the one-member unit of the stage-0 boss, reached
with the clicks of tools/stage_route.py. A neutral monster has no unit on the map, so there is no window to check.
"""
import os
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import mouse_pad
from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, run, same, wram_diff
import army_route
from png_rows import png_pixels
import stage_route

OPEN_FRAME = 12180            # stage_route: the click on the unit; its window opens
WINDOW_FRAME = OPEN_FRAME + 90
STEP = 100                    # frames from one step to the next: every window and list is up by then
ENEMY_SEEN = 40               # enemy flow: compared this long after a step, before the units that march again once the
                              # window closes are a step apart ($18C5, $18EF are their positions)
UNIT = (131, 116)             # where the click that opens the window left the pointer
# The stage map is live: where a frame ends and the phase of the blinking hand and sprites depend on how many instructions
# ran before, and a hook skips some. These scratch, animation and tile-buffer bytes differ for that reason (a pad press one
# frame earlier or later changes which). None is army data, the tactic table or the menu widgets.
BUSY = tuple(range(0x20)) + (0x6F, 0x73, 0x11A, 0x11B, 0x11E, 0x11F, 0x301, 0x165F, 0x17AB) + tuple(
    a + d for a in range(0xFAB, 0xFD7, 8) for d in (0, 3))
IGNORE = SOUND + PAD + (0x00AB,) + STAGE_BUSY + BUSY    # $AB: held A and B, as $AA
PLAN = 0xF901                 # tactic of unit id 0, the Lord's (docs/BATTLE.md)
CLASS = 0x85A                 # class of each character
ARMY = slice(0x800, 0xF90)    # character arrays and unit rosters

# widget centres: the icon bar, the sub-bar of EDIT, the five character places and the header
MOVE, TACTICS, EDIT = (111, 119), (127, 119), (143, 119)
FORMATION, ERASE, CHANGE_CLASS = MOVE, TACTICS, EDIT
LORD, TOP_RIGHT, MID_LEFT, HEADER = (136, 86), (136, 70), (104, 78), (96, 48)
PLAN_LINE = [(110, 62 + 14 * i) for i in range(4)]    # BEST, STRONG, LEADER, WEAK
CLASS_LINE = (110, 30)
YES, NO = (64, 191), (90, 191)
PAGE = (128, 100)


def hover(key, at):
    """A d-pad press, and the pointer on the widget it leads to."""
    return (key, [(0,) + at + ("h",)])


def click(at):
    """A, and a click. A list takes a click only when the pointer was over the line for a frame before."""
    return ("A", [(-10,) + at + ("h",), (0,) + at + ("",)])


def close(key="A", at=PAGE):
    """A message or card that any click closes."""
    return (key, [(0,) + at + ("",)])


BACK = ("B", None)            # a right click where the pointer already is


def pointer(steps):
    """Where the pointer is after `steps`. A right click goes there: one elsewhere would first move the focus."""
    return steps[-1][2][-1][1:3] if steps else UNIT


def timed(steps):
    out = []
    for i, (key, clicks) in enumerate(steps):
        t = 20 + STEP * i
        if clicks is None:
            clicks = [(0,) + pointer(out) + ("r",)]
        out.append((t, key, [(t + d, x, y, k) for d, x, y, k in clicks]))
    return out


TO_TACTICS = [hover("RIGHT", TACTICS), click(TACTICS)]
TO_EDIT = [hover("RIGHT", TACTICS), hover("RIGHT", EDIT), click(EDIT)]

# the list opens on the plan in force: STRONG, LEADER, WEAK one line down each, then three up to BEST
PLANS, picks, line = list(TO_TACTICS), [], 0
for plan in (1, 2, 3, 0):
    if picks:
        PLANS.append(click(TACTICS))
    while line != plan:
        key = "DOWN" if plan > line else "UP"
        line += 1 if plan > line else -1
        PLANS.append(hover(key, PLAN_LINE[line]))
    PLANS.append(click(PLAN_LINE[plan]))
    picks.append((len(PLANS), plan))
PLANS.append(BACK)                                  # leave the window

# status card of two characters: the first is opened and closed with A / a click, the second is opened
CARDS = [hover("UP", LORD), click(LORD), close(), hover("UP", TOP_RIGHT), click(TOP_RIGHT)]

# the header: unit name, cost, terrain, name again
HEADERS = [hover("UP", LORD), hover("UP", TOP_RIGHT), hover("UP", HEADER), click(HEADER), click(HEADER), click(HEADER)]

# each character is picked in the unit (left) and put on a free place of the new panel (right)
FORM = TO_EDIT + [
    click(FORMATION),
    click((88, 86)), hover("RIGHT", (184, 56)), click((184, 56)),    # the panel is 48 left of the window
    click((56, 62)), click((152, 56)),
    click((56, 78)), click((152, 72)),
    click((56, 94)), click((152, 88)),
    click((88, 70)), click((184, 72)),
    click((64, 175)),                               # "Are you sure?" Yes
]

# the Lord is refused; another character: No, then Yes; the roster is stored when the character list closes
ERASING = TO_EDIT + [
    hover("RIGHT", ERASE), click(ERASE),
    click(LORD), close(),                           # back to the sub-bar
    click(ERASE), hover("LEFT", MID_LEFT), click(MID_LEFT), hover("RIGHT", NO), click(NO),   # back to the sub-bar
    click(ERASE), hover("LEFT", MID_LEFT), click(MID_LEFT), click(YES),
    BACK,
]

# a character with no other class is refused; the Amazon at the top right takes the one offered
CLASSES = TO_EDIT + [
    hover("RIGHT", ERASE), hover("RIGHT", CHANGE_CLASS), click(CHANGE_CLASS),
    hover("LEFT", MID_LEFT), click(MID_LEFT), close(),                       # back to the sub-bar
    click(CHANGE_CLASS), hover("RIGHT", LORD), hover("UP", TOP_RIGHT), click(TOP_RIGHT),
    click(CLASS_LINE), click(YES),
    BACK,
]

FLOWS = {"TACTICS": PLANS, "status card": CARDS, "header": HEADERS,
         "FORMATION": FORM, "ERASE CHARACTER": ERASING, "CHANGE CLASS": CLASSES}


# An enemy unit's window has one place per member and nothing else. The kinds checked:
#   cold-boot clicks, frame at which the unit is on the picture, a point on it, its map unit (10..19 are the enemy's),
#   class numbers of its members in roster order, and the member places as (d-pad key leading there, point).
# A place is a HP gauge with the member's picture right of it: `enemy` clicks the gauges, `large` and `boss` the pictures
FOUR = [(None, (104, 68)), ("RIGHT", (136, 60)), ("DOWN", (136, 84)), ("LEFT", (104, 92))]
PICTURES = [(key, (x + 16, y)) for key, (x, y) in FOUR]
def STAGE7():
    return stage_route.expand(stage_route.ROUTE7)


KINDS = {
    # stage 29: units march in from the north
    "enemy": (army_route.start_clicks, army_route.START_FRAME + 3000, (122, 32), 15, None, FOUR),
    # a little later a unit with a COCKATRIS (class 75) is on the picture; it takes two of the five slots
    "large": (army_route.start_clicks, army_route.START_FRAME + 3370, (123, 21), 18, 75, PICTURES),
    # stage 0, the Lord marching north: the boss, roster id 100, alone in its unit
    "boss": (stage_route.expand, 13200, (60, 30), 10, None, [(None, (120, 76))]),
    # stage 7 (OGRE-179), from the world map after stage 6 with the clicks of ROUTE7: the window of a five-member unit
    # (the focus starts on the right column, lower place) and of a three-member unit (focus on the left place)
    "five7": (STAGE7, 28000, (131, 52), 14, None,
              [(None, (137, 80)), ("UP", (137, 64)), ("LEFT", (104, 56)), ("DOWN", (104, 72)), ("DOWN", (104, 88))]),
    "three7": (STAGE7, 34000, (88, 32), 12, None, [(None, (104, 72)), ("RIGHT", (137, 88)), ("UP", (137, 56))]),
}
WORLD_KINDS = ("five7", "three7")    # kinds that start from the saved world map of stage 7 (fourth argument)


def enemy_flow(unit, members):
    """The steps of one kind, and the indices of the steps that open a status card."""
    # The map answers a click a few frames after it (world_map.c, SETTLE_FRAMES) while the units march on, so the click
    # that opens the window is 5 frames before the pad press: both then reach the game's command read in the same frame.
    flow, cards = [("A", [(-16,) + unit + ("h",), (-6,) + unit + ("",)])], []
    for n, (key, at) in enumerate(members):
        if n:                                      # the window opens with the focus on the first member
            flow.append(hover(key, at))
        cards.append(len(flow))
        flow += [click(at), close(at=at)]
    return flow + [BACK], cards                    # the right click that closes the window


def enemy_state(out, kind, world=None):
    """The stage map with the cursor on the enemy unit of `kind`, from a cold boot (or the saved world map) with clicks."""
    boot, frame, at = KINDS[kind][:3]
    state = os.path.join(out, "enemy.state")
    clicks = [c for c in boot() if int(c.split(":")[0].split("-")[0]) < frame - 10]
    run(out, frame + 5, state=world, clicks=clicks + ["%d:%d,%d,h" % ((frame - 10,) + at)], extra=["--save-state", "%d:%s" % (frame, state)])
    check("%s-unit state was built" % kind, os.path.exists(state))
    return state


def check_unit(kind, wram):
    """The cursor is on the intended unit and no other, and that unit holds what `kind` says."""
    _, _, (x, y), unit, monster, members = KINDS[kind]

    def word(a):
        return wram[a] | wram[a + 1] << 8

    # 00:B40C: a unit is under the cursor when its picture ($14ED, $1517) starts less than 16 left of and above it
    under = [u for u in range(10, 20) if 0 < x - word(0x14ED + 2 * u) <= 16 and 0 < y - word(0x1517 + 2 * u) <= 16]
    check("%s: the cursor is on enemy unit %d only (%s)" % (kind, unit, under), under == [unit])
    squad = wram[0x19CD + 2 * unit]
    slots = wram[0xE81 + 5 * squad:0xE81 + 5 * squad + 5]
    ids = [i for i in slots if i not in (0, 255)]
    check("%s: the unit has %d members" % (kind, len(members)), len(ids) == len(members))
    if monster:    # the second slot of a large monster reads 255
        check("%s: the unit holds a large monster (class %d)" % (kind, monster),
              [wram[CLASS + i] for i in ids].count(monster) == 1 and 255 in slots)
    if kind == "boss":
        check("boss: the member is the stage boss (roster id 100)", ids == [100])


def panel(out, shot):
    """Pixels of the enemy window's (and its cards') flat dark red, a colour this map does not use."""
    path = os.path.join(out, "panel.png")
    with open(path, "wb") as fh:
        fh.write(shot)
    return sum(row.count((132, 41, 49)) for row in png_pixels(path))


def check_enemy(out, kind, results, cards, start):
    name = "%s window" % kind
    shown = [panel(out, r[2]) for r in results]
    check("%s: not on the map before the click" % name, panel(out, start[2]) == 0)
    check("%s: open on every step but the last (%d..%d panel pixels)" % (name, min(shown[:-1]), max(shown[:-1])),
          min(shown[:-1]) > 1000)
    check("%s: the right click closes it" % name, shown[-1] == 0)
    check("%s: %d different status cards" % (name, len(cards)), len({results[i][2] for i in cards}) == len(cards))
    check("%s: every card changes the picture" % name, all(results[i][2] != results[i - 1][2] for i in cards))
    check("%s: viewing leaves the army data alone" % name, results[-1][0][ARMY] == start[0][ARMY])


def window_state(out):
    """The Lord's unit window on the stage-0 map, focus on MOVE, from a cold boot with clicks."""
    state = os.path.join(out, "window.state")
    boot = [c for c in stage_route.expand() if int(c.split(":")[0]) <= OPEN_FRAME]
    boot.append("%d:%d,%d,h" % ((OPEN_FRAME + 60,) + MOVE))
    run(out, WINDOW_FRAME + 5, clicks=boot, extra=["--save-state", "%d:%s" % (WINDOW_FRAME, state)])
    check("unit-window state was built", os.path.exists(state))
    return state


def main():
    kind = sys.argv[3] if len(sys.argv) > 3 else None
    assert kind is None or kind in KINDS, "unknown mode: %s" % kind
    enemy = kind is not None
    flows, cards = FLOWS, []
    with tempfile.TemporaryDirectory() as out, ThreadPoolExecutor(os.cpu_count()) as pool:
        world = sys.argv[4] if kind in WORLD_KINDS else None
        state = enemy_state(out, kind, world) if enemy else window_state(out)
        start = run(out, 5, state=state)
        if enemy:
            check_unit(kind, start[0])
            flow, cards = enemy_flow(KINDS[kind][2], KINDS[kind][5])
            flows = {"%s window" % kind: flow}

        def go(clicks=(), script=(), end=0):
            return pool.submit(run, out, end, state=state, clicks=clicks, script=script)

        results = {}
        for name, flow in flows.items():
            steps = timed(flow)
            rows = []
            for i, (t, key, _) in enumerate(steps):
                end = t + (ENEMY_SEEN if enemy else STEP - 20)
                rows.append((key, go(mouse(steps[:i + 1]), end=end), go(script=pad(steps[:i + 1]), end=end),
                             go(mouse(steps, i, pointer(steps[:i])), end=end), go(script=pad(steps, i), end=end),
                             go(mouse(steps[:i]), end=end)))
            done = []
            for i, (key, m, p, right, b, idle) in enumerate(rows):
                m, p, right, b, idle = (f.result() for f in (m, p, right, b, idle))
                same("%s: step %d (%s), mouse and pad" % (name, i, key), m, p, IGNORE)
                done.append(m)
                if enemy and i == 0:    # still on the map, where a right click opens the map menu and B does nothing
                    continue
                same("%s: step %d, right click is the same as B" % (name, i), right, b, IGNORE)
                check("%s: step %d, B changes the screen" % (name, i), b[2] != idle[2])
            results[name] = done
        if enemy:
            check_enemy(out, kind, results["%s window" % kind], cards, start)
            sys.exit(mouse_pad.status())

        for n, plan in picks:
            check("TACTICS: plan %d is stored" % plan, results["TACTICS"][n - 1][0][PLAN] == plan)
        for name in ("FORMATION", "ERASE CHARACTER", "CHANGE CLASS"):
            end = results[name][-1][0]
            diff = wram_diff(start[0][ARMY], end[ARMY])
            check("%s: the army data changed (%d bytes)" % (name, len(diff)), diff)
        erased = results["ERASE CHARACTER"]
        check("ERASE CHARACTER: No leaves the army alone", erased[-4][0][ARMY] == start[0][ARMY])
        classes = [i for i in range(125) if results["CHANGE CLASS"][-1][0][CLASS + i] != start[0][CLASS + i]]
        check("CHANGE CLASS: one character has a new class", len(classes) == 1)
    sys.exit(mouse_pad.status())


main()
