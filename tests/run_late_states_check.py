#!/usr/bin/env python3
"""Late-game states from a cold boot (OGRE-62). Usage: run_late_states_check.py <ogre-exe> <install-dir>

Needs a real install (never the ROM); CTest registers it only when OGRE_TEST_INSTALL is set. Runs
tools/late_states.py into a temporary directory and checks:
  * Music Mode is reached (its song box answers the mouse), a left click on the song box starts a song (0C:8062), wheel down moves
    the line, a click outside the box does nothing;
  * the ending script number 12 (05:C132, script BD3B) and the credits loop (05:C897) run;
  * clicks change nothing in the ending (per-frame hash identical with and without clicks).
About 40 s.
"""
import hashlib, os, re, subprocess, sys, tempfile

exe, inst = sys.argv[1:3]
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import late_states

fail = 0


def check(name, ok):
    global fail
    print("%-60s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def game(out, state, frames, extra):
    cmd = [exe, "--data", inst, "--user", os.path.join(out, "user"), "--no-sram", "--no-mods", "--headless", str(frames),
           "--load-state", os.path.join(out, state)] + extra
    return subprocess.run(cmd, capture_output=True, text=True, timeout=600)


with tempfile.TemporaryDirectory() as out:
    late_states.music(exe, inst, out)
    r = game(out, "music.state", 200, ["--click", "10:128,92,d", "--click", "30:128,92", "--trace-call", "0C:8062"])
    m = re.search(r"call 0C:8062 .* A=([0-9A-F]{4})", r.stderr)
    check("wheel down + click on the box plays song line 2", bool(m) and int(m.group(1), 16) == 5)
    r = game(out, "music.state", 200, ["--click", "10:128,180", "--click", "20:5,5", "--trace-call", "0C:8062"])
    check("click outside the box does nothing", "call 0C:8062" not in r.stderr)

    err = late_states.ending(exe, inst, out)
    check("ending script 12 runs (05:C132 -> BD3B)", bool(re.search(r"call 05:C132 .* X=BD3B", err)))
    check("credits loop runs (05:C897)", "call 05:C897" in err)

    def hashes(clicks):
        a = ["--hash"]
        for c in clicks:
            a += ["--click", c]
        r = game(out, "ending.state", 600, a)
        return hashlib.md5((r.stdout + r.stderr).encode()).hexdigest()
    clicks = ["%d:128,100" % f for f in range(40, 600, 40)] + ["%d:60,60,r" % f for f in range(45, 600, 40)]
    check("clicks do not change the ending scene", hashes([]) == hashes(clicks))
sys.exit(1 if fail else 0)
