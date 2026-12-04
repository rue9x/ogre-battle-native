#!/usr/bin/env python3
"""The target pick by stance, $F901 states 1 and 3 (OGRE-136, docs/BATTLE.md 10). Usage: run_target_stance_check.py <exe> <install-dir> <ogre.state>

Needs a real install and the user's ogre.state (stage 0 map, just before the first battle). Plays the first battle headless four
times with --trace-turns, each time with the enemy side's stance byte ($F901 + 25 = $F91A, written every frame from frame 600)
set to 0, 1, 2 and 3. The picker 03:8D9E logs the candidate list with each candidate's HP and the slot it chooses (03:8DA8). Checks,
for every enemy pick of the run:
  state 1: the candidate with the highest HP (the last one among equals)
  state 3: the candidate with the lowest HP (the first one among equals)
  state 2: the leader of the squad, slot 0
and that the picks of states 1 and 3 differ from each other, so the test cannot pass on a fixed choice.
"""
import os, re, subprocess, sys, tempfile

exe, inst, state = sys.argv[1:4]
fail = 0
tmp = tempfile.mkdtemp(prefix="ogre_stance_")


def check(name, ok, info=""):
    global fail
    print("%-62s %s %s" % (name, "ok" if ok else "FAIL", info))
    fail += not ok


def picks(stance):
    r = subprocess.run([exe, "--data", inst, "--user", os.path.join(tmp, "u"), "--no-sram", "--headless", "3000", "--interp",
                        "--load-state", state, "--auto-dismiss", "--trace-turns", "--hold16", "600-5000:F91A=%d" % stance],
                       capture_output=True, text=True, timeout=900)
    out, cand = [], None
    for l in r.stderr.splitlines():
        m = re.match(r"target frame \d+ att=(\w+) mode=(\w+) cand=(\S*)", l)
        if m:
            cand = (int(m.group(1), 16), int(m.group(2), 16), [tuple(int(x, 16) for x in c.split(":")) for c in m.group(3).split(",") if c])
            continue
        m = re.match(r"chosen frame \d+ slot=(\w+)", l)
        if m and cand:
            if cand[0] >= 5:   # slots 5.. are the enemy
                out.append((cand[1], cand[2], int(m.group(1), 16)))
            cand = None
    return out


def expect(stance, cand):
    best = cand[0]
    for c in cand[1:]:
        if stance == 1 and c[1] >= best[1]:
            best = c
        if stance == 3 and c[1] < best[1]:
            best = c
    return best[0]


chosen = {}
for stance in (1, 2, 3):
    p = picks(stance)
    check("stance %d: enemy picks seen, mode byte is %d" % (stance, stance), len(p) >= 4 and all(m == stance for m, _, _ in p), "%d picks" % len(p))
    if stance == 2:
        bad = [x for x in p if x[2] != 0]
        check("stance 2: every pick is the leader, slot 0", p and not bad, str(bad[:1]))
    else:
        bad = [x for x in p if x[2] != expect(stance, x[1])]
        check("stance %d: every pick is the %s HP" % (stance, "highest" if stance == 1 else "lowest"), p and not bad, str(bad[:1]))
    chosen[stance] = [x[2] for x in p]
check("stances 1 and 3 choose different targets", chosen[1] != chosen[3])
sys.exit(1 if fail else 0)
