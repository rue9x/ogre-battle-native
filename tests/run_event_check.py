#!/usr/bin/env python3
"""Event script check in game (docs/EVENTS.md). Usage: run_event_check.py <ogre-exe> <install-dir> <ogre.state>

Needs a real install and the repo-root save state ogre.state (the user's own files; neither is in the repo), so
CTest registers it only when OGRE_TEST_INSTALL and OGRE_TEST_STATE are set.

Route: ogre.state is stage 0 just before the first battle. The first battle is a unit meeting enemy unit $14, and
05:B881 then runs the script of the `stage_start` table entry (S88E4 in the original); it is the boss-meeting
script, not a stage-start script. The original script skips everything unless event flag 214 is set (the player has
visited town 3), so the run sets it with a poke. --auto-dismiss presses A on the "has met with the enemy" box and on
dialogue. The script is traced at 05:C132 (X = its address) and every line of dialogue at 05:BF93 (A = string id).
Pass 1 runs the unchanged game (strings 1..4 in order). Pass 2 replaces S88E4 with a script that changes the text
(say 5) and the game state (flags, Goth, alignment, Chaos Frame, items). Pass 3 runs a branch matrix: every
conditional opcode in both senses against known WRAM values, one flag per case (the case sets its flag only when
the branch is NOT taken). Each run is a few seconds.
"""
import os, re, shutil, subprocess, sys, tempfile

exe, inst, state = sys.argv[1:4]
FL = 0x8D08          # event flag n is the byte 7E:8D08 + n
fail = 0


def run(body, pokes=(), raw=None):
    d = tempfile.mkdtemp(prefix="ogre_evtcheck_")
    try:
        os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(d, "data"))
        if body is not None or raw is not None:
            m = os.path.join(d, "mods", "t")
            os.makedirs(m)
            open(os.path.join(m, "mod.ini"), "w").write("[mod]\nname = t\n\n[events]\nfile = e.txt\n")
            open(os.path.join(m, "e.txt"), "w").write(raw if raw is not None else "script S88E4\n" + body + "\n")
        a = [exe, "--data", d, "--user", os.path.join(d, "u"), "--no-sram", "--interp", "--headless", "900",
             "--load-state", state, "--auto-dismiss", "--poke16", "1:8F1C=1", "--dump-wram", os.path.join(d, "w.bin"),
             "--trace-call", "05:C132", "--trace-call", "05:BF93"]
        if body is None and raw is None:
            a.insert(a.index("--no-sram") + 1, "--no-mods")
        for p in pokes:
            a += ["--hold16", p]
        r = subprocess.run(a, capture_output=True, text=True, timeout=600)
        w = open(os.path.join(d, "w.bin"), "rb").read()
        return w, r.stderr
    finally:
        shutil.rmtree(d, ignore_errors=True)


def says(log):
    return [int(x, 16) & 0xFF for x in re.findall(r"call 05:BF93 .* A=([0-9A-F]{4}) ", log)]


def check(name, ok, info=""):
    global fail
    print("%-52s %s %s" % (name, "ok" if ok else "FAIL", info))
    fail += not ok


# pass 1: the original opening script
w, log = run(None)
check("original: S88E4 runs, strings 1 2 3 4", "call 05:C132" in log and "X=88E4" in log and says(log)[:4] == [1, 2, 3, 4],
      str(says(log)))

# pass 2: an edited script shows other text and changes the game
body = ("    add_alignment 05\n    add_chaos_frame 05\n    give_item_99 6A\n    set_flag 1F0\n    set_flag 210\n"
        "    say 5\n    say_ext 10\n    end")
w, log = run(body)
check("edited: text 5 then 10 shown", says(log)[:2] == [5, 0x10], str(says(log)))
check("edited: flags set", w[FL + 0x1F0] == 1 and w[FL + 0x210] == 1)
check("edited: alignment 72 -> 77", w[0xC1A] == 77, str(w[0xC1A]))
check("edited: Chaos Frame 53 -> 58", w[0x157C] == 58, str(w[0x157C]))
check("edited: item 6A x99 in slot 1", w[0x157E:0x1580] == bytes([0x6A, 99]), w[0x157E:0x1580].hex())

# pass 3: branch matrix. state: Goth 30000, $157C 53, $0C1A 72, $20 = 0, $1630 = 0, $F620 = 1; pokes $1271 = 1,
# $14C8 = 3, stage flag of stage 0 ($1723) = 1. (opcode, expect branch)
CASES = [
    ("if_flag 5", False), ("if_not_flag 5", True), ("if_stage_flag", True), ("if_not_stage_flag", False),
    ("if_goth_below 8000 0", True), ("if_goth_at_least 8000 0", False), ("if_goth_below 6000 0", False),
    ("if_goth_at_least 6000 0", True),
    ("if_choice_0", False), ("if_choice_1", True), ("if_choice_2", False), ("if_choice_zero", False),
    ("if_choice_nonzero", True),
    ("if_chaos_frame_below 36", True), ("if_chaos_frame_at_least 36", False),
    ("if_alignment_below 10", False), ("if_alignment_at_least 10", True), ("if_alignment_below FF", True),
    ("if_boss_fought", False), ("if_boss_not_fought", True),
    ("if_lord_sprite_zero", False), ("if_lord_sprite_nonzero", True),
    ("if_lord_unit", True), ("if_not_lord_unit", False),
    ("if_cannot_recruit 01", False), ("if_can_recruit 01", True),
    ("if_dark", True), ("if_not_dark", False),
]
# a case that is not taken falls through to set_flag 180+i
# the script must fit the original region: two runs of half the cases each
half = len(CASES) // 2
for lo, hi in ((0, half), (half, len(CASES))):
    parts = ["    %s E%d\n    set_flag %X\nE%d:" % (CASES[i][0], i, 0x180 + i, i) for i in range(lo, hi)]
    w, log = run("\n".join(parts) + "\n    end",
                 pokes=["5:1271=1", "5:14C8=3", "5:1723=1"])
    for i in range(lo, hi):
        c, taken = CASES[i]
        check("branch %-30s" % c, (w[FL + 0x180 + i] == 0) == taken, "taken" if w[FL + 0x180 + i] == 0 else "not taken")

# pass 4: scripts that do not fit the ROM regions run from the overflow area (07:4400, OGRE-82). 120 `nop` bytes make
# each script longer than everything the replaced script frees, so the regions cannot hold it (the install log says so).
pad = "    nop 5B\n" * 120
tail = "    say 5\n    set_flag 1F2\n    end\n"
w, log = run(None, raw="script fresh\n" + pad + tail + "tables\nstage_start 0 fresh\n")
xs = re.findall(r"call 05:C132 .* X=([0-9A-F]{4})", log)
check("overflow: a new script runs from 07:4400", xs[:1] == ["4400"] and says(log)[:1] == [5] and w[FL + 0x1F2] == 1, str(xs[:2]))
w, log = run(None, raw="script S88E4\n    show_picture 2F\n    say 1\n" + pad + "    say 3\n" + tail)
xs = re.findall(r"call 05:C132 .* X=([0-9A-F]{4})", log)
check("overflow: an existing script grown past its slot runs from 07:4400",
      xs[:1] == ["4400"] and says(log)[:3] == [1, 3, 5] and w[FL + 0x1F2] == 1, str(xs[:2]) + str(says(log)))
sys.exit(1 if fail else 0)
