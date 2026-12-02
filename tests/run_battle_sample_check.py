#!/usr/bin/env python3
"""A placed replacement sample survives battle start (OGRE-107, docs/AUDIO.md 2b). Usage: run_battle_sample_check.py <exe> <install-dir> <ogre.state>

Needs a real install and the user's ogre.state (stage 0 map, just before the first battle). A saved state holds the sound RAM of the
run that saved it, so the placement made by the boot upload (chain 2) is not in it. The test boots with a mod whose sample is
longer than the original, reads the placed bytes and the repointed directory entries from the sound RAM at the title screen, writes
them into the sound RAM of a copy of ogre.state (the last section of the state file; same layout as --dump-apu), loads that and
runs the first battle. Battle start uploads song 16 (03:8000), then upload 3. At the end the placed bytes and the entries must equal
the expected values, nothing in 4DB4-4FFF/DA40-DAFF/FEF0-FFBF may have changed, the battle song must play and the last upload id
($D3) must be 3.
"""
import math, os, re, struct, subprocess, sys, tempfile, wave

exe, inst, statefile = sys.argv[1:4]
fail = 0
tmp = tempfile.mkdtemp(prefix="ogre_bsample_")
DSP = 65536 + 57
ARAM_STATE_SIZE = 66315  # the --dump-apu / state APU section: 64 KB ARAM first
FREE = [(0x4DB4, 0x5000), (0xDA40, 0xDB00), (0xFEF0, 0xFF00), (0xFF04, 0xFFC0)]


def check(name, ok, info=""):
    global fail
    print("%-70s %s %s" % (name, "ok" if ok else "FAIL", info))
    fail += not ok


def mkroot(name):
    d = os.path.join(tmp, name)
    os.makedirs(d)
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(d, "data"))
    return d


def run(root, frames, extra, dumps, mod=True):
    cmd = [exe, "--data", root, "--user", os.path.join(root, "u"), "--no-sram", "--headless", str(frames)] + (["--interp"] if mod else ["--no-mods"]) + extra
    out = {}
    for f, kind in dumps:
        p = os.path.join(root, "%s%d.bin" % (kind, f))
        cmd += ["--dump-apu" if kind == "a" else "--dump-wram", ("%d:%s" if kind == "a" else "%s") % ((f, p) if kind == "a" else (p,))]
        out[(f, kind)] = p
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
    return r, {k: (open(p, "rb").read() if os.path.exists(p) else None) for k, p in out.items()}


def ini_samples():
    t = open(os.path.join(inst, "data", "base", "audio", "samples.ini")).read()
    res = {}
    for m in re.finditer(r"\[(\w+)\]\nsource = \S+\nbytes = (\d+)\nsamples = \d+\nloop = (\w+)\nslots =([\d ]*)", t):
        res[m.group(1)] = (int(m.group(2)), m.group(3), [int(x) for x in m.group(4).split()])
    return res


name = "s10"
nbytes, loop, slots = ini_samples()[name]
newsamples = (nbytes // 9 + 8) * 16
newbytes = newsamples // 16 * 9
root = mkroot("mod")
os.makedirs(os.path.join(root, "mods", "t"))
with wave.open(os.path.join(root, "mods", "t", "long.wav"), "wb") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(32000)
    w.writeframes(b"".join(struct.pack("<h", int(9000 * math.sin(2 * math.pi * i / 40.0))) for i in range(newsamples)))
open(os.path.join(root, "mods", "t", "mod.ini"), "w").write("[mod]\nname = t\npriority = 0\n\n[sample]\nfile = long.wav\nname = %s\n" % name)

# 1. expected values: the boot with the mod, at the title screen
r, t = run(root, 301, [], [(300, "a")])
title = t[(300, "a")]
check("title boot with the mod finished", r.returncode == 0 and title is not None, r.stderr[-200:] if r.returncode else "")
if title is None:
    sys.exit(1)
dirent = lambda a, s: a[0x1800 + 4 * s:0x1804 + 4 * s]
want = [dirent(title, s) for s in slots]
at = want[0][0] | want[0][1] << 8
check("title: slots of %s point into free sound RAM, whole sample inside" % name,
      any(lo <= at and at + newbytes <= hi for lo, hi in FREE), "%04X +%d" % (at, newbytes))
placed = title[at:at + newbytes]

# 2. state with the placement in its sound RAM
st = bytearray(open(statefile, "rb").read())
base = len(st) - ARAM_STATE_SIZE
st[base + at:base + at + newbytes] = placed
for s, e in zip(slots, want):
    st[base + 0x1800 + 4 * s:base + 0x1804 + 4 * s] = e
state = os.path.join(root, "patched.state")
open(state, "wb").write(st)
pre = bytes(st[base:base + 65536])

# 3. first battle
r, t = run(root, 1600, ["--load-state", state, "--auto-dismiss"], [(1500, "a"), (1500, "w")])
b, w = t[(1500, "a")], t[(1500, "w")]
check("battle run finished", r.returncode == 0 and b is not None and w is not None, r.stderr[-200:] if r.returncode else "")
if b is None or w is None:
    sys.exit(1)
check("battle start ran: last upload id $D3 = 3 (sample block restored)", w[0xD3] == 3, "D3=%d" % w[0xD3])
check("battle song uploaded ($3400-$4DB3 differs from the state)", b[0x3400:0x4DB4] != pre[0x3400:0x4DB4])
check("placed sample bytes unchanged after battle start", b[at:at + newbytes] == placed, "%04X +%d" % (at, newbytes))
check("directory entries of every slot of %s unchanged after battle start" % name,
      all(dirent(b, s) == e for s, e in zip(slots, want)))
check("the other free ranges are unchanged", all(b[lo:hi] == pre[lo:hi] for lo, hi in FREE if not lo <= at < hi) and
      b[at + newbytes:[hi for lo, hi in FREE if lo <= at < hi][0]] == pre[at + newbytes:[hi for lo, hi in FREE if lo <= at < hi][0]])
check("sample data $5000-$FEEF equals the cold boot after upload 3 (nothing else changed)", b[0x5000:0xFEF0] == title[0x5000:0xFEF0])
check("battle music plays (voices with a nonzero envelope)", sum(1 for v in range(8) if b[DSP + v * 16 + 8] != 0) >= 2)
sys.exit(1 if fail else 0)
