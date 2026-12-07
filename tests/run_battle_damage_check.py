#!/usr/bin/env python3
"""The damage line, $F8B5 and $F926 (OGRE-138, docs/BATTLE.md 4) and the attack codes 0xA0 and up (OGRE-140, docs/BATTLE.md 4.2). Usage: run_battle_damage_check.py <exe> <install-dir> <ogre.state> <rom> <tools-dir>

Needs a real install, the user's ogre.state (stage 0 map, just before the first battle) and the ROM (table reads for the predictor;
nothing is copied). Plays three different battles headless with --trace-damage: the unchanged first battle, and two with another
clock byte ($1571, the daylight $F926), alignment ($0C1A, $F8B5), terrain and stance written into WRAM before the battle starts
(frame 600; the battle starts at about 920). For every hit tools/battle_damage.py predicts the attacker base and the damage of each
target from the traced inputs, and the daylight from the clock. All must match, with a physical (code bit 5 clear, power $F879) and
a magic (bit 5 set, power $F8A1) attack in the run, and the three battles must show different daylight / alignment terms so the test
cannot pass on a fixed value.

Then nine more battles with attack codes 0xA0 and up: a mod makes unit 1 (class 126, player) and / or unit 100 (class 127, enemy Wizard) use one
or two codes (attack_front = attack_back, in 03:F571 / 03:F5D6), 12 codes in all (0xA0, 0xA2, 0xA3, 0xA4, 0xA9..0xB0).
Every hit of the run is predicted (damage, the heal of 0xA0 / 0xA2, the base of 0xAB..0xB0, the recoil of 0xAD and the drain of 0xAE) and each
code must show at least one hit.

Then status effects (OGRE-141, docs/BATTLE.md 11): battles with the codes 0xA1, 0xA6, 0xA7, 0xA8, 0xAA, and battles in which a Tarot card
is played from the battle command bar (A, A, A; the hand $0DBE is written before). The effect id $F937 of every hit line and every change
of the target flags $F982 must be predicted, and each named effect must set (or leave) the expected flag.
"""
import os, subprocess, sys, tempfile

exe, inst, state, rom, tools = sys.argv[1:6]
fail = 0
tmp = tempfile.mkdtemp(prefix="ogre_damage_")
sys.path.insert(0, tools)
import battle_damage


def lines(err):
    return "\n".join(l for l in err.splitlines() if l.startswith(("dmgbase ", "dmghit ", "dmgheal ", "card ", "cardcode ", "status ")))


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
    text = lines(r.stderr)
    check("%s: run finished" % name, r.returncode == 0 and "dmghit " in text, r.stderr[-200:] if r.returncode else "")
    if "dmghit " not in text:
        continue
    nb, nh, bad, codes = battle_damage.check(battle_damage.Rom(rom).byte, text)
    kinds = {"magic" if c & 0x20 else "physical" for c in codes}
    check("%s: %d bases and %d hits match the predicted damage" % (name, nb, nh), not bad and nb >= 2 and nh >= 2, "; ".join(bad[:2]))
    check("%s: a physical and a magic attack" % name, kinds == {"physical", "magic"}, str(sorted(kinds)))
    terms.append({(d["day"], d.get("ali", d.get("tali"))) for _, d in battle_damage.parse(text)})
check("the battles differ in daylight and alignment", len(terms) == 3 and len({frozenset(t) for t in terms}) == 3)

HDR = "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tattack_front\tattack_back\tfront_count\tback_count"
# (player code, enemy code) per battle, None = unchanged; every code must hit at least once. A lone code per battle where two together
# change the course of the battle too much (0xA4 kills, 0xA9 and 0xAA only hit as an enemy code).
SPECIAL = [(0xA4, None), (None, 0xA9), (0xA2, None), (None, 0xAA), (0xA3, None), (0xAB, None), (0xAD, 0xAC), (0xAE, 0xAF), (0xB0, 0xA0)]


def modded(pc, ec, extra=()):
    """One battle with attack code pc for unit 1 (player) and / or ec for unit 100 (enemy); -> the finished process."""
    root = tempfile.mkdtemp(prefix="m%02X%02X_" % (pc or 0, ec or 0), dir=tmp)
    os.makedirs(os.path.join(root, "mods", "m"))
    os.symlink(os.path.join(inst, "data"), os.path.join(root, "data"))
    open(os.path.join(root, "mods", "m", "mod.ini"), "w").write("[mod]\nname = m\npriority = 10\n[table]\nfile = classes.tsv\nschema = classes\n")
    rows, pokes = "", []
    if pc is not None:
        rows += "126\tZOLA\t321\t111\t112\t113\t114\t115\t116\t1\t%d\t%d\t9\t9\n" % (pc, pc)
        pokes += ["--poke16", "1:7BA=%d" % (0x4E + (126 << 8)), "--poke16", "1:85A=%d" % (0x4E + (1 << 8))]
    if ec is not None:
        eid = 127 if pc is not None else 126     # new class ids run on from 126
        rows += "%d\tZORA\t321\t111\t112\t113\t114\t115\t116\t19\t%d\t%d\t9\t9\n" % (eid, ec, ec)
        pokes += ["--poke16", "1:%X=%d" % (0x7BA + 100, eid)]
    open(os.path.join(root, "mods", "m", "classes.tsv"), "w").write(HDR + "\n" + rows)
    return subprocess.run([exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", "4500", "--interp", "--load-state", state,
                           "--auto-dismiss", "--trace-damage"] + pokes + list(extra), capture_output=True, text=True, timeout=900)


for pc, ec in SPECIAL:
    r = modded(pc, ec)
    text = lines(r.stderr)
    want = {c for c in (pc, ec) if c is not None}
    name = "codes " + " and ".join("0x%02X" % c for c in sorted(want))
    check("%s: run finished" % name, r.returncode == 0 and "dmg" in text, r.stderr[-200:] if r.returncode else "")
    nb, nh, bad, codes = battle_damage.check(battle_damage.Rom(rom).byte, text)
    check("%s: %d bases and %d hits match the predicted damage" % (name, nb, nh), not bad and nh >= 2, "; ".join(bad[:2]))
    check("%s: each code hits" % name, want <= codes, str(sorted(codes)))


def status(name, r, want):
    """want: (card flag, card id or attack code, $F982 bits that change) tuples the run must show."""
    text = lines(r.stderr)
    table = battle_damage.Rom(rom).byte
    ns, nh, bad, seen = battle_damage.check_status(table, text)
    bad += battle_damage.check(table, text)[2]
    check("%s: %d status changes, effect id of %d hits match" % (name, ns, nh), r.returncode == 0 and ns and not bad, "; ".join(bad[:2]))
    check("%s: expected flags" % name, set(want) <= seen, str(sorted(seen)))


status("codes 0xA1 and 0xA6", modded(0xA1, 0xA6), [(0, 0xA1, 0x04), (0, 0xA6, 0x10)])
status("code 0xA8", modded(0xA8, None), [(0, 0xA8, 0x10)])
status("code 0xAA", modded(None, 0xAA), [(0, 0xAA, 0x20)])
# 0xA7 only takes a target class below 0x4E: enemy stance 1 (highest HP) picks a fighter, and a high magic power helps the roll
status("code 0xA7", modded(None, 0xA7, ["--hold16", "900-4500:F8AB=500", "--hold16", "900-4500:F91A=1"]), [(0, 0xA7, 0x08)])

# card: (id, extra input, expected flag change). The enemy becomes a fighter (1:81E), cards do not touch the original leader.
CARDS = [(1, [], 0), (2, [], 0), (3, ["--poke16", "1200:F982=64"], 0x40), (4, [], 0x10), (5, [], 0), (5, ["--hold16", "800-1300:F490=255"], 0x08),
         (12, [], 0), (13, ["--poke16", "1200:F982=2064"], 0x10), (20, [], 0)]
script = os.path.join(tmp, "card.scr")
open(script, "w").write("".join("%d %d A\n" % (t, t + 3) for t in (850, 960, 1100, 1160)))
for card, extra, bits in CARDS:
    r = subprocess.run([exe, "--data", inst, "--user", os.path.join(tmp, "u"), "--no-sram", "--no-mods", "--headless", "2000", "--interp",
                        "--load-state", state, "--auto-dismiss", "--trace-damage", "--script", script, "--poke16", "800:DBE=%d" % (card * 0x101),
                        "--poke16", "1:81E=1"] + extra, capture_output=True, text=True, timeout=900)
    status("card %d%s" % (card, " (lucky)" if card == 5 and extra else ""), r, [(1, card, bits)])
sys.exit(1 if fail else 0)
