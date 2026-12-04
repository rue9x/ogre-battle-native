#!/usr/bin/env python3
"""The added songs (OGRE-113, OGRE-132, docs/AUDIO.md 1). Usage: run_new_song_check.py <root> <exe> <install-dir>

Needs a real install. The example mod examples/mods/new-song adds song 33 (upload id 37) and makes the title screen play it.
  * the title screen asks upload 37 (`--trace-call 0C:8062`, A = 0025) and the sound RAM at $3400-$4DB3 afterwards equals the
    sound RAM of a run where the same listing replaces song 0 (the original upload path, upload 4), so the bytes uploaded are
    the assembled listing;
  * the same mod without the scene_music row: the title screen asks upload 4 and the sound RAM equals the one of a run
    without mods (an original song still plays unchanged);
  * a scene_music row naming upload 37 without a [song] 33 section is an error naming the file and line.
"""
import os, re, shutil, subprocess, sys, tempfile

root, exe, inst = sys.argv[1:4]
ex = os.path.join(root, "examples", "mods", "new-song")
fail = 0
tmp = tempfile.mkdtemp(prefix="ogre_newsong_")
FRAMES, DUMP = 1300, 1250


def check(name, ok, info=""):
    global fail
    print("%-72s %s %s" % (name, "ok" if ok else "FAIL", info))
    fail += not ok


def game(name, mod_ini=None, files=None):
    d = os.path.join(tmp, name)
    os.makedirs(d)
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(d, "data"))
    cmd = [exe, "--data", d, "--user", os.path.join(d, "u"), "--no-sram", "--headless", str(FRAMES), "--trace-call", "0C:8062"]
    if mod_ini is None:
        cmd.append("--no-mods")
    else:
        cmd.append("--interp")
        os.makedirs(os.path.join(d, "mods", "t"))
        open(os.path.join(d, "mods", "t", "mod.ini"), "w").write(mod_ini)
        for f in files or ["tune.txt"]:
            shutil.copy(os.path.join(tmp if f.startswith("scene_music4") or f == "scene_music38.tsv" else ex, f), os.path.join(d, "mods", "t", f))
    dump = os.path.join(d, "aram.bin")
    cmd += ["--dump-apu", "%d:%s" % (DUMP, dump)]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
    ups = [int(a, 16) & 255 for a in re.findall(r"call 0C:8062 frame \d+ A=([0-9A-F]{4})", r.stderr) if True]
    frames = [int(f) for f in re.findall(r"call 0C:8062 frame (\d+) A=", r.stderr)]
    aram = open(dump, "rb").read() if os.path.exists(dump) else None
    return r, list(zip(frames, ups)), aram


SONG = slice(0x3400, 0x4DB4)
try:
    r, up, new = game("new", open(os.path.join(ex, "mod.ini")).read(), ["tune.txt", "tune2.txt", "scene_music.tsv"])
    check("example mod loads", r.returncode == 0 and new is not None, r.stderr[-300:] if r.returncode else "")
    check("title screen asks upload 37", any(f > 900 and a == 37 for f, a in up), str(up))
    r, up, ref = game("ref", "[mod]\nname = t\n\n[song]\nfile = tune.txt\nsong = 0\n")
    check("reference run (listing as song 0) asks upload 4 at the title screen", any(f > 900 and a == 4 for f, a in up), str(up))
    check("sound RAM $3400-$4DB3 of the new song equals the assembled listing", new and ref and new[SONG] == ref[SONG] and any(new[SONG]))
    r, up, nt = game("nt", "[mod]\nname = t\n\n[song]\nfile = tune.txt\nsong = 33\n")
    r2, up2, orig = game("orig")
    check("with the song added, the title screen still asks upload 4", any(f > 900 and a == 4 for f, a in up), str(up))
    check("an original song is unchanged with the mod loaded", nt and orig and nt[SONG] == orig[SONG] and any(orig[SONG]))
    # two added songs (OGRE-132): the same scene row names upload 38 = song 34 (tune2) in one run and upload 40 = song 36 in another
    two = "[mod]\nname = t\n\n[song]\nfile = tune.txt\nsong = 33\n\n[song]\nfile = tune2.txt\nsong = 34\n\n[table]\nfile = %s\nschema = scene_music\n"
    open(os.path.join(tmp, "scene_music38.tsv"), "w").write(open(os.path.join(ex, "scene_music.tsv")).read().replace("37", "38"))
    open(os.path.join(tmp, "scene_music40.tsv"), "w").write(open(os.path.join(ex, "scene_music.tsv")).read().replace("37", "40"))
    r, up, s38 = game("s38", two % "scene_music38.tsv", ["tune.txt", "tune2.txt", "scene_music38.tsv"])
    check("title scene row naming upload 38 asks upload 38", any(f > 900 and a == 38 for f, a in up), str(up))
    r, up, ref2 = game("ref2", "[mod]\nname = t\n\n[song]\nfile = tune2.txt\nsong = 0\n", ["tune2.txt"])
    check("sound RAM of upload 38 equals tune2 assembled as song 0 (and differs from tune)",
          s38 and ref2 and s38[SONG] == ref2[SONG] and s38[SONG] != ref[SONG])
    four = ("[mod]\nname = t\n\n[song]\nfile = tune2.txt\nsong = 33\n\n[song]\nfile = tune2.txt\nsong = 34\n\n[song]\nfile = tune2.txt\nsong = 35\n\n"
            "[song]\nfile = tune.txt\nsong = 36\n\n[table]\nfile = scene_music40.tsv\nschema = scene_music\n")
    r, up, s40 = game("s40", four, ["tune.txt", "tune2.txt", "scene_music40.tsv"])
    check("title scene row naming upload 40 asks upload 40", any(f > 900 and a == 40 for f, a in up), str(up))
    check("sound RAM of upload 40 equals tune assembled as song 0", s40 and s40[SONG] == ref[SONG])
    r, up, _ = game("bad", "[mod]\nname = t\n\n[table]\nfile = scene_music.tsv\nschema = scene_music\n", ["scene_music.tsv"])
    check("upload 37 without [song] 33 is an error naming file and line",
          r.returncode != 0 and "scene_music.tsv:2" in r.stderr and "upload id 37" in r.stderr, r.stderr[-200:])
finally:
    shutil.rmtree(tmp, ignore_errors=True)
sys.exit(1 if fail else 0)
