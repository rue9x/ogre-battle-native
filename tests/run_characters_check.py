#!/usr/bin/env python3
"""Decoded bytes of the characters (recruit N) records, in game (OGRE-100). Usage: run_characters_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and stage0-start.state in <state-dir> (not in the repo), so CTest registers it with the other class
roster tests. A town script of stage 0 runs `recruit 01` (the opening script is replaced by `end` to free room, as in
run_class_roster_check.py). Record 1 is `04 6A 04 01 04 13 03 01`: leader level 4 class 6A, unit 2 level 4 class 01,
unit 3 level 4 class 13, formation template 3, stance 1. Reader: 05:8299 (record -> $00..$0E), army entry 03:EB83 (levels
to $F148, stance to $F901, classes to $07BA).
 1. no mod: the recruit adds three units (classes 6A, 01, 13 at level 4) with stance 1.
 2. a mod with level 9, level2 7, class2 5, stance 2 (new column names): the recruited units show those values.
 3. old column names b0, b2, b3, b7 give the same result as the new names.
"""
import os, subprocess, sys, tempfile

exe, inst, sdir = sys.argv[1:4]
fail = 0
tmp = tempfile.mkdtemp()


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


scr = os.path.join(tmp, "a.scr")
open(scr, "w").write("20 22 A\n" + "".join("%d %d A\n" % (f, f + 2) for f in range(80, 2000, 40)))
EV = "script S88E4\n    end\n\nscript my_scene\n    recruit 01\n    end\n\ntables\ntown 0 0 my_scene\n"


def run(name, tsv):
    root = os.path.join(tmp, name)
    os.makedirs(os.path.join(root, "mods", "m"))
    os.symlink(os.path.join(inst, "data"), os.path.join(root, "data"))
    m = os.path.join(root, "mods", "m")
    ini = "[mod]\nname = m\npriority = 10\n[events]\nfile = ev.txt\n"
    open(os.path.join(m, "ev.txt"), "w").write(EV)
    if tsv:
        ini += "[table]\nfile = ch.tsv\nschema = characters\n"
        open(os.path.join(m, "ch.tsv"), "w").write(tsv)
    open(os.path.join(m, "mod.ini"), "w").write(ini)
    dump = os.path.join(root, "w.bin")
    r = subprocess.run([exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", "2100",
                        "--load-state", os.path.join(sdir, "stage0-start.state"), "--dump-wram", dump, "--script", scr],
                       capture_output=True, text=True, timeout=600)
    if "applied" not in r.stderr + r.stdout:
        print(r.stdout, r.stderr[-1500:])
    w = open(dump, "rb").read()
    # army units: (slot, class, level, stance) in id order
    # the recruit makes squad 1: member slots 5..9 (leader, unit 2, unit 3, then two copies picked by the formation template)
    mem = [(w[0x7BA + i], w[0xF148 + i], w[0xDCD + 5 + k] & 15) for k, i in enumerate(range(5, 10))]
    return mem, w[0xF901 + 1]


m, st = run("base", None)
check(m == [(0x6A, 4, 2), (1, 4, 0), (0x13, 4, 6), (1, 4, 4), (0x13, 4, 8)] and st == 1,
      "no mod: leader 6A, unit 2 class 01, unit 3 class 13, all level 4, template 3 positions, stance 1 (%s %s)" % (m, st))
m, st = run("new", "id\tlevel\tlevel2\tclass2\tstance\n1\t9\t7\t5\t2\n")
check(m == [(0x6A, 9, 2), (5, 7, 0), (0x13, 4, 6), (5, 7, 4), (0x13, 4, 8)] and st == 2,
      "level 9, level2 7, class2 5, stance 2: leader level 9, unit 2 class 5 level 7, stance 2 (%s %s)" % (m, st))
m, st = run("level3", "id\tlevel3\tclass3\n1\t8\t7\n")
check(m[2] == (7, 8, 6) and m[4] == (7, 8, 8) and m[0] == (0x6A, 4, 2), "level3 8, class3 7: unit 3 and its copy change (%s)" % m)
m, st = run("form", "id\tformation\n1\t0\n")
check(m == [(0x6A, 4, 8), (1, 4, 6), (0x13, 4, 0), (0x13, 4, 4), (0x13, 4, 2)],
      "formation 0 (05:E83D template 0): positions 8 6 0 4 2, unit 3 fills the last two places (%s)" % m)
m2, st2 = run("old", "id\tb0\tb2\tb3\tb7\n1\t9\t7\t5\t2\n")
check((m2, st2) == (run("new2", "id\tlevel\tlevel2\tclass2\tstance\n1\t9\t7\t5\t2\n")),
      "old names b0 b2 b3 b7 give the same units as level level2 class2 stance")
sys.exit(1 if fail else 0)
