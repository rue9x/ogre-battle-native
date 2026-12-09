#!/usr/bin/env python3
"""YES to Deneb's question on stage 5, mouse against pad (OGRE-173, docs/UI.md).
Usage: run_stage5_deneb_check.py <ogre-exe> <install-dir> <stage5-state>

The state is the world map after stage 4 (CTest fixture stage5_map). With --click only, ROUTE5 of tools/stage_route.py
plays up to the question "Will you forgive me?" and a state is saved just before the question box. From that state one
run answers YES by mouse (the left entry of the list, the cursor rests on it) and one by the pad (A), and the message
pages that follow are closed by a click or by A. A third run answers NO as ROUTE5 does. At every screen mouse and pad give
the same screenshot. At the points below they have the same WRAM apart from the pad registers, stack and scratch bytes and the
sound count. After YES the game shows its own pages, the stage clear and DATA SAVE: $1728 = 1 and $15FC = 5, as after NO.
"""
import os
import sys
import tempfile

from mouse_pad import PAD, SOUND, STAGE_BUSY, check, mouse, pad, read, run, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

state = sys.argv[3]
QUESTION = 33300    # the state is saved here; the box shows at 33311
IGNORE = SOUND + PAD + (0x00AB,) + STAGE_BUSY    # $AB: high byte of the held buttons


def step(t, key, x, y, kind=""):
    return (t, key, [(t, x, y, kind)])


# Frames count from the saved state. YES is the left entry of the list: first question (box low, y 191), then "You'll
# really forgive me?" (box higher, y 178). The message pages after it close on a click or A.
STEPS = [step(12, "A", 64, 191), step(150, "A", 64, 178)] + [step(t, "A", 90, 175) for t in (400, 700)]
HOVER = ["1500:20,20,h"]    # off the DATA SAVE slots, where the pointer of the last page click would sit
SHOTS = [(5, "the question"), (100, "second question"), (300, "Thank you"), (600, "the scroll"), (900, "Congratulations box"),
         (1300, "fireworks"), (1700, "the clear screen"), (3200, "DATA SAVE")]
POINTS = [("second question", 100), ("Thank you", 300), ("the box", 900), ("the clear", 1700), ("DATA SAVE", 3200)]
# NO as ROUTE5 does: the pages of its answer
NO_CLICKS = ["12:91,191", "210:90,175", "400:90,175", "600:90,175"]

with tempfile.TemporaryDirectory() as out:
    branch = os.path.join(out, "question.state")
    check("the stage-5 world-map state exists (run stage4_clear_mouse first)", os.path.exists(state))
    clicks = [c for c in stage_route.expand(stage_route.ROUTE5) if int(c.split(":")[0]) < 33312]
    base = run(out, QUESTION + 2, state=state, clicks=clicks, extra=["--save-state", "%d:%s" % (QUESTION, branch)])
    check("the march to Deneb is played by --click only; stage 5 is not cleared yet",
          os.path.exists(branch) and base[0][0x1728] == 0)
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
        check("the screens differ from each other (%d of %d)" % (len(pictures), len(SHOTS)), len(pictures) >= len(SHOTS) - 2)
        for name, _ in POINTS:
            m, p = got["mouse", name][0], got["pad", name][0]
            diff = wram_diff(m, p, IGNORE)
            check("%s: same WRAM%s" % (name, " (%s)" % " ".join(diff[:8]) if diff else ""), not diff)
        end = got["mouse", "DATA SAVE"][0]
        check("YES: stage 5 is cleared ($1728 = 1, $15FC = 5)", end[0x1728] == 1 and end[0x15FC] == 5)
        yes_pic = read(os.path.join(out, "mouse100.png"))
        no_pic = read(os.path.join(out, "no100.png"))
        check("YES shows other words than NO after the answer", yes_pic is not None and yes_pic != no_pic)
        no = got["no", "DATA SAVE"][0]
        # What the answer causes in WRAM (found by diffing the two runs): $1271 is 0 after YES, 1 after NO; the bytes
        # $1273, $1275 and $1277 are 1 after YES, 2 after NO (2 before the question).
        check("YES sets the answer bytes: $1271 = 0, $1273/$1275/$1277 = 1 (NO: 1, 2, 2, 2; before: 0, 2, 2, 2)",
              [end[a] for a in (0x1271, 0x1273, 0x1275, 0x1277)] == [0, 1, 1, 1]
              and [no[a] for a in (0x1271, 0x1273, 0x1275, 0x1277)] == [1, 2, 2, 2]
              and [base[0][a] for a in (0x1271, 0x1273, 0x1275, 0x1277)] == [0, 2, 2, 2])
        diff = wram_diff(end, no, IGNORE)
        print("info: WRAM bytes that YES and NO leave different at DATA SAVE: %d" % len(diff))
sys.exit(status())
