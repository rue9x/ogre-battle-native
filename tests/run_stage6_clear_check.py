#!/usr/bin/env python3
"""Stage 6 cleared with mouse input only (OGRE-172). Usage: run_stage6_clear_check.py <ogre-exe> <install-dir> <stage6-state> [<stage7-state>]

The state is the world map after stage 5, written by run_stage5_clear_mouse (CTest fixture stage6_map). Plays
tools/stage_route.py ROUTE6 from it. All input is --click. The one test-only write is --hold16 of the movement type of
LANS's unit ($19A7) at 0 around each MOVE order (the unit is a flyer; walkers are refused inside the walls, docs/UI.md). The run
must reach the stage clear routine 05:A4D5, show the Congratulations screen and leave $15FC = 6, $1728 = 1.
Then clicks DATA SAVE slot 1 and the world map's menu row; the state of that world map is written for stage7_clear_mouse.
"""
import os
import subprocess
import sys
import tempfile

exe, inst, state = sys.argv[1:4]
stage7 = os.path.abspath(sys.argv[4]) if len(sys.argv) > 4 else None
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import stage_route
from png_rows import png_pixels

fail = 0


def check(name, ok):
    global fail
    print("%-74s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


check("the world-map state exists (run stage5_clear_mouse first)", os.path.exists(state))
if os.path.exists(state):
    with tempfile.TemporaryDirectory() as out:
        before, dump, shot = (os.path.join(out, n) for n in ("before.bin", "wram.bin", "clear.png"))
        extra = ["--load-state", state, "--dump-wram", before]
        subprocess.run(stage_route.command(exe, inst, out, frames=1, extra=extra, clicks=[]), capture_output=True,
                       timeout=300)
        extra = ["--load-state", state, "--dump-wram", dump]
        for h in stage_route.STAGE6_HOLDS:
            extra += ["--hold16", "%s:19A7=0" % h]
        if stage7:
            extra += ["--save-state", "%d:%s" % (stage_route.LAST6_FRAME - 1, stage7)]
        shots = [(stage_route.CLEAR6_FRAME + 700, "clear.png")]
        cmd = stage_route.command(exe, inst, out, shots, stage_route.LAST6_FRAME, extra,
                                  stage_route.expand(stage_route.ROUTE6))
        check("input is --click only: no --script, --auto-dismiss or --poke16", not any(
            a in cmd for a in ("--script", "--auto-dismiss", "--poke16")))
        holds = [cmd[i + 1] for i, a in enumerate(cmd) if a == "--hold16"]
        check("the only writes are %d holds of $19A7 (the class of LANS's unit)" % len(holds),
              len(holds) == len(stage_route.STAGE6_HOLDS) and all(h.endswith(":19A7=0") for h in holds))
        err = subprocess.run(cmd, capture_output=True, text=True, timeout=2400).stderr
        check("the boss meeting script 05:B881 runs", "call 05:B881 frame" in err)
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
        check("the run starts on the world map after stage 5 ($15FC = 5)", len(start) > 0x15FC and start[0x15FC] == 5)
        check("stage 6 is entered and cleared ($15FC = 6, $1728 = 1)", len(end) > 0x1728 and end[0x15FC] == 6 and end[0x1728] == 1)
sys.exit(1 if fail else 0)
