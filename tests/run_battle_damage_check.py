#!/usr/bin/env python3
"""The damage line, $F8B5 and $F926 (OGRE-138, docs/BATTLE.md 4). Usage: run_battle_damage_check.py <exe> <install-dir> <ogre.state> <rom> <tools-dir>

Needs a real install, the user's ogre.state (stage 0 map, just before the first battle) and the ROM (table reads for the predictor;
nothing is copied). Plays three different battles headless with --trace-damage: the unchanged first battle, and two with another
clock byte ($1571, the daylight $F926), alignment ($0C1A, $F8B5), terrain and stance written into WRAM before the battle starts
(frame 600; the battle starts at about 920). For every hit tools/battle_damage.py predicts the attacker base and the damage of each
target from the traced inputs, and the daylight from the clock. All must match, with a physical (code bit 5 clear, power $F879) and
a magic (bit 5 set, power $F8A1) attack in the run, and the three battles must show different daylight / alignment terms so the test
cannot pass on a fixed value.
"""
import os, subprocess, sys, tempfile

exe, inst, state, rom, tools = sys.argv[1:6]
fail = 0
tmp = tempfile.mkdtemp(prefix="ogre_damage_")
sys.path.insert(0, tools)
import battle_damage


def check(name, ok, info=""):
    global fail
    print("%-62s %s %s" % (name, "ok" if ok else "FAIL", info))
    fail += not ok


BATTLES = [
    ("unchanged", []),
    ("clock 4, Lord alignment 10", ["--hold16", "600-5000:1571=4", "--hold16", "600-5000:0C1A=10"]),
    # the poke of $F925 is a word: 25607 = 7 + 100 * 256 also writes the daylight $F926 = 100 (the clock 12 gives 100 as well)
    ("clock 12, terrain 7 (daylight 100), stances 3", ["--hold16", "600-5000:1571=12", "--hold16", "600-5000:F925=25607", "--hold16", "600-5000:F901=3",
                                        "--hold16", "600-5000:F91A=3"]),
]
terms = []
for name, extra in BATTLES:
    r = subprocess.run([exe, "--data", inst, "--user", os.path.join(tmp, "u"), "--no-sram", "--headless", "3500", "--interp",
                        "--load-state", state, "--auto-dismiss", "--trace-damage"] + extra, capture_output=True, text=True, timeout=900)
    text = "\n".join(l for l in r.stderr.splitlines() if l.startswith(("dmgbase ", "dmghit ")))
    check("%s: run finished" % name, r.returncode == 0 and "dmghit " in text, r.stderr[-200:] if r.returncode else "")
    if "dmghit " not in text:
        continue
    nb, nh, skipped, bad, kinds = battle_damage.check(battle_damage.Rom(rom).byte, text)
    check("%s: %d bases and %d hits match the predicted damage" % (name, nb, nh), not bad and nb >= 2 and nh >= 2, "; ".join(bad[:2]))
    check("%s: a physical and a magic attack" % name, kinds == {"physical", "magic"}, str(sorted(kinds)))
    terms.append({(d["day"], d.get("ali", d.get("tali"))) for _, d in battle_damage.parse(text)})
check("the battles differ in daylight and alignment", len(terms) == 3 and len({frozenset(t) for t in terms}) == 3)
sys.exit(1 if fail else 0)
