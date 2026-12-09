#!/usr/bin/env python3
"""Stage 5 cleared with mouse input only (OGRE-167). Usage: run_stage5_clear_check.py <ogre-exe> <install-dir> <stage5-state> [<stage6-state>]

The state is the world map after stage 4, written by run_stage4_clear_check.py (CTest fixture stage5_map). Plays
tools/stage_route.py ROUTE5 from it. All input is --click and this run writes no memory; the state still holds the
stats that stage_route.STAGE4_POKES raised for stage 4. Checks that the stage-clear routine 05:A4D5 runs, the screen
shows Congratulations, and that at the end the game itself has set the clear flag $1728 (stage 5) while $15FC is still 5.
"""
import os
import subprocess
import sys
import tempfile

exe, inst, state = sys.argv[1:4]
stage6 = os.path.abspath(sys.argv[4]) if len(sys.argv) > 4 else None
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import stage_route
from png_rows import png_pixels

fail = 0


def check(name, ok):
    global fail
    print("%-74s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


check("the world-map state exists (run stage4_clear_mouse first)", os.path.exists(state))
if os.path.exists(state):
    with tempfile.TemporaryDirectory() as out:
        before, dump, shot = (os.path.join(out, n) for n in ("before.bin", "wram.bin", "clear.png"))
        extra = ["--load-state", state, "--dump-wram", before]
        subprocess.run(stage_route.command(exe, inst, out, frames=1, extra=extra, clicks=[]), capture_output=True,
                       timeout=300)
        extra = ["--load-state", state, "--dump-wram", dump]
        if stage6:
            extra += ["--save-state", "%d:%s" % (stage_route.LAST5_FRAME - 1, stage6)]
        shots = [(stage_route.CLEAR5_FRAME + 700, "clear.png")]
        cmd = stage_route.command(exe, inst, out, shots, stage_route.LAST5_FRAME, extra,
                                  stage_route.expand(stage_route.ROUTE5))
        check("input is --click only: no --script, --auto-dismiss, --poke16 or --hold16", not any(
            a in cmd for a in ("--script", "--auto-dismiss", "--poke16", "--hold16")))
        err = subprocess.run(cmd, capture_output=True, text=True, timeout=1200).stderr
        check("stage clear routine 05:A4D5 runs", "call 05:A4D5 frame" in err)
        rows = png_pixels(shot) if os.path.exists(shot) else None
        text = sum(1 for row in rows or () for (r, g, b) in row if r > 200 and g > 140 and b < 90)
        check("the clear screen shows the Congratulations text (%d orange pixels)" % text, text > 150)
        wram = []
        for path in (before, dump):
            data = b""
            if os.path.exists(path):
                with open(path, "rb") as fh:
                    data = fh.read()
            wram.append(data)
        start, end = wram
        check("stage 5 is not cleared at the start ($1728 = 0)", len(start) > 0x1728 and start[0x1728] == 0)
        check("stage 5 is cleared ($1728 = 1, $15FC = 5)", len(end) > 0x1728 and end[0x15FC] == 5 and end[0x1728] == 1)
sys.exit(1 if fail else 0)
