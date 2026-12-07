"""Shared helpers of the mouse-against-pad checks (run_save_check.py, run_options_check.py).

Importing it reads <ogre-exe> <install-dir> from the command line. A flow is a list of steps, run once with clicks and once
with the pad from the same start. The WRAM bytes left out of a comparison are listed at SOUND, PAD and STAGE_BUSY below.
"""
import os
import subprocess
import sys
import tempfile

exe, inst = sys.argv[1:3]
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import army_route

HAND = (190, 88)     # on the world-map hand as it rests: a pointer here neither moves it nor scrolls, and is on no icon
SOUND = (0x00D2,)    # count of sound commands sent to the APU: a hover moves a menu highlight silently, the pad beeps
PAD = (0x00AA, 0x00AC, 0x1FEA)    # the game's pad registers and a stack copy: only the pad run pressed a button
# The stage map is live: a frame ends inside its main loop, at an instruction that depends on how much ran before, and a
# hook skips instructions. These scratch bytes change from one frame to the next with no input, as does the stack.
STAGE_BUSY = (0x001C, 0x001F, 0x006B, 0x165E) + tuple(range(0x1E00, 0x2000))

# One step: (frame, pad button, click events (frame, x, y, kind)). The pointer visits the icons the pad steps over, so both
# runs play the same cursor sounds. The pad press is one frame before the click: the game sees a button a frame late.


fail = 0


def check(name, ok):
    global fail
    print("%-78s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def status():
    return 1 if fail else 0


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


def compare_cancel(name, steps, end, boot=(), at=(20, 20), first=0, title=None, title_ignore=(), ignore=(), **kw):
    """Right click against B at every step from `first`; `title` is the step on the title screen, where neither acts."""
    for i, (_, key, _) in enumerate(steps):
        if i < first:
            continue
        m = run(clicks=list(boot) + mouse(steps, i, at), frames=end, **kw)
        p = run(clicks=boot, script=pad(steps, i), frames=end, **kw)
        same("%s: right click at step %d (%s) is the same as B" % (name, i, key), m, p,
             SOUND + PAD + ignore + (title_ignore if i == title else ()))
        idle = run(clicks=list(boot) + mouse(steps[:i]), frames=end, **kw)
        check("%s: B at step %d %s" % (name, i, "does nothing" if i == title else "leaves that screen"),
              (p[2] == idle[2]) == (i == title))


def world_state(out):
    """A world-map state built from a cold boot with clicks (name FIRESEAL)."""
    world = os.path.join(out, "world.state")
    boot = [c for c in army_route.start_clicks() if int(c.split(":")[0].split("-")[0]) < army_route.WORLD_MAP]
    run(out, army_route.WORLD_MAP + 5, clicks=boot, extra=["--save-state", "%d:%s" % (army_route.WORLD_MAP, world)])
    check("world-map state was built", os.path.exists(world))
    return world
