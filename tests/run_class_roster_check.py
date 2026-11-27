#!/usr/bin/env python3
"""New classes in rosters, recruits and level-up (OGRE-61). Usage: run_class_roster_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and the user's save states ogre.state and stage0-start.state in <state-dir> (neither is in the
repo), so CTest registers it only when OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. Each case writes a small mod
into a temp install (the data is linked) with a new class 126 (base class 24) and reads WRAM after a headless run:

 1. stage_units (stage 0, record 0 = the unit that the stage creates in unit slot 100): class 126 there gives slot
    100 the raw class 126, the effective class 24 and the hp / str of the mod row (units are made by 03:EC5F).
 2. recruit (characters record 1 = class 126, a town script of stage 0 that runs `recruit 1`): the army gets a unit
    of raw class 126 in a free slot.
 3. growth (ogre.state, first battle): unit slot 1 is made class 126 and its exp is held at 100, so the level-up after
    the battle runs. Own growth (hp +30, str +20 per level) must show in hp and str, the other stats stay small, and
    the cost rises by the own cost_per_level (50). The map movement type of the unit (the slowest member decides,
    weight 250) is the own one (7) in $19C5 + 2 * unit.
"""
import os, shutil, subprocess, sys, tempfile

exe, inst, sdir = sys.argv[1:4]
CLASSES = ("id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\thp_per_level\tstr_per_level\tmovement\tweight\tcost\tcost_per_level\n"
           "126\tZOLA\t321\t111\t112\t113\t114\t115\t116\t24\t30\t20\t7\t250\t1234\t50\n")
fail = 0
tmp = tempfile.mkdtemp()


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def run(name, files, frames, state, extra, script=None):
    root = os.path.join(tmp, name)
    os.makedirs(os.path.join(root, "mods", "m"))
    os.symlink(os.path.join(inst, "data"), os.path.join(root, "data"))
    ini = "[mod]\nname = m\npriority = 10\n[table]\nfile = classes.tsv\nschema = classes\n"
    files_out = {"classes.tsv": CLASSES}
    for sec, (fn, text) in files.items():
        ini += "[%s]\nfile = %s\n" % ("events" if sec == "events" else "table", fn) + ("schema = %s\n" % sec if sec != "events" else "")
        files_out[fn] = text
    for fn, text in files_out.items():
        open(os.path.join(root, "mods", "m", fn), "w").write(text)
    open(os.path.join(root, "mods", "m", "mod.ini"), "w").write(ini)
    dump = os.path.join(root, "w.bin")
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", str(frames),
         "--load-state", os.path.join(sdir, state), "--dump-wram", dump] + extra
    if script:
        a += ["--script", script]
    r = subprocess.run(a, capture_output=True, text=True, timeout=600)
    if "applied" not in r.stderr + r.stdout:
        print(r.stdout, r.stderr)
    return open(dump, "rb").read()


# a pad script that enters stage 0 and keeps pressing A (town visits, scene cards)
scr = os.path.join(tmp, "a.scr")
open(scr, "w").write("20 22 A\n" + "".join("%d %d A\n" % (f, f + 2) for f in range(80, 2000, 40)))

# 1. stage roster
w = run("roster", {"stage_units": ("su.tsv", "id\tclass\n1\t126\n")}, 700, "stage0-start.state", [], scr)
check(w[0x7BA + 100] == 126 and w[0x85A + 100] == 24, "roster: slot 100 raw class %d effective %d" % (w[0x7BA + 100], w[0x85A + 100]))
hp = w[0x0ADA + 200] | w[0x0ADA + 201] << 8
check(w[0xF24C + 100] == 111 and hp == 321, "roster: str %d hp %d" % (w[0xF24C + 100], hp))

# 2. recruit from a town script (the opening script is replaced by `end` to free room for the new one)
ev = "script S88E4\n    end\n\nscript my_scene\n    recruit 01\n    end\n\ntables\ntown 0 0 my_scene\n"
w = run("recruit", {"characters": ("ch.tsv", "id\tclass\n1\t126\n"), "events": ("ev.txt", ev)}, 2100, "stage0-start.state", [], scr)
slots = [i for i in range(100) if w[0x7BA + i] == 126]
check(slots and all(w[0x85A + i] == 24 for i in slots), "recruit: new class in army slots %s" % slots)

# 3. growth: before (exp low) and after (exp held at 100) in the first battle
res = []
for held in (False, True):
    ex = ["--auto-dismiss", "--poke16", "1:7BA=%d" % (0x4E + (126 << 8)), "--poke16", "1:85A=%d" % (0x4E + (24 << 8))]
    if held:
        ex += ["--hold16", "1:F1E9=100"]
    w = run("growth%d" % held, {}, 4000, "ogre.state", ex)
    res.append((w[0xF24C + 1], w[0xF2EC + 1], w[0xF38C + 1], w[0x0ADA + 2] | w[0x0ADA + 3] << 8, w[0xF4F4 + 2] | w[0xF4F5 + 2] << 8,
                w[0x19C5]))
(s0, a0, i0, h0, c0, m0), (s1, a1, i1, h1, c1, m1) = res
print("     slot 1 before str %d agi %d int %d hp %d, after str %d agi %d int %d hp %d" % (s0, a0, i0, h0, s1, a1, i1, h1))
check(c1 - c0 == 50, "cost %d -> %d (own cost_per_level 50)" % (c0, c1))
check(m0 == 7 and m1 == 7, "map movement type of unit 0: %d / %d (own 7; the base class has 2)" % (m0, m1))
check(h1 - h0 >= 30 and s1 - s0 >= 20 and a1 - a0 < 20 and i1 - i0 < 20, "growth: own hp +30 and str +20 per level seen")

shutil.rmtree(tmp, ignore_errors=True)
sys.exit(1 if fail else 0)
