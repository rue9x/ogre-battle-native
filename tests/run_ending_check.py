#!/usr/bin/env python3
"""Ending selection check (docs/CAMPAIGN.md section 4). Usage: run_ending_check.py <ogre-exe> <install-dir> <ogre.state>

Needs a real install and the repo-root save state ogre.state (the user's own files; neither is in the repo), so
CTest registers it only when OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. For each case it loads the state, forces
the end of stage 24 (or 29) with --hold16 pokes (the boss slots $0EFE/$0EFF empty, stage $15FC; items in $157E, unit
class ids in $07BA, Chaos Frame $157C, Lord alignment $0C1A, Lord charisma $F42C, sprite flag $F620) and reads the
script that 05:C132 runs for the ending (--trace-call). The expected script is the entry of the table `special`:
ending number n -> the n-th script of 07:B950 (events listing). Each run is about 10 s.
"""
import re, subprocess, sys

exe, inst, state = sys.argv[1:4]
# number -> script address (the unchanged game; `special n` of events.txt)
SCRIPT = {0: 0xB97C, 1: 0xBA7D, 2: 0xBB1E, 3: 0xBBBF, 4: 0xBBEB, 5: 0xBC12, 6: 0xBC48, 7: 0xBC7E, 8: 0xBC9C,
          9: 0xBCCD, 10: 0xBCFF, 11: 0xBD24, 12: 0xBD3B}
ITEMS3 = [186, 187, 7]
ITEMSALL = list(range(186, 200)) + [7]


def run(stage, items=(), classes=(), pokes=()):
    a = [exe, "--data", inst, "--no-sram", "--no-mods", "--headless", "6500", "--load-state", state, "--auto-dismiss",
         "--hold16", "0-6500:EFE=65535", "--hold16", "0-1800:15FC=%d" % stage, "--trace-call", "05:C132"]
    for k, i in enumerate(items):
        a += ["--hold16", "0:%X=%d" % (0x157E + 2 * k, i + 256)]
    for k, c in enumerate(classes):
        a += ["--hold16", "0:%X=%d" % (0x7BA + 90 + k, c + 0x7F00)]
    for p in pokes:
        a += ["--hold16", p]
    r = subprocess.run(a, capture_output=True, text=True, timeout=600)
    calls = re.findall(r"call 05:C132 .* X=([0-9A-F]{4}) ", r.stderr)
    return int(calls[-1], 16) if calls else None


# (name, number, stage, items, classes, pokes)
CASES = [
    ("score 125, Lord sprite set", 6, 24, (), (), ()),
    ("Chaos Frame 0: 50..124, no Tristan", 8, 24, (), (), ("0:157C=0",)),
    ("score < 50, charisma 50+", 10, 24, (), (), ("0:157C=0", "0:C1A=0")),
    ("score < 50, charisma 0", 11, 24, (), (), ("0:157C=0", "0:C1A=0", "0:F42C=0")),
    ("score < 50, class 125 in army", 9, 24, (), (0x7D,), ("0:157C=0", "0:C1A=0")),
    ("50..124, class 99 in army", 7, 24, (), (0x63,), ("0:157C=0",)),
    ("125+, no key items, sprite flag 0, class 103", 3, 24, (), (0x67,), ("0:F620=0",)),
    ("125+, no key items, sprite flag 0", 5, 24, (), (), ("0:F620=0",)),
    ("125+, no key items, sprite flag set, class 99", 4, 24, (), (0x63,), ()),
    ("125+, three key items, sprite flag 0", 1, 24, ITEMS3, (), ("0:F620=0",)),
    ("125+, three key items", 2, 24, ITEMS3, (), ()),
    ("125+, all 15 key items, classes 99 and 103", 0, 24, ITEMSALL, (0x63, 0x67), ()),
    ("stage 29", 12, 29, (), (), ()),
]
fail = 0
for name, n, stage, items, classes, pokes in CASES:
    got = run(stage, items, classes, pokes)
    ok = got == SCRIPT[n]
    print("%-48s number %2d script %s %s" % (name, n, "%04X" % got if got else "none", "ok" if ok else "FAIL (want %04X)" % SCRIPT[n]))
    fail += not ok
sys.exit(1 if fail else 0)
