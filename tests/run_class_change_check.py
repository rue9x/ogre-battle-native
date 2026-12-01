#!/usr/bin/env python3
"""Own Change Class targets and leader icon of new classes (OGRE-83). Usage: run_class_change_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and the user's save state ogre.state in <state-dir> (not in the repo), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. Each case writes a mod into a temp install (the data is linked) with new classes, pokes a
unit into ogre.state, runs a game routine with `--call` at frame 300 and reads WRAM from the dump at the end:

 1. Change Class list (09:95DF, the list builder of the Change Class screen of the army organise menu; the list is at $0390, the unit slot
    in $038A and X). A unit of class 126 (base 1) without `change_to` gets the list of class 1; with `change_to` its own targets (regular and new,
    in the order of the column, only those whose requirements it meets); `change_from` of a new class names a new class as a source.
 2. Leader icon (02:B93E, the status screen label routine, which waits for later frames, so no call-ret): the icon pointer in $12CB follows the leader flag; class 126 (base 1, cannot
    lead) with own leader 1 gets the icon of class 2 and class 127 (base 2) with own leader 0 the icon of class 1.
"""
import os, subprocess, sys, tempfile

exe, inst, sdir = sys.argv[1:4]
HDR = "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class"
fail = 0
tmp = tempfile.mkdtemp()
n = 0


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def run(cols, rows, pokes, call, regs="", ret=True):
    """rows: cell text after the base_class column; returns the WRAM dump (bytes) or None."""
    global n
    n += 1
    root = os.path.join(tmp, "c%d" % n)
    os.makedirs(os.path.join(root, "mods", "m"))
    os.symlink(os.path.join(inst, "data"), os.path.join(root, "data"))
    open(os.path.join(root, "mods", "m", "mod.ini"), "w").write("[mod]\nname = m\npriority = 10\n[table]\nfile = classes.tsv\nschema = classes\n")
    text = HDR + cols + "\n"
    for i, r in enumerate(rows):
        text += "%d\tC%d\t100\t10\t10\t10\t10\t10\t10\t%s\n" % (126 + i, i, r)
    open(os.path.join(root, "mods", "m", "classes.tsv"), "w").write(text)
    dump = os.path.join(root, "wram.bin")
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", "301", "--load-state", os.path.join(sdir, "ogre.state"),
         "--dump-wram", dump]
    for addr, v in pokes:
        a += ["--poke16", "300:%X=%d" % (addr, v)]
    r = subprocess.run(a + ["--call", "300:" + call + regs], capture_output=True, text=True, timeout=600)
    if ret and "call-ret" not in r.stderr:
        print(r.stdout, r.stderr[-2000:])
        return None
    return open(dump, "rb").read()


SLOT = 5


def unit(raw, eff, level=99, ali=50, cha=99):
    return [(0x38A, SLOT), (0x7BA + SLOT, raw), (0x85A + SLOT, eff), (0xF148 + SLOT, level), (0xC1A + SLOT, ali), (0xF42C + SLOT, cha)]


def change_list(cols, rows, raw, eff, **kw):
    w = run(cols, rows, unit(raw, eff, **kw), "09:95DF", ":0:%X" % SLOT)
    if w is None:
        return None
    lst = []
    for b in w[0x390:0x390 + 24]:
        if b == 0:
            break
        lst.append(b)
    return lst


# 1. Change Class list. Classes 126 (base 1) and 127 (base 2); ids 4 and 3 are regular targets (their rows are the game's)
base1 = change_list("", ["1", "2"], 1, 1)
check(bool(base1), "the base class 1 has a list: %s" % base1)
check(change_list("", ["1", "2"], 126, 1) == base1, "no change_to: class 126 keeps the list of its base class")
check(change_list("\tchange_to", ["1\t127 2", "2\t"], 126, 1) == [127, 2], "change_to '127 2': own list, in that order")
check(change_list("\tchange_to", ["1\t2 127", "2\t"], 126, 1) == [2, 127], "change_to '2 127': the order of the column")
check(change_list("\treq_level\tchange_to", ["1\t0\t127 2", "2\t50\t"], 126, 1, level=10) == [2], "a target whose requirements are not met (req_level 50, level 10) is left out")
check(change_list("\treq_level\tchange_to", ["1\t0\t127 2", "2\t50\t"], 126, 1, level=60) == [127, 2], "level 60 meets req_level 50")
check(change_list("\tchange_from", ["1\t", "2\t126"], 126, 1) == base1 + [127], "change_from 126 on class 127: a new class is a source")
check(change_list("\tchange_from\tchange_to", ["1\t\t2", "2\t126\t"], 126, 1) == [2, 127], "own targets and change_from of a new source")
check(change_list("\tchange_from\tchange_to", ["1\t\t2", "2\t1\t"], 126, 1) == [2], "change_from 1 does not add to a unit with own targets")
check(change_list("\tchange_to", ["1\t127", "2\t2"], 127, 2) == [2], "class 127 lists its own targets")

# 2. Leader icon of the status screen: $12CB..$12CC is the icon pointer for the leader flag of the class
def icon(cols, rows, raw, eff):
    w = run(cols, rows, [(0x7BA + SLOT, raw), (0x85A + SLOT, eff)], "02:B93E", ":0:%X" % SLOT, ret=False)
    return None if w is None else w[0x12CB:0x12CD]


i1 = icon("", ["1", "2"], 1, 1)       # class 1 cannot lead
i2 = icon("", ["1", "2"], 2, 2)       # class 2 can
check(i1 and i2 and i1 != i2, "the icon differs by leader flag: %s %s" % (i1 and i1.hex(), i2 and i2.hex()))
check(icon("", ["1", "2"], 126, 1) == i1 and icon("", ["1", "2"], 127, 2) == i2, "no own leader: the icon of the base class")
check(icon("\tleader", ["1\t1", "2\t0"], 126, 1) == i2, "own leader 1 on a base that cannot lead: the leader icon")
check(icon("\tleader", ["1\t1", "2\t0"], 127, 2) == i1, "own leader 0 on a base that can lead: the plain icon")


# the unit list line (02:D198: the slot is the byte at $0E81 + $1E + $0474)
def icon_list(cols, rows, raw, eff):
    w = run(cols, rows, [(0x7BA + SLOT, raw), (0x85A + SLOT, eff), (0x1E, 0), (0x474, 0), (0xE81, SLOT)], "02:D198", ret=False)
    return None if w is None else w[0x12CB:0x12CD]


l1 = icon_list("", ["1", "2"], 1, 1)
l2 = icon_list("", ["1", "2"], 2, 2)
check(l1 and l2 and l1 != l2, "unit list: the icon differs by leader flag: %s %s" % (l1 and l1.hex(), l2 and l2.hex()))
check(icon_list("\tleader", ["1\t1", "2\t0"], 126, 1) == l2 and icon_list("\tleader", ["1\t1", "2\t0"], 127, 2) == l1, "unit list: own leader flags")
sys.exit(1 if fail else 0)
