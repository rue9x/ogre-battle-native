#!/usr/bin/env python3
"""Own attacks, attack counts and sprite sheets of new classes in battle (OGRE-64). Usage: run_class_battle_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and the user's save state ogre.state in <state-dir> (not in the repo), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. Each case writes a mod into a temp install (the data is linked) with class 126 and
runs the first battle of ogre.state headless, reading WRAM and the screen at the end:

 1. player unit: fighter slot 1 is class 126 (base 1, attack_front/back 102 ICECLOUD, counts 5 / 6, sheet 12, map sprite 13). The
    attack code $F93A of the unit is 102 where the unchanged class gives 16, the unit's count in $F996 is 5, and the screen differs
    from the run of the same class without the own columns (other sprite sheet).
 2. enemy: the Wizard (unit 100) is class 126 (base 19, attack 66 = 0x42, counts 3, sheet 1): the enemy casts 0x42, has count 3
    (one used up at the end of the run) and a different sprite.
"""
import os, subprocess, sys, tempfile

exe, inst, sdir = sys.argv[1:4]
HDR = "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class"
fail = 0
tmp = tempfile.mkdtemp()


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def run(name, extra_cols, vals, pokes):
    root = os.path.join(tmp, name)
    os.makedirs(os.path.join(root, "mods", "m"))
    os.symlink(os.path.join(inst, "data"), os.path.join(root, "data"))
    open(os.path.join(root, "mods", "m", "mod.ini"), "w").write("[mod]\nname = m\npriority = 10\n[table]\nfile = classes.tsv\nschema = classes\n")
    open(os.path.join(root, "mods", "m", "classes.tsv"), "w").write(HDR + extra_cols + "\n126\tZOLA\t321\t111\t112\t113\t114\t115\t116\t" + vals + "\n")
    dump, shot = os.path.join(root, "w.bin"), os.path.join(root, "s.png")
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", "2500", "--load-state", os.path.join(sdir, "ogre.state"),
         "--auto-dismiss", "--dump-wram", dump, "--shot", "1500:" + shot] + pokes
    r = subprocess.run(a, capture_output=True, text=True, timeout=600)
    if "applied" not in r.stderr + r.stdout:
        print(r.stdout, r.stderr)
    return open(dump, "rb").read(), open(shot, "rb").read()


own_cols = "\tattack_front\tattack_back\tfront_count\tback_count\tsprite\tmap_sprite"
p_player = ["--poke16", "1:7BA=%d" % (0x4E + (126 << 8)), "--poke16", "1:85A=%d" % (0x4E + (1 << 8))]
w0, s0 = run("p0", "", "1", p_player)
w1, s1 = run("p1", own_cols, "1\t102\t102\t5\t6\t12\t13", p_player)
check(w0[0xF93A] == 0x10 and w1[0xF93A] == 102, "player: attack code %d -> %d (own 102)" % (w0[0xF93A], w1[0xF93A]))
c0, c1 = max(w0[0xF996:0xF99A]), max(w1[0xF996:0xF99A + 2])
check(c1 == 5 and c0 < 5, "player: own attack count in $F996 %d (base %d)" % (c1, c0))
check(s0 != s1, "player: own sprite sheet changes the screen")

p_enemy = ["--poke16", "1:%X=126" % (0x7BA + 100)]
w2, s2 = run("e0", "", "19", p_enemy)
w3, s3 = run("e1", own_cols, "19\t66\t66\t3\t3\t1\t2", p_enemy)
check(w2[0x7BA + 100] == 126 and w3[0x7BA + 100] == 126, "enemy: unit 100 has the new class")
check(w3[0xF93A] == 0x42 and w2[0xF93A] != 0x42, "enemy: attack code %d -> %d (own 66)" % (w2[0xF93A], w3[0xF93A]))
check(max(w3[0xF99B:0xF99F]) >= 2 and max(w3[0xF99B:0xF99F]) > max(w2[0xF99B:0xF99F]), "enemy: own count in $F996 %s (base %s)" % (w3[0xF996:0xF9A0].hex(" "), w2[0xF996:0xF9A0].hex(" ")))
check(s2 != s3, "enemy: own sprite sheet changes the screen")
sys.exit(1 if fail else 0)
