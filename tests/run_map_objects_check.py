#!/usr/bin/env python3
"""Map object table `map_objects` in game (OGRE-126, docs/CAMPAIGN.md 3).
Usage: run_map_objects_check.py <repo-root> <ogre-exe> <install-dir> <ogre.state>

Needs a real install and the repo-root save state (stage 0), so CTest registers it only when OGRE_TEST_INSTALL and
OGRE_TEST_STATE are set. Runs the stage loader 05:8000 (stage 0), puts item 7 in the army and visits object 0
(`--call 05:8B26` at its position, as in run_cond_flags_check.py). The example mod chaos-gate-stage0 changes the code of
object 0 from 3 to $C3. Checks:
  1. without the mod the visit sets no conditional flag and $1C9D is 3
  2. with the mod $1C9D is $C3 and the visit sets exactly $1743
"""
import os
import shutil
import subprocess
import sys
import tempfile

root, exe, inst, state = [os.path.abspath(a) for a in sys.argv[1:5]]
fail = 0


def check(name, ok):
    global fail
    print("%-70s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def run(mod):
    with tempfile.TemporaryDirectory() as d:
        os.symlink(os.path.join(inst, "data"), os.path.join(d, "data"))
        if mod:
            os.makedirs(os.path.join(d, "mods"))
            shutil.copytree(os.path.join(root, "examples", "mods", mod), os.path.join(d, "mods", mod))
        cmd = [exe, "--data", d, "--user", os.path.join(d, "u"), "--no-sram", "--interp", "--headless", "900",
               "--load-state", state, "--auto-dismiss", "--dump-wram", os.path.join(d, "w.bin")]
        if not mod:
            cmd.append("--no-mods")
        cmd += ["--call", "4:05:8000:0:0:0", "--poke16", "99:157E=%d" % 0x0107,
                "--call", "100:05:8B26:0:780:1200"]
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
        if not os.path.exists(os.path.join(d, "w.bin")):
            print(r.stdout[-300:], r.stderr[-600:])
        return open(os.path.join(d, "w.bin"), "rb").read()


w = run(None)
check("no mod: object 0 code is 3", w[0x1C9D] == 3)
check("no mod: the visit reaches object 0 (found mark $1C76)", w[0x1C76] == 1)
check("no mod: the visit sets no conditional flag", list(w[0x1741:0x1748]) == [0] * 7)
w = run("chaos-gate-stage0")
check("mod: object 0 code is $C3", w[0x1C9D] == 0xC3)
check("mod: the visit reaches object 0 (found mark $1C76)", w[0x1C76] == 1)
check("mod: the visit sets exactly $1743", list(w[0x1741:0x1748]) == [0, 0, 1, 0, 0, 0, 0])
sys.exit(1 if fail else 0)
