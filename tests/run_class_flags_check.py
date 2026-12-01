#!/usr/bin/env python3
"""Own leader flag and compatibility of new classes (OGRE-81). Usage: run_class_flags_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and the user's save state ogre.state in <state-dir> (not in the repo), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. Each case writes a mod into a temp install (the data is linked) with new classes and
runs game routines of ogre.state with `--call` (the routine runs as a JSR at the start of a frame; its registers and the direct page
are printed at the RTS):

 1. leader: 02:955A asks whether a group (member list at 7E:0F35 + 22 * $0346) has a unit that can lead; carry set = yes. Slot 5 is
    class 126 (base 1, which cannot lead), slot 6 is class 127 (base 2, which can). Without own columns the carry is 0 / 1, with
    `leader` 1 / 0 it is 1 / 0.
 2. compatibility: 03:8DBF picks, for the unit in $F939, the candidate in the list at $F9C8 whose compatibility differs most
    (dp $08 = its index); the three reads are at 03:8DCB, 03:8DDA and 03:8DF9. The units are classes 126..128 with own compatibility
    values; swapping them changes the pick.
"""
import os, re, subprocess, sys, tempfile

exe, inst, sdir = sys.argv[1:4]
HDR = "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class"
fail = 0
tmp = tempfile.mkdtemp()


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def run(name, cols, rows, pokes, call):
    root = os.path.join(tmp, name)
    os.makedirs(os.path.join(root, "mods", "m"))
    os.symlink(os.path.join(inst, "data"), os.path.join(root, "data"))
    open(os.path.join(root, "mods", "m", "mod.ini"), "w").write("[mod]\nname = m\npriority = 10\n[table]\nfile = classes.tsv\nschema = classes\n")
    text = HDR + cols + "\n"
    for i, r in enumerate(rows):
        text += "%d\tC%d\t100\t10\t10\t10\t10\t10\t10\t%s\n" % (126 + i, i, r)
    open(os.path.join(root, "mods", "m", "classes.tsv"), "w").write(text)
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", "301", "--load-state", os.path.join(sdir, "ogre.state")]
    for addr, v in pokes:
        a += ["--poke16", "300:%X=%d" % (addr, v)]
    r = subprocess.run(a + ["--call", "300:" + call], capture_output=True, text=True, timeout=600)
    m = re.search(r"call-ret A=(\w+) X=(\w+) Y=(\w+) C=(\d) Z=(\d) dp:((?: \w\w){16})", r.stderr)
    if not m:
        print(r.stdout, r.stderr[-2000:])
        return None
    return int(m.group(4)), bytes.fromhex(m.group(6))


# 1. leader flag: slot 5 = class 126 (base 1), slot 6 = class 127 (base 2); the group at $0346 = 1 lists one unit
def leader(cols, vals, slot):
    pokes = [(0x346, 1), (0x4A, 0), (0xF4B, slot + 0xFF00), (0x7BA + 5, 126 + 127 * 256), (0x85A + 5, 1 + 2 * 256)]
    r = run("l%s%d" % (cols.replace("\t", ""), slot), cols, ["1" + ("\t" + vals[0] if cols else ""), "2" + ("\t" + vals[1] if cols else "")], pokes, "02:955A")
    return r[0] if r else None


l0 = [leader("", ("", ""), s) for s in (5, 6)]
l1 = [leader("\tleader", ("1", "0"), s) for s in (5, 6)]
check(l0 == [0, 1], "no own leader: base 1 cannot lead, base 2 can: carry %s" % l0)
check(l1 == [1, 0], "own leader 1 / 0 turns both around: carry %s" % l1)


# 2. compatibility: unit u0 = slot 1 (class 126), candidates u1 = slot 2 (127) and u2 = slot 3 (128)
def compat(a, b, c):
    pokes = [(0xF98C, 0 + 1 * 256), (0xF98E, 2 + 0 * 256), (0xE81, 1 + 2 * 256), (0xE83, 3), (0xF939, 0), (0xF9C8, 1 + 2 * 256), (0xF9CA, 255),
             (0x7BA + 1, 126 + 127 * 256), (0x7BA + 3, 128), (0x85A + 1, 1 + 2 * 256), (0x85A + 3, 3)]
    r = run("c%d_%d_%d" % (a, b, c), "\tcompatibility", ["1\t%d" % a, "2\t%d" % b, "3\t%d" % c], pokes, "03:8DBF")
    return r[1][8] if r else None


p0 = compat(15, 10, 200)   # largest difference: the unit with 200
p1 = compat(190, 10, 200)  # the unit with 10
p2 = compat(15, 200, 10)
check(p0 == 2, "own compatibility 15 / 10 / 200: the pick is candidate %s (2)" % p0)
check(p1 == 1, "own compatibility 190 / 10 / 200: the pick is candidate %s (1)" % p1)
check(p2 == 1, "own compatibility 15 / 200 / 10: the pick is candidate %s (1)" % p2)
sys.exit(1 if fail else 0)
