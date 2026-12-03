#!/usr/bin/env python3
"""Which screen reads which tilemap block, in game (OGRE-97). Usage: run_tilemap_screens_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and the user's save state ogre.state in <state-dir> (not in the repo), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. `--trace-lz` logs every run of the LZ decoder with the name of the tilemap block it
reads (`lz frame N src OFFSET tilemap_NNN`); each case runs a screen and checks the blocks that the table in docs/GRAPHICS.md 3.12
says it reads, and that a block of another screen is not read:
 1. the first battle of ogre.state (stage map -> battle): tilemap_021 (battle screen layout) and tilemap_019 (battle floor)
    at the start of the battle
 2. the same battle with the attack code $F93A held at a value from frame 1300: the effect animation of that attack reads its block
    (ICECLOUD 102 -> tilemap_073, HEALING 160 -> tilemap_029, NITEMARE 44 -> tilemap_051, BOLT 40 -> tilemap_027, FIREBALL 32 ->
    tilemap_068, METEOR 109 -> tilemap_031) and not the block of another attack
 2b. the same with $F934 = $FF (player side): codes 33, 176 -> tilemap_032, 97 -> 035, 37 -> 041, 172 -> 048, 164 -> 058, 113 -> 063
 3. a cold boot, the new game: the fortune teller scene (tilemap_025), the tarot card questions (tilemap_020) and the world-map
    scroll (tilemap_024) in this order. Pad script as in tools/late_states.py.
 4. the floor of the battle follows $F925 (OGRE-99): 0, 5, 18 read tilemap_000, 005, 018; 20 reads the layout tilemap_026
 5. the title screen left idle (OGRE-130): after the attract demo of 06:BD97 has shown its 28 pages (01:F263 with A = 0..27, about
    330 frames each from frame 15200), page 27 reads tilemap_023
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


def blocks(frames, state=None, script=None, hold=None, floor=None, player=False):
    """{block name: first frame it is read} for a headless run; with hold, only reads from frame 1300 on count (the unit's own first
    attack, ICECLOUD, is read at about frame 956)."""
    global n
    n += 1
    a = [exe, "--data", inst, "--user", os.path.join(tmp, "u%d" % n), "--no-sram", "--no-mods", "--headless", str(frames), "--trace-lz",
         "--auto-dismiss"]
    if state:
        a += ["--load-state", os.path.join(sdir, state)]
    if script:
        a += ["--script", script]
    if hold is not None:
        a += ["--hold16", "1300-%d:F93A=%d" % (frames, hold)]
    if player:   # $F934 = $FF: the player unit attacks (the first battle runs the enemy side)
        a += ["--hold16", "1300-%d:F934=255" % frames]
    if floor is not None:
        a += ["--poke16", "726:F925=%d" % floor]
    r = subprocess.run(a, capture_output=True, text=True, timeout=900)
    seen = {}
    for m in re.finditer(r"^lz frame (\d+) src \w+ (tilemap_\d+)$", r.stderr, re.M):
        if hold is None or int(m.group(1)) >= 1300:
            seen.setdefault(m.group(2), int(m.group(1)))
    return seen


# 1. battle screen layout and floor
base = blocks(900, "ogre.state")   # the battle starts at frame 727; the first effect (ICECLOUD) is read at 956
check("tilemap_021" in base and "tilemap_019" in base, "first battle reads tilemap_021 (layout) and tilemap_019 (floor): %s" % sorted(base))
check(base.get("tilemap_021", 10**9) < 1000 and not any(b in base for b in ("tilemap_073", "tilemap_029")), "the layout is read at the battle start, before any effect")

# 2. effect animations
EFFECTS = [(102, "ICECLOUD", "tilemap_073"), (160, "HEALING", "tilemap_029"), (44, "NITEMARE", "tilemap_051"), (40, "BOLT", "tilemap_027"),
           (32, "FIREBALL", "tilemap_068"), (109, "METEOR", "tilemap_031")]
got = {}
for code, name, blk in EFFECTS:
    got[code] = set(blocks(2000, "ogre.state", hold=code))
    check(blk in got[code], "attack %d %s reads %s (effect blocks read: %s)" % (code, name, blk, sorted(got[code])))
for code, name, blk in EFFECTS:
    others = {b for c, _, b in EFFECTS if c != code}
    check(not (got[code] & others), "attack %d %s does not read the block of another attack" % (code, name))

# 2b. effect blocks that only the player side reaches (OGRE-131; tools/tilemap_callers.py finds them in the ROM: the effect kind of the
#     attack with $F934 = $FF, where the first battle runs the enemy side, so the traces before saw 033 / 034 / 040 / 049 / 059 / 062)
PLAYER = [(33, "tilemap_032"), (176, "tilemap_032"), (97, "tilemap_035"), (37, "tilemap_041"), (172, "tilemap_048"), (164, "tilemap_058"),
          (113, "tilemap_063")]
for code, blk in PLAYER:
    g = set(blocks(2000, "ogre.state", hold=code, player=True))
    check(blk in g, "attack %d on the player side reads %s (effect blocks read: %s)" % (code, blk, sorted(g)))

# 3. cold boot: fortune teller, tarot questions, world-map scroll
script = os.path.join(tmp, "boot.script")
with open(script, "w") as f:
    f.write("1200 1210 START\n")
    for fr in range(1240, 7400, 30):
        f.write("%d %d A\n" % (fr, fr + 3))
boot = blocks(7400, script=script)
check(all(b in boot for b in ("tilemap_025", "tilemap_020", "tilemap_024")), "cold boot reads tilemap_025, tilemap_020, tilemap_024: %s" % boot)
check(boot.get("tilemap_025", 0) < boot.get("tilemap_020", 0) < boot.get("tilemap_024", 0), "in the order fortune teller, tarot questions, world map")
check("tilemap_021" not in boot and "tilemap_019" not in boot, "the boot to the world map does not read the battle blocks")

# 4. the battle floor is chosen by $F925 (04:88FD, pointer table 04:9036): poked before the battle starts (frame 727), floor N reads
#    tilemap_00N and not the floor of the original battle; a value of 20 and up reads the other screen layout tilemap_026 (04:8727)
for fl in (0, 5, 18):
    got = blocks(900, "ogre.state", floor=fl)
    name = "tilemap_%03d" % fl
    check(name in got and "tilemap_019" not in got and "tilemap_021" in got, "$F925 = %d: the battle floor is %s: %s" % (fl, name, sorted(got)))
got = blocks(900, "ogre.state", floor=20)
check("tilemap_026" in got and "tilemap_021" not in got, "$F925 = 20: the battle layout is tilemap_026, not tilemap_021: %s" % sorted(got))

# 5. the title left idle: the attract demo (05:AD12 returns 2 after about 14000 idle frames; 00:808E calls 06:BD97) shows 28 pages through
#    01:F263; the record of page 27 in 01:F0F9 has the flag 0, so 01:F2E2 loads tilemap_023 there (frame 24302), on no other page
idle = blocks(24500)
check("tilemap_023" in idle and idle["tilemap_023"] > 24000, "the title left idle reads tilemap_023 on the last attract page: %s" % idle.get("tilemap_023"))
check("tilemap_021" not in idle and "tilemap_019" not in idle, "the idle title does not read the battle blocks")

# 6. the trace is off in a normal run and does not change the run
def hashes(*extra):
    r = subprocess.run([exe, "--data", inst, "--user", os.path.join(tmp, "uh"), "--no-sram", "--no-mods", "--headless", "900", "--load-state",
                        os.path.join(sdir, "ogre.state"), "--auto-dismiss", "--hash"] + list(extra), capture_output=True, text=True, timeout=900)
    return r.stdout + r.stderr


plain, traced = hashes(), hashes("--trace-lz")
check("lz frame" not in plain and "lz frame" in traced, "no trace lines without --trace-lz")
check([l for l in plain.splitlines() if "pc=" in l] == [l for l in traced.splitlines() if "pc=" in l], "the per-frame hashes are the same with and without --trace-lz")
sys.exit(1 if fail else 0)
