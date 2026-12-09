#!/usr/bin/env python3
"""Stage 6: why the MOVE order refuses every destination inside the walls (OGRE-177, docs/UI.md "Stage 6, the walled city").
Usage: stage6_city_probe.py <ogre-exe> <install-dir> <stage6-state>

<stage6-state> is the world map after stage 5 (the state stage5_clear_mouse saved on the OGRE-175 branch). The probe deploys
the army's first unit by --click (the DEPLOY clicks of ROUTE5 with the stage click at 131,138), which leaves the game asking
for the destination, and saves that state. From it each target is tried with the pad only: short held d-pad runs bring the
cursor ($14E2/$14E4, 1/16 of the game position) to the target cell, A answers. Per target it prints the cursor cell, the tile
terrain of the cell and the answer: "Sorry!" is the block 00:AE12 (the order handler, system message 20) running.
The flood fill 00:D4FE (64 x 64 cells of 2 x 2 tiles) is printed as the number of cells it reached and whether the target
cell is among them. Needs the local install; reads no ROM and writes only to a temporary directory.
"""
import os
import struct
import subprocess
import sys
import tempfile

exe, inst, state = sys.argv[1:4]
DEPLOY = ["20:131,138,h", "100:131,138", "2503:128,100,r", "2879:86,118,h", "2909:86,118", "3079:110,28", "3279:128,100",
          "3479:64,175"]
# (name, cell column, cell row) of the 64 x 64 flood grid; a cell is 16 x 16 cursor units
TARGETS = [("small walled place, north of the start", 40, 15), ("city street", 9, 14), ("castle (centre of the city)", 12, 16),
           ("outside the walls (control)", 25, 30)]


def run(out, frames, load, script=(), clicks=(), extra=()):
    cmd = [exe, "--data", inst, "--user", os.path.join(out, "user"), "--no-sram", "--no-mods", "--headless", str(frames),
           "--load-state", load, "--dump-wram", os.path.join(out, "w.bin"), "--trace-call", "00:AE12"]
    for c in clicks:
        cmd += ["--click", c]
    if script:
        with open(os.path.join(out, "pad.txt"), "w") as fh:
            fh.write("\n".join(script) + "\n")
        cmd += ["--script", os.path.join(out, "pad.txt")]
    r = subprocess.run(cmd + list(extra), capture_output=True, text=True, timeout=1200)
    w = open(os.path.join(out, "w.bin"), "rb").read()
    return w, r.stderr.count("call 00:AE12")


def cursor(w):
    return w[0x14E2] | w[0x14E3] << 8, w[0x14E4] | w[0x14E5] << 8


def tile(w, r, c):    # tile (r, c) of the 128 x 128 map: even rows at 7F:8000, odd rows at 7F:A000, 128 bytes a row
    return w[0x10000 + (0x8000 if r % 2 == 0 else 0xA000) + (r // 2) * 128 + c]


with tempfile.TemporaryDirectory() as out:
    dep = os.path.join(out, "dep.state")
    run(out, 3701, state, clicks=DEPLOY, extra=["--save-state", "3700:" + dep])
    w, _ = run(out, 5, dep)
    print("start: cursor %s (cell %d,%d), movement type $19A5 = %d" % (cursor(w), cursor(w)[0] // 16, cursor(w)[1] // 16, w[0x19A5]))
    ok = True
    for name, col, row in TARGETS:
        tx, ty = col * 16 + 8, row * 16 + 8
        left, up = (cursor(w)[0] - tx) / 3.2, (cursor(w)[1] - ty) / 3.6    # frames of d-pad; measured, then corrected
        for _ in range(4):
            script = ["5 %d %s" % (5 + abs(int(n)), b) for n, b in ((left, "LEFT" if left > 0 else "RIGHT"), (up, "UP" if up > 0 else "DOWN")) if abs(int(n)) > 0]
            end = 12 + max(abs(int(left)), abs(int(up)))
            w2, _ = run(out, end + 20, dep, script)
            cx, cy = cursor(w2)
            if (cx // 16, cy // 16) == (col, row):
                break
            left += (cx - tx) / 3.4
            up += (cy - ty) / 3.6
        a = end + 20
        w3, sorry = run(out, a + 400, dep, script + ["%d %d A" % (a, a + 2)])
        dist = struct.unpack("<4096H", w3[0x8F28:0x8F28 + 0x2000])
        cell = (cursor(w3)[0] // 16, cursor(w3)[1] // 16)
        print("%-40s cursor %s cell %s tile %02X %02X/%02X %02X: %s; flood reached %d cells, target %s" % (
            name, cursor(w3), cell, tile(w3, 2 * cell[1], 2 * cell[0]), tile(w3, 2 * cell[1], 2 * cell[0] + 1),
            tile(w3, 2 * cell[1] + 1, 2 * cell[0]), tile(w3, 2 * cell[1] + 1, 2 * cell[0] + 1),
            "Sorry! (system message 20)" if sorry else "accepted",
            sum(v != 0x7FFF for v in dist), "reached" if dist[cell[1] * 64 + cell[0]] != 0x7FFF else "NOT reached"))
