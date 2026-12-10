#!/usr/bin/env python3
"""YES to the boss's surrender question on stage 6, mouse against pad (OGRE-191, docs/UI.md).
Usage: run_stage6_boss_yes_check.py <ogre-exe> <install-dir> <stage6-state>

The state is the world map after stage 5 (CTest fixture stage6_map). With --click and the --hold16 of $19A7 only, ROUTE6 of
tools/stage_route.py plays up to the boss's question "Don't be fools! Surrender to me now!" and a state is saved just before
the box. From that state one run answers YES by mouse (the left entry of the list) and one by the pad (A); the message pages
that follow close on a click or on A. A third run answers NO as ROUTE6 does. At every screen mouse and pad give the same
screenshot. At the points below they have the same WRAM apart from the pad registers, stack and scratch bytes and the sound count.
"""
import os
import sys
import tempfile

from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

state = sys.argv[3]
QUESTION = 182018   # the state is saved here (ROUTE6 frames); the box shows at once
# $AB: high byte of the held buttons; $11A, $11B, $11E, $11F, $165F: frame-dependent scratch on the map (docs/UI.md)
IGNORE = SOUND + PAD + (0x00AB, 0x011A, 0x011B, 0x011E, 0x011F, 0x165F) + STAGE_BUSY


def step(t, key, x, y, kind=""):
    return (t, key, [(t, x, y, kind)])


# Frames count from the saved state. YES is the left entry of the list (box low, y 191); then three message pages.
STEPS = [step(12, "A", 64, 191)] + [step(t, "A", 90, 175) for t in (200, 500, 800)]
SHOTS = [(5, "the question"), (100, "Excellent, the Empire can be quite merciful"), (300, "LANS's Unit has surrendered"),
         (1500, "the dark map"), (4500, "the map by day")]
# After the last page the pointer of the mouse run rests at the page click; the pad run's cursor rests at 128,112 (map
# pixels $14DE / $14E0). A hover there before the shots makes the two runs identical.
HOVER = ["1000:128,112,h"]
POINTS = [("the question", 5), ("after the answer", 100), ("the surrender", 300), ("the branch's end", 4500)]
NO_CLICKS = ["12:91,191"]    # NO as ROUTE6 does

with tempfile.TemporaryDirectory() as out:
    branch = os.path.join(out, "question.state")
    check("the stage-6 world-map state exists (run stage5_clear_mouse first)", os.path.exists(state))
    if os.path.exists(state):
        clicks = [c for c in stage_route.expand(stage_route.ROUTE6) if int(c.split(":")[0]) <= QUESTION]
        holds = []
        for h in stage_route.STAGE6_HOLDS:
            holds += ["--hold16", "%s:19A7=0" % h]
        base = run(out, QUESTION + 2, state=state, clicks=clicks, extra=holds + ["--save-state", "%d:%s" % (QUESTION, branch)])
        check("the route to the boss is played by --click only (and the $19A7 holds); the state is saved at the question",
              os.path.exists(branch))
    if os.path.exists(branch):
        got = {}
        for how, kw in (("mouse", {"clicks": mouse(STEPS) + HOVER}), ("pad", {"script": pad(STEPS)}), ("no", {"clicks": NO_CLICKS})):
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
        check("the screens differ from each other (%d of %d)" % (len(pictures), len(SHOTS)), len(pictures) >= len(SHOTS) - 1)
        for name, _ in POINTS:
            m, p = got["mouse", name][0], got["pad", name][0]
            diff = wram_diff(m, p, IGNORE)
            check("%s: same WRAM%s" % (name, " (%s)" % " ".join(diff[:8]) if diff else ""), not diff)
        yes_pic = read(os.path.join(out, "mouse100.png"))
        no_pic = read(os.path.join(out, "no100.png"))
        check("YES shows other words than NO after the answer", yes_pic is not None and yes_pic != no_pic)
        end = got["mouse", "the branch's end"][0]
        print("info: at the end $1728 = %d, $15FC = %d (as before the question)" % (end[0x1728], end[0x15FC]))
        diff = wram_diff(end, got["no", "the branch's end"][0], IGNORE)
        print("info: WRAM bytes that YES and NO leave different at 4500: %d" % len(diff))
sys.exit(status())
