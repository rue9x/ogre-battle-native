#!/usr/bin/env python3
"""Stage 7 cleared with mouse input only (OGRE-189). Usage: run_stage7_clear_check.py <ogre-exe> <install-dir> <stage7-state> [<stage8-state>]

The state is the world map after stage 6 and its DATA SAVE, written by run_stage6_clear_check.py (CTest fixture stage7_map).
Plays tools/stage_route.py ROUTE7 from it: select stage 7 on the world map, DEPLOY, march to the castle, the boss, Congratulations,
DATA SAVE, the world map; the state of that world map is written for stage8_clear_mouse. All input is --click and this run writes no memory. Must reach 05:A4D5 and leave $15FC = 7, $172A = 1.
"""
import os
import subprocess
import sys
import tempfile

exe, inst, state = sys.argv[1:4]
stage8 = os.path.abspath(sys.argv[4]) if len(sys.argv) > 4 else None
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import stage_route
from png_rows import png_pixels

fail = 0


def check(name, ok):
    global fail
    print("%-74s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


check("the world-map state exists (run stage6_clear_mouse first)", os.path.exists(state))
if os.path.exists(state):
    with tempfile.TemporaryDirectory() as out:
        before, dump, shot = (os.path.join(out, n) for n in ("before.bin", "wram.bin", "clear.png"))
        extra = ["--load-state", state, "--dump-wram", before]
        subprocess.run(stage_route.command(exe, inst, out, frames=1, extra=extra, clicks=[]), capture_output=True,
                       timeout=300)
        extra = ["--load-state", state, "--dump-wram", dump]
        if stage8:
            extra += ["--save-state", "%d:%s" % (stage_route.LAST7_FRAME - 1, stage8)]
        shots = [(stage_route.CLEAR7_FRAME + 700, "clear.png")]
        cmd = stage_route.command(exe, inst, out, shots, stage_route.LAST7_FRAME, extra,
                                  stage_route.expand(stage_route.ROUTE7))
        check("input is --click only: no --script, --auto-dismiss, --poke16 or --hold16", not any(
            a in cmd for a in ("--script", "--auto-dismiss", "--poke16", "--hold16")))
        err = subprocess.run(cmd, capture_output=True, text=True, timeout=1500).stderr
        check("a fight on the way: the boss meeting script 05:B881 runs", "call 05:B881 frame" in err)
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
        check("the run starts on the world map after stage 6 (stage 6 cleared, stage 7 not: $1729 = 1, $172A = 0)", len(start) > 0x172A and start[0x1729] == 1 and start[0x172A] == 0)
        check("stage 7 is entered and cleared ($15FC = 7, $172A = 1)", len(end) > 0x172A and end[0x15FC] == 7 and end[0x172A] == 1)
sys.exit(1 if fail else 0)
