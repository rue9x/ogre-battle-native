#!/usr/bin/env python3
"""Battle screen layouts, tilemaps and palettes replaced by mods (OGRE-73). Usage: run_backdrop_check.py <repo-root> <ogre-exe> <ogre-install-exe> <rom> <state-dir> [recompiled-ogre-exe]

Needs the user's ROM (to run the installer into a scratch dir: the export is part of what is tested) and save states in <state-dir>
(not in the repo), so CTest registers it only when OGRE_TEST_ROM, OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. Cases:

 1. the install exports every item: tilemaps/*.tsv + tilemaps.ini, tables/pal_mode7.tsv, tables/pal_effect.tsv, graphics/backdrop_*.png
 2. the example mod examples/mods/own-backdrop (tilemap_021 = battle screen layout, tilemap_019 = battle floor of stage 19) changes
    the first battle of ogre.state; each tilemap alone changes the screen; a mod that replaces a block by its own exported text
    leaves the screen (and the whole run) the same as with no mod
 2b. a tile sheet "backdrop_00" (master 271; pictures 0..3 of the event scripts, 05:BC3E) replaced by a flat image shows in the scene
    (a script mod shows picture 0); the sheet replaced by its own exported PNG leaves the scene as it was
 2c. menu_panel_tiles (the desk and book art of the battle screen, OGRE-77) replaced by a flat image / by its own PNG
 3. pal_effect: a spell effect shows the new colours (battle of ogre.state, shots while spells are cast)
 4. pal_mode7: the world map of worldmap.state, after A on the first location, shows the new colours
 5. errors name the file and the line: a bad cell, a missing cell, too many cells, an unknown tilemap name (mod.ini line)
 6. --check-mods lists the tilemaps
 7. with a recompiled build (optional 5th argument) the per-frame hashes equal those of --interp with the mod
"""
import hashlib, os, shutil, struct, subprocess, sys, tempfile, zlib

repo, exe, installer, rom, sdir = sys.argv[1:6]
recomp = sys.argv[6] if len(sys.argv) > 6 and sys.argv[6] else None
fail = 0
tmp = tempfile.mkdtemp()
inst = os.path.join(tmp, "inst")
r = subprocess.run([installer, rom, "--dest", inst, "--no-gui"], capture_output=True, text=True, timeout=600)
if r.returncode:
    print("FAIL installer:", r.stdout, r.stderr)
    sys.exit(1)
base = os.path.join(inst, "data", "base")


def check(ok, msg):
    global fail
    print(("ok   " if ok else "FAIL ") + msg)
    fail += not ok


def make(name, files, ini):
    root = os.path.join(tmp, name)
    os.makedirs(os.path.join(root, "mods", "m"))
    os.symlink(os.path.join(inst, "data"), os.path.join(root, "data"))
    for f, text in files.items():
        open(os.path.join(root, "mods", "m", f), "w").write(text)
    open(os.path.join(root, "mods", "m", "mod.ini"), "w").write("[mod]\nname = m\npriority = 10\n" + ini)
    return root


def shots(root, state, frames, at, script=None, extra=()):
    a = [exe, "--data", root, "--user", os.path.join(root, "user"), "--no-sram", "--headless", str(frames), "--load-state",
         os.path.join(sdir, state), "--auto-dismiss"] + list(extra)
    if script:
        open(os.path.join(root, "script"), "w").write(script)
        a += ["--script", os.path.join(root, "script")]
    for f in at:
        a += ["--shot", "%d:%s/s%d.png" % (f, root, f)]
    r = subprocess.run(a, capture_output=True, text=True, timeout=900)
    out = [hashlib.md5(open("%s/s%d.png" % (root, f), "rb").read()).hexdigest() for f in at]
    return out, r.stdout + r.stderr


def tsv(table, fill):
    lines = open(os.path.join(base, "tables", table + ".tsv")).read().split("\n")
    head = lines[0].split("\t")
    return lines[0] + "\n" + "".join("%s\t%s\n" % (l.split("\t")[0], "\t".join([fill] * (len(head) - 1))) for l in lines[1:] if l)


BATTLE = [1200, 1500, 1600, 2000, 2200]

# 1. exports
tm = [f for f in os.listdir(os.path.join(base, "tilemaps")) if f.endswith(".tsv")]
check(len(tm) == 82 and os.path.exists(os.path.join(base, "tilemaps", "tilemaps.ini")), "install exports %d tilemaps and tilemaps.ini" % len(tm))
for f in ("tables/pal_mode7.tsv", "tables/pal_effect.tsv", "graphics/backdrop_00.png", "graphics/menu_panel_tiles.png", "graphics/cloud_backdrop.png", "graphics/town_backdrop.png"):
    check(os.path.exists(os.path.join(base, f)), "install exports " + f)

# 2. tilemaps in the battle
none = make("none", {}, "")
ref, _ = shots(none, "ogre.state", 2300, BATTLE)
again, _ = shots(make("none2", {}, ""), "ogre.state", 2300, BATTLE)
check(ref == again, "two runs without a mod give the same screens")
ex = os.path.join(repo, "examples", "mods", "own-backdrop")
files = {}
subprocess.run([sys.executable, "-I", os.path.join(ex, "gen.py"), os.path.join(tmp, "b.tsv"), os.path.join(tmp, "f.tsv")], check=True)
files = {"b.tsv": open(os.path.join(tmp, "b.tsv")).read(), "f.tsv": open(os.path.join(tmp, "f.tsv")).read()}
both, out = shots(make("both", files, "[tilemap]\nname = tilemap_021\nfile = b.tsv\n[tilemap]\nname = tilemap_019\nfile = f.tsv\n"), "ogre.state", 2300, BATTLE)
check("applied" in out and all(a != b for a, b in zip(ref, both)), "own-backdrop: every battle screen differs from the run without the mod")
one, _ = shots(make("lay", files, "[tilemap]\nname = tilemap_021\nfile = b.tsv\n"), "ogre.state", 2300, [1500])
two, _ = shots(make("flo", files, "[tilemap]\nname = tilemap_019\nfile = f.tsv\n"), "ogre.state", 2300, [1500])
check(one[0] != ref[1] and two[0] != ref[1] and one[0] != two[0], "tilemap_021 (screen layout) and tilemap_019 (floor) each change the screen on their own")
same = open(os.path.join(base, "tilemaps", "tilemap_021.tsv")).read()
unch, _ = shots(make("same", {"s.tsv": same}, "[tilemap]\nname = tilemap_021\nfile = s.tsv\n"), "ogre.state", 2300, BATTLE)
check(unch == ref, "a tilemap replaced by its own exported text gives the original screens")

# 2b. backdrop tile sheet, seen through picture 0 (see docs/GRAPHICS.md 3.4 and 3.10)
def png(path, w, h, idx):
    rows = b"".join(b"\x00" + bytes([idx]) * w for _ in range(h))
    pal = bytes(c for i in range(256) for c in (i, (i * 7) % 256, 255 - i))

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0)) + chunk(b"PLTE", pal)
                           + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


EV = "script S88E4\n    if_not_flag 214 done\n    show_picture 00\n    say 5\ndone:\n    end\n"


def scene(name, png_file):
    ini = "[events]\nfile = e.txt\n" + ("[graphics]\nname = backdrop_00\nfile = x.png\n" if png_file else "")
    root = make(name, {"e.txt": EV}, ini)
    if png_file == "flat":
        png(os.path.join(root, "mods", "m", "x.png"), 128, 128, 3)
    elif png_file == "same":
        shutil.copy(os.path.join(base, "graphics", "backdrop_00.png"), os.path.join(root, "mods", "m", "x.png"))
    return shots(root, "ogre.state", 120, [100], extra=["--poke16", "1:8F1C=1"])[0][0]


s0, s1, s2 = scene("bd0", None), scene("bd1", "flat"), scene("bd2", "same")
check(s0 != s1, "backdrop_00 replaced by a flat image: picture 0 looks different")
check(s0 == s2, "backdrop_00 replaced by its own exported PNG: picture 0 looks the same")

# 2c. the desk and book art of the battle screen is the sheet menu_panel_tiles (128x240, block 0xC0BFF): a flat fill shows on every battle
# screen; the sheet replaced by its own exported PNG leaves the screens as they were
GI = "[graphics]\nname = menu_panel_tiles\nfile = x.png\n"
desk = make("desk", {}, GI)
png(os.path.join(desk, "mods", "m", "x.png"), 128, 240, 3)
dflat, out = shots(desk, "ogre.state", 2300, BATTLE)
check(all(a != b for a, b in zip(ref, dflat)), "menu_panel_tiles replaced by a flat image: every battle screen differs (desk and books)")
dsame = make("desk2", {}, GI)
shutil.copy(os.path.join(base, "graphics", "menu_panel_tiles.png"), os.path.join(dsame, "mods", "m", "x.png"))
dunch, _ = shots(dsame, "ogre.state", 2300, BATTLE)
check(dunch == ref, "menu_panel_tiles replaced by its own exported PNG gives the original battle screens")

# 3. effect palette
eff, out = shots(make("eff", {"e.tsv": tsv("pal_effect", "#00FF00")}, "[table]\nschema = pal_effect\nfile = e.tsv\n"), "ogre.state", 2300, BATTLE)
check(sum(a != b for a, b in zip(ref, eff)) >= 2, "pal_effect: spell effects show the new colours (%d of %d shots differ)" % (sum(a != b for a, b in zip(ref, eff)), len(BATTLE)))

# 4. Mode 7 palette
M7 = [100, 300, 500, 700]
SC = "30 33 A\n150 153 A\n250 253 A\n"
m0, _ = shots(make("m70", {}, ""), "worldmap.state", 750, M7, SC)
m1, _ = shots(make("m71", {"m.tsv": tsv("pal_mode7", "#FF0000")}, "[table]\nschema = pal_mode7\nfile = m.tsv\n"), "worldmap.state", 750, M7, SC)
check(m0[:2] == m1[:2] and m0[2] != m1[2] and m0[3] != m1[3], "pal_mode7: the stage map shows the new colours (same before the map loads, different after)")

# 5. errors
lines = same.split("\n")
bad = "\n".join(lines[:3] + [lines[3].replace(lines[3].split("\t")[2], "12G4", 1)] + lines[4:])
few = "\n".join(lines[:-3]) + "\n"
many = same + "0000\n"
for tag, text, want in (("bad", bad, "t.tsv:4:"), ("few", few, "cells found"), ("many", many, "too many cells")):
    r = subprocess.run([exe, "--data", make("e" + tag, {"t.tsv": text}, "[tilemap]\nname = tilemap_021\nfile = t.tsv\n"), "--check-mods"], capture_output=True, text=True)
    o = r.stdout + r.stderr
    check(r.returncode != 0 and "mods/m/t.tsv:" in o and want in o, "error (%s) names the file and line: %s" % (tag, [l for l in o.split("\n") if "t.tsv" in l][:1]))
root = make("eunk", {"t.tsv": same}, "\n[tilemap]\nname = tilemap_999\nfile = t.tsv\n")
r = subprocess.run([exe, "--data", root, "--check-mods"], capture_output=True, text=True)
check(r.returncode != 0 and "mod.ini:5" in r.stdout + r.stderr and "tilemap_999" in r.stdout + r.stderr, "an unknown tilemap name names mod.ini and the line")

# 6. --check-mods lists the tilemaps
root = make("cm", files, "[tilemap]\nname = tilemap_021\nfile = b.tsv\n[tilemap]\nname = tilemap_019\nfile = f.tsv\n")
r = subprocess.run([exe, "--data", root, "--check-mods"], capture_output=True, text=True)
o = r.stdout + r.stderr
check(r.returncode == 0 and "tilemap" in o and "tilemap_021" in o and "tilemap_019" in o, "--check-mods lists the tilemaps")

# 7. recompiled == interpreter
if recomp:
    logs = []
    for e, flag in ((exe, "--interp"), (recomp, None), (recomp, "--interp")):
        a = [e, "--data", os.path.join(tmp, "both"), "--user", os.path.join(tmp, "both", "user"), "--no-sram", "--headless", "600", "--load-state",
             os.path.join(sdir, "ogre.state"), "--auto-dismiss", "--hash"] + ([flag] if flag else [])
        logs.append(subprocess.run(a, capture_output=True, text=True, timeout=900).stdout)
    check(logs[0].count("\n") >= 600 and logs[0] == logs[1] == logs[2], "recompiled and --interp hashes are identical with the tilemaps (600 frames)")
else:
    print("skipped: recompiled build not given")

shutil.rmtree(tmp, ignore_errors=True)
sys.exit(1 if fail else 0)
