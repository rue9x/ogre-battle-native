#!/usr/bin/env python3
"""Stage 4 cleared with mouse input only (OGRE-159). Usage: run_stage4_clear_check.py <ogre-exe> <install-dir> <stage4-state> [<stage5-state>]

The state is the world map after stage 3, written by run_stage3_clear_check.py (CTest fixture stage4_map). Plays
tools/stage_route.py ROUTE4 from it. All input is --click. One preparation is not input: stage_route.STAGE4_POKES raises
HP, strength, agility and intelligence of the Lord's and LANS's units once, at frame 1, because the army of the earlier
routes cannot win this stage. The stage clock, the enemies and the clear flags are not written. Checks that the
stage-clear routine 05:A4D5 runs, the screen shows Congratulations, and that at the end the game itself has set the
clear flag $1727 (stage 4) while $15FC is still 4.
The optional last argument saves the world map after DATA SAVE for run_stage5_clear_check.py.
"""
import os
import subprocess
import sys
import tempfile

exe, inst, state = sys.argv[1:4]
stage5 = os.path.abspath(sys.argv[4]) if len(sys.argv) > 4 else None
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import stage_route
from png_rows import png_pixels

fail = 0


def check(name, ok):
    global fail
    print("%-74s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


# per-character arrays the pokes may write, for roster ids 0..9: HP, maximum HP (u16); strength, agility, intelligence (u8)
OWN_STATS = [(0x099A, 20), (0x0ADA, 20), (0xF24C, 10), (0xF2EC, 10), (0xF38C, 10)]


def own_stat_poke(poke):
    frame, rest = poke.split(":")
    addr = int(rest.split("=")[0], 16)
    return frame == "1" and any(base <= addr and addr + 2 <= base + size for base, size in OWN_STATS)


check("the pokes write only stats of the route's own characters, at frame 1",
      all(own_stat_poke(p) for p in stage_route.STAGE4_POKES))
check("the world-map state exists (run stage3_clear_mouse first)", os.path.exists(state))
if os.path.exists(state):
    with tempfile.TemporaryDirectory() as out:
        before, dump, shot = (os.path.join(out, n) for n in ("before.bin", "wram.bin", "clear.png"))
        extra = ["--load-state", state, "--dump-wram", before]
        subprocess.run(stage_route.command(exe, inst, out, frames=1, extra=extra, clicks=[]), capture_output=True,
                       timeout=300)
        extra = ["--load-state", state, "--dump-wram", dump]
        for p in stage_route.STAGE4_POKES:
            extra += ["--poke16", p]
        if stage5:
            extra += ["--save-state", "%d:%s" % (stage_route.LAST4_FRAME - 1, stage5)]
        shots = [(stage_route.CLEAR4_FRAME + 700, "clear.png")]
        cmd = stage_route.command(exe, inst, out, shots, stage_route.LAST4_FRAME, extra,
                                  stage_route.expand(stage_route.ROUTE4))
        check("input is --click only: no --script, --auto-dismiss or --hold16", not any(
            a in cmd for a in ("--script", "--auto-dismiss", "--hold16")))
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
        check("stage 4 is not cleared at the start ($1727 = 0)", len(start) > 0x1727 and start[0x1727] == 0)
        check("stage 4 is cleared ($1727 = 1, $15FC = 4)", len(end) > 0x1727 and end[0x15FC] == 4 and end[0x1727] == 1)
sys.exit(1 if fail else 0)
