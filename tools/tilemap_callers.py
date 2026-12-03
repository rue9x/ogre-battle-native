#!/usr/bin/env python3
"""Static scan: which ROM code can load each tilemap block (OGRE-131).

Usage: tilemap_callers.py ROM [--all] [--no-check]

Reads the user's ROM (never copied anywhere; prints addresses and codes only). For each block of src/res/tilemap.c that is a
master-table block (`master` column >= 0) it lists every way the original code can pick it:

 * master table 00:FB50 (325 x 3-byte pointers): code that reads it is found by scanning for the immediates $FB50 (table base),
   $FC28 (master 72, effect graphics) and $FCDC (master 132, second effect block). Every site must be one of SITES below, so a
   new site (a new loader) makes the check fail and has to be read by hand.
 * sheet path (01:F2E7, 01:F5B8, 03:8974, 03:DFFE): master index = byte 01:E357[class], classes 0..101 (01:E3BD starts the attack
   names).
 * effect path (03:93B8..03:9457): attack code in `03:954B` -> kind `03:958F` (+1 when the attacker is the enemy and bit 7 of
   `01:E128` is set) -> record `03:95D2 + 7 * (kind & $7F)`: byte 4 selects master 72 + b, byte 6 (low 7 bits) master 132 + b.
   A kind can also be stored directly (`LDA #n` `STA $1CF2`, found by scan: 04:D8A0).
 * the 3-byte pointer itself, or its address as an immediate (`LDX/LDY/LDA #addr`) next to the bank immediate, anywhere in the ROM
   outside the master table.

Without --no-check the result of the 8 blocks that no traced screen reached (docs/GRAPHICS.md 3.12) is compared with EXPECT: the
script fails when a block of "no caller" gets one or a named caller disappears. Exit 0 = match.
"""
import os, re, sys

MASTER = 0x7B50          # file offset of 00:FB50
MASTER_N = 325

# Code sites that read the master table (opcode before the immediate: LDA/LDX/LDY #imm). Reviewed by hand (GRAPHICS.md 3.12).
SITES = {
    "01:F2FA": ("$FB50", "sheet 01:E357[class] * 3 (title / attract art, 01:F2E7)"),
    "01:F5D1": ("$FB50", "sheet 01:E357[class] * 3 (01:F5B8)"),
    "03:8974": ("$FB50", "sheet 01:E357[class] * 3 (battle slot sheet)"),
    "03:DFFE": ("$FB50", "sheet 01:E357[class] * 3 (03:DF3D unit sheet)"),
    "03:948B": ("$FC28", "effect record byte 4 (03:9457..)"),
    "03:9418": ("$FCDC", "effect record byte 6 (03:93FC..)"),
}

# Byte patterns that look like a read but sit inside compressed data (checked: inside LZ block 70, battle sprite sheet 25, file 0x14D444).
NOT_CODE = {"29:E207": "$FB50"}

# Blocks no traced screen reached before OGRE-131 -> sorted callers (empty = no caller in the ROM).
EXPECT = {
    "tilemap_032": ["attack code 33 (player side)", "attack code 176 (player side)"],
    "tilemap_035": ["attack code 97 (player side)", "attack code 101 (player side)", "attack code 144 (player side)"],
    "tilemap_041": ["attack code 37 (player side)"],
    "tilemap_048": ["attack code 172 (player side)"],
    "tilemap_058": ["attack code 164 (player side)"],
    "tilemap_063": ["attack code 113 (player side)"],
    "tilemap_072": [],
    "tilemap_081": [],
}


def addr(o):
    return "%02X:%04X" % (o >> 15, 0x8000 | (o & 0x7FFF))


def off(bank, a):
    return bank * 0x8000 + (a - 0x8000)


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    if len(args) != 1:
        print(__doc__)
        return 2
    d = open(args[0], "rb").read()
    if len(d) % 0x8000 == 512:
        d = d[512:]
    if len(d) < 0x180000:
        print("ROM too short")
        return 2

    here = os.path.dirname(os.path.abspath(__file__))
    names = {}
    for m in re.finditer(r'\{\s*"(tilemap_\d+)",\s*(-?\d+),', open(os.path.join(here, "..", "src", "res", "tilemap.c")).read()):
        if int(m.group(2)) >= 0:
            names[int(m.group(2))] = m.group(1)

    callers = {i: [] for i in range(MASTER_N)}   # master index -> list of callers

    # 1. master table users
    sites = {}
    for pat, base in ((b"\x50\xfb", "$FB50"), (b"\x28\xfc", "$FC28"), (b"\xdc\xfc", "$FCDC")):
        p = d.find(pat)
        while p >= 0:
            if p > 0 and d[p - 1] in (0xA9, 0xA2, 0xA0, 0xBD, 0xB9, 0xAD, 0xBF, 0xAF):
                sites[addr(p - 1)] = base
            p = d.find(pat, p + 1)
    ok = True
    for s, b in sorted(sites.items()):
        if NOT_CODE.get(s) == b:
            continue
        if s not in SITES or SITES[s][0] != b:
            print("FAIL unknown reader of the master table: %s (%s)" % (s, b))
            ok = False
    for s in SITES:
        if s not in sites:
            print("FAIL known reader of the master table is gone: %s" % s)
            ok = False

    # 2. sheet path
    for cls in range(102):
        v = d[off(1, 0xE357) + cls]
        if v < MASTER_N:
            callers[v].append("sheet 01:E357[class %d] (class art loaders 01:F2FA, 01:F5D1, 03:8974, 03:DFFE)" % cls)

    # 3. effect path
    def record(k):
        r = off(3, 0x95D2) + 7 * (k & 0x7F)
        return d[r + 4], d[r + 6] & 0x7F

    codes = []
    p = off(3, 0x954B)
    while d[p] != 0xFF:
        codes.append(d[p])
        p += 1
    assert len(codes) == 67, len(codes)
    for i, code in enumerate(codes):
        kind = d[off(3, 0x958F) + i]
        flags = d[off(1, 0xE128) + i]
        for side, k in (("player", kind), ("enemy", kind + 1 if flags & 0x80 else None)):
            if k is None:
                continue
            b2, b4 = record(k)
            callers[72 + b2].append("attack code %d (%s side)" % (code, side))
            if b4:
                callers[132 + b4].append("attack code %d (%s side, second block)" % (code, side))
    # direct kind stores: LDA #n, STA $1CF2
    p = d.find(b"\x8d\xf2\x1c")
    while p >= 0:
        if p >= 2 and d[p - 2] == 0xA9:
            b2, b4 = record(d[p - 1])
            callers[72 + b2].append("kind %d stored at %s" % (d[p - 1], addr(p - 2)))
            if b4:
                callers[132 + b4].append("kind %d stored at %s (second block)" % (d[p - 1], addr(p - 2)))
        p = d.find(b"\x8d\xf2\x1c", p + 1)

    # 4. raw pointers and immediates
    for i in range(MASTER_N):
        e = MASTER + 3 * i
        lo, hi, bank = d[e:e + 3]
        p = d.find(d[e:e + 3])
        while p >= 0:
            if not MASTER <= p < MASTER + 3 * MASTER_N:
                callers[i].append("pointer bytes at %s" % addr(p))
            p = d.find(d[e:e + 3], p + 1)
        for op in (0xA2, 0xA0, 0xA9):
            q = d.find(bytes([op, lo, hi]))
            while q >= 0:
                w = d[max(0, q - 24):q + 27]
                if bytes([0xA9, bank]) in w or bytes([0xA9, bank | 0x80]) in w:
                    callers[i].append("immediate address and bank near %s" % addr(q))
                q = d.find(bytes([op, lo, hi]), q + 1)

    out = {}
    for i, n in names.items():
        out[n] = sorted(set(callers[i]))
    show = sorted(out) if "--all" in sys.argv else sorted(EXPECT)
    for n in show:
        c = out[n]
        print("%s: %s" % (n, "; ".join(c) if c else "no caller in the ROM"))
    if "--no-check" not in sys.argv:
        for n, want in sorted(EXPECT.items()):
            got = out[n]
            if got != sorted(want):
                print("FAIL %s: expected %s, found %s" % (n, sorted(want) or "no caller", got or "no caller"))
                ok = False
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


sys.exit(main())
