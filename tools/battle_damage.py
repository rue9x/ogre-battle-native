#!/usr/bin/env python3
"""Predict the damage of each battle hit and compare it with a --trace-damage log (docs/BATTLE.md 4).

Usage: battle_damage.py ROM TRACE        TRACE = stderr of: ogre ... --interp --trace-damage
       battle_damage.py --selftest       (unit checks of the formula, no ROM)

Each `dmgbase` line (the attacker base, 03:C1D5) and `dmghit` line (one per target, 03:C06A..C27B) carries every input of the formula
(alignment `$F8B5`, daylight `$F926`, terrain, powers, the two rand(8) draws, the resistance byte); the daylight is also predicted from the clock; the prediction uses only those and
two ROM tables (terrain speed, `damage_base` words). The output has no ROM data. Attack codes below 0xA0 and 0xA3, 0xAA and above use the
generic line (03:BD42; 0xA3 x1.5); 0xA0 and 0xA2 heal (03:BDBE), 0xA4 deals 999 (03:BE9E), 0xA9 halves the HP (03:BE7F), docs/BATTLE.md 4.2.
The codes 0xA1, 0xA5..0xA8 do no HP change. `dmgheal` lines (03:C30E) carry dp $04 before the cap at max HP.

Status effects (docs/BATTLE.md 11): `card` lines give the effect id $F937 (the Tarot card of the hand), which every later `cardcode`,
`status` and hit line must show; `status` lines carry the target's $F982 before and after, predicted from the card or the attack code.
Of the card hits only the fixed damage of cards 1, 2 and 12 is predicted. Exit status 0 when every value matches.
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


def heal_amount(h):
    """03:BDBE..BE0D (codes 0xA0, 0xA2): ((alignment >> 1) + magic power - |alignment - daylight| / 4 + rand(8)) >> 2 of the attacker."""
    x = ((h["aali"] >> 1) + h["apow"] - (abs(h["aali"] - h["day"]) >> 2)) & M16
    return ((x + h["srnd"]) & M16) >> 2


def table_base(code, b):
    """03:BFC7..C014: the base dp $02 after the code table at 03:BFD3 ($14 = code - 0xAA, codes 0xAB..0xB0), from $F949."""
    if code == 0xAB:
        return (b << 1) & M16                 # 03:C00C: x2
    if code in (0xAC, 0xAF, 0xB0):
        return (b + ((b & 0xFF) * 30) // 100) & M16   # 03:BFDF: + 30% of the low byte
    if code == 0xAD:
        return (b & 0xFF00) | ((((b & 0xFF) >> 1) + (b & 0xFF)) & 0xFF)   # 03:C006: x1.5 in the low byte
    return b


def self_damage(h):
    """03:C3FD (state after the attack when $F93C bit 5 is set): code 0xAE heals the attacker by $F947, the others hit it for $F949 / 3 (03:C46F)."""
    return h["f947"] if h["code"] == 0xAE else h["f949"] // 3


def special_damage(rom, h):
    """The damage dp $04 of a hit by an attack code 0xA0 and up (03:BD54, 03:BD94 jump table 03:BD76); None when the code has no HP change."""
    c = h["code"]
    if h.get("self"):
        return self_damage(h)
    if c in (0xA0, 0xA2):
        return heal_amount(h)
    if c == 0xA4:
        return 0x3E7
    if c == 0xA9:
        return max(h["hp"] >> 1, 1)         # 03:BE8D..BE94: half of the target's HP, at least 1
    d = hit_damage(rom, h)
    return d + (d >> 1) if c == 0xA3 else d  # 03:C17F: x1.5, the generic line for 0xA3 and 0xAA and up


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


# the fixed damage word $04 of the card handlers 03:D250, 03:D25A and 03:D3ED (docs/BATTLE.md 11)
CARD_DAMAGE = {1: 50, 2: 999, 12: 999}
# attack code -> the $F982 bit its handler of the table 03:BD76 sets
CODE_STATUS = {0xA1: 0x04, 0xA6: 0x10, 0xA7: 0x08, 0xA8: 0x10, 0xAA: 0x20}


def status_after(s):
    """$F982 of the target after its handler, from a `status` line (card handlers 03:D1EC, attack code handlers 03:BD76)."""
    before = s["before"]
    if not s["card"]:
        return before | CODE_STATUS.get(s["code"], 0)
    card = s["effect"]
    if card == 3:
        return before & 0xBF                  # 03:D274: one more attack
    if card == 4:
        return before | 0x10                  # 03:D2B2
    if card == 5:
        return before | 0x08 if s["roll"] <= s["thr"] else before   # 03:D354
    if card == 13:
        return before & 0xC7                  # 03:D428: cure
    if card == 20 and not s["fail"]:
        return (before & 0x3F) | 0x80         # 03:D5B3: defeated
    return before


def check_status(rom, text):
    """-> (status lines checked, hit lines whose effect id was checked, mismatches, set of (card flag, effect or code, bits changed))."""
    effect = None
    ns = nh = 0
    bad, seen = [], set()
    for line in text.splitlines():
        m = re.match(r"^(card|cardcode|status|dmghit|dmgheal) frame (\d+) (.*)$", line)
        if not m:
            continue
        kind, frame = m.group(1), m.group(2)
        d = {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)\b", m.group(3))}
        if kind == "card":
            hand = bytes.fromhex(re.search(r"hand=([0-9A-F]+)", line).group(1))
            if hand[d["idx"]] != d["effect"]:
                bad.append("card frame %s: effect %d, hand has %d" % (frame, d["effect"], hand[d["idx"]]))
            effect = hand[d["idx"]]
            continue
        if effect is None:
            effect = d["effect"]              # no card played yet: $F937 keeps the value of the state
        if d["effect"] != effect:
            bad.append("%s frame %s: effect %d, predicted %d" % (kind, frame, d["effect"], effect))
        if kind == "cardcode":
            if d["code"] != rom(0x03CF27 + effect):
                bad.append("cardcode frame %s: card %d code %d, table %d" % (frame, effect, d["code"], rom(0x03CF27 + effect)))
        elif kind == "status":
            ns += 1
            want = status_after(d)
            # damage inside the same handler can defeat the target (03:C2A8 keeps the low six bits)
            if d["after"] != want and not (d["after"] & 0x80 and d["after"] == (want & 0x3F) | 0x80):
                bad.append("status frame %s: predicted %d, observed %d (%s)" % (frame, want, d["after"], d))
            seen.add((d["card"], effect if d["card"] else d["code"], d["before"] ^ d["after"]))
        else:
            nh += 1
            if d["card"] and effect in CARD_DAMAGE and d["dmg"] != CARD_DAMAGE[effect]:
                bad.append("%s frame %s: card %d damage predicted %d, observed %d" % (kind, frame, effect, CARD_DAMAGE[effect], d["dmg"]))
    return ns, nh, bad, seen


LINE = re.compile(r"^(dmgbase|dmghit|dmgheal) frame \d+ (.*)$")


def parse(text):
    out = []
    for l in text.splitlines():
        m = LINE.match(l)
        if m:
            d = {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", m.group(2))}
            out.append((m.group(1), d))
    return out


def check(rom, text):
    """-> (bases checked, hits checked, mismatches, set of the attack codes of the hits)."""
    nb = nh = 0
    bad, codes = [], set()
    for kind, d in parse(text):
        if kind == "dmgbase":
            want = base_damage(rom, d)
            nb += 1
            got = d["base"]
        elif d.get("card"):
            continue                          # a card handler's own damage, not this formula (check_status)
        else:
            want = special_damage(rom, d)
            if "f949" in d and not d["self"] and d["code"] not in (0xA0, 0xA2, 0xA4, 0xA9) and d["base"] != table_base(d["code"], d["f949"]):
                bad.append("dmghit code %d att %d: base predicted %d, observed %d" % (d["code"], d["att"], table_base(d["code"], d["f949"]), d["base"]))
            nh += 1
            got = d["dmg"]
            codes.add(d["code"])
        if "clock" in d and daylight(d["clock"], d["off"], d["scripted"]) != d["day"]:
            bad.append("%s code %d att %d: daylight %d, predicted %d" % (kind, d["code"], d["att"], d["day"], daylight(d["clock"], d["off"], d["scripted"])))
        if want != got:
            bad.append("%s code %d att %d: predicted %d, observed %d (%s)" % (kind, d["code"], d["att"], want, got, d))
    return nb, nh, bad, codes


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
    sp = dict(aali=60, apow=40, day=75, srnd=3, hp=11, code=0xA0)
    assert special_damage(rom, sp) == ((30 + 40 - 3 + 3) >> 2) and special_damage(rom, dict(sp, code=0xA4)) == 999 and special_damage(rom, dict(sp, code=0xA9)) == 5
    assert special_damage(rom, dict(sp, code=0xA9, hp=1)) == 1
    h = dict(h, base=44, code=0xA3)
    assert special_damage(rom, h) == 36 + 18
    st = dict(card=0, code=0xA6, effect=0, before=0x44, roll=0, thr=0, fail=0)
    assert status_after(st) == 0x54 and status_after(dict(st, code=0x10)) == 0x44
    assert status_after(dict(st, card=1, effect=13, before=0x78)) == 0x40 and status_after(dict(st, card=1, effect=5, roll=6, thr=5)) == 0x44
    log = "card frame 1 idx=1 effect=4 hand=0004\nstatus frame 2 card=1 effect=4 code=178 tgt=5 before=1 after=17 fail=0 roll=0 thr=0"
    assert check_status(rom, log)[:3] == (1, 0, []) and check_status(rom, log.replace("after=17", "after=1"))[2]
    print("selftest ok")


if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]:
        selftest()
        sys.exit(0)
    rom = Rom(sys.argv[1]).byte
    text = open(sys.argv[2]).read()
    nb, nh, bad, codes = check(rom, text)
    ns, ne, sbad, _ = check_status(rom, text)
    bad += sbad
    for b in bad:
        print(b)
    print("battle damage: %d bases, %d hits checked, %d mismatches; attack codes %s" % (nb, nh, len(bad), sorted(codes)))
    print("status effects: %d checked, effect id of %d hit lines" % (ns, ne))
    sys.exit(1 if bad or not (nh or ns) else 0)
