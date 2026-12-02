#!/usr/bin/env python3
"""Pitch scale of the instrument records (OGRE-102, docs/AUDIO.md 2a). Usage: run_pitch_check.py <root> <ogre-exe> <install-dir>

Needs a real install (the user's own ROM). Nothing of the game's audio is stored. Checks:
  * the byte steps of the driver code (0F2D-0F52) and the closed formula tools/pitch.py give the same value;
  * title music, 3 APU dumps (`--dump-apu`): every playing voice's DSP pitch is the formula's value for the record of its
    SRCN and one note 0..71 (6 or more distinct note/record pairs, at least 3 distinct record pitches);
  * an `instruments` mod (record 8 pitch doubled / +100): the same voices play the same notes with the changed value;
  * an `sfx_instruments` mod (record 10 pitch 2000): the effect voice of the menu confirm plays the formula's value.
"""
import os, subprocess, sys, tempfile

root, exe, inst = sys.argv[1:4]
sys.path.insert(0, os.path.join(root, "tools"))
import pitch as P   # noqa: E402

fail = 0


def check(name, ok, info=""):
    global fail
    print("%-66s %s %s" % (name, "ok" if ok else "FAIL", info))
    fail += not ok


tmp = tempfile.mkdtemp(prefix="ogre_pitch_")
DSP = 65536 + 57   # the --dump-apu layout: 64 KB ARAM, 57 bytes of SPC700 state, 128 DSP registers


def run(frames, dumps, mods=None, script=None):
    d = tempfile.mkdtemp(dir=tmp)
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(d, "data"))
    cmd = [exe, "--data", d, "--user", os.path.join(d, "u"), "--no-sram", "--headless", str(frames)]
    if mods:
        cmd.append("--interp")
        os.makedirs(os.path.join(d, "mods", "t"))
        for fn, text in mods.items():
            open(os.path.join(d, "mods", "t", fn), "w").write(text)
    else:
        cmd.append("--no-mods")
    if script:
        open(os.path.join(d, "script.txt"), "w").write(script)
        cmd += ["--script", os.path.join(d, "script.txt")]
    for f in dumps:
        cmd += ["--dump-apu", "%d:%s" % (f, os.path.join(d, "a%d.bin" % f))]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
    out = {}
    for f in dumps:
        b = open(os.path.join(d, "a%d.bin" % f), "rb").read()
        out[f] = (b, [(b[DSP + v * 16 + 4], b[DSP + v * 16 + 2] | b[DSP + v * 16 + 3] << 8) for v in range(8)])
    return out


def mod(table, rows):
    return {"mod.ini": "[mod]\nname = t\npriority = 0\n\n[table]\nfile = t.tsv\nschema = %s\n" % table,
            "t.tsv": "id\tpitch\n" + "".join("%d\t%d\n" % r for r in rows)}


def records(aram, at, n):
    return [(aram[at + 6 * i], aram[at + 6 * i + 4] | aram[at + 6 * i + 5] << 8) for i in range(n)]


FR = (1000, 1100, 1200)
base = run(1250, FR)
aram = base[FR[0]][0]
bw = [aram[0x1755 + i] | aram[0x1756 + i] << 8 for i in range(0, 24, 2)]
recs = records(aram, 0x1A00, 45)

ok = all(P.pitch_value(n, p, bw) == P.pitch_value_asm(n, p, bw) for n in range(72) for p in range(0, 0x10000, 37))
check("formula = driver byte steps (72 notes x 1771 pitches)", ok)
ok = all(abs(P.APPROX_BASE[i] - bw[i]) <= 0.002 * bw[i] for i in range(12))
check("tools/pitch.py APPROX_BASE within 0.2 percent of the driver table", ok)

pairs = set()
voices = []
for f in FR:
    b, vs = base[f]
    for v, (srcn, p) in enumerate(vs):
        if not p:
            continue
        cand = [(n, rp) for s, rp in recs if s == srcn for n in range(72) if P.pitch_value(n, rp, bw) == p]
        check("frame %d voice %d SRCN %d pitch %d = formula" % (f, v, srcn, p), len(cand) >= 1)
        if cand:
            pairs.add((srcn, cand[0][0], cand[0][1]))
            voices.append((f, v, srcn, cand[0]))
check("title music: 6+ distinct notes/records, 3+ distinct record pitches",
      len(pairs) >= 6 and len({q for _, _, q in pairs}) >= 3, "%d pairs" % len(pairs))

# an `instruments` mod: record 8 (row 9) pitch doubled, then +100
inst8 = recs[8][1]
for newp in (inst8 * 2, inst8 + 100):
    m = run(1250, FR[-1:], mods=mod("instruments", [(9, newp)]))
    b, vs = m[FR[-1]]
    bad = 0
    n8 = 0
    for f, v, srcn, (n, rp) in voices:
        if f != FR[-1]:
            continue
        want = P.pitch_value(n, newp if srcn == recs[8][0] and rp == inst8 else rp, bw)
        n8 += srcn == recs[8][0]
        bad += vs[v][1] != want
    check("instruments mod: record 8 pitch %d -> %d, voices as the formula says" % (inst8, newp), bad == 0 and n8 >= 2,
          "%d voices of record 8" % n8)

# an `sfx_instruments` mod: the menu confirm effect (START at 1200, A at 1260) uses record 10
SC = "1200 1205 START\n1260 1265 A\n"
sb = run(1400, (1264,), script=SC)
sm = run(1400, (1264,), mods=mod("sfx_instruments", [(11, 2000)]), script=SC)
sfx = records(sb[1264][0], 0x1C00, 66)
hit = []
for v in range(8):
    (s0, p0), (s1, p1) = sb[1264][1][v], sm[1264][1][v]
    if p0 != p1:
        notes = [n for n in range(72) if P.pitch_value(n, sfx[10][1], bw) == p0 and P.pitch_value(n, 2000, bw) == p1]
        hit.append((v, s0, p0, p1, notes))
check("sfx_instruments mod: record 10 pitch %d -> 2000 changes the effect voice as the formula says" % sfx[10][1],
      len(hit) == 1 and hit[0][1] == (sfx[10][0] + 0x40) % 0x70 and len(hit[0][4]) >= 1, str(hit))

print("FAILED" if fail else "all ok")
sys.exit(1 if fail else 0)
