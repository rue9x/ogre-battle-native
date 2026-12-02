#!/usr/bin/env python3
"""New attack codes (OGRE-95). Usage: run_new_attacks_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and the user's save state ogre.state in <state-dir> (not in the repo), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. The first battle of ogre.state is run headless with the attack code $F93A held
at a value from frame 1300 (the name box shows at frame 1500, the effect animation plays from about frame 1550):
  * ref: no mod, code 102 (ICECLOUD, name ICECLOUD);
  * same: the mod gives code 103 the name ICECLOUD and effect_from 102: the screen must equal ref at frames 1500..1750
    (the name found, the effect index and handler of 102 used; code 103 has the bits of 102, so damage and targets match);
  * name: code 103 named ICE FANG: frame 1500 differs from ref (the box shows the other name);
  * other: code 103 with effect_from 110: the effect frames differ from ref;
  * without effect_from in the list, a duplicate, an original code and a long name are refused with file and line.
"""
import os, subprocess, sys, tempfile

exe, inst, sdir = sys.argv[1:4]
fail = 0
tmp = tempfile.mkdtemp()
FRAMES = (1500, 1550, 1650, 1750)


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def run(name, rows, code, frames=1800):
    root = os.path.join(tmp, name)
    os.makedirs(os.path.join(root, "mods"))
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(root, "data"))
    if rows is not None:
        d = os.path.join(root, "mods", "m")
        os.makedirs(d)
        open(os.path.join(d, "mod.ini"), "w").write("[mod]\nname = m\npriority = 0\n[attacks]\nfile = a.tsv\n")
        open(os.path.join(d, "a.tsv"), "w").write("code\tname\teffect_from\n" + "".join("%s\t%s\t%s\n" % r for r in rows))
    shots = {f: os.path.join(root, "s%d.png" % f) for f in FRAMES}
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", str(frames), "--load-state",
         os.path.join(sdir, "ogre.state"), "--auto-dismiss", "--hold16", "1300-%d:F93A=%d" % (frames, code)]
    for f, p in shots.items():
        a += ["--shot", "%d:%s" % (f, p)]
    r = subprocess.run(a, capture_output=True, text=True, timeout=600)
    img = {f: open(p, "rb").read() if os.path.exists(p) else None for f, p in shots.items()}
    return r.stdout + r.stderr, img


log0, ref = run("ref", None, 102)
log1, same = run("same", [(103, "ICECLOUD", 102)], 103)
log2, named = run("name", [(103, "ICE FANG", 102)], 103)
log3, other = run("other", [(103, "ICECLOUD", 110)], 103)
check("applied" in log1 and "applied" in log2 and "applied" in log3 and all(ref.values()), "the runs applied their mods")
check(all(same[f] == ref[f] for f in FRAMES), "a new code with the name and effect_from of 102 looks like 102")
check(named[1500] != ref[1500], "the new name is shown in the name box")
check(any(other[f] != ref[f] for f in FRAMES[1:]), "another effect_from plays another effect")
for nm, rows, text in [
    ("orig", [(102, "X", 102)], "mods/m/a.tsv:2:code 102 is used by an original attack"),
    ("dup", [(103, "X", 102), (103, "Y", 102)], "mods/m/a.tsv:3:code 103 is defined twice"),
    ("from", [(103, "X", 103)], "mods/m/a.tsv:2:effect_from 103 is not in the attack effect list"),
    ("long", [(103, "ELEVEN-LETT", 102)], "mods/m/a.tsv:2:name 'ELEVEN-LETT' is 11 bytes"),
]:
    log, _ = run(nm, rows, 102, 5)
    path, line, msg = text.split(":", 2)
    check(path + ":" + line + ": " + msg in log, "error: " + msg)
sys.exit(1 if fail else 0)
