#!/usr/bin/env python3
"""A dead character revived at a temple by mouse, mouse against pad (OGRE-171, docs/UI.md).
Usage: run_temple_check.py <ogre-exe> <install-dir> [no|poor|away|two|back_list|back_monk|back_price|unit]

No state is needed: the script plays stage 0 from a cold boot with --click only (tools/stage_route.py) up to the
Roshfallian Temple on the hill (liberated, Warren's pages closed) and clicks the unit there, which opens its unit window.
The one preparation is a poke on the army: character 1 of the unit dies (HP $099C = 0, status $08FB = 1). The state is
saved with the unit window open; from it one run uses the mouse and one the pad:
  unit window: the third icon is REVIVE CHARACTER (it shows only at a temple, with a dead character in the unit),
  the dead character, "It will cost 780 Goth to revive this character." and the monk's "Are you ready?" YES / NO.
Both runs give the same screenshot at every screen. At the end they have the same WRAM apart from the pad registers,
stack and scratch bytes and the sound count. With YES the gold drops by the price and the character is alive (HP > 0,
status bit 0 clear); with NO (argument no) the gold and the character are as before.
Two refusals (OGRE-174): "poor" pokes the gold to 100 before the same flow, so after the price the game says "You don't have enough
money to revive this character." (message 60), dismissed by a click; "away" saves the state at the start of the stage (frame
12220, unit window open, the unit nowhere near a temple): there is no REVIVE icon, the third icon is EDIT. In both the gold
and the dead character are unchanged at the end and mouse and pad agree.
Two dead characters (OGRE-178): "two" kills a second character too ($099E / $08FC, the one under the hand when the list opens) and
picks the other one, the second in the list; only it is revived, the gold drops by its price. "back_list" and "back_monk" run the
flow up to the character list / the monk's question and there press a right click (mouse) or B (pad): the gold is unchanged and both
characters stay dead.
Two more (OGRE-180): "back_price" presses a right click (mouse) or B (pad) at the price message: the game goes back to the character list,
the gold is unchanged and the character stays dead. "unit" saves the state before the unit is clicked (frame 27870, the stage map with the
unit on the temple), so the unit click (mouse) / A on the game's cursor (pad) and the choice box's UNIT icon come first, then the same
flow as the default up to YES.
"""
import os
import sys
import tempfile

from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

variant = sys.argv[3] if len(sys.argv) > 3 else "yes"
IGNORE = SOUND + PAD + (0x00AB,) + STAGE_BUSY    # $AB: high byte of the held buttons
MONEY, HP, STATUS = 0x1578, 0x099C, 0x08FB       # gold (24 bit), HP of character 1 (16 bit), its status byte
HP2, STATUS2 = HP + 2, STATUS + 1                # the same for character 2 (HP 2 bytes apart, status 1 byte apart)
PRICE = 780                                      # 3 times the character's deployment cost (message 59)
SAVE = 28060     # the unit window is open: the route clicks the unit at frame 27880 and its icon at 27980
POKES = ["27700:%04X=0" % HP, "27700:%04X=1" % STATUS]
CANCEL = None    # index of the step that becomes a right click (mouse) / B (pad), the flow ends there
if variant == "poor":
    POKES.append("27700:%04X=100" % MONEY)
if variant in ("two", "back_list", "back_monk"):
    # a second dead character: the one under the hand when the list opens (top of the left column); the picked one
    # (top of the right column) is the second in the list
    POKES += ["27700:%04X=0" % HP2, "27700:%04X=1" % STATUS2]
if variant == "unit":
    SAVE = 27870     # the stage map, before the route clicks the unit at 27880
if variant == "away":
    SAVE = 12220     # the route clicks the unit at frame 12180; the window is open
    POKES = ["12100:%04X=0" % HP, "12100:%04X=1" % STATUS]


def step(t, key, x, y, kind=""):
    # a hover first, as a list takes a click only when the pointer was over it for a frame
    return (t, key, [(t - 20, x, y, "h"), (t, x, y, kind)] if kind != "h" else [(t, x, y, "h")])


def money(w):
    return w[MONEY] | w[MONEY + 1] << 8 | w[MONEY + 2] << 16


steps = [
    step(150, "RIGHT", 132, 118, "h"),    # REVIVE CHARACTER (the window's hand rests on TACTICS)
    step(200, "A", 132, 118),
    step(500, "RIGHT", 137, 67, "h"),     # the dead character, top of the right column
    step(550, "A", 137, 67),
    step(900, "A", 128, 100),             # "It will cost 780 Goth to revive this character."
]
if variant == "away":
    steps = [step(150, "RIGHT", 143, 118, "h"), step(200, "A", 143, 118)]     # the third icon, EDIT
elif variant == "poor":
    steps += [step(1300, "A", 128, 100)]       # message 60 follows the price: a click dismisses it
elif variant == "no":
    steps += [step(1300, "RIGHT", 90, 192, "h"), step(1350, "A", 90, 192)]     # "Are you ready?" NO
else:
    steps += [step(1300, "A", 62, 192)]                                         # YES
if variant == "unit":
    # the unit click and the choice box's first icon (UNIT) come before the window, which is open 190 frames after the save
    OFF = 190
    # the mouse clicks where the pad's cursor rests (128,112): the cursor position WRAM follows the pointer, a click at 131,105 differs there
    # the hand rests on MOVE here, not on TACTICS: the pad needs one more RIGHT (the mouse hovers over TACTICS on the way)
    steps = [step(10, "A", 128, 112), step(110, "A", 118, 121), step(250, "RIGHT", 120, 118, "h")] + [
        (t + OFF, k, [(f + OFF, x, y, kd) for f, x, y, kd in cl]) for t, k, cl in steps]
SHOTS = [(90, "unit window"), (190, "REVIVE selected"), (490, "the characters"), (540, "dead one picked"),
         (880, "the price"), (1290, "are you ready"), (1340, "answer chosen"), (1900, "after")]
if variant == "unit":
    SHOTS = [(5, "the map"), (105, "choice box")] + [(f + OFF, n) for f, n in SHOTS]
if variant == "back_price":
    CANCEL = 4     # the step that dismisses the price message
    SHOTS = SHOTS[:5] + [(1100, "after right click / B")]
if variant == "away":
    SHOTS = [(90, "unit window"), (190, "third icon selected"), (490, "after")]
if variant == "poor":
    SHOTS = SHOTS[:5] + [(1290, "not enough money"), (1700, "after")]
if variant == "back_list":
    CANCEL = 2     # the step that picks the character
    SHOTS = [(90, "unit window"), (190, "REVIVE selected"), (490, "the characters"), (700, "after right click / B")]
if variant == "back_monk":
    CANCEL = 5     # the step that answers the monk
    SHOTS = SHOTS[:6] + [(1700, "after right click / B")]
END = SHOTS[-1][0]

with tempfile.TemporaryDirectory() as out:
    branch = os.path.join(out, "temple.state")
    clicks = [c for c in stage_route.expand() if int(c.split(":")[0]) < SAVE]
    base = run(out, SAVE + 1, clicks=clicks, pokes=POKES, extra=["--save-state", "%d:%s" % (SAVE, branch)])
    check("the march to the temple is played by --click only", os.path.exists(branch))
    if os.path.exists(branch):
        w0 = base[0]
        check("a character of the unit is dead (HP 0, status 1)", w0[HP] | w0[HP + 1] << 8 == 0 and w0[STATUS] == 1)
        if variant in ("two", "back_list", "back_monk"):
            check("a second character of the unit is dead (HP 0, status 1)", w0[HP2] | w0[HP2 + 1] << 8 == 0 and w0[STATUS2] == 1)
        got = {}
        for how, kw in (("mouse", {"clicks": mouse(steps, CANCEL)}), ("pad", {"script": pad(steps, CANCEL)})):
            shots = []
            for f, _ in SHOTS:
                shots += ["--shot", "%d:%s" % (f, os.path.join(out, "%s%d.png" % (how, f)))]
            got[how] = run(out, END + 1, state=branch, extra=shots, **kw)
        pictures = set()
        for f, name in SHOTS:
            m, p = (read(os.path.join(out, "%s%d.png" % (how, f))) for how in ("mouse", "pad"))
            check("screen \"%s\": mouse and pad the same" % name, m is not None and m == p)
            pictures.add(m)
        check("the screens differ from each other (%d of %d)" % (len(pictures), len(SHOTS)),
              len(pictures) >= len(SHOTS) - 1)
        m, p = got["mouse"][0], got["pad"][0]
        diff = wram_diff(m, p, IGNORE)
        check("end: same WRAM%s" % (" (%s)" % " ".join(diff[:8]) if diff else ""), not diff)
        check("end: same gold and character state", (money(m), m[HP:HP + 2], m[STATUS]) ==
              (money(p), p[HP:HP + 2], p[STATUS]))
        if variant in ("no", "poor", "away", "back_list", "back_monk", "back_price"):
            check("%s: gold unchanged (%d)" % (variant, money(m)), money(m) == money(w0))
            check("%s: the character is still dead" % variant, m[HP] | m[HP + 1] << 8 == 0 and m[STATUS] == 1)
        if variant in ("back_list", "back_monk"):
            check("%s: the second dead character is still dead" % variant,
                  m[HP2] | m[HP2 + 1] << 8 == 0 and m[STATUS2] == 1)
        if variant == "two":
            check("two: the second dead character stays dead", m[HP2] | m[HP2 + 1] << 8 == 0 and m[STATUS2] == 1)
        if variant in ("yes", "two", "unit"):
            check("%s: gold dropped by %d (%d -> %d)" % (variant, PRICE, money(w0), money(m)), money(w0) - money(m) == PRICE)
            check("%s: " % variant + "the character is alive (HP %d, status %d)" % (m[HP] | m[HP + 1] << 8, m[STATUS]),
                  m[HP] | m[HP + 1] << 8 > 0 and m[STATUS] & 1 == 0)
sys.exit(status())
