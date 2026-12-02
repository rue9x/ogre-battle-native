#!/usr/bin/env python3
"""Attack names past the original block (OGRE-93). Usage: run_attack_names_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and the user's save state ogre.state in <state-dir> (not in the repo), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. The first battle of ogre.state is run headless (frame 1500 shows the attack name box
with HEALING, name rows 36 and 53) in three installs:
  * base: no mod;
  * long: the example mod examples/mods/long-attack-names, whose 54 names total more than the 387 byte block, so the names are
    stored in the added area (the log says so) and the box reads HEAL WOUND from there;
  * fits: the same two names, but names 1..12 shortened so that everything fits the original block: written in place.
Checks: long differs from base (the box shows the other name), long and fits give the same screen (the same text is drawn
from the added area as from the block), a name over the 10 letter box is refused with file and line.
"""
import os, shutil, subprocess, sys, tempfile

exe, inst, sdir = sys.argv[1:4]
here = os.path.dirname(os.path.abspath(__file__))
fail = 0
tmp = tempfile.mkdtemp()


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def run(name, names, frames=1800):
    root = os.path.join(tmp, name)
    os.makedirs(os.path.join(root, "mods"))
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(root, "data"))
    if names is not None:
        d = os.path.join(root, "mods", "m")
        os.makedirs(d)
        open(os.path.join(d, "mod.ini"), "w").write("[mod]\nname = m\npriority = 0\n[table]\nfile = n.tsv\nschema = attack_names\n")
        open(os.path.join(d, "n.tsv"), "w").write("id\tname\n" + "".join("%d\t%s\n" % kv for kv in names))
    shot = os.path.join(root, "s.png")
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", str(frames), "--load-state",
         os.path.join(sdir, "ogre.state"), "--auto-dismiss", "--shot", "1500:" + shot]
    r = subprocess.run(a, capture_output=True, text=True, timeout=600)
    img = open(shot, "rb").read() if os.path.exists(shot) else None
    return r.stdout + r.stderr, img


def load_example():
    rows = []
    for line in open(os.path.join(here, "..", "examples", "mods", "long-attack-names", "names.tsv")).read().splitlines()[1:]:
        k, v = line.split("\t")
        rows.append((int(k), v))
    return rows


ex = load_example()
log0, base = run("base", None)
log1, long_ = run("long", ex)
short = [(i, "A") for i in range(1, 13)] + [r for r in ex if r[0] > 12]
log2, fits = run("fits", short)
check("applied" in log1 and "applied" in log2 and base and long_ and fits, "the runs applied their mods")
check(base != long_, "the long names change the screen (the box shows HEAL WOUND, not HEALING)")
check(long_ == fits, "the name read from the added area looks the same as the name in the original block")
log3, _ = run("bad", [(36, "ELEVEN-LETT")], 5)
check("mods/m/n.tsv:2:" in log3 and "longest allowed is 10" in log3, "a name wider than the box is refused with file and line")
sys.exit(1 if fail else 0)
