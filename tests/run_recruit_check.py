#!/usr/bin/env python3
"""Recruit table meaning, in game (OGRE-96). Usage: run_recruit_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and the user's save state ogre.state in <state-dir> (not in the repo), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. The recruit table gives, per class of the unit that recruits, the classes the
Recruit screen (02:880D, from the town menu) offers for the new unit. Each case pokes a unit into ogre.state, selects it in the
army position $0422 / $0E81, runs the list builder 02:894E with `--call` at frame 300 and reads WRAM from the dump:
the offered class ids are at $03A0.. (zero ended), their name pointers at $12B3.. (4 bytes each, 11:BA2F table), and
the level of the new unit at $03A6 (the recruiter's level - 2, at least 1).
 1. no mod: class 99 offers 2 6 20 25 27; Lord class 123 (row 102) offers 43 49; class 1 offers nothing.
 2. a mod row 99 `5 7`: class 99 offers 5 7 with the name pointers of those classes; other classes (row 123 -> 102) are not changed.
 3. a mod row 102 `7`: a unit of raw class 123 (the Lord's row, id - $15) offers 7, a unit of class 99 is unchanged.
"""
import os, subprocess, sys, tempfile

exe, inst, sdir = sys.argv[1:4]
fail = 0
tmp = tempfile.mkdtemp()
n = 0
SLOT = 5


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def offered(cls, rows=None, level=10):
    """rows: {row: 'ids'} written as the recruit table of a mod, or None for no mod. Returns (ids, name pointer words, new level)."""
    global n
    n += 1
    root = os.path.join(tmp, "c%d" % n)
    os.makedirs(os.path.join(root, "mods", "m"))
    os.symlink(os.path.join(inst, "data"), os.path.join(root, "data"))
    if rows:
        open(os.path.join(root, "mods", "m", "mod.ini"), "w").write("[mod]\nname = m\npriority = 10\n[table]\nfile = recruit.tsv\nschema = recruit\n")
        open(os.path.join(root, "mods", "m", "recruit.tsv"), "w").write("id\tclasses\n" + "".join("%d\t%s\n" % kv for kv in rows.items()))
    dump = os.path.join(root, "wram.bin")
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", "301", "--load-state", os.path.join(sdir, "ogre.state"),
         "--dump-wram", dump]
    for addr, v in [(0x422, 0), (0xE81, SLOT), (0x7BA + SLOT, cls), (0x85A + SLOT, cls), (0xF148 + SLOT, level)]:
        a += ["--poke16", "300:%X=%d" % (addr, v)]
    r = subprocess.run(a + ["--call", "300:02:894E"], capture_output=True, text=True, timeout=600)
    if "call-ret" not in r.stderr:
        print(r.stdout, r.stderr[-2000:])
        return None, None, None
    w = open(dump, "rb").read()
    ids = []
    for b in w[0x3A0:0x3A0 + 16]:
        if b == 0:
            break
        ids.append(b)
    ptrs = [w[0x12B3 + 4 * i] | w[0x12B3 + 4 * i + 1] << 8 for i in range(len(ids))]
    return ids, ptrs, w[0x3A6]


base99, ptr99, lvl = offered(99)
check(base99 == [2, 6, 20, 25, 27], "no mod: class 99 offers %s" % base99)
check(lvl == 8, "new unit level is the recruiter's level - 2 (%s)" % lvl)
check(offered(99, level=2)[2] == 1 and offered(99, level=1)[2] == 1, "new unit level is at least 1")
base123 = offered(123)[0]
check(base123 == [43, 49], "no mod: Lord class 123 (row 102) offers %s" % base123)
check(offered(1)[0] == [], "no mod: class 1 offers nothing")

ids, ptrs, _ = offered(99, {99: "5 7"})
check(ids == [5, 7], "mod row 99 '5 7': class 99 offers %s" % ids)
_, p57, _ = offered(99, {99: "7 5"})
check(ptrs == p57[::-1] and len(set(ptrs)) == 2, "the name pointers follow the offered class ids")
check(offered(123, {99: "5 7"})[0] == base123, "mod row 99: class 123 (row 102) unchanged")

check(offered(123, {102: "7"})[0] == [7], "mod row 102 '7': raw class 123 reads row 123 - 21 = 102")
check(offered(99, {102: "7"})[0] == base99, "mod row 102: class 99 unchanged")

print("recruit check: %s" % ("FAIL" if fail else "ok"))
sys.exit(1 if fail else 0)
