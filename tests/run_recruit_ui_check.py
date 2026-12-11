#!/usr/bin/env python3
"""The Recruit command of the unit window by mouse, mouse against pad (OGRE-195, docs/UI.md).
Usage: run_recruit_ui_check.py <ogre-exe> <install-dir> [yes|full|poor|back_*|multi|big|big_right|big_one]

No state is needed: the script plays stage 0 from a cold boot with --click only (tools/stage_route.py) up to the stage-1 map
(frame 82900: the Lord's unit and Lans's unit stand on the headquarters, a city), clicks Lans's unit and its icon in the choice
box, and saves a state with the unit window open. The window shows the third icon RECRUIT CHARACTER (`02:80E9`: icon id 0C; it
needs a unit that is not the first one, a city under it and the stage number or the stage-0 clear flag non-zero). From that
state one run uses the mouse and one the pad:
  the class list (FIGHTER, the classes of the leader), "It will cost 120 Goth to add this character.", "Are you sure?" YES / NO,
  then the free place of the unit panel (the hand rests on it).
yes: one member of the unit is removed first ($0E8A = $FF, a poke on the roster), so the unit has a free place; the flow ends
with the new character in that place and the gold down by 120.
full: no poke; the unit has five members, so after YES the game says "Sorry! No more characters may be added to this unit.".
poor: as yes, with the gold poked to 100: after the class the game says "Sorry! You don't have enough money to add this character.".
multi (OGRE-200): the leader's class is poked to 99 ($07BF, setup only), whose recruit row offers five classes (KNIGHT SAMURAI MAGE SHAMAN
MERMAID); the fourth, SHAMAN, is picked by hovering down the list (pad: DOWN x3) and a click (A).
big, big_one: the leader's class is poked to 101 (row: RED DRAGON, GOLD DRAGON, TIAMAT, WYVERN); the first, a large character, is picked.
big has three free places and gets the character; big_one has one free place and the game says "You cannot add a large character to
this unit." (gold and roster unchanged).
back_*: as yes; a right click (mouse) / B (pad) at the class list, the cost message, "Are you sure?" or the free place.
Both runs give the same screenshot at every screen and the same WRAM at the end, apart from the pad registers, stack and
scratch bytes and the sound count.
"""
import os
import sys
import tempfile

from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

variant = sys.argv[3] if len(sys.argv) > 3 else "yes"
# $AB: high byte of the held buttons; $00..$1F, $6F, $73, $11A, $11B, $11E, $11F: direct-page and other scratch bytes of the map
# loop that depend on where the last frame ends (the screens, gold and roster are compared as well)
IGNORE = SOUND + PAD + (0x00AB, 0x006F, 0x0073, 0x011A, 0x011B, 0x011E, 0x011F) + tuple(range(0x20)) + STAGE_BUSY
MONEY, ROSTER, FREE = 0x1578, 0x0E86, 0x0E8A     # gold (24 bit), the unit's roster ids (5 bytes from $0E86), its last place
HERE = 82900     # stage-1 map: both units stand on the headquarters; the route clicks the unit at frame 82921
COST = 120       # "It will cost 120 Goth" for a FIGHTER

LEADER = 0x07BF  # $07BA + 5: the class of Lans, the unit leader (roster id 5); $07C0 (id 6, class 1) is the byte next to it
POKES = []       # applied at frame 5 of the run that opens the window
if variant != "full":
    POKES.append("5:%04X=%d" % (FREE, 0x0AFF))    # the last member leaves; the byte after it ($0E8B, a member of the next unit) stays
if variant == "multi":
    POKES.append("5:%04X=%d" % (LEADER, 99 | 1 << 8))
if variant.startswith("big"):
    POKES.append("5:%04X=%d" % (LEADER, 101 | 1 << 8))
if variant in ("big", "big_right"):
    POKES.append("5:%04X=%d" % (0x0E87, 0xFFFF))    # three free places: $0E87..$0E8A
    POKES.append("5:%04X=%d" % (0x0E89, 0xFFFF))
PLACE = {"big": (104, 62), "big_right": (136, 55)}.get(variant, (132, 82))    # where the pad's hand rests: the first free place ($0E87, top left) or the last ($0E8A)
PICK = {"multi": 3}.get(variant, 0)     # entry of the class list
NEW = {"multi": 25, "big": 52, "big_right": 52}.get(variant)    # SHAMAN; RED DRAGON (large)
if variant == "poor":
    POKES.append("5:%04X=100" % MONEY)

OPEN = ["10:128,106,h", "20:128,106",         # the unit (the first of the choice box's icons is the Lord's unit, the second Lans's)
        "120:127,121,h", "150:127,121"]      # Lans's unit: its window opens
SAVE = 250


def step(t, key, x, y, kind=""):
    # a hover first, as a list takes a click only when the pointer was over it for a frame
    return (t, key, [(t - 20, x, y, "h"), (t, x, y, kind)] if kind != "h" else [(t, x, y, "h")])


def money(w):
    return w[MONEY] | w[MONEY + 1] << 8 | w[MONEY + 2] << 16


pick = [step(250 + 50 * i, "DOWN", 104, 28 + 16 * (i + 1), "h") for i in range(PICK)]
steps = [
    step(10, "RIGHT", 120, 118, "h"),        # TACTICS (the window's hand rests on MOVE)
    step(60, "RIGHT", 132, 118, "h"),        # RECRUIT CHARACTER
    step(110, "A", 132, 118),
] + pick + [
    step(400, "A", 104, 28 + 16 * PICK),     # the class list: FIGHTER (the first entry) or the picked one
    step(700, "A", 128, 100),                # "It will cost 120 Goth to add this character."
    step(1000, "A", 64, 175),                # "Are you sure?" YES (the pad's hand rests on YES)
] + ([step(1100, "RIGHT", *PLACE, "h")] if variant == "big_right" else []) + [
    step(1300, "A", *PLACE),            # the free place of the unit panel (the pad's hand rests on it)
]
SHOTS = [(5, "unit window"), (100, "RECRUIT selected"), (390, "class list"), (690, "the cost"), (990, "are you sure"),
         (1290, "free place"), (1700, "after")]
CANCEL = None
if variant in ("full", "big_one"):
    steps = steps[:6] + [step(1300, "A", 128, 100)]      # "Sorry! No more characters may be added to this unit." / "...a large character..."
    SHOTS = SHOTS[:5] + [(1290, "refusal"), (1700, "after")]
elif variant == "poor":
    steps = steps[:4] + [step(700, "A", 128, 100)]       # "Sorry! You don't have enough money to add this character."
    SHOTS = SHOTS[:3] + [(690, "not enough money"), (1100, "after")]
elif variant.startswith("back_"):
    CANCEL = {"back_list": 3, "back_cost": 4, "back_sure": 5, "back_place": 6}[variant]
    SHOTS = [s for s in SHOTS if s[0] < steps[CANCEL][0]] + [(steps[CANCEL][0] + 300, "after right click / B")]
END = SHOTS[-1][0]

with tempfile.TemporaryDirectory() as out:
    here, win = os.path.join(out, "here.state"), os.path.join(out, "window.state")
    clicks = [c for c in stage_route.expand() if int(c.split(":")[0]) < HERE]
    run(out, HERE + 1, clicks=clicks, extra=["--save-state", "%d:%s" % (HERE, here)])
    check("the march to the stage-1 map is played by --click only", os.path.exists(here))
    if os.path.exists(here):
        run(out, SAVE + 2, state=here, clicks=OPEN, pokes=POKES, extra=["--save-state", "%d:%s" % (SAVE, win)])[0]
        check("the unit window is open", os.path.exists(win))
        got = {}
        for how, kw in (("mouse", {"clicks": mouse(steps, CANCEL)}), ("pad", {"script": pad(steps, CANCEL)})):
            shots = []
            for f, _ in SHOTS:
                shots += ["--shot", "%d:%s" % (f, os.path.join(out, "%s%d.png" % (how, f)))]
            got[how] = run(out, END + 1, state=win, extra=shots, **kw)
        pictures = set()
        for f, name in SHOTS:
            m, p = (read(os.path.join(out, "%s%d.png" % (how, f))) for how in ("mouse", "pad"))
            check("screen \"%s\": mouse and pad the same" % name, m is not None and m == p)
            pictures.add(m)
        check("the screens differ from each other (%d of %d)" % (len(pictures), len(SHOTS)), len(pictures) >= len(SHOTS) - 1)
        m, p = got["mouse"][0], got["pad"][0]
        diff = wram_diff(m, p, IGNORE)
        check("end: same WRAM%s" % (" (%s)" % " ".join("%s:%02X/%02X" % (i, m[int(i, 16)], p[int(i, 16)]) for i in diff[:8]) if diff else ""), not diff)
        start = run(out, SAVE + 2, state=win)[0]    # the window state itself: gold and roster before the flow
        if variant == "yes":
            check("yes: gold dropped by %d (%d -> %d)" % (COST, money(start), money(m)), money(start) - money(m) == COST)
            check("yes: the free place holds a new character (%02X)" % m[FREE], start[FREE] == 0xFF and m[FREE] != 0xFF)
        elif NEW:
            new = [r for r in m[ROSTER:ROSTER + 5] if r not in start[ROSTER:ROSTER + 5]]
            check("%s: gold dropped (%d -> %d), not by the FIGHTER's %d" % (variant, money(start), money(m), COST), money(start) - money(m) not in (0, COST))
            check("%s: one new character (%s) of class %d" % (variant, new, NEW), len(new) == 1 and m[0x07BA + new[0]] == NEW)
        else:
            check("%s: gold unchanged (%d)" % (variant, money(m)), money(m) == money(start))
            check("%s: the unit is as before" % variant, m[ROSTER:ROSTER + 5] == start[ROSTER:ROSTER + 5])
sys.exit(status())
