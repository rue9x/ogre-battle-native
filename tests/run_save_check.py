#!/usr/bin/env python3
"""Save and load a game by mouse only (OGRE-146). Usage: run_save_check.py <ogre-exe> <install-dir>

Needs a real install (never the ROM); CTest registers it only when OGRE_TEST_INSTALL is set. A world-map state is built
from a cold boot with clicks (tools/army_route.py, name FIRESEAL); all files stay in a temporary directory. Each flow
runs once with clicks and once with the pad from the same start:

  save       scroll menu, DATA, SAVE, slot 1; Goth is poked to 1234, then slot 2: the save RAM is identical
  continue   cold boot, title Continue, slot 2: the whole WRAM is identical (both runs skip the boot screens with the same
             clicks; the pad cannot skip the publisher text)
  data load  Goth is poked to 1, then scroll menu, DATA, LOAD, slot 1: WRAM is identical

At each step of the three flows a right click leaves the same WRAM, save RAM and picture as B (step 0 of the save is the
right click that opens the menu, so it has no B to compare with). The WRAM bytes left out of a comparison are listed at
SOUND, PAD and IDLE below.
"""
import os
import subprocess
import sys
import tempfile

exe, inst = sys.argv[1:3]
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import army_route

GOLD = 0x1578
HAND = (190, 88)     # on the world-map hand as it rests: a pointer here neither moves it nor scrolls, and is on no icon
BOOT = ["200:128,100", "500:128,100"]    # end the screens before the title, in the click and the pad runs alike

SOUND = (0x00D2,)    # count of sound commands sent to the APU: a hover moves a menu highlight silently, the pad beeps
PAD = (0x00AA, 0x00AC, 0x1FEA)    # the game's pad registers and a stack copy: only the pad run pressed a button
IDLE = (0x001C, 0x001D)    # title only: frames without pad input (starts the demo), B restarts it

# One step: (frame, pad button, click events (frame, x, y, kind)). The pointer visits the icons the pad steps over, so both
# runs play the same cursor sounds. The pad press is one frame before the click: the game sees a button a frame late.
SAVE = [
    (10, "X", [(10,) + HAND + ("r",)]),                       # world map: the scroll menu
    (100, "RIGHT", [(100, 127, 105, "h")]),                   # OPTIONS
    (130, "RIGHT", [(130, 143, 105, "h")]),                   # DATA
    (160, "A", [(160, 143, 105, "")]),                        # the SAVE / LOAD row, SAVE highlighted
    (260, "A", [(250, 119, 103, "h"), (260, 119, 103, "")]),  # SAVE: the slot column
    (410, "A", [(400, 128, 104, "h"), (410, 128, 104, "")]),  # slot 1
    (610, "DOWN", [(600, 128, 120, "h")]),                    # slot 2
    (640, "A", [(640, 128, 120, "")]),
]
SAVE_POKE = ["500:%X=1234" % GOLD]
SAVE_END = 850

CONTINUE = [
    (1300, "A", [(1300, 170, 127, "")]),                      # title: Continue (preselected when there is a save)
    (1750, "DOWN", [(1750, 128, 165, "h")]),                  # DATA LOAD: slot 2
    (1800, "A", [(1800, 128, 165, "")]),
]
CONTINUE_END = 2300
LOADED = 2200            # the world map is back with the scroll menu open; the DATA LOAD state is saved here

DATA_LOAD = [
    (100, "RIGHT", [(100, 127, 105, "h")]),                   # OPTIONS
    (130, "RIGHT", [(130, 143, 105, "h")]),                   # DATA
    (160, "A", [(160, 143, 105, "")]),
    (250, "RIGHT", [(250, 135, 103, "h")]),                   # LOAD
    (270, "A", [(270, 135, 103, "")]),
    (400, "UP", [(400, 128, 104, "h")]),                      # slot 1 (slot 2, the last used, is highlighted)
    (440, "A", [(440, 128, 104, "")]),
]
DATA_POKE = ["20:%X=1" % GOLD]
DATA_END = 900

fail = 0


def check(name, ok):
    global fail
    print("%-78s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def gold(w):
    return int.from_bytes(w[GOLD:GOLD + 3], "little")


def read(path):
    if not os.path.exists(path):
        return None
    with open(path, "rb") as fh:
        return fh.read()


def run(out, frames, state=None, sram=None, clicks=(), script=(), pokes=(), extra=()):
    """One headless run with its own user directory; returns (WRAM, save file or None if unchanged, picture)."""
    with tempfile.TemporaryDirectory(dir=out) as user:
        srm, dump, shot = (os.path.join(user, n) for n in ("ogre.srm", "w.bin", "s.png"))
        if sram:
            with open(srm, "wb") as fh:
                fh.write(sram)
        cmd = [exe, "--data", inst, "--user", user, "--no-mods", "--headless", str(frames),
               "--dump-wram", dump, "--shot", "%d:%s" % (frames - 1, shot)]
        if state:
            cmd += ["--load-state", state]
        for c in clicks:
            cmd += ["--click", c]
        for p in pokes:
            cmd += ["--poke16", p]
        if script:
            pad = os.path.join(user, "pad.txt")
            with open(pad, "w") as fh:
                fh.write("\n".join(script) + "\n")
            cmd += ["--script", pad]
        subprocess.run(cmd + list(extra), check=True, capture_output=True, text=True, timeout=1200)
        return read(dump), read(srm), read(shot)


def mouse(steps, cancel=None, at=(20, 20)):
    """Click events of `steps`; with `cancel` = a step index, that step is a right click and the flow ends there."""
    out = []
    for i, (t, _, clicks) in enumerate(steps):
        if i == cancel:
            return out + ["%d:%d,%d,r" % ((t,) + at)]
        out += ["%d:%d,%d%s" % (f, x, y, "," + k if k else "") for f, x, y, k in clicks]
    return out


def pad(steps, cancel=None):
    out = []
    for i, (t, key, _) in enumerate(steps):
        out.append("%d %d %s" % (t - 1, t + 1, "B" if i == cancel else key))
        if i == cancel:
            break
    return out


def wram_diff(a, b, ignore=()):
    return ["%X" % i for i in range(len(a)) if a[i] != b[i] and i not in ignore]


def same(name, m, p, ignore=()):
    """Compare two run() results: WRAM, save file, picture."""
    diff = wram_diff(m[0], p[0], ignore)
    check(name + (" (WRAM %s)" % " ".join(diff[:8]) if diff else ""), not diff and m[1:] == p[1:])


def compare_cancel(name, steps, end, boot=(), at=(20, 20), first=0, title=None, **kw):
    """Right click against B at every step from `first`; `title` is the step on the title screen, where neither acts."""
    for i, (_, key, _) in enumerate(steps):
        if i < first:
            continue
        m = run(clicks=list(boot) + mouse(steps, i, at), frames=end, **kw)
        p = run(clicks=boot, script=pad(steps, i), frames=end, **kw)
        same("%s: right click at step %d (%s) is the same as B" % (name, i, key), m, p,
             SOUND + PAD + (IDLE if i == title else ()))
        idle = run(clicks=list(boot) + mouse(steps[:i]), frames=end, **kw)
        check("%s: B at step %d %s" % (name, i, "does nothing" if i == title else "leaves that screen"),
              (p[2] == idle[2]) == (i == title))


with tempfile.TemporaryDirectory() as out:
    world = os.path.join(out, "world.state")
    boot = [c for c in army_route.start_clicks() if int(c.split(":")[0].split("-")[0]) < army_route.WORLD_MAP]
    run(out, army_route.WORLD_MAP + 5, clicks=boot,
        extra=["--save-state", "%d:%s" % (army_route.WORLD_MAP, world)])
    check("world-map state was built", os.path.exists(world))

    # ---- save
    kw = dict(out=out, state=world, pokes=SAVE_POKE)
    w_click, s_click, p_click = run(frames=SAVE_END, clicks=mouse(SAVE), **kw)
    w_pad, s_pad, p_pad = run(frames=SAVE_END, script=pad(SAVE), **kw)
    check("save: clicks write a save file", s_click is not None and any(s_click))
    check("save: clicks and pad give identical save RAM", s_click == s_pad)
    same("save: clicks and pad end with the same WRAM and picture", (w_click, s_click, p_click), (w_pad, s_pad, p_pad), SOUND)
    one = run(frames=500, clicks=mouse(SAVE[:6]), **kw)[1]
    check("save: slot 1 is written first, then slot 2 changes the save RAM", one is not None and one != s_click)
    compare_cancel("save", SAVE, SAVE_END, at=HAND, first=1, **kw)

    # ---- title Continue, from a cold boot
    kw = dict(out=out, sram=s_click)
    w_click, _, p_click = run(frames=CONTINUE_END, clicks=BOOT + mouse(CONTINUE), **kw)
    w_pad, _, p_pad = run(frames=CONTINUE_END, clicks=BOOT, script=pad(CONTINUE), **kw)
    check("continue: slot 2 is loaded (%d Goth)" % gold(w_click), gold(w_click) & 0xffff == 1234)
    check("continue: clicks and pad give identical WRAM and picture", w_click == w_pad and p_click == p_pad)
    compare_cancel("continue", CONTINUE, CONTINUE_END, boot=BOOT, title=0, **kw)

    # ---- DATA LOAD from the world-map scroll menu, in the game loaded by Continue
    loaded = os.path.join(out, "loaded.state")
    run(frames=LOADED + 5, clicks=BOOT + mouse(CONTINUE), extra=["--save-state", "%d:%s" % (LOADED, loaded)], **kw)
    kw = dict(out=out, state=loaded, pokes=DATA_POKE)
    w_click, _, p_click = run(frames=DATA_END, clicks=mouse(DATA_LOAD), **kw)
    w_pad, _, p_pad = run(frames=DATA_END, script=pad(DATA_LOAD), **kw)
    w_none = run(frames=100, **kw)[0]
    check("data load: slot 1 is loaded over the poked Goth (%d -> %d)" % (gold(w_none), gold(w_click)),
          gold(w_none) & 0xffff == 1 and gold(w_click) == 300000)
    same("data load: clicks and pad give identical WRAM and picture", (w_click, None, p_click), (w_pad, None, p_pad), SOUND)
    compare_cancel("data load", DATA_LOAD, DATA_END, at=HAND, **kw)
sys.exit(1 if fail else 0)
