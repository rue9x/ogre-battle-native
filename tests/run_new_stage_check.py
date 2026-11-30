#!/usr/bin/env python3
"""A stage added by a mod, in game (OGRE-68, docs/CAMPAIGN.md "Adding a stage").
Usage: run_new_stage_check.py <repo-root> <ogre-exe> <install-dir> [recompiled-ogre-exe]

Needs an install made from your own ROM (never the ROM itself) and no save state: every run starts from a cold boot with
the scripted new-game route of tools/late_states.py (START, A through the Tarot questions, B on the army screen opens
the world-map scroll). The example mod examples/mods/new-stage is generated into a temporary install. Checks, by WRAM:

  1. stage 0 not cleared: the new stage's marker is hidden (7F:701D = 0)
  2. stage 0 cleared: the marker is selectable (7F:701D = 1) and the cursor over it shows its label
  3. started: stage 1 is the base (the game sees $15FC = 1), the overlay flag is set, the roster pointer is the window
     (05:6000), the first unit has the mod's class, the map has the mod's pond, the scene card has the mod's title
  4. cleared (boss slots held empty): the stage clear runs, the world map takes the new stage's flag out again: the
     overlay flag is clear, the new stage is cleared (state 2), the base stage's own flag is as before
  5. the Data Save after the stage keeps the overlay's flags; Continue from that slot gives the same world map
  6. a save state taken during the stage, loaded in a new run, plays on and clears the same way
  7. with a recompiled build (optional 4th argument) the per-frame hashes equal those of --interp for the route to the
     stage start
"""
import os
import shutil
import subprocess
import sys
import tempfile

root, exe, install = sys.argv[1], sys.argv[2], sys.argv[3]
recomp = sys.argv[4] if len(sys.argv) > 4 and sys.argv[4] else None
sys.path.insert(0, os.path.join(root, "tools"))
import late_states as L   # noqa: E402

fail = 0


def check(cond, msg):
    global fail
    if not cond:
        fail += 1
        print("FAIL:", msg)
    else:
        print("ok:", msg)


tmp = tempfile.mkdtemp()
inst = os.path.join(tmp, "inst")
os.makedirs(os.path.join(inst, "mods"))
os.symlink(os.path.join(install, "data"), os.path.join(inst, "data"))
shutil.copytree(os.path.join(root, "examples", "mods", "new-stage"), os.path.join(inst, "mods", "new-stage"))
r = subprocess.run([sys.executable, "-I", "gen.py", "map.tsv", "units.tsv", install], cwd=os.path.join(inst, "mods", "new-stage"),
                   capture_output=True, text=True)
if r.returncode:
    sys.exit("gen.py failed: " + r.stderr)

STATES = 0x10000 + 0x7000          # 7F:7000 + stage
OBJ_STATE = STATES + 29            # the new stage's location (object 32)
ACTIVE, CLEARED, SAVED = 0x8F1F, 0x8F20, 0x8F21
# route: B closes the scroll menu, LEFT / DOWN move the cursor from Warren (240,104) to the new location (216,150), A starts
ROUTE = ["7300 7303 B", "8000 8003 B", "8100 8112 LEFT", "8120 8140 DOWN", "8250 8253 A"]
STAGE_FRAME = 8800                 # the stage is loaded and running


def run(name, frames, extra_script=(), flags=(), mash=7200, user=None, sram=False, exe_path=None, data=None, clicks=True):
    out = os.path.join(tmp, name)
    os.makedirs(out)
    script = os.path.join(out, "script")
    L.write_script(script, mash_until=mash, extra=list(ROUTE) + list(extra_script))
    cmd = [exe_path or exe, "--data", data or inst, "--user", user or os.path.join(out, "user"), "--headless", str(frames),
           "--script", script, "--dump-wram", os.path.join(out, "wram")]
    if not sram:
        cmd.append("--no-sram")
    if clicks:
        for a in L.name_clicks("AAA"):
            cmd += a.split("=", 1)
    cmd += list(flags)
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=1500)
    wram = open(os.path.join(out, "wram"), "rb").read() if os.path.exists(os.path.join(out, "wram")) else b""
    return wram, p.stdout, p.stderr, out


def read_png_text(path):
    return os.path.exists(path) and os.path.getsize(path) > 0


# 1. stage 0 not cleared
w, _, err, _ = run("hidden", 8260)
check("mod: New Stage (new-stage): applied" in err, "the mod applies")
check(w[OBJ_STATE] == 0, "stage 0 not cleared: the new stage's marker is hidden (7F:701D = 0)")

# 2. stage 0 cleared: selectable, label shown under the cursor
shot2 = os.path.join(tmp, "label.png")
w, _, err, _ = run("visible", 8245, flags=["--poke16", "7250:1723=1", "--shot", "8240:" + shot2])
check(w[OBJ_STATE] == 1, "stage 0 cleared: the new stage's marker is selectable (7F:701D = 1)")
check(w[0x412] == 40, "the cursor over the new location shows label frame 40 ($0412 = %d)" % w[0x412])
check(read_png_text(shot2), "screenshot of the label written")

# 3. started
shot3 = os.path.join(tmp, "card.png")
w, _, err, _ = run("started", STAGE_FRAME, flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--shot", "8570:" + shot3,
                                                   "--trace-call", "05:8299"])
check(w[0x15FC] == 1, "the game sees the base stage ($15FC = %d)" % w[0x15FC])
check(w[ACTIVE] == 1 and w[CLEARED] == 0, "overlay flags: active, not cleared")
check(w[0x15FE] == 0x00 and w[0x15FF] == 0x60, "the roster pointer is the window (05:6000)")
check(w[0x7BA + 100] == 24, "unit slot 100 has the class of the mod's first roster record (%d)" % w[0x7BA + 100])
check("Y=6000" in err, "the unit creation routine read the record from the window")
sea = 0x10000 + 0x8000
check(all(w[sea + 128 * 14 + x] == 1 for x in range(20, 25)), "the map has the mod's pond (sea tiles)")
check(read_png_text(shot3), "screenshot of the scene card written (title Ripples)")
base_w, _, _, _ = run("base", STAGE_FRAME, flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--no-mods"],
                      extra_script=[])   # the same keys without the mod: the cursor does not reach a location, so no stage starts
check(base_w[0x15FC] == 0 and base_w[ACTIVE] == 0, "without the mod nothing of the new stage exists")

# 4. cleared, 5. Data Save and Continue
usr = os.path.join(tmp, "user_save")
os.makedirs(usr)
w2, _, err, _ = run("cleared", 23000, extra_script=["17000 17003 A", "17300 17303 A"], sram=True, user=usr,
                    flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--hold16", "8700-16000:EFE=65535", "--trace-call", "05:A4D5"])
check("05:A4D5" in err, "the stage clear ran")
check(w2[ACTIVE] == 0 and w2[CLEARED] == 1, "the world map took the new stage out: not active, cleared")
check(w2[0x1723] == 1 and w2[0x1724] == 0, "the base stage's own flag is back ($1724 = %d)" % w2[0x1724])
check(w2[OBJ_STATE] == 2, "the new stage's marker shows cleared (7F:701D = 2)")
srm = open(os.path.join(usr, "ogre.srm"), "rb").read() if os.path.exists(os.path.join(usr, "ogre.srm")) else b""
check(len(srm) == 8192 and srm[0xA5B] & 1 == 1 and srm[0xA5D] == 0xC0, "the Data Save has the overlay's active flag and both stage flags")
# Continue: title, Continue, slot 1
load_user = os.path.join(tmp, "user_load")
os.makedirs(load_user)
shutil.copy(os.path.join(usr, "ogre.srm"), os.path.join(load_user, "ogre.srm"))
out = os.path.join(tmp, "load")
os.makedirs(out)
script = os.path.join(out, "script")
open(script, "w").write("1200 1230 START\n")
cmd = [exe, "--data", inst, "--user", load_user, "--headless", "4500", "--script", script, "--click", "1750:147,130",
       "--click", "2000:200,130", "--dump-wram", os.path.join(out, "wram")]
subprocess.run(cmd, capture_output=True, text=True, timeout=600)
w3 = open(os.path.join(out, "wram"), "rb").read()
check(w3[ACTIVE] == 0 and w3[CLEARED] == 1 and w3[0x1724] == 0, "Continue from the save: the new stage is cleared, base flag as before")
check(w3[OBJ_STATE] == 2, "Continue from the save: the world map shows the new stage cleared")

# 6. a save state during the stage
state = os.path.join(tmp, "stage.state")
run("midsave", 9500, flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--save-state", "9400:" + state])
out = os.path.join(tmp, "midload")
os.makedirs(out)
script = os.path.join(out, "script")
open(script, "w").write("7500 7503 A\n7800 7803 A\n")
cmd = [exe, "--data", inst, "--user", os.path.join(out, "user"), "--no-sram", "--headless", "9500", "--script", script,
       "--load-state", state, "--auto-dismiss", "--hold16", "1-6500:EFE=65535", "--dump-wram", os.path.join(out, "wram"),
       "--trace-call", "05:A4D5"]
p = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
w4 = open(os.path.join(out, "wram"), "rb").read()
check("05:A4D5" in p.stderr, "loaded save state: the stage clear ran")
check(w4[ACTIVE] == 0 and w4[CLEARED] == 1 and w4[0x1724] == 0 and w4[OBJ_STATE] == 2,
      "loaded save state: cleared, overlay flags and base flag as in the straight run")

# 7. recompiled equals interpreter
if recomp:
    hashes = []
    for extra in ([], ["--interp"]):
        w5, so, se, _ = run("hash%d" % len(extra), 9000, flags=["--poke16", "7250:1723=1", "--hash"] + extra, exe_path=recomp)
        hashes.append(so)
    check(hashes[0].count("\n") >= 9000 and hashes[0] == hashes[1], "recompiled and --interp hashes are identical (9000 frames)")
else:
    print("skipped: recompiled build not given")

shutil.rmtree(tmp, ignore_errors=True)
print("FAILED" if fail else "all checks passed")
sys.exit(1 if fail else 0)
