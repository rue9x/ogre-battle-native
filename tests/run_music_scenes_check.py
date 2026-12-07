#!/usr/bin/env python3
"""Where the songs play (OGRE-76, docs/AUDIO.md 3c). Usage: run_music_scenes_check.py <root> <ogre-exe> <install-dir> <ogre.state>

Needs a real install and the repo-root save state ogre.state (the user's own files, never in the repo). Every check reads
the upload id the game asks for (`--trace-call 0C:8062`, A low byte = song + 4) or the scene routine entry (`05:AA7F`,
`05:AAA1`, `05:9ECC`); nothing of the game's audio is read or stored. Checks:
  * title screen: scene song 05:AD28 (scene_music 1), upload 4;
  * attract demo (about 4700 idle frames): upload 5 with head 2 from 07:E0CA;
  * a town visit (the lord at the headquarters) starts no song;
  * the scripted battle: event opcode 52 (begin_battle) sets $1667, the next opcode 53 plays upload 14 (song 10);
  * Rest in Peace: bit 0 of $08FA, scene 05:9ECC, upload 21 (song 17);
  * MUSIC MODE: all 24 lines play upload = song + 4 (table in AUDIO.md 3c);
  * the stage 0 clear (tools/stage_route.py, mouse route): Thrill of Liberation (05:8971, scene_music 20, upload 18),
    Morning Star with the stage number forced to 24 (scene_music 21, upload 19), then A Brief Respite (04:AAFB, upload 22);
  * the ending credits (05:AA7F with A = $17) play upload 24;
  * a scene_music mod row changes the song of Rest in Peace.
About 2 minutes.
"""
import os, re, shutil, subprocess, sys, tempfile

root, exe, inst, state = sys.argv[1:5]
sys.path.insert(0, os.path.join(root, "tools"))
import late_states as L   # noqa: E402
import stage_route as R   # noqa: E402

fail = 0


def check(name, ok, info=""):
    global fail
    print("%-62s %s %s" % (name, "ok" if ok else "FAIL", info))
    fail += not ok


def calls(log, addr):
    """[(frame, A)] of every entry of the routine `addr` in the trace log."""
    return [(int(f), int(a, 16)) for f, a in re.findall(r"call %s frame (\d+) A=([0-9A-F]{4})" % addr, log)]


tmp = tempfile.mkdtemp(prefix="ogre_music_")


def game(frames, flags, load=None, script=None, mods=None, name_clicks=False, trace=("0C:8062",)):
    d = tempfile.mkdtemp(dir=tmp)
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(d, "data"))
    cmd = [exe, "--data", d, "--user", os.path.join(d, "u"), "--no-sram", "--headless", str(frames)]
    if mods:
        cmd.append("--interp")
        os.makedirs(os.path.join(d, "mods", "t"))
        for fn, text in mods.items():
            open(os.path.join(d, "mods", "t", fn), "w").write(text)
    else:
        cmd.append("--no-mods")
    if load:
        cmd += ["--load-state", load]
    if script:
        cmd += ["--script", script]
    if name_clicks:
        for a in L.name_clicks("AAA"):
            cmd += a.split("=", 1)
    for t in trace:
        cmd += ["--trace-call", t]
    cmd += flags
    return subprocess.run(cmd, capture_output=True, text=True, timeout=900).stderr


try:
    # title screen and attract demo, cold boot, no input
    err = game(5100, [], trace=("0C:8062", "05:AA7F", "07:E0CA"))
    up = calls(err, "0C:8062")
    t = [f for f, a in calls(err, "05:AA7F") if a == 1]
    check("title: scene_music 1 (05:AD28, A = 1) asks upload 4", bool(t) and any(f == t[0] and a & 255 == 4 for f, a in up), str(t))
    check("attract demo: upload 5 after about 4700 frames, head 2", any(f > 4000 and a == 0x0205 for f, a in up), str(up[-2:]))

    # the scripted battle ($1667): begin_battle then play_scene_song in the stage 0 boss-meeting script
    body = "script S88E4\n    begin_battle\n    play_scene_song\n    end\n"
    err = game(900, ["--auto-dismiss", "--poke16", "1:8F1C=1"], load=state, trace=("0C:8062", "05:AAA1", "05:C132"),
               mods={"mod.ini": "[mod]\nname = t\n\n[events]\nfile = e.txt\n", "e.txt": body})
    check("scripted battle: scene_music index 12 played (05:AAA1 A = $0C)", any(a == 0x0C for f, a in calls(err, "05:AAA1")))
    check("scripted battle: upload 14 (song 10)", any(a & 255 == 14 for f, a in calls(err, "0C:8062")))

    # Rest in Peace: bit 0 of $08FA on the stage 0 map (cold boot); and a scene_music mod row changes it
    stage = os.path.join(tmp, "stage.script")
    L.write_script(stage, mash_until=7200, extra=["7300 7303 B", "8000 8003 B", "8250 8253 A"])
    flags = ["--poke16", "9900:8FA=1"]
    err = game(10000, flags, script=stage, name_clicks=True, trace=("0C:8062", "05:9ECC"))
    check("Rest in Peace: scene 05:9ECC runs and asks upload 21", bool(calls(err, "05:9ECC")) and
          any(f > 9000 and a & 255 == 21 for f, a in calls(err, "0C:8062")))
    tsv = open(os.path.join(inst, "data", "base", "tables", "scene_music.tsv")).read().splitlines()
    tsv = [(l if not l.startswith("25\t") else "25\t9\t1") for l in tsv]
    err = game(10000, flags, script=stage, name_clicks=True, trace=("0C:8062", "05:9ECC"),
               mods={"mod.ini": "[mod]\nname = t\n\n[table]\nfile = s.tsv\nschema = scene_music\n", "s.tsv": "\n".join(tsv) + "\n"})
    up = [a & 255 for f, a in calls(err, "0C:8062") if f > 9000]
    check("scene_music mod row 25 = upload 9: Rest in Peace plays it", up[:1] == [9], str(up))

    # town visit: the lord at the headquarters of stage 0 starts no song
    script = os.path.join(tmp, "town.script")
    L.write_script(script, mash_until=7200, extra=["7300 7303 B", "8000 8003 B", "8250 8253 A"] +
                   ["%d %d A" % (f, f + 3) for f in range(9500, 10300, 60)])
    err = game(10600, ["--auto-dismiss"], script=script, name_clicks=True, trace=("0C:8062", "05:B801", "05:AA7F"))
    visit = calls(err, "05:B801")
    check("town visit: the town script runs (05:B801)", bool(visit))
    f0 = visit[0][0] if visit else 0
    check("town visit: no song is started within 600 frames after it",
          not [f for f, a in calls(err, "0C:8062") + calls(err, "05:AA7F") if f0 - 20 <= f <= f0 + 600])

    # MUSIC MODE: every line
    L.music(exe, inst, tmp)
    ms = os.path.join(tmp, "music.state")
    want = [4, 5, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 23, 8, 15, 16, 17, 17, 17, 18, 19, 20, 21, 22]
    got = []
    for line in range(1, 25):
        flags = []
        for i in range(line - 1):
            flags += ["--click", "%d:128,92,d" % (5 + i * 3)]
        flags += ["--click", "%d:128,92" % (20 + line * 5)]
        e = game(60 + line * 5, flags, load=ms)
        c = calls(e, "0C:8062")
        got.append(c[0][1] & 255 if c else None)
    check("MUSIC MODE: the 24 lines play uploads of AUDIO.md 3c", got == want, str(got))

    # the stage clear of stage 0 (mouse route, about 1 minute each): liberation song, Morning Star (stage 24), Brief Respite
    def route(frames, extra):
        d = tempfile.mkdtemp(dir=tmp)
        return R.run(exe, os.path.abspath(inst), d, frames=frames, extra=extra)
    trace = ["--trace-call", "05:8971", "--trace-call", "05:AA7F", "--trace-call", "0C:8062", "--trace-call", "04:AAFB"]
    err = route(R.STAGE0_FRAMES, trace)
    lib = [f for f, a in calls(err, "05:8971")]
    check("liberation: 05:8971 runs once at the stage clear", len(lib) == 1, str(lib))
    f0 = lib[0] if lib else 0
    check("liberation: scene_music 20 (05:AA7F A = $14) at once", (f0, 0x14) in calls(err, "05:AA7F"))
    check("liberation: it asks upload 18 (song 14)", any(f0 <= f <= f0 + 200 and a & 255 == 18 for f, a in calls(err, "0C:8062")))
    resp = [f for f, a in calls(err, "04:AAFB")]
    check("Brief Respite: 04:AAFB, then upload 22 (song 18)", bool(resp) and any(resp[0] <= f <= resp[0] + 20 and a & 255 == 22
                                                                          for f, a in calls(err, "0C:8062")), str(resp))
    err = route(f0 + 300, ["--poke16", "%d:15FC=24" % (f0 - 56)] + trace) if f0 else ""
    check("Morning Star: stage 24 gives scene_music 21 (A = $15) and upload 19",
          (f0, 0x15) in calls(err, "05:AA7F") and any(f0 <= f <= f0 + 200 and a & 255 == 19 for f, a in calls(err, "0C:8062")))

    # ending credits: the stage 29 clear, then the ending script and the credits (tools/late_states.py, about 40 s)
    script = os.path.join(tmp, "ending.script")
    L.write_script(script, mash_until=7200, extra=["7300 7303 B", "7800 7803 A"])
    err = L.run(exe, inst, tmp, 18510, script, "FIRESEAL", flags=["--auto-dismiss", "--hold16", "8300-18510:EFE=65535",
                "--trace-call", "05:AA7F", "--trace-call", "0C:8062", "--trace-call", "05:C897"])
    late = [(f, a) for f, a in calls(err, "05:AA7F") if f > 16000]
    check("ending: credits scene song (05:AA7F A = $17) after the ending script", any(a == 0x17 for f, a in late), str(late))
    check("ending: it asks upload 24", any(f > 16000 and a & 255 == 24 for f, a in calls(err, "0C:8062")))
finally:
    shutil.rmtree(tmp, ignore_errors=True)
sys.exit(1 if fail else 0)
