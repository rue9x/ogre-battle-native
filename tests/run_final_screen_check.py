#!/usr/bin/env python3
"""Last screen (Chaos Frame / Conquest, OGRE-139). Usage: run_final_screen_check.py <ogre-exe> <install-dir>

Needs a real install (never the ROM); CTest registers it only when OGRE_TEST_INSTALL is set. Builds final.state
with tools/late_states.py (about 55 s), then checks with --interp:
  * right and middle clicks leave the per-frame hash of the final screen unchanged;
  * a left click resets the console: the intro screens run again (05:AD4F, the title setup, is reached after the
    clicks that skip them) and the title answers a click on New Game (05:B296, X = 0);
  * the save RAM survives the reset: with a save slot put into final.state, Continue is offered (05:B296, X = 1)
    and a click on the slot loads it (00:827A, the end of the game's load routine).
"""
import hashlib, os, re, subprocess, sys, tempfile

exe, inst = sys.argv[1:3]
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import late_states

fail = 0


def check(name, ok):
    global fail
    print("%-66s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def game(out, frames, extra, state="final.state"):
    cmd = [exe, "--data", inst, "--user", os.path.join(out, "user"), "--no-sram", "--no-mods", "--interp", "--headless",
           str(frames), "--load-state", os.path.join(out, state)] + extra
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
    return r.stdout + r.stderr


def add_save(out):
    """Write save.state: final.state with slot 1 of the save RAM valid. The game's check (00:827D): header word 0x0AA7
    at 2, checksum of the slot data at 2 + 0x0AA7; all-zero data sums to 0 (docs/CAMPAIGN.md "Flag homes"). A save
    state holds the WRAM and then the save RAM, so the WRAM dump of the same frame locates both."""
    new, wram = os.path.join(out, "x.state"), os.path.join(out, "wram")
    game(out, 3, ["--save-state", "2:" + new, "--dump-wram", wram])
    state, w = bytearray(open(new, "rb").read()), open(wram, "rb").read()
    sram = state.index(w) + len(w)
    check("final.state has an empty save RAM", not any(state[sram:sram + 0x2000]))
    state[sram + 2:sram + 4] = (0x0AA7).to_bytes(2, "little")
    open(os.path.join(out, "save.state"), "wb").write(state)


def clicks(spec):
    a = []
    for c in spec:
        a += ["--click", c]
    return a


with tempfile.TemporaryDirectory() as out:
    late_states.final(exe, inst, out)
    check("final.state written", os.path.exists(os.path.join(out, "final.state")))

    other = ["%d:128,100,r" % f for f in range(20, 600, 40)] + ["%d:128,100,m" % f for f in range(40, 600, 40)]
    h = lambda extra: hashlib.md5(game(out, 600, ["--hash"] + extra).encode()).hexdigest()
    check("right and middle clicks change nothing (per-frame hash)", h([]) == h(clicks(other)))

    o = game(out, 1500, clicks(other) + ["--trace-call", "05:AD4F"])
    check("no left click: the intro screens do not restart", "call 05:AD4F" not in o)

    skip = ["%d:128,100" % f for f in range(140, 800, 25)]  # off the title words
    o = game(out, 1500, clicks(["10:128,100"] + skip) + ["--trace-call", "05:AD4F"])
    check("left click resets: boot screens run, title setup 05:AD4F follows", "call 05:AD4F" in o)

    o = game(out, 1500, clicks(["10:128,100"] + skip + ["1000:90,127"]) + ["--trace-call", "05:B296"])
    check("the title answers a click on New Game (05:B296, X = 0)", bool(re.search(r"call 05:B296 .* X=0000", o)))

    add_save(out)
    o = game(out, 1900, clicks(["10:128,100"] + skip + ["1000:167,129", "1400:200,130"]) +
             ["--trace-call", "05:B296", "--trace-call", "00:827A"], state="save.state")
    check("the save survives the reset: Continue (05:B296, X = 1)", bool(re.search(r"call 05:B296 .* X=0001", o)))
    check("the save slot loads after the reset (00:827A)", "call 00:827A" in o)
sys.exit(1 if fail else 0)
