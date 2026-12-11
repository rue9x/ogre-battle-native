#!/usr/bin/env python3
"""The shop of a town that is not liberated is never offered (OGRE-202, docs/UI.md "Shop of a town that is not liberated").
Usage: run_shop_unliberated_check.py <ogre-exe> <install-dir>

The unit window's icon builder asks `05:D092` (called through `02:FD30`) what the town under a unit offers: A = the unit's
slot, answer A = 1 (a city, with a shop: the BUY ITEM and SELL ITEM icons) or 2 (a temple) only when the town's owner flag
`$1C4D + 2 * town` equals the unit's side; a town that is not liberated (flag 1, the player's side is 0) answers 0. The
start state is the stage map of tools/army_route.py (cold boot, --click only), where the unit stands on town 0. The owner
flag is poked for setup only (a not-liberated headquarters ends the stage, so no click flow can be played from it).
"""
import re
import subprocess
import sys
import tempfile

from mouse_pad import exe, inst, check, status
import army_route    # tools/, on the path through mouse_pad

OWNER = 0x1C4D


def answer(start, owner, unit=0):
    """A returned by 02:FD30 for `unit` with the owner flag of town 0 poked to `owner` (None: no poke)."""
    with tempfile.TemporaryDirectory() as user:
        cmd = [exe, "--data", inst, "--user", user, "--no-sram", "--no-mods", "--interp", "--headless", "30",
               "--load-state", start, "--call", "10:02:FD30:%X" % unit]
        if owner is not None:
            cmd += ["--poke16", "5:%X=%d" % (OWNER, owner)]
        r = subprocess.run(cmd, capture_output=True, text=True, timeout=600)
        m = re.search(r"call-ret A=(\w+)", r.stderr)
        return int(m.group(1), 16) if m else None


with tempfile.TemporaryDirectory() as out:
    start = army_route.build_start(exe, inst, out)
    check("start state: the unit on town 0, owner flag = player", answer(start, None) == 1)
    check("town 0 liberated (owner 0): city with a shop (A=1)", answer(start, 0) == 1)
    check("town 0 not liberated (owner 1): nothing offered (A=0)", answer(start, 1) == 0)
sys.exit(status())
