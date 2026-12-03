#!/usr/bin/env python3
"""The seven conditional stage flags $1741..$1747 in game (OGRE-112, docs/CAMPAIGN.md 3).
Usage: run_cond_flags_check.py <ogre-exe> <install-dir> <ogre.state>

Needs a real install and the repo-root save state (the user's own files), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. The state is stage 0 with map object 0 at (x $1600, y $0780).
The writer is the map-object handler: `--call 05:8B26` with X, Y = that position runs it as if a unit stood there.
An object whose code (`$1C9D`) is $C1 + N sets the flag $1741 + N, but only when item 7 (BRUNHILD) is in the
army (`$157E` slots or the `7E:F5BC` list, `05:BA49`). Checks, for N = 0..6:
  1. without item 7 no flag is set; with item 7 in `$157E` exactly flag N is set
  2. item 7 only in the `7E:F5BC` list also sets it
  3. the stage link table (`04:B5AA` builds `7F:7000 + stage`): stage SRC of flag N cleared, the target TGT is
     hidden with the flag clear and selectable with the flag set
  4. a code outside $C1..$C7 + the item (a plain town code $03) sets no flag
"""
import os
import subprocess
import sys
import tempfile

exe, inst, state = sys.argv[1:4]
# flag N: (stage that holds the object, conditional target) from the link table (CAMPAIGN.md 3)
GATES = [(10, 26), (11, 25), (12, 26), (15, 28), (17, 27), (25, 26), (26, 25)]
fail = 0


def check(name, ok):
    global fail
    print("%-70s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def run(pokes, call, frames=900):
    with tempfile.TemporaryDirectory() as d:
        os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(d, "data"))
        cmd = [exe, "--data", d, "--user", os.path.join(d, "u"), "--no-sram", "--no-mods", "--interp",
               "--headless", str(frames), "--load-state", state, "--auto-dismiss", "--dump-wram", os.path.join(d, "w.bin")]
        for a, v in pokes:
            cmd += ["--poke16", "1:%X=%d" % (a, v)]
        cmd += ["--call", call]
        subprocess.run(cmd, capture_output=True, text=True, timeout=300)
        return open(os.path.join(d, "w.bin"), "rb").read()


def flags(w):
    return list(w[0x1741:0x1748])


for n, (src, tgt) in enumerate(GATES):
    code = 0xFF00 | (0xC1 + n)             # $1C9D = object code, $1C9E stays $FF
    obj = [(0x1C9D, code)]
    visit = "3:05:8B26:0:1600:780"
    w = run(obj, visit)
    check("flag %d: code $%02X without item 7 sets nothing" % (n, 0xC1 + n), flags(w) == [0] * 7)
    w = run(obj + [(0x157E, 0x0107)], visit)
    want = [0] * 7
    want[n] = 1
    check("flag %d: code $%02X with item 7 in $157E sets only $%X" % (n, 0xC1 + n, 0x1741 + n), flags(w) == want)
    w = run(obj + [(0xF5BC, 7)], visit)
    check("flag %d: item 7 in the 7E:F5BC list also sets it" % n, flags(w) == want)
    for fl in (0, 1):
        w = run([(0x1723 + src, 1), (0x1741 + n, fl)], "3:04:B5AA", 20)
        st = w[0x17000:0x17000 + 29]
        check("flag %d: stage %d cleared, flag %d: target %d is %d" % (n, src, fl, tgt, fl),
              st[src] == 2 and st[tgt] == fl)
w = run([(0x1C9D, 0xFF03), (0x157E, 0x0107)], "3:05:8B26:0:1600:780")
check("code $03 with item 7 sets no flag", flags(w) == [0] * 7)
sys.exit(1 if fail else 0)
