#!/usr/bin/env python3
"""Stages 0 and 1 cleared with the mouse only (OGRE-66, OGRE-148, OGRE-149). Usage: run_stage_clear_check.py <ogre-exe> <install-dir> [stage2-state-out]

Needs a real install (never the ROM); CTest registers it only when OGRE_TEST_INSTALL is set. Plays the new game from a
cold boot with tools/stage_route.py: only --click events (no --script pad input, no --auto-dismiss), through the title,
name entry, tarot questions and card, the world map, stage 0 to its clear, DATA SAVE, stage 1 (unit deployment, marches,
battles, boss) to its clear, DATA SAVE and the stage-2 selection. Checks:
  * every checkpoint routine of the route is reached (town scripts, boss meetings, battle rounds, two stage clears
    05:A4D5) and both stage-clear screens are on screenshots (bright text);
  * the stage-1 unit window is on a screenshot;
  * at the end of the run the stage number $15FC is 2 and the clear flags $1723 (stage 0) and $1724 (stage 1) are set;
  * the command line carries clicks only (no --script, --auto-dismiss, --poke16 or --hold16).
About 6 minutes interpreted.
"""
import os
import re
import sys
import tempfile

exe, inst = sys.argv[1:3]
save = sys.argv[3] if len(sys.argv) > 3 else None   # state of the stage-2 map, for run_stage2_clear_check.py
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import stage_route
from png_rows import png_pixels

fail = 0


def check(name, ok):
    global fail
    print("%-62s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


with tempfile.TemporaryDirectory() as out:
    clears = ["clear%d.png" % i for i in range(len(stage_route.CLEAR_FRAMES))]
    window, dump = "window.png", os.path.join(out, "wram.bin")
    extra = ["--dump-wram", dump]
    if save:
        if os.path.exists(save):
            os.remove(save)     # never leave a stale state for the stage-2 check
        extra += ["--save-state", "%d:%s" % (stage_route.LAST_FRAME - 1, save)]
    err = stage_route.run(exe, inst, out, extra=extra,
                          shots=[(f + 700, n) for f, n in zip(stage_route.CLEAR_FRAMES, clears)]
                          + [(stage_route.WINDOW_FRAME, window)])
    for what, addr, need in stage_route.CHECKPOINTS:
        n = len(re.findall(r"call %s frame" % re.escape(addr), err))
        check("%s (%s): %d, need %d" % (what, addr, n, need), n >= need)
    for stage, name in enumerate(clears):
        path = os.path.join(out, name)
        rows = png_pixels(path) if os.path.exists(path) else None
        check("stage-%d clear screenshot was written" % stage, rows is not None)
        if rows:
            # "YOU COMPLETED THIS MAP." / "BONUS MONEY": orange-yellow text (red and green high, blue low) on a dark map
            text = sum(1 for row in rows for (r, g, b) in row if r > 200 and g > 140 and b < 90)
            check("stage-%d clear screen shows the Congratulations text (%d orange pixels)" % (stage, text), text > 150)
    wram = open(dump, "rb").read() if os.path.exists(dump) else b""
    check("stage 2 is being played ($15FC = 2) after stages 0 and 1 were cleared ($1723, $1724)",
          len(wram) > 0x1724 and wram[0x15FC] == 2 and wram[0x1723] == 1 and wram[0x1724] == 1)
    path = os.path.join(out, window)
    rows = png_pixels(path) if os.path.exists(path) else None
    check("stage-1 screenshot was written", rows is not None)
    if rows:
        # the unit window's panel is a flat dark blue, a colour the map itself does not use
        panel = sum(row.count((41, 66, 165)) for row in rows)
        check("stage-1 map shows the unit window (%d panel pixels)" % panel, panel > 1500)
    cmd = stage_route.command(exe, inst, out)
    check("only --click input: no --script, no --auto-dismiss, no --poke", not any(
        a in cmd for a in ("--script", "--auto-dismiss", "--poke16", "--hold16")))
    check("every click fits the --click limit (4096)", cmd.count("--click") <= 4096)
sys.exit(1 if fail else 0)
