#!/usr/bin/env python3
"""Event screens that stage 0 does not use, driven by mouse only from a cold boot (OGRE-74).
Usage: run_event_screens_check.py <ogre-exe> <install-dir>

Needs a real install (never the ROM); CTest registers it only when OGRE_TEST_INSTALL is set. No save state: the run
plays the stage-0 route of tools/stage_route.py up to the first temple (about 25400 frames), where the test mod
tests/event_screens_mod replaces the second-visit script of that temple (`list2 0 0`) with a script that runs
  give_item (the "You got a ..." window), find_random_item, ask_retry (YES / NO list), ask (YES / NO list)
and shows a marker line (`say N`) after each screen. Input is `--click` only (no --script, --auto-dismiss, --poke).
Checks (trace of 05:BF93 and 05:C005, WRAM dump at the end):
  * the markers 1, 2, 3, 4 appear in this order: the item window closed on a click, `ask_retry` answered YES
    (branch of `if_choice_zero`), `ask` answered NO (branch of `if_choice_nonzero`); the wrong-branch markers 5, 6 never;
  * the two questions (05:C005, string 0C) were shown;
  * the item is in the army list: `$157E` starts with item 6A, count 1 (docs/EVENTS.md, `give_item`).
About 35 s interpreted.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

exe, inst = sys.argv[1:3]
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, "..", "tools"))
import stage_route

LAST_ROUTE_FRAME = 25390   # the route up to the "keep this card?" answer; the temple's second action runs at 25388
# (frame, x, y) clicks after that, found by a traced run: the item window (25560), pages (every 60 frames), the first
# question is shown at 26162 (YES list at x 64), the second at 26462 (NO at x 90)
CLICKS = ([(f, 128, 100) for f in range(25560, 26161, 60)] + [(26300, 64, 175)] +
          [(f, 128, 100) for f in range(26400, 26701, 60)] + [(27100, 90, 175)] +
          [(f, 128, 100) for f in range(27200, 27601, 60)])
LAST_FRAME = 28000
fail = 0


def check(name, ok):
    global fail
    print("%-66s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


with tempfile.TemporaryDirectory(prefix="ogre_evscreens_") as d:
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(d, "data"))
    shutil.copytree(os.path.join(here, "event_screens_mod"), os.path.join(d, "mods", "event_screens"))
    clicks = [c for c in stage_route.expand() if int(c.split(":")[0]) <= LAST_ROUTE_FRAME]
    clicks += ["%d:%d,%d" % c for c in CLICKS]
    wram = os.path.join(d, "w.bin")
    cmd = [exe, "--data", d, "--user", os.path.join(d, "user"), "--no-sram", "--interp", "--headless", str(LAST_FRAME),
           "--dump-wram", wram, "--trace-call", "05:BF93", "--trace-call", "05:C005"]
    for c in clicks:
        cmd += ["--click", c]
    err = subprocess.run(cmd, capture_output=True, text=True, timeout=1200).stderr
    check("mod applied", "event_screens" in err and "applied" in err)
    # BF93 runs for every dialogue line; keep the markers after the temple script started (frame > 25388)
    says = [(int(f), int(a, 16) & 0xFF) for f, a in re.findall(r"call 05:BF93 frame (\d+) A=([0-9A-F]{4})", err) if int(f) > 25388]
    ids = [s for _, s in says]
    check("markers 1 2 3 4 in order after the item window, YES and NO clicks: %s" % ids, ids == [1, 2, 3, 4])
    asks = [int(f) for f, a in re.findall(r"call 05:C005 frame (\d+) A=([0-9A-F]{4})", err) if a == "000C"]
    check("both YES / NO questions were shown: frames %s" % asks, len([f for f in asks if f > 25388]) == 2)
    w = open(wram, "rb").read() if os.path.exists(wram) else b""
    check("item 6A x1 is the first slot of the army list: %s" % w[0x157E:0x1580].hex(), w[0x157E:0x1580] == bytes([0x6A, 1]))
    check("only --click input: no --script, --auto-dismiss, --poke, --hold", not any(
        a in cmd for a in ("--script", "--auto-dismiss", "--poke16", "--hold16")))
sys.exit(1 if fail else 0)
