#!/usr/bin/env python3
"""Stage 3 cleared with the mouse only (OGRE-153). Usage: run_stage3_clear_check.py <ogre-exe> <install-dir> <stage3-state> [<stage4-state>]

The state is the world map after stage 2, written by run_stage2_clear_check.py (CTest fixture stage3_map). Plays
tools/stage_route.py ROUTE3 from it with --click events only. Checks that the stage-clear routine 05:A4D5 runs, the
screen shows Congratulations, and that at the end the clear flag $1726 (stage 3) is set while $15FC is still 3.
The optional last argument saves the world map after DATA SAVE for run_stage4_clear_check.py. About 3 minutes interpreted.
"""
import os
import subprocess
import sys
import tempfile

exe, inst, state = sys.argv[1:4]
stage4 = os.path.abspath(sys.argv[4]) if len(sys.argv) > 4 else None
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import stage_route
from png_rows import png_pixels

fail = 0


def check(name, ok):
    global fail
    print("%-74s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


check("the world-map state exists (run stage2_clear_mouse first)", os.path.exists(state))
if os.path.exists(state):
    with tempfile.TemporaryDirectory() as out:
        dump, shot = os.path.join(out, "wram.bin"), os.path.join(out, "clear.png")
        shots = [(stage_route.CLEAR3_FRAME + 700, "clear.png")]
        cmd = stage_route.command(exe, inst, out, shots, stage_route.LAST3_FRAME,
                                  ["--load-state", state, "--dump-wram", dump]
                                  + (["--save-state", "%d:%s" % (stage_route.LAST3_FRAME - 1, stage4)] if stage4 else []),
                                  stage_route.expand(stage_route.ROUTE3))
        check("only --click input: no --script, no --auto-dismiss, no --poke", not any(
            a in cmd for a in ("--script", "--auto-dismiss", "--poke16", "--hold16")))
        err = subprocess.run(cmd, capture_output=True, text=True, timeout=1200).stderr
        check("stage clear routine 05:A4D5 runs", "call 05:A4D5 frame" in err)
        rows = png_pixels(shot) if os.path.exists(shot) else None
        text = sum(1 for row in rows or () for (r, g, b) in row if r > 200 and g > 140 and b < 90)
        check("the clear screen shows the Congratulations text (%d orange pixels)" % text, text > 150)
        wram = b""
        if os.path.exists(dump):
            with open(dump, "rb") as fh:
                wram = fh.read()
        check("stage 3 is cleared ($1726 = 1, $15FC = 3)", len(wram) > 0x1726 and wram[0x15FC] == 3 and wram[0x1726] == 1)
sys.exit(1 if fail else 0)
