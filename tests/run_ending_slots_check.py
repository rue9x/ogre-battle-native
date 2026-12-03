#!/usr/bin/env python3
"""The ending slots $0EFE/$0EFF, $F620 and 05:C75D in game (OGRE-116, docs/CAMPAIGN.md 4.1, 4.5).
Usage: run_ending_slots_check.py <ogre-exe> <install-dir> <ogre.state>

Needs a real install and the repo-root save state (the user's own files), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. Checks:
  1. `--call 05:9E27` (the "stage not over" test): with $0EFE/$0EFF (boss entities 30 / 31, $FF = none) and their
     flag bytes $095E/$095F (bit 7 set and bit 0 clear = still in play) it returns 0 (not over) exactly when one
     present entity is in play, else 1; all 16 combinations of (present, in play) for the two entities.
  2. `--call 05:C75D` (the epilogue picture variant, input the ending number $1668): 0 for 0..6, 1 for 7, 8, 12,
     2 for 9, 10, 11.
  3. A cold boot with the first answer to every question (sex "Male"): `$F620` = 0 once the tarot questions are
     done and the stage-0 boss entity is set up: `$0EFE` = $64 (unit slot 100), `$0EFF` = $FF, `$095E` & $81 = $80.
"""
import os
import re
import subprocess
import sys
import tempfile

exe, inst, state = sys.argv[1:4]
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import stage_route

fail = 0


def check(name, ok):
    global fail
    print("%-70s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def call(pokes, routine):
    with tempfile.TemporaryDirectory() as d:
        os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(d, "data"))
        cmd = [exe, "--data", d, "--user", os.path.join(d, "u"), "--no-sram", "--no-mods", "--interp",
               "--headless", "900", "--load-state", state, "--auto-dismiss"]
        for a, v in pokes:
            cmd += ["--poke16", "1:%X=%d" % (a, v)]
        cmd += ["--call", "2:" + routine]
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
        m = re.search(r"call-ret A=(\w+)", r.stderr)
        return int(m.group(1), 16) & 0xFF if m else None


# 1. 05:9E27
bad = []
for p30 in (0, 1):
    for a30 in (0, 1):
        for p31 in (0, 1):
            for a31 in (0, 1):
                slot30, slot31 = (0x64 if p30 else 0xFF), (0x65 if p31 else 0xFF)
                f30, f31 = (0x80 if a30 else 0x81), (0x80 if a31 else 0x81)
                want = 0 if (p30 and a30) or (p31 and a31) else 1
                got = call([(0xEFE, slot30 | slot31 << 8), (0x95E, f30 | f31 << 8)], "05:9E27")
                if got != want:
                    bad.append((p30, a30, p31, a31, got, want))
check("05:9E27: all 16 slot / flag combinations", not bad)
for b in bad:
    print("  p30 a30 p31 a31 = %s got %s want %s" % (b[:4], b[4], b[5]))
# a flag byte with other bits: only bits 7 and 0 count
check("05:9E27: flag $A0 (bit 7 set, bit 0 clear) = in play",
      call([(0xEFE, 0x64 | 0xFF00), (0x95E, 0xA0)], "05:9E27") == 0)
check("05:9E27: flag $FF (bit 0 set) = not in play",
      call([(0xEFE, 0x64 | 0xFF00), (0x95E, 0xFF)], "05:9E27") == 1)

# 2. 05:C75D
want = {n: 0 for n in range(7)}
want.update({7: 1, 8: 1, 12: 1, 9: 2, 10: 2, 11: 2})
bad = [n for n in sorted(want) if call([(0x1668, n)], "05:C75D") != want[n]]
check("05:C75D: ending number -> picture variant (13 numbers)", not bad)

# 3. cold boot, sex "Male" (first answer), stage-0 boss entity
with tempfile.TemporaryDirectory() as d:
    w = os.path.join(d, "w.bin")
    cmd = stage_route.command(exe, inst, d, frames=20000, extra=["--interp", "--dump-wram", w])
    subprocess.run(cmd, capture_output=True, text=True, timeout=1200)
    ram = open(w, "rb").read()
check("cold boot, first answer (Male): $F620 = 0", ram[0xF620] == 0)
check("stage 0: $0EFE = $64 (unit slot 100), $0EFF = $FF", ram[0xEFE] == 0x64 and ram[0xEFF] == 0xFF)
check("stage 0: $095E & $81 == $80 (boss in play)", ram[0x95E] & 0x81 == 0x80)
sys.exit(1 if fail else 0)
