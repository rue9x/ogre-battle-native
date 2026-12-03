#!/usr/bin/env python3
"""The scene number "SCENE n" of the card before a stage, in game (OGRE-114, docs/CAMPAIGN.md section 2).
Usage: run_scene_number_check.py <ogre-exe> <install-dir> <ogre.state>

Needs a real install and the repo-root save state (the user's own files), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. The card routine 05:B4FD stores the number in `$1F00` (`STY $1F00` at
05:B548, text variable 0 of "SCENE {NUM 00}"): number = 1 + the count of non-zero stage flags `$1723+0..28`
(routine 00:83E1, which counts 29 bytes). It is a count of stages played, not the stage number or a table, so the
same stage shows different numbers when it is reached in a different order. Checks (stage $15FC, flags poked):
  1. stage 0 with no flag set shows 1; the same stage with flags of stages 5, 2, 9 set shows 4
  2. the number follows the count, not the stage: three different stages with the same two flags all show 3
  3. a flag value of 2 counts like 1; flag bytes $1740+ (stages 29 and up) are not counted
  4. every count 0..28 gives count + 1 (flags set in the order 0..28)
  5. stage 29 and a stage whose flag is set write the same number rule (the card then shows the name)
"""
import os
import subprocess
import sys
import tempfile

exe, inst, state = sys.argv[1:4]
fail = 0


def check(name, ok):
    global fail
    print("%-72s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def scene(stage, flags, extra=()):
    """Run the card routine for `stage` with the flag bytes set; return $1F00."""
    with tempfile.TemporaryDirectory() as d:
        os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(d, "data"))
        cmd = [exe, "--data", d, "--user", os.path.join(d, "u"), "--no-sram", "--no-mods", "--interp",
               "--headless", "60", "--load-state", state, "--auto-dismiss", "--dump-wram", os.path.join(d, "w.bin"),
               "--poke16", "1:1F00=77", "--poke16", "1:15FC=%d" % stage]
        for a, v in sorted(list(flags) + list(extra)):            # ascending: a poke writes two bytes
            cmd += ["--poke16", "1:%X=%d" % (0x1723 + a, v)]
        cmd += ["--call", "3:05:B4FD"]
        subprocess.run(cmd, capture_output=True, text=True, timeout=300)
        w = open(os.path.join(d, "w.bin"), "rb").read()
        return w[0x1F00] | w[0x1F01] << 8


check("stage 0, no stage played: SCENE 1", scene(0, []) == 1)
check("stage 0, stages 2, 5, 9 played: SCENE 4", scene(0, [(2, 1), (5, 1), (9, 1)]) == 4)
for st in (3, 12, 20):
    check("stage %d, stages 1 and 7 played: SCENE 3 (not the stage number)" % st, scene(st, [(1, 1), (7, 1)]) == 3)
check("a flag value of 2 counts like 1", scene(4, [(6, 2), (8, 1)]) == 3)
check("flag bytes of stages 29 and 30 are not counted", scene(4, [(6, 1), (29, 1), (30, 1)]) == 2)
check("stage 29 writes count + 1 (its card shows the name)", scene(29, [(6, 1), (7, 1)]) == 3)
check("stage with its own flag set writes count + 1 (the card shows the name)", scene(6, [(6, 1), (7, 1)]) == 3)
check("count 0..28 gives count + 1", all(scene(0, [(i, 1) for i in range(n)]) == n + 1 for n in (0, 1, 13, 28, 29)))
sys.exit(1 if fail else 0)
