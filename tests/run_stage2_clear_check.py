#!/usr/bin/env python3
"""Stage 2 cleared with the mouse only (OGRE-152). Usage: run_stage2_clear_check.py <ogre-exe> <install-dir> <stage2-state> <stage3-state-out>

The state is the stage-2 map of tools/stage_route.py, written by run_stage_clear_check.py (CTest fixture stage2_map).
Plays tools/stage_route.py ROUTE2 from it with --click events only. Checks:
  * the stage-clear routine 05:A4D5 runs, the screen shows Congratulations, and at the end the clear flag $1725
    (stage 2) is set while $15FC is still 2;
  * in one fight of the route the mouse does what the pad does on the battle command bar (src/game/battle_menu.c,
    prompts.c): right click = A opens the bar, click = A on TAROT CARD and on a card, a click uses the shown card
    like A, and a right click puts it back like B.
The world map after the clear is saved to <stage3-state-out> for run_stage3_clear_check.py.
About 3 minutes interpreted.
"""
import os
import subprocess
import sys
import tempfile

exe, inst, state, next_state = sys.argv[1:5]
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import stage_route
from png_rows import png_pixels

fail = 0


def check(name, ok):
    global fail
    print("%-74s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def read(path):
    if not os.path.exists(path):
        return b""
    with open(path, "rb") as fh:
        return fh.read()


def route(out):
    dump, shot = os.path.join(out, "wram.bin"), os.path.join(out, "clear.png")
    battle = os.path.join(out, "battle.state")
    clicks = stage_route.expand(stage_route.ROUTE2)
    extra = ["--load-state", state, "--dump-wram", dump,
             "--save-state", "%d:%s" % (stage_route.BATTLE2_FRAME, battle),
             "--save-state", "%d:%s" % (stage_route.LAST2_FRAME - 1, next_state)]
    shots = [(stage_route.CLEAR2_FRAME + 700, "clear.png")]
    cmd = stage_route.command(exe, inst, out, shots, stage_route.LAST2_FRAME, extra, clicks)
    check("only --click input: no --script, no --auto-dismiss, no --poke", not any(
        a in cmd for a in ("--script", "--auto-dismiss", "--poke16", "--hold16")))
    err = subprocess.run(cmd, capture_output=True, text=True, timeout=1200).stderr
    check("stage clear routine 05:A4D5 runs", "call 05:A4D5 frame" in err)
    rows = png_pixels(shot) if os.path.exists(shot) else None
    text = sum(1 for row in rows or () for (r, g, b) in row if r > 200 and g > 140 and b < 90)
    check("the clear screen shows the Congratulations text (%d orange pixels)" % text, text > 150)
    wram = read(dump)
    check("stage 2 is cleared ($1725 = 1, $15FC = 2)", len(wram) > 0x1725 and wram[0x15FC] == 2 and wram[0x1725] == 1)
    return battle


def fight(out, battle, tag, clicks=(), pad=()):
    """700 frames of the saved fight; returns (screenshot bytes) at the end."""
    shot = os.path.join(out, tag + ".png")
    cmd = [exe, "--data", inst, "--user", os.path.join(out, "user"), "--no-sram", "--no-mods", "--headless", "700",
           "--load-state", battle, "--shot", "699:" + shot]
    for c in clicks:
        cmd += ["--click", c]
    if pad:
        script = os.path.join(out, tag + ".scr")
        with open(script, "w") as fh:
            fh.write("".join("%d %d %s\n" % (f, f + 3, b) for f, b in pad))
        cmd += ["--script", script]
    subprocess.run(cmd, capture_output=True, timeout=600)
    return read(shot)


with tempfile.TemporaryDirectory() as out:
    if os.path.exists(next_state):
        os.remove(next_state)
    check("the stage-2 map state exists (run stage_clear_mouse first)", os.path.exists(state))
    battle = route(out) if os.path.exists(state) else None
    if battle and os.path.exists(battle):
        # frames: the route opens the bar 12 frames after BATTLE2_FRAME. A pad press reaches the game on the same frame
        # as the click or one frame off it, depending on the screen; the offsets make both land on the same game frame.
        OPEN, TAROT, CARD, USE = 36, 180, 330, 480
        opening = [("%d:200,200,r" % OPEN, (OPEN, "A")), ("%d:104,118" % TAROT, (TAROT + 1, "A")),
                   ("%d:80,36" % CARD, (CARD, "A"))]
        shots = []
        for n, what in enumerate(("command bar opens", "tarot card list opens", "picked card is shown"), 1):
            mouse = fight(out, battle, "m%d" % n, clicks=[c for c, _ in opening[:n]])
            pad = fight(out, battle, "p%d" % n, pad=[p for _, p in opening[:n]])
            check("%s: mouse and pad give the same picture" % what, mouse != b"" and mouse == pad)
            shots.append(mouse)
        check("the three screens differ from each other", len(set(shots)) == 3)
        clicks, pads = [c for c, _ in opening], [p for _, p in opening]
        for what, click, button, at in (("use the card (click = A)", "80,36", "A", USE - 1),
                                        ("put the card back (right click = B)", "200,200,r", "B", USE)):
            mouse = fight(out, battle, "m" + button, clicks=clicks + ["%d:%s" % (USE, click)])
            pad = fight(out, battle, "p" + button, pad=pads + [(at, button)])
            check("%s: mouse and pad give the same picture" % what, mouse != b"" and mouse == pad and mouse != shots[2])
    else:
        check("the fight state was saved", False)
sys.exit(1 if fail else 0)
