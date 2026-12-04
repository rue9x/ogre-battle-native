#!/usr/bin/env python3
"""effect_kind w0, w1, b3 (OGRE-135). Usage: run_effect_kind_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and the user's save state ogre.state in <state-dir> (not in the repo), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. The first battle of ogre.state is run headless with attack code ICECLOUD (102,
effect_kind row 75: w0 0x1016, w1 352, b3 0x40, b4 149) held from frame 1300; the VRAM at frame 1600 (--dump-ppu) is compared
with the unmodded run. Documented effect (docs/BATTLE.md section 5):
  * w0 = tilemap rectangle, low byte = width, high byte = height (tiles): height 16 -> 8 leaves rows 0..7 of the tilemap as they
    were and changes rows 8..15 only;
  * b3 = BG2 tilemap descriptor ($2108 format): the rectangle is written at VRAM byte (b3 >> 2) * 0x800, 0x40 -> 0x20 moves it
    from 0x8000 to 0x4000;
  * w1 = offset in 7F of the tilemap source (used when b4 is not 0): w1 changes tilemap entries and no other VRAM byte;
  * w0 = 0 writes no tilemap rectangle: preset 0x1C uploads the decoded block raw to VRAM bytes 0x6000.. instead.
"""
import os, subprocess, sys, tempfile

exe, inst, sdir = sys.argv[1:4]
fail = 0
tmp = tempfile.mkdtemp()
TM = 0x8000
ROW = 64


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def run(name, cols, kid=75):
    root = os.path.join(tmp, name)
    os.makedirs(os.path.join(root, "mods"))
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(root, "data"))
    if cols:
        d = os.path.join(root, "mods", "m")
        os.makedirs(d)
        open(os.path.join(d, "mod.ini"), "w").write("[mod]\nname = m\npriority = 0\n[table]\nfile = t.tsv\nschema = effect_kind\n")
        open(os.path.join(d, "t.tsv"), "w").write("id\t" + "\t".join(cols) + "\n" + str(kid) + "\t" + "\t".join(str(v) for v in cols.values()) + "\n")
    dump = os.path.join(root, "p.bin")
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", "1620", "--load-state",
         os.path.join(sdir, "ogre.state"), "--auto-dismiss", "--hold16", "1300-1620:F93A=102", "--dump-ppu", "1600:" + dump]
    r = subprocess.run(a, capture_output=True, text=True, timeout=600)
    ok = os.path.exists(dump) and (not cols or "applied" in r.stdout + r.stderr)
    return ok, (open(dump, "rb").read()[:0x10000] if os.path.exists(dump) else b"")


def cell(v, base, row, col):
    o = base + row * ROW + col * 2
    return v[o:o + 2]


ok0, ref = run("ref", None)
ok1, h8 = run("h8", {"w0": 0x0816})
ok2, mv = run("b3", {"b3": 0x20})
ok3, w1 = run("w1", {"w1": 0})
ok4, nowh = run("w0z", {"w0": 0})
check(ok0 and ok1 and ok2 and ok3 and ok4, "the runs applied their mods and dumped the PPU")
check(any(ref[TM:TM + 0x800]), "ref: the effect writes a tilemap at VRAM 0x8000")
rows = lambda a, b: [r for r in range(16) if any(cell(a, TM, r, c) != cell(b, TM, r, c) for c in range(22))]
d = rows(ref, h8)
check(d and min(d) == 8 and max(d) == 15, "w0 high byte 16 -> 8: only tilemap rows 8..15 change (%s)" % d)
check(all(h8[i] == ref[i] for i in range(0x10000) if not TM <= i < TM + 0x800), "w0 height: no VRAM byte outside the tilemap changes")
same = sum(cell(ref, TM, r, c) == cell(mv, 0x4000, r, c) for r in range(16) for c in range(22))
check(same >= 0.9 * 16 * 22 and not any(mv[TM:TM + 0x800]), "b3 0x40 -> 0x20: the tilemap rectangle moves from 0x8000 to 0x4000 (%d of 352 cells)" % same)
diff = [i for i in range(0x10000) if ref[i] != w1[i]]
check(diff and all(TM <= i < TM + 0x800 for i in diff), "w1 352 -> 0: tilemap entries change, no other VRAM byte (%d bytes)" % len(diff))
dz = [i for i in range(0x10000) if ref[i] != nowh[i]]
check(len(dz) > 5000 and all(0x6000 <= i < 0xA000 for i in dz), "w0 = 0: no tilemap rectangle, the block is uploaded raw to VRAM 0x6000..0x9FFF (%d bytes differ)" % len(dz))
sys.exit(1 if fail else 0)
