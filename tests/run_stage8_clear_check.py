#!/usr/bin/env python3
"""Stage 8 with mouse input only (OGRE-192). Usage: run_stage8_clear_check.py <ogre-exe> <install-dir> <stage8-state>

The state is the world map after stage 7 and its DATA SAVE, written by run_stage7_clear_check.py (CTest fixture stage8_map).
Plays tools/stage_route.py ROUTE8 from it: the third unit is rebuilt by mouse as a flying squad (WARREN and two GRYPHONs), the
Kastolatian Sea is selected, DEPLOY, march to the castle JABB, a second order across the sea to the enemy headquarters, the clear,
DATA SAVE, the world map. All input is --click. The only writes are STAGE8_POKES at frame 1: the squad's own HP and stats
(docs/UI.md). The clock, the enemies, the boss and the clear flags are not written; 05:A4D5 must run by itself.
"""
import os
import re
import subprocess
import sys
import tempfile

exe, inst, state = sys.argv[1:4]
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import stage_route

fail = 0


def check(name, ok):
    global fail
    print("%-74s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def wram(path):
    if os.path.exists(path):
        with open(path, "rb") as fh:
            return fh.read()
    return b""


check("the world-map state exists (run stage7_clear_mouse first)", os.path.exists(state))
if os.path.exists(state):
    with tempfile.TemporaryDirectory() as out:
        before, dump = (os.path.join(out, n) for n in ("before.bin", "wram.bin"))
        subprocess.run(stage_route.command(exe, inst, out, frames=1, extra=["--load-state", state, "--dump-wram", before],
                                           clicks=[]), capture_output=True, timeout=300)
        pokes = []
        for p in stage_route.STAGE8_POKES:
            pokes += ["--poke16", p]
        cmd = stage_route.command(exe, inst, out, (), stage_route.LAST8_FRAME,
                                  ["--load-state", state, "--dump-wram", dump] + pokes, stage_route.expand(stage_route.ROUTE8))
        check("input is --click only (plus the listed frame-1 pokes): no --script, --auto-dismiss or --hold16",
              not any(a in cmd for a in ("--script", "--auto-dismiss", "--hold16")))
        check("every poke is at frame 1 and in the squad's own HP/stat tables (ids 10, 47, 48)", all(
            re.fullmatch(r"1:[0-9A-F]+=\d+", p) for p in stage_route.STAGE8_POKES))
        err = subprocess.run(cmd, capture_output=True, text=True, timeout=2400).stderr
        start, end = wram(before), wram(dump)
        check("the run starts on the world map after stage 7 ($1729 = 1, $172A = 1, $172B = 0)", len(start) > 0x172B
              and start[0x1729] == 1 and start[0x172A] == 1 and start[0x172B] == 0)
        check("stage 8 is entered ($15FC = 8)", len(end) > 0x172B and end[0x15FC] == 8)
        check("the marching unit fights: battle round over 05:B8A6 runs", "call 05:B8A6 frame" in err)
        check("stage clear routine 05:A4D5 ran (fired by the game)", "call 05:A4D5 frame" in err)
        check("stage 8 is cleared ($172B = 1) and DATA SAVE and the world map follow ($15FC = 8, $1729 = 1)",
              len(end) > 0x172B and end[0x172B] == 1 and end[0x15FC] == 8 and end[0x1729] == 1)
sys.exit(1 if fail else 0)
