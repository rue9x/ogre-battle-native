#!/usr/bin/env python3
"""Predict the battle attack order and compare it with a --trace-turns log (docs/BATTLE.md 9).

Usage: battle_order.py ROM TRACE        TRACE = stderr of: ogre ... --interp --trace-turns
       battle_order.py --selftest        (unit checks of the pool and key code, no ROM)

The prediction is made from the inputs of the round the log shows at the start of each round (the `round` line:
slot, unit, roster id, class, flags, base key $F8C9, luck, terrain, random pool), never from the observed order.
The ROM is read for two tables only (the terrain speed nibble and an enemy's luck); the output has no ROM data.
Exit status 0 when every pick of every round matches, 1 otherwise. Prints one summary line, plus one line per mismatch.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from recomp import Rom  # noqa: E402

POOL_WORDS = 55          # $11C8..$1235, words; the index $11C6 counts bytes
POOL_FROM = 24           # words 0..23 get w - w[k + 31]; words 24..54 get w - w[k - 24]


def pool_refill(p):
    """00:8470: lagged subtraction of the 55-word pool, modulo $4000 (a negative result gets +$4000)."""
    for k in range(POOL_WORDS):
        w = (p[k] - p[k + 31 if k < POOL_FROM else k - 24]) & 0xFFFF
        p[k] = (w + 0x4000) & 0xFFFF if w & 0x8000 else w


def rand7(pool, idx):
    """00:8510 as called with A = 7 (03:E569): the pool index moves on by 2 first, a full pool is refilled first
    and the index restarts at 0. Returns (value 0..6, new index)."""
    idx += 2
    if idx >= 2 * POOL_WORDS:
        pool_refill(pool)
        idx = 0
    return ((pool[idx // 2] & 0xFF) * 7) >> 8, idx


def speed_nibble(rom, cls, terrain):
    """03:BCD9: nibble `terrain` of the row `01:E194[class] * 10` of the table at 03:F8FF (the terrain speed table)."""
    b = rom(0x03F8FF + rom(0x01E194 + cls) * 10 + (terrain >> 1))
    return (b >> 4 if terrain & 1 else b) & 15


SQUAD_CUTS = (0, 10, 20, 30, 40, 50, 60, 0x7FFF)   # 03:84CC, compared with the unsigned A
SQUAD_STEPS = (-3, -2, -1, 0, 1, 2, 3, 4)          # 03:84DC


def squad_step(diff, dist):
    """03:84AE: the change of a squad member's agility base. diff = leader agility - member agility, dist = |03:F63B[leader class]
    - 03:F63B[member class]|. A = diff - dist + 30; A < 0 gives -3, else the first cut that A is below gives the step."""
    a = diff - dist + 30
    if a < 0:
        return SQUAD_STEPS[0]
    return next(SQUAD_STEPS[k] for k in range(1, 8) if a < SQUAD_CUTS[k])


def squad_bases(rom, slots, leaders):
    """The sort key base $F8C9 of every slot from the rule at 03:83DB..84AB (docs/BATTLE.md 9): the unit's agility `$F2EC[roster]`,
    and for each member of a squad (every slot of the leader's side except the leader) plus `squad_step` against the squad leader,
    clamped at 0 (03:84A2). `leaders` = roster ids of the player and the enemy squad leader ($F94B, $F94C)."""
    bases = [sl[6] for sl in slots]
    for enemy, leader in enumerate(leaders):
        lead = next((i for i, sl in enumerate(slots) if sl[1] == leader and (sl[0] >= 0x7D) == bool(enemy)), None)
        if lead is None:
            continue
        for i, sl in enumerate(slots):
            if i == lead or (sl[0] >= 0x7D) != bool(enemy):
                continue
            dist = abs(rom(0x03F63B + slots[lead][2]) - rom(0x03F63B + sl[2]))
            bases[i] = max(0, sl[6] + squad_step(slots[lead][6] - sl[6], dist))
    return bases


def round_order(rom, n, terrain, idx, pool, slots, bases=None):
    """Predicted pick order of one round: the slots (0..n-1) sorted by key, highest first, equal keys in slot order
    (03:8712..8825). `slots` = list of (unit, roster, class, flags, observed base, luck, agility); `bases` = the key bases
    (`squad_bases`; default: the observed $F8C9). Returns (order, keys)."""
    pool = list(pool)
    keys = []
    for s in range(n):
        unit, _roster, cls, flags, base, luck = slots[s][:6]
        if bases:
            base = bases[s]
        if flags & 0xF0:                      # a unit that cannot act: key 0, no random draw
            keys.append(0)
            continue
        if unit >= 0x7D:                      # enemy: the luck comes from the class table 03:F490
            luck = rom(0x03F490 + cls)
        r, idx = rand7(pool, idx)
        keys.append(base + (luck >> 1) + (r + 3) * speed_nibble(rom, cls, terrain))
    return sorted(range(n), key=lambda s: -keys[s]), keys


def parse(text):
    """Rounds of a trace: each is {n, terrain, rnd, pool, slots, turns: [(prev, idx, flags)]}."""
    rounds = []
    for line in text.splitlines():
        if line.startswith("round "):
            f = dict(re.findall(r"(\w+)=(\S+)", line))
            slots = [tuple(int(x, 16) for x in sl.split(":")) for sl in f["slots"].split(",")]
            rounds.append({"leaders": [int(x, 16) for x in f["squads"].split(":")][1::2], "n": int(f["n"]), "terrain": int(f["terrain"], 16), "rnd": int(f["rnd"], 16),
                           "pool": [int(f["pool"][i:i + 4], 16) for i in range(0, len(f["pool"]), 4)],
                           "slots": slots, "turns": []})
        elif line.startswith("turn ") and rounds:
            f = dict(re.findall(r"(\w+)=(\S+)", line))
            rounds[-1]["turns"].append((int(f["prev"], 16), int(f["idx"], 16), bytes.fromhex(f["flags"])))
    return rounds


def check(rom, text, base="rule"):
    """base: "rule" = the squad rule, "agility" = the bare $F2EC with no squad step (shows what the rule changes). Returns (attacks checked, rounds, [mismatch strings], observed order per round)."""
    rounds = parse(text)
    bad, seen, observed = [], 0, []
    # The pick that ends round i is logged as `prev` by the first turn line of the next round (or the last line).
    prevs = [t[0] for r in rounds for t in r["turns"]]
    for i, r in enumerate(rounds):
        if not r["turns"]:
            continue
        bases = squad_bases(rom, r["slots"], r["leaders"]) if base == "rule" else [sl[6] for sl in r["slots"]]
        if base == "rule":                           # the rule must give the base the game holds, for every slot that can act
            for s in range(r["n"]):
                if not r["slots"][s][3] & 0xF0 and bases[s] != r["slots"][s][4]:
                    bad.append("round %d slot %d: rule base %04X, observed $F8C9 %04X" % (i, s, bases[s], r["slots"][s][4]))
        order, keys = round_order(rom, r["n"], r["terrain"], r["rnd"], r["pool"], r["slots"], bases)
        picks = []                            # observed attackers of this round
        for j, (prev, idx, flags) in enumerate(r["turns"]):
            # the attacker chosen by this call is `prev` of the next turn line, wherever that line is
            nxt = r["turns"][j + 1][0] if j + 1 < len(r["turns"]) else (rounds[i + 1]["turns"][0][0] if i + 1 < len(rounds) and rounds[i + 1]["turns"] else None)
            want = next((order[k] for k in range(idx, len(order)) if not flags[order[k]] & 0xF0), None)
            if want is None:                  # list used up: this call ends the round, nothing is picked
                continue
            if nxt is None:
                continue
            picks.append(nxt)
            seen += 1
            if nxt != want:
                bad.append("round %d pick %d: predicted slot %d, observed %d (order %s keys %s)" % (i, j, want, nxt, order, keys))
        observed.append(picks)
    return seen, len(rounds), bad, observed


def selftest():
    rom = lambda a: 0
    q = [i for i in range(POOL_WORDS)]
    pool_refill(q)
    assert q[0] == 0x4000 - 31 and all(0 <= w < 0x8000 for w in q)
    pool = [0x0000, 0x00FF] + [0] * 53
    assert rand7(pool, 0) == (6, 2)
    # slot 1 has the higher key; equal keys keep slot order; a flagged slot sorts last
    slots = [(0, 0, 0, 0, 10, 0, 0), (1, 1, 0, 0, 20, 0, 0), (2, 2, 0, 0x40, 99, 0, 0), (3, 3, 0, 0, 10, 0, 0)]
    order, _ = round_order(rom, 4, 0, 0x6C, [0] * POOL_WORDS, slots)
    assert order == [1, 0, 3, 2], order
    # the squad step: A = diff - dist + 30; the first cut above A picks the step; negative A is -3
    assert [squad_step(d, 0) for d in (-31, -30, -21, -20, -10, 0, 10, 20, 29, 30, 99)] == [-3, -2, -2, -1, 0, 1, 2, 3, 3, 4, 4]
    assert squad_step(10, 3) == 1 and squad_step(8, 3) == 1 and squad_step(10, 123) == -3
    t = {0x03F63B + 0x50: 53, 0x03F63B + 1: 50}
    sl = [(0, 0, 0x50, 0, 0, 0, 59), (1, 2, 1, 0, 0, 0, 49), (0x7D, 9, 1, 0, 0, 0, 5), (0x7E, 8, 1, 0, 0, 0, 90)]
    assert squad_bases(lambda a: t.get(a, 0), sl, [0, 9]) == [59, 50, 5, 87]
    print("selftest ok")


if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]:
        selftest()
        sys.exit(0)
    rom = Rom(sys.argv[1]).byte
    seen, nr, bad, obs = check(rom, open(sys.argv[2]).read())
    for b in bad:
        print(b)
    print("battle order: %d rounds, %d attacks checked, %d mismatches; observed %s" % (nr, seen, len(bad), obs))
    sys.exit(1 if bad or not seen else 0)
