#!/usr/bin/env python3
"""The battle turn scheduler (OGRE-134, docs/BATTLE.md 9). Usage: run_turn_order_check.py <exe> <install-dir> <ogre.state> <rom> <tools-dir>

Needs a real install, the user's ogre.state (stage 0 map, just before the first battle) and the ROM (two table reads for the
predictor; nothing is copied). Plays three different battles headless with --trace-turns: the unchanged first battle, and two with
other unit agility / luck / terrain written into WRAM before the battle starts (frame 600; the battle starts at about 920). For
each, tools/battle_order.py predicts every pick from the inputs of the round start and must match the observed attacker, in every
round. The three observed orders must differ, so the test cannot pass on a fixed order.
"""
import os, subprocess, sys, tempfile

exe, inst, state, rom, tools = sys.argv[1:6]
fail = 0
tmp = tempfile.mkdtemp(prefix="ogre_turns_")
sys.path.insert(0, tools)
import battle_order


def check(name, ok, info=""):
    global fail
    print("%-62s %s %s" % (name, "ok" if ok else "FAIL", info))
    fail += not ok


BATTLES = [
    ("unchanged", []),
    ("agi 90/10/200, luck 1", ["--hold16", "600-5000:F2EE=90", "--hold16", "600-5000:F2F0=10", "--hold16", "600-5000:F492=1",
                               "--hold16", "600-5000:F2F2=200"]),
    ("terrain 7, agi 250/20", ["--hold16", "600-5000:F925=7", "--hold16", "600-5000:F2EE=20", "--hold16", "600-5000:F2EC=250"]),
    # the squad rule (docs/BATTLE.md 9): the fighters' agility 23 / 54 / 80 / 96 against the Lord's ($F2EC = 59) gets the steps
    # +4, +3, -3 and -3; with the bare agility two slots (3 and 5) would attack in the other order
    ("squad steps +4/+3/-3/-3", ["--hold16", "600-5000:F2ED=23", "--hold16", "600-5000:F2EE=54", "--hold16", "600-5000:F2EF=80",
                                 "--hold16", "600-5000:F2F0=96"]),
]
orders = []
for name, extra in BATTLES:
    r = subprocess.run([exe, "--data", inst, "--user", os.path.join(tmp, "u"), "--no-sram", "--headless", "5000", "--interp",
                        "--load-state", state, "--auto-dismiss", "--trace-turns"] + extra, capture_output=True, text=True, timeout=900)
    text = "\n".join(l for l in r.stderr.splitlines() if l.startswith(("round ", "turn ")))
    check("%s: run finished" % name, r.returncode == 0 and "turn " in text, r.stderr[-200:] if r.returncode else "")
    if "turn " not in text:
        continue
    open(os.path.join(tmp, "trace.txt"), "w").write(text)
    seen, nrounds, bad, observed = battle_order.check(battle_order.Rom(rom).byte, text)
    check("%s: %d rounds, %d attacks match the predicted order" % (name, nrounds, seen), not bad and nrounds >= (1 if name.startswith("squad") else 2) and seen >= (4 if name.startswith("squad") else 8),
          "; ".join(bad[:2]))
    orders.append(observed)
    if name.startswith("squad"):          # the rule changes the order: without the squad step the same battle is predicted wrongly
        check("%s: the bare agility (no squad step) predicts a wrong order" % name,
              bool(battle_order.check(battle_order.Rom(rom).byte, text, base="agility")[2]))
check("the battles have different attack orders", len(orders) == len(BATTLES) and len({str(o) for o in orders}) == len(BATTLES))
sys.exit(1 if fail else 0)
