#!/usr/bin/env python3
"""Five stages added by one mod, in game (OGRE-86, docs/CAMPAIGN.md section 7).
Usage: run_new_stages_check.py <repo-root> <ogre-exe> <install-dir>

Needs an install made from your own ROM. The example mod examples/mods/new-stage (stage id 30, object 32) is generated into a
temporary install and given a second stage, id 31 (stage2.ini) and a third, id 32 (stage3.ini: its own roster, first unit class 26;
its place is world-map object 35) a fourth, id 33 (stage4.ini: first unit class 27, object 36) and a fifth, id 34 (stage5.ini: class 28, object 37): base stage 1 again, its own roster (first unit class 25 instead of
24), unlocked by stage 0, its place is world-map object 34 (src/core/place34.c). Every run starts from a cold boot with the
scripted new-game route of tools/late_states.py. Checks, by WRAM:

  1. stage 0 not cleared: both markers hidden (7F:701D and 7F:701F = 0)
  2. stage 0 cleared: both selectable; the cursor over the second place shows label frame $80
  3. A on the second place starts stage 31: the game sees stage 1, the active flag is set with index 1, the roster is the second stage's (class 25,
     window 05:6000 of stage 31), not the first stage's (class 24)
  4. stage 30 still starts as before (active flag 1, class 24)
  3b. A on the third place starts stage 32 (index 2, class 26); 8F26 is its clear flag, the palette mirror 8F28.. is untouched
  3c. A on the fourth place starts stage 33 (index 3, class 27); its clear flag is 8F25
  3d. stage 33 cleared, Data Save, Continue: the clear flag 8F25 and the marker state 2 are back (OGRE-110)
  3f. A on the sixth place starts stage 35 (index 5, class 29); cleared, Data Save, Continue: its clear flag 8F21 and marker state 2 are back (OGRE-127)
  3e. A on the fifth place starts stage 34 (index 4, class 28); cleared, Data Save, Continue: its clear flag 8F22 and marker state 2 are back (OGRE-124)
  5. stage 31 cleared (boss slots held empty): the world map takes it out again, cleared flag 8F24 set, 8F20 not, marker state 2,
     the base stage's own flag is back
"""
import os
import shutil
import subprocess
import sys
import tempfile

root, exe, install = sys.argv[1], sys.argv[2], sys.argv[3]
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
mod = os.path.join(inst, "mods", "new-stage")
shutil.copytree(os.path.join(root, "examples", "mods", "new-stage"), mod)
r = subprocess.run([sys.executable, "-I", "gen.py", "map.tsv", "units.tsv", install], cwd=mod, capture_output=True, text=True)
if r.returncode:
    sys.exit("gen.py failed: " + r.stderr)
# the second stage: the same squads, the first one led by class 25
rows = [l.split("\t") for l in open(os.path.join(mod, "units.tsv")).read().split("\n") if l]
rows[1][rows[0].index("class")] = "25"
open(os.path.join(mod, "units2.tsv"), "w").write("\n".join("\t".join(r) for r in rows) + "\n")
open(os.path.join(mod, "stage2.ini"), "w").write("""[stage]
base = 1
name = The Lake Keep
title = Reeds
unlock_after = 0
x = 208
y = 88
label = @39 A6:6 80:6 A4:6 88
units = units2.tsv
""")
rows[1][rows[0].index("class")] = "26"
open(os.path.join(mod, "units3.tsv"), "w").write("\n".join("\t".join(r) for r in rows) + "\n")
open(os.path.join(mod, "stage3.ini"), "w").write("""[stage]
base = 1
name = The High Pass
title = Snow
unlock_after = 0
x = 208
y = 104
label = @39 A6:6 80:6 A4:6 88
units = units3.tsv
""")
rows[1][rows[0].index("class")] = "27"
open(os.path.join(mod, "units4.tsv"), "w").write("\n".join("\t".join(r) for r in rows) + "\n")
open(os.path.join(mod, "stage4.ini"), "w").write("""[stage]
base = 1
name = The Deep Wood
title = Moss
unlock_after = 0
x = 208
y = 120
label = @39 A6:6 80:6 A4:6 88
units = units4.tsv
""")
rows[1][rows[0].index("class")] = "28"
open(os.path.join(mod, "units5.tsv"), "w").write("\n".join("\t".join(r) for r in rows) + "\n")
open(os.path.join(mod, "stage5.ini"), "w").write("""[stage]
base = 1
name = The Last Camp
title = Embers
unlock_after = 0
x = 208
y = 136
label = @39 A6:6 80:6 A4:6 88
units = units5.tsv
""")
rows[1][rows[0].index("class")] = "29"
open(os.path.join(mod, "units6.tsv"), "w").write("\n".join("\t".join(r) for r in rows) + "\n")
open(os.path.join(mod, "stage6.ini"), "w").write("""[stage]
base = 1
name = The Final Camp
title = Ashes
unlock_after = 0
x = 208
y = 152
label = @39 A6:6 80:6 A4:6 88
units = units6.tsv
""")
rows[1][rows[0].index("class")] = "30"
open(os.path.join(mod, "units7.tsv"), "w").write("\n".join("\t".join(r) for r in rows) + "\n")
open(os.path.join(mod, "stage7.ini"), "w").write("""[stage]
base = 1
name = The Last Camp
title = Embers
unlock_after = 0
x = 208
y = 56
label = @39 A6:6 80:6 A4:6 88
units = units7.tsv
""")
open(os.path.join(mod, "mod.ini"), "a").write("\n[new_stage]\nid = 31\nfile = stage2.ini\n\n[new_stage]\nid = 32\nfile = stage3.ini\n\n[new_stage]\nid = 33\nfile = stage4.ini\n\n[new_stage]\nid = 34\nfile = stage5.ini\n\n[new_stage]\nid = 35\nfile = stage6.ini\n\n[new_stage]\nid = 36\nfile = stage7.ini\n")

STATES = 0x10000 + 0x7000
OBJ1, OBJ2, OBJ3, OBJ4, OBJ5, OBJ6, OBJ7 = STATES + 29, STATES + 31, STATES + 32, STATES + 33, STATES + 34, STATES + 35, STATES + 36
PLAYED = 0x8F1F   # the played stage number (0 none, else index + 1), a whole byte (OGRE-128); a save made before it spread it over bit 0 of 8F1F, 8F27, 8F23
CLEARED1, CLEARED2, CLEARED3, CLEARED4, CLEARED5, CLEARED6, CLEARED7 = 0x8F20, 0x8F24, 0x8F26, 0x8F25, 0x8F22, 0x8F21, 0x8F27
PALETTE_MIRROR = 0x8F28
ROUTE1 = ["7300 7303 B", "8000 8003 B", "8100 8112 LEFT", "8120 8140 DOWN", "8250 8253 A"]
ROUTE2 = ["7300 7303 B", "8000 8003 B", "8100 8116 LEFT", "8120 8128 UP", "8250 8253 A"]
ROUTE3 = ["7300 7303 B", "8000 8003 B", "8100 8116 LEFT", "8250 8253 A"]   # no vertical move: the cursor rests at y 108 (the test is y - 4), the third place is at y 104
ROUTE5 = ["7300 7303 B", "8000 8003 B", "8100 8116 LEFT", "8120 8136 DOWN", "8250 8253 A"]   # cursor y 140, the fifth place is at y 136
ROUTE6 = ["7300 7303 B", "8000 8003 B", "8100 8116 LEFT", "8120 8140 DOWN", "8250 8253 A"]   # cursor y 153, the sixth place is at y 152
ROUTE7 = ["7300 7303 B", "8000 8003 B", "8100 8116 LEFT", "8120 8140 UP", "8250 8253 A"]   # the seventh place is at y 56
ROUTE4 = ["7300 7303 B", "8000 8003 B", "8100 8116 LEFT", "8120 8128 DOWN", "8250 8253 A"]   # cursor y 108 + 16 = 124, the fourth place is at y 120
MASH = ["%d %d A" % (f, f + 3) for f in range(9500, 12000, 60)]


def played(w):
    return w[PLAYED]


def idx(w):
    return played(w) - 1


def run(name, frames, route, extra=(), flags=(), sram=False, user=None):
    out = os.path.join(tmp, name)
    os.makedirs(out)
    script = os.path.join(out, "script")
    L.write_script(script, mash_until=7200, extra=list(route) + list(extra))
    cmd = [exe, "--data", inst, "--user", user or os.path.join(out, "user"), "--headless", str(frames), "--script", script,
           "--dump-wram", os.path.join(out, "wram")]
    if not sram:
        cmd.append("--no-sram")
    for a in L.name_clicks("AAA"):
        cmd += a.split("=", 1)
    cmd += list(flags)
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=1500)
    w = open(os.path.join(out, "wram"), "rb").read() if os.path.exists(os.path.join(out, "wram")) else b""
    return w, p.stderr


w, err = run("hidden", 8260, ROUTE2[:-1])
check("mod: New Stage (new-stage): applied" in err, "the mod with two stages applies")
check(w[OBJ1] == 0 and w[OBJ2] == 0 and w[OBJ3] == 0 and w[OBJ4] == 0 and w[OBJ5] == 0, "stage 0 not cleared: all markers hidden (%d, %d, %d, %d, %d)" % (w[OBJ1], w[OBJ2], w[OBJ3], w[OBJ4], w[OBJ5]))

w, err = run("visible", 8245, ROUTE2[:-1], flags=["--poke16", "7250:1723=1"])
check(w[OBJ1] == 1 and w[OBJ2] == 1 and w[OBJ3] == 1 and w[OBJ4] == 1 and w[OBJ5] == 1, "stage 0 cleared: all markers selectable (%d, %d, %d, %d, %d)" % (w[OBJ1], w[OBJ2], w[OBJ3], w[OBJ4], w[OBJ5]))
check(w[0x412] == 0x80, "the cursor over the second place shows label frame $80 ($0412 = %d)" % w[0x412])

w, err = run("started2", 9200, ROUTE2, flags=["--poke16", "7250:1723=1", "--auto-dismiss"])
check(w[0x15FC] == 1, "the game sees the base stage ($15FC = %d)" % w[0x15FC])
check(idx(w) == 1, "the active flag is set and the index is 1 for the second new stage (%d, %d)" % (played(w), idx(w)))
check(w[0x15FE] == 0x00 and w[0x15FF] == 0x60, "the roster pointer is the window (05:6000)")
check(w[0x7BA + 100] == 25, "unit slot 100 has the class of the second stage's roster (%d)" % w[0x7BA + 100])

w, err = run("visible3", 8245, ROUTE3[:-1], flags=["--poke16", "7250:1723=1"])
check(w[0x412] == 0x81, "the cursor over the third place shows label frame $81 ($0412 = %d)" % w[0x412])

w, err = run("started3", 9200, ROUTE3, flags=["--poke16", "7250:1723=1", "--auto-dismiss"])
check(w[0x15FC] == 1 and idx(w) == 2, "the third stage starts: base stage seen, index 2 ($15FC = %d, index %d)" % (w[0x15FC], idx(w)))
check(w[0x7BA + 100] == 26, "unit slot 100 has the class of the third stage's roster (%d)" % w[0x7BA + 100])

w, err = run("visible4", 8245, ROUTE4[:-1], flags=["--poke16", "7250:1723=1"])
check(w[0x412] == 0x82, "the cursor over the fourth place shows label frame $82 ($0412 = %d)" % w[0x412])

w, err = run("started4", 9200, ROUTE4, flags=["--poke16", "7250:1723=1", "--auto-dismiss"])
check(w[0x15FC] == 1 and idx(w) == 3, "the fourth stage starts: base stage seen, index 3 ($15FC = %d, index %d)" % (w[0x15FC], idx(w)))
check(w[0x7BA + 100] == 27, "unit slot 100 has the class of the fourth stage's roster (%d)" % w[0x7BA + 100])

w, err = run("visible5", 8245, ROUTE5[:-1], flags=["--poke16", "7250:1723=1"])
check(w[0x412] == 0x83, "the cursor over the fifth place shows label frame $83 ($0412 = %d)" % w[0x412])

w, err = run("started5", 9200, ROUTE5, flags=["--poke16", "7250:1723=1", "--auto-dismiss"])
check(w[0x15FC] == 1 and idx(w) == 4, "the fifth stage starts: base stage seen, index 4 ($15FC = %d, index %d)" % (w[0x15FC], idx(w)))
check(w[0x7BA + 100] == 28, "unit slot 100 has the class of the fifth stage's roster (%d)" % w[0x7BA + 100])

w, err = run("visible6", 8245, ROUTE6[:-1], flags=["--poke16", "7250:1723=1"])
check(w[0x412] == 0x84, "the cursor over the sixth place shows label frame $84 ($0412 = %d)" % w[0x412])

w, err = run("started6", 9200, ROUTE6, flags=["--poke16", "7250:1723=1", "--auto-dismiss"])
check(w[0x15FC] == 1 and idx(w) == 5, "the sixth stage starts: base stage seen, index 5 ($15FC = %d, index %d)" % (w[0x15FC], idx(w)))
check(w[0x7BA + 100] == 29, "unit slot 100 has the class of the sixth stage's roster (%d)" % w[0x7BA + 100])

w, err = run("visible7", 8245, ROUTE7[:-1], flags=["--poke16", "7250:1723=1"])
check(w[0x412] == 0x85, "the cursor over the seventh place shows label frame $85 ($0412 = %d)" % w[0x412])

w, err = run("started7", 9200, ROUTE7, flags=["--poke16", "7250:1723=1", "--auto-dismiss"])
check(w[0x15FC] == 1 and idx(w) == 6, "the seventh stage starts: base stage seen, index 6 ($15FC = %d, index %d)" % (w[0x15FC], idx(w)))
check(w[0x7BA + 100] == 30, "unit slot 100 has the class of the seventh stage's roster (%d)" % w[0x7BA + 100])

w, err = run("started1", 9200, ROUTE1, flags=["--poke16", "7250:1723=1", "--auto-dismiss"])
check(idx(w) == 0 and w[0x7BA + 100] == 24, "the first stage still starts with its own roster (played %d, class %d)" % (played(w), w[0x7BA + 100]))

w, err = run("cleared2", 23000, ROUTE2, extra=["19200 19203 A", "19500 19503 A", "21000 21003 B", "21600 21603 B"],
              flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--hold16", "8700-16000:EFE=65535", "--trace-call", "05:A4D5"])
check("05:A4D5" in err, "the stage clear ran")
check(played(w) == 0 and w[CLEARED2] == 1 and w[CLEARED1] == 0, "the world map took stage 31 out: not active, cleared (8F24), stage 30 not")
check(w[0x1723] == 1 and w[0x1724] == 0, "the base stage's own flag is back ($1724 = %d)" % w[0x1724])
check(w[OBJ2] == 2 and w[OBJ1] == 1, "marker states: second cleared, first selectable (%d, %d)" % (w[OBJ2], w[OBJ1]))
check(w[0x412] == 0x80, "the cursor sits on the second place after the stage (label frame %d)" % w[0x412])
w0 = w   # reference for the palette mirror: the world map after clearing stage 31 (stage 31's flags are 8F24..8F25)

w, err = run("cleared3", 23000, ROUTE3, extra=["19200 19203 A", "19500 19503 A", "21000 21003 B", "21600 21603 B"],
              flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--hold16", "8700-16000:EFE=65535", "--trace-call", "05:A4D5"])
check("05:A4D5" in err, "the stage clear ran (stage 32)")
check(played(w) == 0 and w[CLEARED3] == 1 and w[CLEARED2] == 0 and w[CLEARED1] == 0, "the world map took stage 32 out: cleared (8F26), 31 and 30 not")
check(w[OBJ3] == 2 and w[OBJ2] == 1, "marker states: third cleared, second selectable (%d, %d)" % (w[OBJ3], w[OBJ2]))
check(w[0x1723] == 1 and w[0x1724] == 0, "the base stage's own flag is back ($1724 = %d)" % w[0x1724])
# the flags of stage 32 end at 8F27; the palette mirror starts at 8F28 and is the same as on the world map after stage 31
check(w[PALETTE_MIRROR:PALETTE_MIRROR + 32] == w0[PALETTE_MIRROR:PALETTE_MIRROR + 32], "stage 32's flags leave the palette mirror 8F28.. as it was")


# a stage cleared, Data Save, Continue: the clear flag is in the save
def save_continue(n, route, cleared, obj, below, name):
    usr = os.path.join(tmp, "user_save%d" % n)
    os.makedirs(usr)
    w, err = run("cleared%d" % n, 23000, route, extra=["19200 19203 A", "19500 19503 A", "21000 21003 B", "21600 21603 B"], sram=True, user=usr,
                 flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--hold16", "8700-16000:EFE=65535", "--trace-call", "05:A4D5"])
    others = [c for c in (CLEARED1, CLEARED2, CLEARED3, CLEARED4, CLEARED5, CLEARED6, CLEARED7) if c != cleared]
    check("05:A4D5" in err, "the stage clear ran (stage %d)" % n)
    check(played(w) == 0 and w[cleared] == 1 and not any(w[c] for c in others), "the world map took stage %d out: cleared (%04X), the others not" % (n, cleared))
    check(w[obj] == 2 and w[below] == 1, "marker states: stage %d cleared, the one before selectable (%d, %d)" % (n, w[obj], w[below]))
    check(w[0x1723] == 1 and w[0x1724] == 0, "the base stage's own flag is back ($1724 = %d)" % w[0x1724])
    check(w[PALETTE_MIRROR:PALETTE_MIRROR + 32] == w0[PALETTE_MIRROR:PALETTE_MIRROR + 32], "stage %d's flags leave the palette mirror 8F28.. as it was" % n)
    srm = open(os.path.join(usr, "ogre.srm"), "rb").read() if os.path.exists(os.path.join(usr, "ogre.srm")) else b""
    side = open(os.path.join(usr, "ogre.srm.mods")).read() if os.path.exists(os.path.join(usr, "ogre.srm.mods")) else ""
    # OGRE-129: the flags are not in the slot (the nine event flag bits 0x217..0x21F are the original's zeros), they are in the sidecar
    check(len(srm) == 8192 and not any(flag_bit(srm, f) for f in range(0x217, 0x220)), "the Data Save has no new-stage flag bit in the slot (bytes %s)" % srm[0xA58:0xA5E].hex())
    check(side.startswith("ogre-mods 1\n") and ("slot 0 new_stage.played %d\n" % (n - 29)) in side, "the sidecar has the played stage number %d for slot 0 (%r)" % (n - 29, side[:120]))
    load_user = os.path.join(tmp, "user_load%d" % n)
    os.makedirs(load_user)
    shutil.copy(os.path.join(usr, "ogre.srm"), os.path.join(load_user, "ogre.srm"))
    shutil.copy(os.path.join(usr, "ogre.srm.mods"), os.path.join(load_user, "ogre.srm.mods"))
    continue_checks(load_user, "sidecar", n, cleared, obj, below, "Continue from the save")
    if n < 36:   # stage 36 has no bit in the slot: it never existed before the sidecar
        # migration: a save made before the sidecar has the flags in the slot (bits of 7E:8F1F..8F27) and no sidecar file
        legacy = os.path.join(tmp, "user_legacy%d" % n)
        os.makedirs(legacy)
        p_n = n - 29
        bits = {0x8F1F: p_n & 1, 0x8F27: p_n >> 1 & 1, 0x8F23: p_n >> 2 & 1}
        for line in side.split("\n"):
            f = line.split()
            if len(f) == 4 and f[2].startswith("new_stage.") and f[2].endswith(".cleared") and f[2] != "new_stage.36.cleared":
                bits[(CLEARED1, CLEARED2, CLEARED3, CLEARED4, CLEARED5, CLEARED6)[int(f[2].split(".")[1]) - 30]] = int(f[3])
        old = bytearray(srm)
        for addr, v in bits.items():
            set_flag_bit(old, addr - 0x8D08, v)
        old[2 + 0xAA7:2 + 0xAA9] = (sum(old[4:2 + 0xAA7]) & 0xFFFF).to_bytes(2, "little")
        open(os.path.join(legacy, "ogre.srm"), "wb").write(old)
        continue_checks(legacy, "legacy", n, cleared, obj, below, "Continue from a save made before the sidecar")
    # no sidecar, no legacy bits: nothing is cleared
    none = os.path.join(tmp, "user_none%d" % n)
    os.makedirs(none)
    clean = bytearray(srm)
    for f in range(0x217, 0x220):
        set_flag_bit(clean, f, 0)
    open(os.path.join(none, "ogre.srm"), "wb").write(clean)
    w = continue_wram(none, "none%d" % n)
    check(w[cleared] == 0 and played(w) == 0, "Continue with no sidecar and no flags: stage %d is not cleared" % n)


def flag_bit(srm, f):
    return srm[2 + 0xA17 + (f >> 3)] >> (7 - (f & 7)) & 1


def set_flag_bit(srm, f, v):
    i = 2 + 0xA17 + (f >> 3)       # the packing (00:819D) shifts the first flag of a byte in first: it ends up in bit 7
    srm[i] = (srm[i] & ~(0x80 >> (f & 7)) | v << (7 - (f & 7))) & 0xFF


def continue_wram(user, name):
    out = os.path.join(tmp, "load_" + name)
    os.makedirs(out)
    script = os.path.join(out, "script")
    open(script, "w").write("1200 1230 START\n")
    subprocess.run([exe, "--data", inst, "--user", user, "--headless", "4500", "--script", script, "--click", "1750:147,130",
                    "--click", "2000:200,130", "--dump-wram", os.path.join(out, "wram")], capture_output=True, text=True, timeout=600)
    return open(os.path.join(out, "wram"), "rb").read()


def continue_checks(user, name, n, cleared, obj, below, what):
    w = continue_wram(user, "%s%d" % (name, n))
    others = [c for c in (CLEARED1, CLEARED2, CLEARED3, CLEARED4, CLEARED5, CLEARED6, CLEARED7) if c != cleared]
    check(w[cleared] == 1 and played(w) == 0 and not any(w[c] for c in others), "%s: stage %d is cleared (%04X), the others are not" % (what, n, cleared))
    check(w[0x1724] == 0 and w[obj] == 2 and w[below] == 1, "%s: the world map shows stage %d cleared (%d, %d)" % (what, n, w[obj], w[below]))


save_continue(33, ROUTE4, CLEARED4, OBJ4, OBJ3, "fourth")
save_continue(34, ROUTE5, CLEARED5, OBJ5, OBJ4, "fifth")
save_continue(35, ROUTE6, CLEARED6, OBJ6, OBJ5, "sixth")
save_continue(36, ROUTE7, CLEARED7, OBJ7, OBJ6, "seventh")

shutil.rmtree(tmp, ignore_errors=True)
print("FAILED" if fail else "all checks passed")
sys.exit(1 if fail else 0)
