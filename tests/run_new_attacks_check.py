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
  * palette (OGRE-108): the PPU dump (--dump-ppu) of frames 1560..1700 holds CGRAM colours 0x30..0x3F (BG2 palette 3); with the
    palette column the effect shows the mod colours and never the original row, code 102 still shows the original row;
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


ROW5 = "#000042 #00005A #0000A5 #0018FF #0073FF #00BDFF #84FFFF #00BDFF #0073FF #0018FF #0000A5 #00005A #000031 #CE52C6 #CE52C6 #CE52C6".split()   # pal_effect row 5 (ICECLOUD)
DUMPS = (1560, 1590, 1620, 1650, 1680, 1710)


def rgb(h):
    return [int(h[i:i + 2], 16) >> 3 for i in (1, 3, 5)]


def bgr(h):
    r, g, b = rgb(h)
    return r | g << 5 | b << 10


def run(name, rows, code, frames=1800, header="code\tname\teffect_from\n"):
    root = os.path.join(tmp, name)
    os.makedirs(os.path.join(root, "mods"))
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(root, "data"))
    if rows is not None:
        d = os.path.join(root, "mods", "m")
        os.makedirs(d)
        open(os.path.join(d, "mod.ini"), "w").write("[mod]\nname = m\npriority = 0\n[attacks]\nfile = a.tsv\n")
        open(os.path.join(d, "a.tsv"), "w").write(header + "".join("\t".join(str(c) for c in r) + "\n" for r in rows))
    shots = {f: os.path.join(root, "s%d.png" % f) for f in FRAMES}
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", str(frames), "--load-state",
         os.path.join(sdir, "ogre.state"), "--auto-dismiss", "--hold16", "1300-%d:F93A=%d" % (frames, code)]
    for f, p in shots.items():
        a += ["--shot", "%d:%s" % (f, p)]
    for f in DUMPS:
        a += ["--dump-ppu", "%d:%s" % (f, os.path.join(root, "p%d.bin" % f))]
    r = subprocess.run(a, capture_output=True, text=True, timeout=600)
    img = {f: open(p, "rb").read() if os.path.exists(p) else None for f, p in shots.items()}
    img["pal"] = []
    for f in DUMPS:
        p = os.path.join(root, "p%d.bin" % f)
        if os.path.exists(p):
            c = open(p, "rb").read()[65536 + 96:65536 + 128]
            img["pal"].append(sorted(c[i] | c[i + 1] << 8 for i in range(0, 32, 2)))
    return r.stdout + r.stderr, img


log0, ref = run("ref", None, 102)
log1, same = run("same", [(103, "ICECLOUD", 102)], 103)
log2, named = run("name", [(103, "ICE FANG", 102)], 103)
log3, other = run("other", [(103, "ICECLOUD", 110)], 103)
check("applied" in log1 and "applied" in log2 and "applied" in log3 and all(v for k, v in ref.items() if k != "pal"), "the runs applied their mods")
check(all(same[f] == ref[f] for f in FRAMES), "a new code with the name and effect_from of 102 looks like 102")
check(named[1500] != ref[1500], "the new name is shown in the name box")
check(any(other[f] != ref[f] for f in FRAMES[1:]), "another effect_from plays another effect")
# own effect palette: the colour set of palette 3 (the game rotates a range, so compare sorted sets)
MOD = ["#420000", "#5A0000", "#A50000", "#FF1800", "#FF7300", "#FFBD00", "#FFFF84", "#FFBD00", "#FF7300", "#FF1800", "#A50000", "#5A0000", "#310000", "#CE52C6", "#CE52C6", "#CE52C6"]
orig, modset = sorted(bgr(c) for c in ROW5), sorted(bgr(c) for c in MOD)
log4, owncol = run("pal", [(103, "ICE FANG", 102, " ".join(MOD))], 103, header="code\tname\teffect_from\tpalette\n")
log5, plain = run("palplain", [(103, "ICE FANG", 102, "")], 103, header="code\tname\teffect_from\tpalette\n")
check("applied" in log4 and len(owncol["pal"]) == len(DUMPS), "the palette run applied its mod")
check(orig in ref["pal"], "ref: ICECLOUD (102) writes the original row 5 to palette 3")
check(modset in owncol["pal"] and orig not in owncol["pal"], "ICE FANG (103) writes the mod colours to palette 3, not the original row")
check(orig in plain["pal"] and modset not in plain["pal"], "a new code without a palette keeps the original row")
log6, back = run("palback", [(103, "ICE FANG", 102, " ".join(MOD))], 102, header="code\tname\teffect_from\tpalette\n")
check(orig in back["pal"] and modset not in back["pal"], "with the mod loaded, code 102 still writes the original row")
PH = dict(header="code\tname\teffect_from\tpalette\n")
for nm, rows, text, kw in [
    ("orig", [(102, "X", 102)], "mods/m/a.tsv:2:code 102 is used by an original attack", {}),
    ("dup", [(103, "X", 102), (103, "Y", 102)], "mods/m/a.tsv:3:code 103 is defined twice", {}),
    ("from", [(103, "X", 103)], "mods/m/a.tsv:2:effect_from 103 is not in the attack effect list", {}),
    ("long", [(103, "ELEVEN-LETT", 102)], "mods/m/a.tsv:2:name 'ELEVEN-LETT' is 11 bytes", {}),
    ("fewcol", [(103, "X", 102, " ".join(MOD[:15]))], "mods/m/a.tsv:2:palette has 15 colours, expected 16", PH),
    ("badcol", [(103, "X", 102, " ".join(MOD[:15] + ["#12345G"]))], "mods/m/a.tsv:2:palette colour '#12345G' is not a colour", PH),
]:
    log, _ = run(nm, rows, 102, 5, **kw)
    path, line, msg = text.split(":", 2)
    check(path + ":" + line + ": " + msg in log, "error: " + msg)
sys.exit(1 if fail else 0)
