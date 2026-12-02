#!/usr/bin/env python3
"""Which sound effect id fires at which action, in game (OGRE-101). Usage: run_sfx_trace_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and the user's save states ogre.state and worldmap.state in <state-dir> (not in the repo), so CTest registers it
only when OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. `--trace-sfx` logs each call of the sound driver sender 0C:8157 that carries a
request (`sfx frame N A=XX B=YY from BB:AAAA up AAAA`); each case runs an action and checks the id that docs/AUDIO.md 5.1 lists for it:
 1. cold boot: the title menu confirm (A at frame 1240) requests $68, and the first fortune teller text prints with $71 (text tick)
 2. world map (worldmap.state, cursor on Castle of Warren): A there requests $66; A after the cursor moved off the stage requests $6C
 3. the battle of ogre.state with the attack code $F93A held from frame 1300: the effect animation requests $B8 (start of the attack),
    then the id of the attack: BOLT 40 -> $D3, FIREBALL 32 -> $D7, METEOR 109 -> $B1
 4. the trace is off in a normal run and does not change the per-frame hashes
"""
import os, re, subprocess, sys, tempfile

exe, inst, sdir = sys.argv[1:4]
fail = 0
tmp = tempfile.mkdtemp()
n = 0


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def run(frames, state=None, script=None, hold=None, trace=True, extra=()):
    global n
    n += 1
    a = [exe, "--data", inst, "--user", os.path.join(tmp, "u%d" % n), "--no-sram", "--no-mods", "--headless", str(frames), "--auto-dismiss"]
    if trace:
        a.append("--trace-sfx")
    if state:
        a += ["--load-state", os.path.join(sdir, state)]
    if script:
        a += ["--script", script]
    if hold is not None:
        a += ["--hold16", "1300-%d:F93A=%d" % (frames, hold)]
    r = subprocess.run(a + list(extra), capture_output=True, text=True, timeout=900)
    return r.stdout + r.stderr


def sfx(text, first=0):
    """[(frame, A, B)] of the requests from frame `first` on."""
    return [(int(m.group(1)), int(m.group(2), 16), int(m.group(3), 16))
            for m in re.finditer(r"^sfx frame (\d+) A=(\w\w) B=(\w\w) ", text, re.M) if int(m.group(1)) >= first]


# 1. cold boot: title confirm, then dialogue text
script = os.path.join(tmp, "boot.script")
with open(script, "w") as f:
    f.write("1200 1210 START\n")
    for fr in range(1240, 1500, 30):
        f.write("%d %d A\n" % (fr, fr + 3))
boot = sfx(run(1500, script=script))
check(any(1235 <= f <= 1250 and a == 0x68 for f, a, b in boot), "title menu confirm requests $68 at frame ~1240: %s" % boot[:3])
check(sum(1 for f, a, b in boot if a == 0x71 and f > 1300) >= 10, "the fortune teller text prints with $71 (text tick)")

# 2. world map: A on the first stage, A after moving the cursor off it
def wmap(text):
    p = os.path.join(tmp, "wm%d.script" % n)
    open(p, "w").write(text)
    return sfx(run(200, state="worldmap.state", script=p))


wm = wmap("100 103 A\n")
check(any(95 <= f <= 110 and a == 0x66 for f, a, b in wm), "world map A on Castle of Warren requests $66: %s" % wm)
wm = wmap("30 60 RIGHT\n100 103 A\n")
check(any(95 <= f <= 110 and a == 0x6C for f, a, b in wm), "world map A off the stage requests $6C: %s" % wm)

# 3. attack effects
for code, name, eid in ((40, "BOLT", 0xD3), (32, "FIREBALL", 0xD7), (109, "METEOR", 0xB1)):
    s = [x for x in sfx(run(1700, state="ogre.state", hold=code), 1300) if x[1] != 0x71]
    check(s and s[0][1] == 0xB8 and any(a == eid for f, a, b in s[1:3]), "attack %d %s requests $B8 then $%02X: %s" % (code, name, eid, s[:3]))

# 4. off by default, no effect on the run
def hashes(*extra):
    return run(900, state="ogre.state", trace=False, extra=("--hash",) + extra)


plain, traced = hashes(), hashes("--trace-sfx")
check("sfx frame" not in plain and "sfx frame" in traced, "no trace lines without --trace-sfx")
check([l for l in plain.splitlines() if "pc=" in l] == [l for l in traced.splitlines() if "pc=" in l], "the per-frame hashes are the same with and without --trace-sfx")

sys.exit(1 if fail else 0)
