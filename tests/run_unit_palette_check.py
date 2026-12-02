#!/usr/bin/env python3
"""OBJ palette slot of each battle unit and the colours it gets (OGRE-103). Usage: run_unit_palette_check.py <ogre-exe> <install-dir> <state-dir>

Needs a real install and the user's save state ogre.state in <state-dir> (not in the repo), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. Runs the first battle of ogre.state headless, dumps WRAM and the PPU on the battle
screen, and checks the rule of docs/GRAPHICS.md 3.13 with the tables of the install. Three battles (OGRE-106): the first battle as it is, the same
with a second enemy class and a two-slot unit poked in, and one where every player unit is two-slot (counter runs past slot 7):

 1. slot: the units of the battle list ($F977 order, unit id $F98C, record $0E81) get a slot 0..7 kept as palette bits of the
    attribute byte $0399 + list index. Player units count up from 0 (a unit with bit 6 of $08FA takes two numbers); the first
    enemy gets 5, an enemy of another class than the first enemy gets 6.
 2. colours: CGRAM row 8 + slot (colours 1..15) is class_palette of the unit's palette class (class_remap rule for classes over
    101, Lord variant by $F620 for the leader): colour 1 = $0842, 2..6 = ramp_a, 7..11 = ramp_b, 12..14 = set, 15 = $7FFF.
"""
import os, subprocess, sys, tempfile

exe, inst, sdir = sys.argv[1:4]
tabs = os.path.join(inst, "data", "base", "tables")
fail = 0


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def table(name):
    rows = [l.rstrip("\n").split("\t") for l in open(os.path.join(tabs, name + ".tsv"))]
    return {int(r[0]): r[1:] for r in rows[1:]}


def bgr(h):   # "#RRGGBB" -> BGR555
    r, g, b = (int(h[i:i + 2], 16) >> 3 for i in (1, 3, 5))
    return r | g << 5 | b << 10


ramps = {k: [bgr(c) for c in v] for k, v in table("pal_unit_ramps").items()}
sets = {k: [bgr(c) for c in v] for k, v in table("pal_unit_sets").items()}
cpal = {k: [int(x) for x in v] for k, v in table("class_palette").items()}
remap = {int(v[0]): int(v[1]) for v in table("class_remap").values()}

def poke(f, a, v):
    return ["--poke16", "%d:%X=%d" % (f, a, v)]


def battle(name, pokes, nunits, want_slots):
    """Run one battle, check slot bits and CGRAM rows of every unit in the list."""
    print("--", name)
    tmp = tempfile.mkdtemp()
    dump, ppu = os.path.join(tmp, "w.bin"), os.path.join(tmp, "p.ppu")
    subprocess.run([exe, "--data", inst, "--user", os.path.join(tmp, "user"), "--no-sram", "--headless", "2500", "--load-state",
                    os.path.join(sdir, "ogre.state"), "--auto-dismiss", "--dump-wram", dump, "--dump-ppu", "2490:" + ppu] + pokes,
                   capture_output=True, text=True, timeout=600)
    w, p = open(dump, "rb").read(), open(ppu, "rb").read()
    cg = [p[0x10000 + 2 * i] | p[0x10001 + 2 * i] << 8 for i in range(256)]

    units = []
    for i in range(16):
        if w[0xF977 + i] == 0xFF:
            break
        u = w[0xF98C + i]
        rec = w[0x0E81 + u]
        units.append((i, u, rec, w[0x7BA + rec], w[0x85A + rec]))
    check(len(units) == nunits, "battle list has %d units (expected %d)" % (len(units), nunits))

    cnt, first_enemy, uslot = 0, None, []
    for i, u, rec, base, eff in units:
        if u < 0x7D:
            slot = cnt & 7
            cnt += 2 if w[0x8FA + rec] & 0x40 else 1
        else:
            if first_enemy is None:
                first_enemy, slot = eff, 5
            else:
                slot = 5 if eff == first_enemy else 6
        attr = w[0x399 + i]
        check((attr >> 1) & 7 == slot, "unit %d (id %d, record %d, class %d/%d, flags $%02X): slot %d, attribute $%02X" %
              (i, u, rec, base, eff, w[0x8FA + rec], slot, attr))
        uslot.append(slot)
    check(uslot == want_slots, "slots %s (expected %s)" % (uslot, want_slots))

    # colours: units sharing a slot share the row, the last one of the list is the last DMA to it
    last = {}
    for (i, u, rec, base, eff), slot in zip(units, uslot):
        cls = eff
        if base >= 0x66 and remap.get(base) == eff:
            cls = base
        elif rec == 0 and 0x4E <= cls < 0x52:
            cls = 0x4E + (w[0xF620] & 1)
        last[slot] = (i, cls)
    rows = {}
    for slot, (i, cls) in sorted(last.items()):
        ra, rb, st, _ = cpal[cls]
        exp = [0x0842] + ramps[ra + 1][:5] + ramps[rb + 1][:5] + sets[st + 1][:3] + [0x7FFF]
        got = cg[(8 + slot) * 16 + 1:(8 + slot) * 16 + 16]
        rows[slot] = got
        check(got == exp, "slot %d (last unit %d) class %d: CGRAM row %d colours 1..15 %s (ramps %d/%d set %d)" %
              (slot, i, cls, 8 + slot, "match" if got == exp else "%s != %s" % (got, exp), ra, rb, st))
    return rows


rows = battle("first battle", [], 6, [0, 1, 2, 3, 4, 5])
check(len({tuple(v) for v in rows.values()}) >= 3, "at least three different palettes in the first battle")

# Frame 660 is just before the game sorts the list ($F977) and 03:DEFB sets the attributes (frame 664). Add the enemy unit 126
# (record 101, class 24, a second enemy class; the game lists a unit 127 after it, which has the record of
# the Lord, class 79, and so is a third check of slot 6) and make the player unit of record 4 two-slot (bit 6 of $08FA).
add = poke(660, 0xF977 + 6, 0xFF06) + poke(660, 0xF98C + 6, 126) + poke(660, 0xE81 + 126, 101) + poke(660, 0x7BA + 101, 24) \
    + poke(660, 0x85A + 101, 24) + poke(660, 0x8FA + 4, 0x40)
rows = battle("second enemy class, two-slot unit", add, 8, [0, 1, 2, 4, 5, 5, 6, 6])
check(rows[6] != rows[5], "slot 6 (second enemy class) has its own colours")

# every player unit two-slot: the counter goes 0 2 4 6 8, the fifth unit gets 8 & 7 = 0 (shares row 8 with the Lord)
many = [a for r in range(5) for a in poke(660, 0x8FA + r, 0xC0 if r == 0 else 0x40)]
battle("all player units two-slot", many, 6, [0, 2, 4, 6, 0, 5])
sys.exit(1 if fail else 0)
