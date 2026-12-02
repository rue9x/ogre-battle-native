#!/usr/bin/env python3
"""A replacement sample longer than the original (OGRE-104, docs/AUDIO.md 2b). Usage: run_long_sample_check.py <exe> <install-dir>

Needs a real install (the user's own ROM). The WAVs are generated here. Checks, on the title music (`--dump-apu`):
  * a playing voice's sample is replaced by a sine WAV longer than the original: the directory entries of every slot that
    used it point into free sound RAM, the BRR bytes there decode to the WAV, the end block is flagged;
  * every other sample byte ($5000-$FEEF) and every other directory entry is unchanged, the old data is still there;
  * the title music still plays (voices with a nonzero envelope, the SPC700 keeps running);
  * a WAV that fits nowhere makes ogre stop with an error naming mod.ini, its line and the free bytes.
"""
import math, os, re, struct, subprocess, sys, tempfile, wave

exe, inst = sys.argv[1:3]
fail = 0


def check(name, ok, info=""):
    global fail
    print("%-70s %s %s" % (name, "ok" if ok else "FAIL", info))
    fail += not ok


tmp = tempfile.mkdtemp(prefix="ogre_long_")
DSP = 65536 + 57


def wav(path, n, period=40.0):
    with wave.open(path, "wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(32000)
        w.writeframes(b"".join(struct.pack("<h", int(9000 * math.sin(2 * math.pi * i / period))) for i in range(n)))


def run(frames, dumps, mod=None, files=None, texts=None):
    d = tempfile.mkdtemp(dir=tmp)
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(d, "data"))
    cmd = [exe, "--data", d, "--user", os.path.join(d, "u"), "--no-sram", "--headless", str(frames)]
    if mod:
        cmd.append("--interp")
        os.makedirs(os.path.join(d, "mods", "t"))
        open(os.path.join(d, "mods", "t", "mod.ini"), "w").write(mod)
        for name, text in (texts or {}).items():
            open(os.path.join(d, "mods", "t", name), "w").write(text)
        for name, n in (files or {}).items():
            wav(os.path.join(d, "mods", "t", name), n)
    else:
        cmd.append("--no-mods")
    for f in dumps:
        cmd += ["--dump-apu", "%d:%s" % (f, os.path.join(d, "a%d.bin" % f))]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
    out = {}
    for f in dumps:
        p = os.path.join(d, "a%d.bin" % f)
        out[f] = open(p, "rb").read() if os.path.exists(p) else None
    return r, out


def decode(brr):
    out, p1, p2 = [], 0, 0
    for b in range(0, len(brr), 9):
        h = brr[b]; sh = h >> 4; fl = h >> 2 & 3
        for i in range(16):
            n = brr[b + 1 + i // 2]; n = n >> 4 if i % 2 == 0 else n & 15
            n = n - 16 if n >= 8 else n
            s = (n << sh) >> 1 if sh <= 12 else (-2048 if n < 0 else 0)
            if fl == 1: s += p1 - (p1 >> 4)
            elif fl == 2: s += (p1 << 1) - ((p1 * 3) >> 5) - p2 + (p2 >> 4)
            elif fl == 3: s += (p1 << 1) - ((p1 * 13) >> 6) - p2 + ((p2 * 3) >> 4)
            s = max(-32768, min(32767, s))
            s = (s << 1) & 0xFFFF
            s = s - 65536 if s >= 32768 else s
            s >>= 1
            out.append(s * 2)
            p2, p1 = p1, s
    return out


def ini_samples():
    t = open(os.path.join(inst, "data", "base", "audio", "samples.ini")).read()
    res = {}
    for m in re.finditer(r"\[(\w+)\]\nsource = \S+\nbytes = (\d+)\nsamples = \d+\nloop = (\w+)\nslots =([\d ]*)", t):
        res[m.group(1)] = (int(m.group(2)), m.group(3), [int(x) for x in m.group(4).split()])
    return res


FR = 1000
FRS = [FR + 30 * i for i in range(14)]
# The title song's sounding voices use big samples, so a table mod points the record the song's instrument 8 plays (id 9) at slot 10
# (s10, a short sample): the title song then plays s10.
base_mod = "[mod]\nname = base\npriority = 0\n\n[table]\nfile = ins.tsv\nschema = instruments\n"
ins = {"ins.tsv": "id\tsample\n9\t10\n"}
r, base = run(FR + 420, FRS, base_mod, None, ins)
a0 = base[FR]
check("baseline dump", a0 is not None)
samples = ini_samples()
dirent = lambda a, slot: a[0x1800 + 4 * slot] | a[0x1801 + 4 * slot] << 8
playing = {(f, v) for f in FRS for v in range(8) if base[f][DSP + v * 16 + 8] != 0}
check("title music has playing voices", len(playing) >= 20, str(len(playing)))
pick = ("s10",) + samples["s10"]
check("s10 sounds in the title song after the table mod",
      any(base[f][DSP + v * 16 + 4] & 0x7F in pick[3] for f, v in playing), str(pick))
name, nbytes, loop, slots = pick
newsamples = (nbytes // 9 + 8) * 16
newbytes = newsamples // 16 * 9
mod = base_mod + "\n[sample]\nfile = long.wav\nname = %s\n" % name
r, md = run(FR + 420, FRS, mod, {"long.wav": newsamples}, ins)
check("mod run finished", r.returncode == 0, r.stderr[-200:])
a1 = md[FR]
if a1 is None:
    sys.exit(1)
new = {dirent(a1, s) for s in slots}
old = {dirent(a0, s) for s in slots}
check("all slots of %s point to one new place" % name, len(new) == 1 and not (new & old), "%s -> %s" % (old, new))
at = new.pop()
free = [(0x4DB4, 0x5000), (0xDA40, 0xDB00), (0xFEF0, 0xFF00), (0xFF04, 0xFFC0)]
check("the new place is inside a free range and holds the whole sample",
      any(lo <= at and at + newbytes <= hi for lo, hi in free), "%04X +%d" % (at, newbytes))
brr = a1[at:at + newbytes]
check("end block flag set, loop flag as the original", brr[-9] & 1 == 1 and (brr[-9] >> 1 & 1) == (loop != "none"), "%02X" % brr[-9])
pcm = decode(brr)
ref = [int(9000 * math.sin(2 * math.pi * i / 40.0)) for i in range(newsamples)]
dot = sum(a * b for a, b in zip(pcm, ref)); na = math.sqrt(sum(a * a for a in pcm)); nb = math.sqrt(sum(b * b for b in ref))
check("BRR bytes decode to the WAV (correlation > 0.99)", na and nb and dot / (na * nb) > 0.99, "%.4f" % (dot / (na * nb) if na and nb else 0))
if loop != "none":
    la = a1[0x1800 + 4 * slots[0] + 2] | a1[0x1800 + 4 * slots[0] + 3] << 8
    check("loop entry is a block of the new sample", at <= la < at + newbytes and (la - at) % 9 == 0, "%04X" % la)
other = [s for s in range(83) if s not in slots and not 45 <= s < 64]
check("other directory entries unchanged", all(dirent(a0, s) == dirent(a1, s) and
      a0[0x1802 + 4 * s:0x1804 + 4 * s] == a1[0x1802 + 4 * s:0x1804 + 4 * s] for s in other))
check("sample data $5000-$FEEF unchanged", a0[0x5000:0xFEF0] == a1[0x5000:0xFEF0])
check("driver code $0500-$16FF unchanged", a0[0x500:0x1700] == a1[0x500:0x1700])
mp = {(f, v) for f in FRS for v in range(8) if md[f] is not None and md[f][DSP + v * 16 + 8] != 0}
check("song still plays: as many voice/frame pairs sound as in the unmodded run, SPC700 state moves",
      len(mp) >= len(playing) - 2 and md[FRS[-1]][65536:65536 + 57] != a1[65536:65536 + 57], "%d vs %d" % (len(mp), len(playing)))
check("the changed voice plays the sample from the new place (SRCN of a sounding voice is a slot of the sample)",
      any(md[f][DSP + v * 16 + 4] & 0x7F in slots for f, v in mp))

# no room: more than every free range together
r, _ = run(30, [], mod.replace("long.wav", "huge.wav"), {"huge.wav": 16000}, ins)
check("a sample that fits nowhere is an error naming mod.ini, line and free bytes",
      r.returncode != 0 and re.search(r"mod\.ini:9: .*no free sound RAM.*bytes are free in total", r.stderr + r.stdout) is not None,
      (r.stderr + r.stdout)[-300:].replace("\n", " "))
sys.exit(1 if fail else 0)
