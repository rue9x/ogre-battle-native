#!/usr/bin/env python3
"""Build late-game and hidden-screen test states from a cold boot (OGRE-62). No save state or ROM data is needed.

usage: late_states.py <ogre-exe> <install-dir> <out-dir> [music|ending|final|all]

The install is the one `ogre-install` wrote from your own ROM. Everything starts at power-on; the script plays
the new game with scripted pad input and --click events, and writes save states and screenshots into <out-dir>
(use a scratch directory; never commit the files):

  music    name MUSIC/ON in the name entry opens Music Mode (the hidden sound test, 04:E8D9, docs/UI.md).
           -> music.state, music.png
  ending   name FIRESEAL starts the game with the strong "Lexar" army and the last stage (29, Dragon's Haven)
           open at once (04:EE04). The stage is played with the boss slots $0EFE/$0EFF held empty, so the
           stage clear fires (as tests/run_ending_check.py does), then the ending scene, the credits and the
           copyright screen run. -> stage29.state (map just loaded), ending.state (just before the ending
           script), credits.state (first staff-roll page), plus a screenshot of each.
  final    continues past the credits to the last screen (Chaos Frame / Conquest), which waits forever.
           -> final.state, final.png (needs about 31000 frames, about 55 s)

Frames are deterministic from a cold boot. The constants below were found with --trace-call:
04:E9BF is the new-game screen machine (name entry from frame 1736), 05:C132 runs the ending script,
05:C897 is the credits loop.
"""
import os
import subprocess
import sys

# new game: START at 1200, then A every 30 frames up to the name entry (1740..2090 would type "0"s there)
NAME_FRAME = 1760        # first name-entry click
GRID = ["0123456789", "ABCDEFGHIJ", "KLMNOPQRST", "UVWXYZ/-=!", "?&+%,.:   "]  # the 10x5 grid, END bottom right


def cell(ch):
    for r, row in enumerate(GRID):
        if ch in row:
            return row.index(ch), r
    raise ValueError("no such name-entry character: %r" % ch)


def name_clicks(name):
    """--click arguments that type `name`, press END and answer Yes (grid geometry: src/game/name_entry.c)."""
    out, f = [], NAME_FRAME
    for ch in name:
        c, r = cell(ch)
        out.append("%d:%d,%d" % (f, 44 + 16 * c + (8 if c >= 5 else 0) + 8, 68 + 16 * r + 8))
        f += 10
    out.append("%d:%d,%d" % (f, 44 + 16 * 8 + 8 + 8, 68 + 16 * 4 + 8))  # END
    f += 60
    out.append("%d:60,191" % f)                                           # "Is the name OK?" Yes
    return ["--click=" + c for c in out]


def write_script(path, mash_until=0, extra=()):
    """START, A up to the name entry, then (optionally) A every 30 frames from 2100 to `mash_until`."""
    lines = ["1200 1230 START"]
    lines += ["%d %d A" % (f, f + 3) for f in range(1260, 1711, 30)]
    lines += ["%d %d A" % (f, f + 3) for f in range(2100, mash_until, 30)]
    lines += list(extra)
    with open(path, "w") as fh:
        fh.write("\n".join(lines) + "\n")


def run(exe, inst, out, frames, script, name, saves=(), shots=(), flags=(), user=None):
    cmd = [exe, "--data", inst, "--user", user or os.path.join(out, "user"), "--no-sram", "--no-mods",
           "--headless", str(frames), "--script", script]
    for a in name_clicks(name):
        cmd += a.split("=", 1)
    for f, n in saves:
        cmd += ["--save-state", "%d:%s" % (f, os.path.join(out, n))]
    for f, n in shots:
        cmd += ["--shot", "%d:%s" % (f, os.path.join(out, n))]
    cmd += list(flags)
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
    return r.stderr


def music(exe, inst, out):
    script = os.path.join(out, "music.script")
    write_script(script)
    run(exe, inst, out, 2700, script, "MUSIC/ON", saves=[(2650, "music.state")], shots=[(2650, "music.png")])


def ending(exe, inst, out, last=18510, extra_saves=(), extra_shots=()):
    script = os.path.join(out, "ending.script")
    # A through the Tarot questions, B on the army screen (opens the world-map scroll, the hand rests on Dragon's
    # Haven, the last stage), A starts it
    write_script(script, mash_until=7200, extra=["7300 7303 B", "7800 7803 A"])
    saves = [(8400, "stage29.state"), (16850, "ending.state"), (18500, "credits.state")] + list(extra_saves)
    shots = [(8400, "stage29.png"), (17500, "ending.png"), (18500, "credits.png")] + list(extra_shots)
    # boss slots empty from the stage start: the stage clear fires after about 7000 frames
    return run(exe, inst, out, last, script, "FIRESEAL", saves=saves, shots=shots,
               flags=["--auto-dismiss", "--hold16", "8300-%d:EFE=65535" % last, "--trace-call", "05:C132",
                      "--trace-call", "05:C897"])


def final(exe, inst, out):
    return ending(exe, inst, out, last=30800, extra_saves=[(30700, "final.state")], extra_shots=[(30700, "final.png")])


if __name__ == "__main__":
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    exe, inst, out = sys.argv[1:4]
    what = sys.argv[4] if len(sys.argv) > 4 else "all"
    os.makedirs(out, exist_ok=True)
    if what in ("music", "all"):
        music(exe, inst, out)
    if what == "ending":
        ending(exe, inst, out)
    if what in ("final", "all"):
        final(exe, inst, out)
    print("wrote:", " ".join(sorted(f for f in os.listdir(out) if f.endswith((".state", ".png")))))
