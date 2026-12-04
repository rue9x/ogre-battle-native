#!/usr/bin/env python3
"""Predict the damage of each battle hit and compare it with a --trace-damage log (docs/BATTLE.md 4).

Usage: battle_damage.py ROM TRACE        TRACE = stderr of: ogre ... --interp --trace-damage
       battle_damage.py --selftest       (unit checks of the formula, no ROM)

Each `dmgbase` line (the attacker base, 03:C1D5) and `dmghit` line (one per target, 03:C06A..C27B) carries every input of the formula
(alignment `$F8B5`, daylight `$F926`, terrain, powers, the two rand(8) draws, the resistance byte); the daylight is also predicted from the clock; the prediction uses only those and
two ROM tables (terrain speed, `damage_base` words). The output has no ROM data. Only attack codes below 0xA0 are predicted (the
generic line, 03:BD42); a hit of another code is counted and skipped. Exit status 0 when every predicted value matches.
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from battle_order import speed_nibble  # noqa: E402
from recomp import Rom  # noqa: E402

M16 = 0xFFFF


def s16(v):
    v &= M16
    return v - 0x10000 if v & 0x8000 else v


def daylight(clock, offset, scripted):
    """05:9261 -> $F926: 0..100 from the clock byte $1571 and the stage offset $15FD (signed byte); 0 in a scripted battle ($1667)."""
    if scripted:
        return 0
    total = (clock + offset) & 0xFF          # 05:926C, the signed compare at 05:9273 treats it as a signed byte
    if total >= 128 or total < 3:
        return 0
    if total < 6:
        return 25
    if total == 6:
        return 50
    if total < 10:
        return 75
    diff = (clock - offset) & 0xFF
    if diff < 15:
        return 100
    if diff < 18:
        return 75
    if diff == 18:
        return 50
    if diff < 22:
        return 25
    return 0


def align_term(ali, day):
    """|alignment - daylight| / 5 (03:C201, 03:C076)."""
    return abs(ali - day) // 5


def base_damage(rom, d):
    """03:C1D5: the attacker base $F949 from a `dmgbase` line."""
    b = rom(0x03C25D + 2 * d["mode"]) | rom(0x03C25E + 2 * d["mode"]) << 8
    b += d["pow"] >> 1
    b += 2 * speed_nibble(rom, d["acls"], d["terrain"])
    b -= align_term(d["ali"], d["day"])
    b += d["rnd"] + 1
    if d["flags"] & 4:
        b += 8
    return b & M16


def hit_damage(rom, h):
    """03:C016..C27B: the damage dp $04 of one target from a `dmghit` line (generic attack codes)."""
    x = (8 if h["tflags"] & 4 else 0) + (h["tpow"] >> 1)
    x += 2 * speed_nibble(rom, h["tcls"], h["terrain"])
    q = align_term(h["tali"], h["day"])
    borrow = (x & M16) < q
    x = (x - q) & M16
    if borrow:
        x = (x - 1) & M16          # 03:C09E decrements the word on a borrow
    x = (x + h["rnd"] + 3) & M16
    a = 0xFF if x >> 8 else x & 0xFF
    x = (a * h["res"]) // 100
    if h["mod"] & 0x40 and h["side"] == 0:
        x = x + (x * 30) // 100
        if x & 0x8000:
            x = 0x3E7
    if h["mod"] & 0x20 and h["side"] != 0:
        y = s16(x - (x * 30) // 100)
        x = y if y >= 0 else 1
    st = rom(0x03C1A2 + 2 * h["stance"]) | rom(0x03C1A3 + 2 * h["stance"]) << 8
    x = (x + st) & M16
    r = s16(h["base"] - x)
    return r if r > 0 else 1


LINE = re.compile(r"^(dmgbase|dmghit) frame \d+ (.*)$")


def parse(text):
    out = []
    for l in text.splitlines():
        m = LINE.match(l)
        if m:
            d = {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", m.group(2))}
            out.append((m.group(1), d))
    return out


def check(rom, text):
    """-> (bases checked, hits checked, hits skipped, mismatches, [(code, kind)] seen)."""
    nb = nh = skipped = 0
    bad, kinds = [], set()
    for kind, d in parse(text):
        if d["code"] >= 0xA0:
            skipped += kind == "dmghit"
            continue
        if kind == "dmgbase":
            want = base_damage(rom, d)
            nb += 1
            got = d["base"]
        else:
            want = hit_damage(rom, d)
            nh += 1
            got = d["dmg"]
            kinds.add("magic" if d["code"] & 0x20 else "physical")
        if "clock" in d and daylight(d["clock"], d["off"], d["scripted"]) != d["day"]:
            bad.append("%s code %d att %d: daylight %d, predicted %d" % (kind, d["code"], d["att"], d["day"], daylight(d["clock"], d["off"], d["scripted"])))
        if want != got:
            bad.append("%s code %d att %d: predicted %d, observed %d (%s)" % (kind, d["code"], d["att"], want, got, d))
    return nb, nh, skipped, bad, kinds


def selftest():
    rom = lambda a: 0
    assert daylight(0, 0, 0) == 0 and daylight(4, 0, 0) == 25 and daylight(6, 0, 0) == 50 and daylight(8, 0, 0) == 75
    assert daylight(30, 0, 0) == 0 and daylight(12, 0, 0) == 100 and daylight(20, 0, 0) == 25 and daylight(255, 0, 0) == 0 and daylight(12, 0, 1) == 0
    assert align_term(42, 75) == 6 and align_term(100, 0) == 20
    d = dict(mode=0, pow=75, acls=0, terrain=0, ali=42, day=75, rnd=0, flags=0)
    assert base_damage(rom, d) == 37 - 6 + 1
    h = dict(tflags=0, tpow=50, tcls=0, terrain=0, tali=72, day=75, rnd=6, res=25, mod=0, side=0, stance=0, base=44)
    assert hit_damage(rom, h) == 44 - ((25 + 9) * 25) // 100
    h["base"] = 1
    assert hit_damage(rom, h) == 1
    print("selftest ok")


if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]:
        selftest()
        sys.exit(0)
    rom = Rom(sys.argv[1]).byte
    nb, nh, sk, bad, kinds = check(rom, open(sys.argv[2]).read())
    for b in bad:
        print(b)
    print("battle damage: %d bases, %d hits checked, %d hits skipped (code >= 0xA0), %d mismatches; kinds %s" % (nb, nh, sk, len(bad), sorted(kinds)))
    sys.exit(1 if bad or not nh else 0)
