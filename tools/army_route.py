#!/usr/bin/env python3
"""Army management by mouse only (OGRE-72): shop, items, equipment, status, formation, class and leader change, erase.

usage: army_route.py                       print the --click arguments of the route (one per line, "F:x,y[,r|m|h]")
       army_route.py <ogre> <install> <out-dir>   build the start state and run every checkpoint, print the result

Start state (build_start): a cold boot that plays the new game with --click only (title, name FIRESEAL, tarot questions
and card, world map) and starts stage 29 by clicking its place on the world map. The name FIRESEAL gives the strong
army of 39 characters in 7 units and 300000 Goth (04:EE04, docs/UI.md). When the stage map is loaded, ONE preparation
is made and the state is saved:

  * stage 29 has one shop town that the first unit does not stand on, and stage 0 has none, so every town of the
    stage gets shop 0 and the player as owner (`$1C25 + 2 * town` and `$1C4D + 2 * town`, headless notes in docs/UI.md);
  * two equipment items (ids 1 and 2, two of each) are put into the item list `$157E`.

After that state is saved the route is clicks only: no --script, no --auto-dismiss, no --poke16, no --hold16.

The route (frames count from the loaded start state; one click per frame at most, hover first when a box has a
choice list: `,h` only moves the pointer):

  shop        the unit on the stage map -> unit window -> BUY ITEM -> CURE, amount 3 (wheel), "OK?" Yes
  items       X menu (right click) -> ITEMS -> EQUIP ITEM -> SONIC, unit, character, "Are you sure?" Yes;
              again with DURANDAL: the game swaps ("A SONIC was removed, and a DURANDAL equipped")
              SELL ITEM -> CURE, amount 1, "Are you sure?" Yes
  army        X menu -> EDIT UNITS (the army screen) -> VIEW STATUS (unit, character: the unit info page, closed by a
              click), FORMATION (unit 1: all five characters moved to new places, "Are you sure?" Yes),
              CHANGE CLASS (unit 2, its first character, class CLERIC, Yes), CHANGE LEADER (unit 2), ERASE CHARACTER
              (unit 2, Yes)

Each checkpoint runs the route up to a frame, dumps WRAM and checks the game's own RAM (item list `$157E`, money
`$1578`, equipment list `$F5BC`, unit member order `$0E82`, class ids `$085A`, leader flags `$08FA`, stock `$0F35`) or a routine hit (`--trace-call`).
"""
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import late_states
import stage_route

# ---------------------------------------------------------------------------------------- the start state
NAME = "FIRESEAL"
NAME_FRAME = 4400            # first name-entry click (stage_route.py has the letter A here)
TAROT_FROM, WORLD_MAP = 4800, 11200
STAGE_CLICK = (192, 92)      # Dragon's Haven, the place the army screen's cursor rests on
STAGE_AT = WORLD_MAP + 30    # hover, then click one frame batch later
START_FRAME = 12200          # the stage map is loaded; the state is saved here
POKE_FRAME = START_FRAME - 20
TOWNS = 5                    # stage 29 has five towns (cities table 05:F47B)
ITEMS = {0x157E: 1 | 2 << 8, 0x1580: 2 | 2 << 8}   # item id | count << 8: item 1 (SONIC) x2, item 2 (DURANDAL) x2


def name_clicks(name=NAME, frame=NAME_FRAME):
    """Click events that type `name` on the name-entry grid, press END and answer Yes (geometry: src/game/name_entry.c)."""
    out, f = [], frame
    for ch in name:
        c, r = late_states.cell(ch)
        out.append("%d:%d,%d" % (f, 44 + 16 * c + (8 if c >= 5 else 0) + 8, 68 + 16 * r + 8))
        f += 10
    out.append("%d:%d,%d" % (f + 50, 44 + 16 * 8 + 8 + 8, 68 + 16 * 4 + 8))   # END
    out.append("%d:60,191" % (f + 160))                                       # "Is the name OK?" Yes
    return out


def start_clicks():
    base = stage_route.expand()
    pre = [c for c in base if int(c.split(":")[0]) < NAME_FRAME]
    tail = [c for c in base if TAROT_FROM <= int(c.split(":")[0]) < WORLD_MAP]
    x, y = STAGE_CLICK
    return pre + name_clicks() + tail + ["%d:%d,%d,h" % (STAGE_AT, x, y), "%d:%d,%d" % (STAGE_AT + 30, x, y)]


def start_pokes():
    """(frame, address, value): the one preparation of the start state (addresses hex, values decimal)."""
    p = []
    for t in range(TOWNS):
        p.append((POKE_FRAME, 0x1C25 + 2 * t, 0))   # shop 0
        p.append((POKE_FRAME, 0x1C4D + 2 * t, 0))   # owner: the player
    for addr, val in ITEMS.items():
        p.append((POKE_FRAME, addr, val))
    return p


def build_start(exe, inst, out, state="start.state"):
    cmd = [exe, "--data", inst, "--user", os.path.join(out, "user-start"), "--no-sram", "--no-mods",
           "--headless", str(START_FRAME + 5)]
    for c in start_clicks():
        cmd += ["--click", c]
    for f, a, v in start_pokes():
        cmd += ["--poke16", "%d:%X=%d" % (f, a, v)]
    cmd += ["--save-state", "%d:%s" % (START_FRAME, os.path.join(out, state))]
    subprocess.run(cmd, capture_output=True, text=True, timeout=1200)
    return os.path.join(out, state)


# ---------------------------------------------------------------------------------------- the route
class Route:
    """Click list; frames count from the loaded start state."""

    def __init__(self):
        self.clicks, self.marks = [], {}

    def at(self, frame, x, y, kind=""):
        self.clicks.append("%d:%d,%d%s" % (frame, x, y, "," + kind if kind else ""))

    def hover_click(self, frame, x, y):
        self.at(frame, x, y, "h")
        self.at(frame + 10, x, y)


def equip(r, t, row_y):
    """Equip the item in list row `row_y`: item, "Please choose a unit." closes, unit, character, the pages, Yes.
    Returns the frame after the last click."""
    r.hover_click(t, 110, row_y)
    r.at(t + 90, 128, 60)         # "Please choose a unit." closes
    r.at(t + 150, 126, 108)       # the unit on the map: its window
    r.at(t + 220, 136, 84)        # a character
    r.at(t + 290, 128, 100)       # its status page closes
    r.at(t + 340, 128, 100)       # "Are you sure?" appears
    r.at(t + 430, 64, 176, "h")
    r.at(t + 440, 64, 176)        # Yes
    r.at(t + 520, 128, 100)       # "A SONIC was equipped."
    r.at(t + 580, 128, 100)       # the item list comes back
    return t + 640


# ADD CHARACTER (stock to unit 2, whose Cymbal was just removed, so it has a free slot). One entry per step:
# (frame of the step, pad button the keyboard path presses, click events (frame, x, y, kind) of the mouse path). The same
# list drives the route, the keyboard comparison and the right-click cancel checks of tests/run_army_check.py. Frames
# count from the first step, with the army screen's icon bar up and the pointer on REMOVE CHARACTER.
ADD_STEPS = [
    (0, "LEFT", [(0, 87, 117, "h")]),                        # ADD CHARACTER icon (the 2nd of the bar)
    (20, "A", [(20, 87, 117, "")]),                          # open: the unit picker
    (40, "DOWN", [(40, 30, 115, "h")]),                      # unit 2 (a panel of the first column)
    (60, "A", [(60, 30, 115, "")]),                          # confirm it
    (160, "A", [(160, 128, 100, "")]),                       # "Please choose the character you wish to add." closes
    (220, "A", [(210, 24, 48, "h"), (220, 24, 48, "")]),     # first stock character (Cymbal) of the stock list
    (280, "A", [(270, 104, 58, "h"), (280, 104, 58, "")]),   # the free slot of the unit panel
    (440, "A", [(430, 64, 176, "h"), (440, 64, 176, "")]),   # "This unit will be registered. OK?" Yes
]
ADD_DONE = 440 + 100     # the army screen's icon bar is back

# The same add with a stock of more than 22 characters (poked at frame 100 before the list is built): the stock is then
# shown as pages of 22 characters, the 2nd and 3rd are panels of the picker, and a panel is chosen before a character.
# Here page 2, pointed at low in its panel (11 rows high); the pad moves one panel to the right.
ADD_PAGES_STOCK = 50
ADD_PAGES_STEPS = ADD_STEPS[:5] + [
    (200, "RIGHT", [(200, 110, 180, "h")]),                  # page 2
    (220, "A", [(210, 110, 180, "h"), (220, 110, 180, "")]),  # open it
    (320, "A", [(310, 24, 48, "h"), (320, 24, 48, "")]),     # its first character
    (380, "A", [(370, 104, 58, "h"), (380, 104, 58, "")]),   # the free slot of the unit panel
    (540, "A", [(530, 64, 176, "h"), (540, 64, 176, "")]),   # "This unit will be registered. OK?" Yes
]
ADD_PAGES_DONE = 540 + 100

# CHANGE LEADER (unit 2: the lead goes to the lower character of its left column), same format as ADD_STEPS. Frames count from the
# first step, with the army screen's icon bar up and the pointer on CHANGE CLASS. The game asks no "Are you sure?": picking
# a character who may lead stores it, and the character list stays open.
CHANGE_LEADER_STEPS = [
    (0, "RIGHT", [(0, 167, 117, "h")]),                      # CHANGE LEADER icon (the 7th of the bar)
    (20, "A", [(20, 167, 117, "")]),                         # open: the unit picker
    (100, "DOWN", [(100, 30, 115, "h")]),                    # unit 2
    (120, "A", [(120, 30, 115, "")]),                        # confirm it
    (240, "DOWN", [(240, 24, 71, "h")]),                     # the lower character of the left column
    (260, "A", [(260, 24, 71, "")]),                         # make it the leader
]
CHANGE_LEADER_DONE = 260 + 100

# ERASE CHARACTER, same format. Frames count from the first step, with the icon bar up and the pointer on CHANGE LEADER. The
# roster is stored when the character list closes, so the last step closes it (it is a right click, not a step to cancel).
ERASE_ICON_STEPS = [
    (0, "LEFT", [(0, 151, 117, "h")]),                       # CHANGE CLASS icon
    (20, "LEFT", [(20, 135, 117, "h")]),                     # ERASE CHARACTER icon (the 5th of the bar)
    (40, "A", [(40, 135, 117, "")]),                         # open: the unit picker
]
# a character of a unit: unit 2, a character of its right column (not its leader, who cannot be erased)
ERASE_STEPS = ERASE_ICON_STEPS + [
    (120, "DOWN", [(120, 30, 115, "h")]),                    # unit 2
    (140, "A", [(140, 30, 115, "")]),                        # confirm it
    (260, "RIGHT", [(260, 56, 58, "h")]),                    # the character
    (280, "A", [(280, 56, 58, "")]),                         # pick it
    (400, "A", [(390, 64, 191, "h"), (400, 64, 191, "")]),   # "This character will be permanently erased. Is that OK?" Yes
    (520, "B", [(520, 128, 100, "r")]),                      # close the character list
]
# a character of the stock: its panel is right of the units. The pad pushes RIGHT three times (the third scrolls), the
# mouse turns the wheel once (or clicks the column peeking in at the right edge), then picks the panel
ERASE_STOCK_STEPS = ERASE_ICON_STEPS + [
    (120, "RIGHT", []),
    (140, "RIGHT", []),
    (160, "RIGHT", [(160, 128, 100, "d")]),                  # scroll one column: the stock panel shows
    (240, "A", [(230, 200, 40, "h"), (240, 200, 40, "")]),   # open the stock
    (360, "RIGHT", [(360, 56, 48, "h")]),                    # its second character
    (380, "A", [(380, 56, 48, "")]),                         # pick it
    (500, "A", [(490, 64, 191, "h"), (500, 64, 191, "")]),   # Yes
    (620, "B", [(620, 128, 100, "r")]),                      # close the stock list
]
# the same with the unit's leader (as left by CHANGE_LEADER_STEPS): "You cannot erase a Unit Leader.", closed by a click
# (mouse only: the pad's DOWN does not lead to that character from here)
ERASE_LEADER_STEPS = ERASE_STEPS[:5] + [
    (260, "", [(260, 24, 71, "h")]),
    (280, "", [(280, 24, 71, "")]),
    (400, "", [(400, 128, 100, "")]),                        # the message closes
    (520, "", [(520, 128, 100, "r")]),                       # close the character list
]
ERASE_DONE = 520 + 100
ERASE_STOCK_DONE = 620 + 100


# USE ITEM and DISPOSE ITEM (OGRE-143). Same step format as ADD_STEPS. They start with the item icon row of the map's X menu
# up, the pointer on EQUIP ITEM, and the item list `$157E` set to ITEM_LIST (build_item_state). Row 3 of the list is STR.
ITEM_LIST = ((157, 2), (158, 2), (159, 3), (166, 2))   # (id, count): PROMOTE, HP, STR, HEAL
USE_STEPS = [
    (0, "LEFT", [(0, 87, 118, "h")]),                        # USE ITEM icon
    (20, "A", [(20, 87, 118, "")]),                          # open: the item list
    (150, "DOWN", []),
    (170, "DOWN", [(170, 100, 60, "h")]),                    # STR
    (190, "A", [(190, 100, 60, "")]),
    (280, "A", [(280, 128, 100, "")]),                       # "Please choose a unit." closes
    (350, "A", [(340, 126, 108, "h"), (350, 126, 108, "")]),  # the unit on the map: its window
    (450, "A", [(450, 104, 63, "")]),                        # the hand appears in the window
    (500, "LEFT", [(500, 104, 63, "h")]),                    # a character that is not the leader
    (550, "A", [(550, 104, 63, "")]),                        # use it: "STR UP!", then the item list again
    (800, "B", [(800, 128, 100, "r")]),                      # leave the item list
]
USE_DONE = 800 + 150
DISPOSE_STEPS = [
    (0, "RIGHT", [(0, 119, 118, "h")]),
    (20, "RIGHT", [(20, 135, 118, "h")]),                    # DISPOSE ITEM icon
    (40, "A", [(40, 135, 118, "")]),                         # open: the item list
    (170, "DOWN", []),
    (190, "DOWN", [(190, 100, 60, "h")]),                    # STR
    (210, "A", [(210, 100, 60, "")]),                        # "How many will you throw away?" 01
    (310, "DOWN", [(310, 128, 100, "u")]),                   # 02 (pad: down = more; mouse: wheel up)
    (340, "A", [(340, 66, 176, "")]),                        # the amount
    (440, "A", [(430, 64, 176, "h"), (440, 64, 176, "")]),   # "Are you sure?" Yes
    (560, "B", [(560, 128, 100, "r")]),                      # leave the item list
]
DISPOSE_DONE = 560 + 150
# the same USE from the army screen (EDIT UNITS, its ITEM icon): the unit is picked in the unit picker, not on the map
# Here the row opens on USE ITEM already (no LEFT), and the unit picker opens without a message.
USE_ARMY_STEPS = USE_STEPS[1:5] + [
    (350, "DOWN", [(350, 30, 115, "h")]),                    # unit 2
    (370, "A", [(370, 30, 115, "")]),                        # its character list, with the status page
    (470, "LEFT", [(470, 24, 58, "h")]),                     # a character that is not the leader
    (490, "A", [(490, 24, 58, "")]),                         # use it
    (750, "B", [(750, 128, 100, "r")]),
]
USE_ARMY_DONE = 750 + 150
ITEM_STATE_FRAME = 200   # of the start state: X menu (right click), item list poked, ITEMS


def build_item_state(exe, inst, out, state, army=False):
    """From the start state: the item icon row with ITEM_LIST in the army's items, opened from the map's X menu (ITEMS)
    or, with `army`, from the army screen (X menu, EDIT UNITS, ITEM). Returns the state file."""
    path = os.path.join(out, "items-army.state" if army else "items.state")
    clicks = ["10:128,100,r"]
    clicks += ["100:119,118", "260:183,117,h", "280:183,117"] if army else ["100:103,118"]
    frame = ITEM_STATE_FRAME + (200 if army else 0)
    cmd = [exe, "--data", inst, "--user", os.path.join(out, "user"), "--no-sram", "--no-mods", "--headless",
           str(frame + 5), "--load-state", state, "--save-state", "%d:%s" % (frame, path)]
    for c in clicks:
        cmd += ["--click", c]
    for i, (item, count) in enumerate(ITEM_LIST):
        cmd += ["--poke16", "50:%X=%d" % (0x157E + 2 * i, item | count << 8)]
    subprocess.run(cmd, capture_output=True, text=True, timeout=1200)
    return path



# The army screen of the world-map scroll menu (OGRE-145): no stage is running, so no unit is deployed ("OUT"). The icon
# bar has ADD CHARACTER only when the stock has characters: 8 icons (first centred at x=71) with the FIRESEAL stock, 7
# (from x=79) with an empty one, as in a new game. Same step format as ADD_STEPS; frames count from the icon bar being up
# with the pointer on VIEW STATUS.
ICONS = ("view", "add", "remove", "formation", "erase", "class", "leader", "item")
# FORMATION of unit 5: (pick in the left panel, drop in the right panel). The pad picks and drops in this order by itself,
# except for one DOWN before the second drop.
FORMATION_MOVES = (((56, 78), (148, 54)), ((56, 62), (148, 80)), ((88, 70), (180, 54)), ((56, 94), (180, 70)),
                   ((88, 86), (180, 88)))


def click_step(t, key, x, y):
    """A pad press at `t` and the hover + click on (x, y) that does the same."""
    return (t, key, [(t - 10, x, y, "h"), (t, x, y, "")])


def shift(steps, d):
    return [(t + d, key, [(f + d, x, y, k) for f, x, y, k in cl]) for t, key, cl in steps]


def world_flow(name, seven=False):
    """(steps, frames until done) of VIEW STATUS, REMOVE CHARACTER, FORMATION, CHANGE LEADER or ERASE CHARACTER
    ("erase", "erase stock", "erase leader") on that screen."""
    command_name = name.split()[0]
    icons = [i for i in ICONS if not (seven and i == "add")]
    n = icons.index(command_name)
    x = (79 if seven else 71) + 16 * n
    steps = [(20 * i, "RIGHT", []) for i in range(n)]
    o = 20 * n + 10
    steps.append(click_step(o, "A", x, 117))                 # the icon: the unit picker
    if name == "erase stock":                                # the stage map's steps after its icon (ERASE_ICON_STEPS)
        d = o - ERASE_ICON_STEPS[-1][0]
        return steps + shift(ERASE_STOCK_STEPS[len(ERASE_ICON_STEPS):], d), ERASE_STOCK_DONE + d
    if name == "formation":                                  # unit 5
        steps += [(o + 90, "DOWN", []), (o + 110, "RIGHT", [(o + 110, 120, 120, "h")]), (o + 130, "A", [(o + 130, 120, 120, "")])]
        t = o + 230
        for k, (pick, drop) in enumerate(FORMATION_MOVES):
            steps.append(click_step(t, "A", *pick))
            if k == 1:
                steps.append((t + 30, "DOWN", []))
            steps.append(click_step(t + 60, "A", *drop))
            t += 100
        steps.append(click_step(t + 40, "A", 64, 175))       # "Are you sure?" Yes
        return steps, t + 160
    steps += [(o + 90, "DOWN", [(o + 90, 30, 115, "h")]), (o + 110, "A", [(o + 110, 30, 115, "")])]   # unit 2
    t = o + 210
    if name == "view":                                       # the status page follows the pointer
        steps += [(t, "LEFT", [(t, 24, 58, "h")]), (t + 100, "B", [(t + 100, 128, 100, "r")]),
                  (t + 160, "B", [(t + 160, 128, 100, "r")])]
        return steps, t + 260
    if name == "erase":                                      # the lower character of the left column
        steps += [(t, "LEFT", []), (t + 20, "DOWN", [(t + 20, 24, 71, "h")]), (t + 40, "A", [(t + 40, 24, 71, "")]),
                  click_step(t + 160, "A", 64, 191),         # "... permanently erased. Is that OK?" Yes
                  (t + 280, "B", [(t + 280, 128, 100, "r")])]   # close the list: the roster is stored
        return steps, t + 380
    if name == "erase leader":                               # the unit's leader: "You cannot erase a Unit Leader."
        steps += [(t, "RIGHT", [(t, 56, 58, "h")]), (t + 20, "A", [(t + 20, 56, 58, "")]),
                  (t + 140, "A", [(t + 140, 128, 100, "")]),    # the message closes
                  (t + 260, "B", [(t + 260, 128, 100, "r")])]
        return steps, t + 360
    if name == "remove":
        steps += [(t, "LEFT", [(t, 24, 58, "h")]), (t + 20, "A", [(t + 20, 24, 58, "")]),
                  click_step(t + 120, "A", 64, 176)]         # "Are you sure?" Yes
        return steps, t + 220
    steps += [(t, "LEFT", []), (t + 20, "DOWN", [(t + 20, 24, 71, "h")]),     # the lower character of the left column
              (t + 40, "A", [(t + 40, 24, 71, "")])]                          # make it the leader
    return steps, t + 140


# The army screen of the stage map: unit 1 is deployed and shows "OUT" in this picker; the game does not let it be picked.
OUT_UNIT_STEPS = [
    (0, "RIGHT", []),
    (20, "RIGHT", [(20, 103, 117, "h")]),                    # REMOVE CHARACTER icon
    click_step(40, "A", 103, 117),                           # open: the unit picker
    click_step(140, "A", 30, 55),                            # unit 1
]
OUT_UNIT_DONE = 140 + 100


def build_world_states(exe, inst, out):
    """Cold boot by clicks to the world map, then scroll menu -> EDIT UNITS. Returns {seven: state file}; the 7-icon
    state has the stock list emptied (a poke) before the army screen opens."""
    world = os.path.join(out, "world.state")
    frame = WORLD_MAP + 20
    base = [exe, "--data", inst, "--user", os.path.join(out, "user-world"), "--no-sram", "--no-mods", "--headless"]
    cmd = base + [str(frame + 5), "--save-state", "%d:%s" % (frame, world)]
    for c in start_clicks():
        if int(c.split(":")[0]) < STAGE_AT:
            cmd += ["--click", c]
    subprocess.run(cmd, capture_output=True, text=True, timeout=1200)
    states = {}
    for seven in (False, True):
        states[seven] = os.path.join(out, "world-army%d.state" % (7 if seven else 8))
        cmd = base + ["305", "--load-state", world, "--save-state", "300:%s" % states[seven]]
        for c in ("30:128,100,r", "80:109,105,h", "100:109,105"):
            cmd += ["--click", c]
        if seven:
            cmd += ["--poke16", "50:F35=65535"]
        subprocess.run(cmd, capture_output=True, text=True, timeout=1200)
    return states


def step_clicks(base, steps, cancel=None, at=(128, 100)):
    """Click events of `steps` from frame `base`; with `cancel` = step index, that step is a right click at `at` instead."""
    out = []
    for i, (t, _, cl) in enumerate(steps):
        if cancel is not None and i == cancel:
            return out + ["%d:%d,%d,r" % ((base + t,) + at)]
        out += ["%d:%d,%d%s" % (base + f, x, y, "," + k if k else "") for f, x, y, k in cl]
    return out


def step_script(steps, cancel=None):
    """Pad script lines "from to BUTTON" of the same steps; `cancel` = step index: that step presses B."""
    out = []
    for i, (t, key, _) in enumerate(steps):
        out.append("%d %d %s" % (t, t + 2, "B" if i == cancel else key))
        if i == cancel:
            break
    return out


def build_route():
    r = Route()
    # --- shop: the first unit stands on a town that now has a shop -----------------------------------------------
    r.at(10, 126, 108)            # the unit on the map: "unit / town" choice box
    r.at(60, 118, 120)            # the unit icon: unit window
    r.at(110, 136, 84)            # a character of the unit window: its info page (02:D293), 02:EC3E waits for a click
    r.marks["info_page"] = 150
    r.at(180, 128, 100)           # the click closes the page
    r.at(250, 135, 117)           # BUY ITEM
    r.at(320, 128, 40)            # CURE
    r.marks["before_amount"] = 375
    r.at(380, 128, 100, "u")      # wheel up, pointer away from the digits: 01 -> 02
    r.at(384, 128, 100, "u")      # 02 -> 03
    r.at(410, 66, 176)            # amount 03 (click on it)
    r.at(470, 64, 190)            # "That comes to a total of 1200 Goth, OK?" Yes
    r.marks["bought"] = 570
    r.at(580, 128, 100)           # "You got a CURE!" closes
    r.at(640, 128, 100, "r")      # the shop list closes: the unit window
    r.at(720, 128, 100, "r")      # the unit window closes
    r.at(800, 128, 100, "r")      # right click on the map: the X menu
    # --- items: equip SONIC (item 1), then DURANDAL (item 2) on the same character -----------------------------------
    r.at(900, 103, 118)           # ITEMS
    r.at(940, 103, 118)           # EQUIP ITEM
    t = equip(r, 1000, 28)
    r.marks["equipped"] = 1000 + 440 + 60
    t = equip(r, t, 44)
    r.marks["swapped"] = t - 640 + 620
    # --- items: sell the CURE ----------------------------------------------------------------------------------
    r.at(t, 128, 100, "r")        # the item list closes: the item row
    r.at(t + 60, 119, 118)        # SELL ITEM
    r.hover_click(t + 120, 110, 60)   # CURE (third row)
    r.at(t + 200, 66, 176)        # "How many will you sell?" 01
    r.at(t + 270, 128, 100)       # "This comes to a total of 200 Goth." closes
    r.at(t + 320, 64, 176, "h")
    r.at(t + 330, 64, 176)        # "Are you sure?" Yes
    r.marks["sold"] = t + 400
    r.at(t + 420, 128, 100, "r")  # the item list closes
    r.at(t + 480, 128, 100, "r")  # the item row closes: the X menu
    r.at(t + 540, 119, 118)       # EDIT UNITS: the army screen
    a = t + 660
    r.marks["army"] = a
    r.marks["before_view"] = a - 10
    # --- army screen from the X menu: VIEW STATUS (unit 2, its character: the unit info page) -----------------------
    r.at(a, 71, 117)              # VIEW STATUS (the army screen's icon bar starts at x=63 here: 8 icons)
    r.at(a + 50, 30, 115)         # unit 2
    r.hover_click(a + 110, 24, 58)    # a character: its status page follows the pointer
    r.marks["status"] = a + 190
    r.at(a + 260, 128, 100, "r")  # back out of the character list
    r.at(a + 320, 128, 100, "r")  # and out of the unit list: the icon bar
    # --- REMOVE CHARACTER: Cymbal of unit 2 goes back to the stock ---------------------------------------------------
    r.at(a + 400, 103, 117)
    r.at(a + 450, 30, 115)
    r.hover_click(a + 510, 24, 58)
    r.at(a + 600, 64, 176, "h")
    r.at(a + 610, 64, 176)        # "Are you sure?" Yes
    r.marks["removed"] = a + 680
    r.at(a + 690, 128, 100, "r")  # the icon bar
    # --- ADD CHARACTER: unit 2 has a free slot now; Cymbal comes back from the stock into it ----------------------------
    ad = a + 760
    r.marks["before_add"] = ad - 10
    r.clicks += step_clicks(ad, ADD_STEPS)
    r.marks["added"] = ad + ADD_DONE
    # --- FORMATION of unit 5: its five characters go to new places in the right panel, "Are you sure?" Yes ---------------
    f = ad + ADD_DONE + 40
    r.marks["before_formation"] = f - 10
    r.at(f, 119, 117)
    r.at(f + 50, 120, 120)        # unit 5 (a unit that is not out on the map)
    for k, (pick, drop) in enumerate((((56, 62), (148, 54)), ((56, 78), (148, 70)), ((56, 94), (148, 88)),
                                      ((88, 70), (180, 56)), ((88, 86), (180, 76)))):
        r.at(f + 110 + 50 * k, *pick)
        r.at(f + 135 + 50 * k, *drop)
    r.at(f + 390, 64, 175, "h")
    r.at(f + 400, 64, 175)        # "Are you sure?" Yes
    r.marks["formed"] = f + 500
    # --- CHANGE CLASS: Maleena (unit 2) becomes a CLERIC ---------------------------------------------------------------
    c = f + 560
    r.marks["before_class"] = c - 10
    r.at(c, 151, 117)
    r.at(c + 50, 30, 115)
    r.hover_click(c + 110, 56, 70)
    r.hover_click(c + 200, 50, 157)   # CLERIC
    r.at(c + 280, 64, 190, "h")
    r.at(c + 290, 64, 190)        # "This character will become a CLERIC. Is that OK?" Yes
    r.marks["classed"] = c + 400
    r.at(c + 420, 128, 100, "r")  # back out of the character list: the icon bar
    # --- CHANGE LEADER of unit 2 ------------------------------------------------------------------------------------
    ld = c + 520
    r.marks["before_leader"] = ld - 10
    r.clicks += step_clicks(ld, CHANGE_LEADER_STEPS)
    r.marks["led"] = ld + CHANGE_LEADER_DONE
    r.at(ld + CHANGE_LEADER_DONE + 20, 128, 100, "r")   # back out of the character list: the icon bar
    # --- ERASE CHARACTER: a character of unit 2 ------------------------------------------------------------------------
    er = ld + CHANGE_LEADER_DONE + 100
    r.marks["before_erase"] = er - 10
    r.clicks += step_clicks(er, ERASE_STEPS)
    r.marks["erased"] = er + ERASE_DONE
    r.marks["end"] = er + ERASE_DONE + 20
    return r


def command(exe, inst, out, state, frames, extra=()):
    cmd = [exe, "--data", inst, "--user", os.path.join(out, "user"), "--no-sram", "--no-mods", "--headless", str(frames),
           "--load-state", state]
    for c in build_route().clicks:
        cmd += ["--click", c]
    return cmd + list(extra)


def run(exe, inst, out, state, frames, shots=(), traces=(), extra=()):
    """Run the route up to `frames`; returns (WRAM bytes, stderr)."""
    dump = os.path.join(out, "wram.bin")
    extra = ["--dump-wram", dump] + list(extra)
    for f, name in shots:
        extra += ["--shot", "%d:%s" % (f, os.path.join(out, name))]
    for t in traces:
        extra += ["--trace-call", t]
    r = subprocess.run(command(exe, inst, out, state, frames, extra), capture_output=True, text=True, timeout=1200)
    with open(dump, "rb") as fh:
        return fh.read(), r.stderr


if __name__ == "__main__":
    if len(sys.argv) == 1:
        print("\n".join(build_route().clicks))
    else:
        exe, inst, out = sys.argv[1:4]
        os.makedirs(out, exist_ok=True)
        st = build_start(exe, inst, out)
        w, err = run(exe, inst, out, st, build_route().marks["end"] + 100)
        print("ok", len(w))
