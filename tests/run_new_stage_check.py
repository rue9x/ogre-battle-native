#!/usr/bin/env python3
"""A stage added by a mod, in game (OGRE-68, OGRE-71, docs/CAMPAIGN.md "Adding a stage").
Usage: run_new_stage_check.py <repo-root> <ogre-exe> <install-dir> [recompiled-ogre-exe] [ogre.state]

Needs an install made from your own ROM (never the ROM itself) and no save state for the main part: every run starts from a
cold boot with the scripted new-game route of tools/late_states.py (START, A through the Tarot questions, B on the army screen
opens the world-map scroll). The example mod examples/mods/new-stage is generated into a temporary install. Checks, by WRAM
and by the traces of the game's own routines:

  1. stage 0 not cleared: the new stage's marker is hidden (7F:701D = 0)
  2. stage 0 cleared: the marker is selectable (7F:701D = 1) and the cursor over it shows its label
  3. started: stage 1 is the base (the game sees $15FC = 1), the overlay flag is set, the roster pointer is the window
     (05:6000), the first unit has the mod's class, the map has the mod's pond, the scene card has the mod's title
  4. the story (OGRE-71): the opening script of the mod runs (05:C132 at 07:6001) and shows its own lines 100..102 of its own
     dialogue block (the cache holds "Orrin" on top of stage 1's lines); the song of the mod plays (upload 9, the base stage has 8); the
     town records are the mod's (count, population, names in bank 09); a town visit (A pressed on the Lord at the headquarters)
     runs the mod's town 0 script (07:600B)
  5. cleared (boss slots held empty): the stage clear runs, the world map takes the new stage's flag out again: the
     overlay flag is clear, the new stage is cleared (state 2), the base stage's own flag is as before, and the world-map
     cursor sits on the new stage's own location (label frame 40)
  6. the Data Save after the stage keeps the overlay's flags; Continue from that slot gives the same world map
  7. a save state taken during the stage, loaded in a new run, plays on and clears the same way
  8. the base stage played normally with the mod installed: no overlay, its own dialogue, towns and song
  9. with ogre.state (optional 5th argument): a boss meeting (the unit meets enemy unit $14) runs the mod's own script and shows
     its own dialogue; without the overlay the original script runs
 8b. (OGRE-89) the encounter routine creates units of the mod's own encounter row on the new stage and of stage 1's own on the base stage
 8c. (OGRE-91) the stage loader copies the mod's unit count and slot list on the new stage and the base stage's own on the base stage
 8d. (OGRE-90) tiles_from: the terrain table 7F:C000 the stage loader builds from the graphics record of the stage is the chosen
     stage's on the new stage (equal to a new stage whose base is that stage), stage 1's own without the key and on the base stage
 10. with a recompiled build (optional 4th argument) the per-frame hashes equal those of --interp for the route to the
     stage start, the opening and a town visit
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

root, exe, install = sys.argv[1], sys.argv[2], sys.argv[3]
recomp = sys.argv[4] if len(sys.argv) > 4 and sys.argv[4] else None
state = sys.argv[5] if len(sys.argv) > 5 and sys.argv[5] else None
sys.path.insert(0, os.path.join(root, "tools"))
import late_states as L   # noqa: E402

fail = 0


def check(cond, msg):
    global fail
    if not cond:
        fail += 1
        print("FAIL:", msg)
    else:
        print("ok:", msg)


tmp = tempfile.mkdtemp()
inst = os.path.join(tmp, "inst")
os.makedirs(os.path.join(inst, "mods"))
os.symlink(os.path.join(install, "data"), os.path.join(inst, "data"))
shutil.copytree(os.path.join(root, "examples", "mods", "new-stage"), os.path.join(inst, "mods", "new-stage"))
r = subprocess.run([sys.executable, "-I", "gen.py", "map.tsv", "units.tsv", install], cwd=os.path.join(inst, "mods", "new-stage"),
                   capture_output=True, text=True)
if r.returncode:
    sys.exit("gen.py failed: " + r.stderr)

STATES = 0x10000 + 0x7000          # 7F:7000 + stage
OBJ_STATE = STATES + 29            # the new stage's location (object 32)
ACTIVE, CLEARED, SAVED = 0x8F1F, 0x8F20, 0x8F21
# route: B closes the scroll menu, LEFT / DOWN move the cursor from Warren (240,104) to the new location (216,150), A starts
ROUTE = ["7300 7303 B", "8000 8003 B", "8100 8112 LEFT", "8120 8140 DOWN", "8250 8253 A"]
# the same for stage 1 itself, which is at (240,120): 16 pixels down
ROUTE_BASE = ["7300 7303 B", "8000 8003 B", "8120 8131 DOWN", "8250 8253 A"]
STAGE_FRAME = 8800                 # the stage is loaded and running (the opening starts at about 9100)
# the example's scripts, from the start of the bank 07 window: a script that only ends, opening_scene (4 bytes), boss_meeting (4),
# after_battle (2), hq_visit
OPENING, HQ_VISIT = "6001", "600B"
MASH = ["%d %d A" % (f, f + 3) for f in range(9500, 12000, 60)]


def run(name, frames, extra_script=(), flags=(), mash=7200, user=None, sram=False, exe_path=None, data=None, clicks=True,
        route=ROUTE):
    out = os.path.join(tmp, name)
    os.makedirs(out)
    script = os.path.join(out, "script")
    L.write_script(script, mash_until=mash, extra=list(route) + list(extra_script))
    cmd = [exe_path or exe, "--data", data or inst, "--user", user or os.path.join(out, "user"), "--headless", str(frames),
           "--script", script, "--dump-wram", os.path.join(out, "wram")]
    if not sram:
        cmd.append("--no-sram")
    if clicks:
        for a in L.name_clicks("AAA"):
            cmd += a.split("=", 1)
    cmd += list(flags)
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=1500)
    wram = open(os.path.join(out, "wram"), "rb").read() if os.path.exists(os.path.join(out, "wram")) else b""
    return wram, p.stdout, p.stderr, out


def read_png_text(path):
    return os.path.exists(path) and os.path.getsize(path) > 0


def says(log):
    return [int(x, 16) & 0xFF for x in re.findall(r"call 05:BF93 .* A=([0-9A-F]{4}) ", log)]


def scripts(log):
    return re.findall(r"call 05:C132 .* X=([0-9A-F]{4}) ", log)


def uploads(log, after=8000):
    return [int(a, 16) & 0xFF for f, a in re.findall(r"call 0C:8062 frame (\d+) A=([0-9A-F]{4}) ", log) if int(f) > after]


def word(w, a):
    return w[a] | w[a + 1] << 8


# 1. stage 0 not cleared
w, _, err, _ = run("hidden", 8260)
check("mod: New Stage (new-stage): applied" in err, "the mod applies")
check(w[OBJ_STATE] == 0, "stage 0 not cleared: the new stage's marker is hidden (7F:701D = 0)")

# 2. stage 0 cleared: selectable, label shown under the cursor
shot2 = os.path.join(tmp, "label.png")
w, _, err, _ = run("visible", 8245, flags=["--poke16", "7250:1723=1", "--shot", "8240:" + shot2])
check(w[OBJ_STATE] == 1, "stage 0 cleared: the new stage's marker is selectable (7F:701D = 1)")
check(w[0x412] == 40, "the cursor over the new location shows label frame 40 ($0412 = %d)" % w[0x412])
check(read_png_text(shot2), "screenshot of the label written")

# 3. started, 4. the story: opening, song, towns, a town visit
shot3 = os.path.join(tmp, "card.png")
w, _, err, _ = run("started", 10500, extra_script=MASH,
                   flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--shot", "8570:" + shot3, "--trace-call", "05:8299",
                          "--trace-call", "05:C132", "--trace-call", "05:BF93", "--trace-call", "0C:8062"])
check(w[0x15FC] == 1, "the game sees the base stage ($15FC = %d)" % w[0x15FC])
check(w[ACTIVE] == 1 and w[CLEARED] == 0, "overlay flags: active, not cleared")
check(w[0x15FE] == 0x00 and w[0x15FF] == 0x60, "the roster pointer is the window (05:6000)")
check(w[0x7BA + 100] == 24, "unit slot 100 has the class of the mod's first roster record (%d)" % w[0x7BA + 100])
check("Y=6000" in err, "the unit creation routine read the record from the window")
sea = 0x10000 + 0x8000
check(all(w[sea + 128 * 14 + x] == 1 for x in range(20, 25)), "the map has the mod's pond (sea tiles)")
check(read_png_text(shot3), "screenshot of the scene card written (title Ripples)")
sc = scripts(err)
check(OPENING in sc, "the opening script of the mod ran from the window (07:%s), scripts run: %s" % (OPENING, sc[:3]))
check(says(err)[:3] == [100, 101, 102], "the opening showed the mod's lines 100, 101, 102 (%s)" % says(err)[:3])
check(w[0x8F23] & 2, "the opening is marked as shown for this visit (bit 1 of 7E:8F23)")
dlg = bytes(w[0xD028:0xD028 + 9000])
check(b"Orrin" in dlg and b"Mira:The pond" in dlg and b"Usar" in dlg, "the dialogue block in memory is the mod's (own lines on top of stage 1's)")
check(uploads(err) and uploads(err)[0] == 9, "the stage plays the song of the mod (upload %s, the base stage has 8)" % uploads(err)[:2])
check(w[0x1603] == 5 and word(w, 0x1BAD) == 9100 and w[0x1BFD] == 70, "the town records are the mod's (count %d, first population %d)" %
      (w[0x1603], word(w, 0x1BAD)))
check(word(w, 0x1B85) >= 0x6000 and word(w, 0x1B85) < 0x8000, "the town names point into the overlay window (%04X)" % word(w, 0x1B85))
check(w[0x1C25 + 4] == 1, "the third town has shop number 1")
check(HQ_VISIT in sc[1:], "a town visit runs the mod's town 0 script (07:%s)" % HQ_VISIT)
base_w, _, _, _ = run("base_nomods", STAGE_FRAME, flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--no-mods"],
                      extra_script=[])   # the same keys without the mod: the cursor does not reach a location, so no stage starts
check(base_w[0x15FC] == 0 and base_w[ACTIVE] == 0, "without the mod nothing of the new stage exists")

# 8. the base stage, played normally with the mod installed
w, _, err, _ = run("base", 10200, route=ROUTE_BASE, extra_script=MASH,
                   flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--trace-call", "05:C132", "--trace-call", "0C:8062"])
check(w[0x15FC] == 1 and w[ACTIVE] == 0, "base stage 1 started normally: no overlay ($15FC = %d)" % w[0x15FC])
check(OPENING not in scripts(err) and HQ_VISIT not in scripts(err), "the mod's scripts did not run in the base stage (%s)" % scripts(err)[:3])
check(w[0x1603] == 5 and word(w, 0x1BAD) == 9962 and word(w, 0x1B85) >= 0x8000, "base stage: its own town records (population %d)" % word(w, 0x1BAD))
check(uploads(err) and uploads(err)[0] == 8, "base stage: its own song (upload %s)" % uploads(err)[:2])
check(b"Orrin" not in bytes(w[0xD028:0xD028 + 9000]), "base stage: none of the mod's dialogue")
check(w[0x7BA + 100] != 24 and w[0x15FE] | w[0x15FF] << 8 != 0x6000, "base stage: its own roster")

# 8b. random encounters (OGRE-89): the game's encounter routine 05:91E8 picks one of the three records at the row pointer read
# from 05:D38F (+ 2 * stage) and creates the unit through 05:916D with A = the record's class. The example's row has classes 38,
# 63, 49; stage 1's own row has 37, 62, 48. Eight calls at frames after the stage started, the classes read from the trace.
def encounter_classes(log):
    return [int(a, 16) & 0xFF for a in re.findall(r"call 05:916D .* A=([0-9A-F]{4}) ", log)]


calls = []
for i in range(8):
    calls += ["--call", "%d:05:91E8:0:6E:0" % (10300 + 30 * i)]
w, _, err, _ = run("enc_mod", 10700, extra_script=MASH,
                   flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--trace-call", "05:916D"] + calls)
cl = encounter_classes(err)
check(w[ACTIVE] == 1 and len(cl) == 8 and set(cl) <= {38, 63, 49} and len(set(cl)) >= 2,
      "new stage: the encounter units come from the mod's row (classes %s)" % cl)
w, _, err, _ = run("enc_base", 10700, route=ROUTE_BASE, extra_script=MASH,
                   flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--trace-call", "05:916D"] + calls)
cl = encounter_classes(err)
check(w[ACTIVE] == 0 and len(cl) == 8 and set(cl) <= {37, 62, 48} and len(set(cl)) >= 2,
      "base stage afterwards: its own encounters (classes %s)" % cl)

# 8c. unit count and slot list (OGRE-91): the stage loader 05:8000 copies 05:D425 to $1632 and the 10 (x, y) words of the list at
# 05:D3CB to $1CC7 / $1CDB. The example counts 3 units and its slots are stage 1's with x + 32; stage 1 counts 6 and starts (6304, 4448).
w, _, _, _ = run("slots_mod", 10200, extra_script=MASH, flags=["--poke16", "7250:1723=1", "--auto-dismiss"])
check(w[ACTIVE] == 1 and w[0x1632] == 3 and word(w, 0x1CC7) == 6336 and word(w, 0x1CDB) == 4448 and word(w, 0x1CC7 + 18) == 6336,
      "new stage: its own unit count (%d) and slots (%d, %d)" % (w[0x1632], word(w, 0x1CC7), word(w, 0x1CDB)))
w, _, _, _ = run("slots_base", 10200, route=ROUTE_BASE, extra_script=MASH, flags=["--poke16", "7250:1723=1", "--auto-dismiss"])
check(w[ACTIVE] == 0 and w[0x1632] == 6 and word(w, 0x1CC7) == 6304 and word(w, 0x1CDB) == 4448,
      "base stage afterwards: its own unit count (%d) and slots (%d, %d)" % (w[0x1632], word(w, 0x1CC7), word(w, 0x1CDB)))
# 8d. tiles_from (OGRE-90): 00:CFF9 gives stage 1 record 1 and stage 5 record 2, so the terrain table 7F:C000 (256 tiles x 4) differs.
# A: base = 5 (the reference: the loader reads record 2); B: base = 1, tiles_from = 5; C: the example (record 1); D: stage 1 itself.
def variant(name, ini_edit):
    d = os.path.join(tmp, name)
    os.makedirs(os.path.join(d, "mods"))
    os.symlink(os.path.join(install, "data"), os.path.join(d, "data"))
    shutil.copytree(os.path.join(inst, "mods", "new-stage"), os.path.join(d, "mods", "new-stage"), symlinks=True)
    f = os.path.join(d, "mods", "new-stage", "stage.ini")
    text = open(f).read()
    open(f, "w").write(ini_edit(text))
    return d


TERRAIN = 0x1C000
dirA = variant("instA", lambda t: "".join(l for l in t.replace("base = 1", "base = 5").splitlines(True)
                                                      if not l.startswith(("dialogue", "events", "towns", "shops"))))
dirB = variant("instB", lambda t: t.replace("base = 1", "base = 1\ntiles_from = 5"))
terr = {}
for k, d in (("A", dirA), ("B", dirB), ("C", inst)):
    w, _, err, _ = run("tiles" + k, 9200, flags=["--poke16", "7250:1723=1", "--auto-dismiss"], data=d)
    check(len(w) > ACTIVE and w[ACTIVE] == 1, "tiles %s: the new stage is active %s" % (k, err[-300:] if len(w) <= ACTIVE else ""))
    if len(w) <= ACTIVE or w[ACTIVE] != 1:
        print(err[-600:], "$15FC =", w[0x15FC] if len(w) > 0x15FC else None)
        continue
    terr[k] = bytes(w[TERRAIN:TERRAIN + 1024])
w, _, err, _ = run("tilesD", 9200, route=ROUTE_BASE, flags=["--poke16", "7250:1723=1", "--auto-dismiss"])
terr["D"] = bytes(w[TERRAIN:TERRAIN + 1024])
check("A" in terr and any(terr["A"]) and terr["A"] != terr["C"], "stage 5's terrain table differs from stage 1's")
check(terr["B"] == terr["A"], "tiles_from = 5: the new stage has stage 5's terrain table")
check(terr["C"] == terr["D"], "without tiles_from: the base stage's terrain table")

# 8d. stage rule bytes (OGRE-92): 05:8000 copies 05:D173 to $1655 (word), 05:D1AF to $15FD, 05:D407 to $1631; 05:D1CD swaps the first two
# towns of $1A95 / $1B0D. The example sets 5, 2 and no swap (the rating terms stay stage 1's 1: 2 changes the enemy stance rows and the loaded-state run below no longer ends the stage in time); stage 1 has 3, 0, 1 and swaps.
w, _, _, _ = run("rules_mod", 10200, extra_script=MASH, flags=["--poke16", "7250:1723=1", "--auto-dismiss"])
wb, _, _, _ = run("rules_base", 10200, route=ROUTE_BASE, extra_script=MASH, flags=["--poke16", "7250:1723=1", "--auto-dismiss"])
check(w[ACTIVE] == 1 and word(w, 0x1655) == 5 and w[0x15FD] == 2 and w[0x1631] == 1,
      "new stage: its own day limit (%d), time offset (%d) and rating terms (%d, the base value)" % (word(w, 0x1655), w[0x15FD], w[0x1631]))
check(wb[ACTIVE] == 0 and word(wb, 0x1655) == 3 and wb[0x15FD] == 0 and wb[0x1631] == 1,
      "base stage afterwards: its own day limit (%d), time offset (%d) and rating terms (%d, the base value)" % (word(wb, 0x1655), wb[0x15FD], wb[0x1631]))
check(word(w, 0x1A95) == word(wb, 0x1A97) and word(w, 0x1A97) == word(wb, 0x1A95) and word(w, 0x1A95) != word(w, 0x1A97),
      "headquarters order: the new stage does not swap, stage 1 does (%d %d / %d %d)" % (word(w, 0x1A95), word(w, 0x1A97), word(wb, 0x1A95), word(wb, 0x1A97)))

# 5. cleared, 6. Data Save and Continue
usr = os.path.join(tmp, "user_save")
os.makedirs(usr)
w2, _, err, _ = run("cleared", 23000, extra_script=["19200 19203 A", "19500 19503 A", "21000 21003 B", "21600 21603 B"], sram=True, user=usr,
                    flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--hold16", "8700-16000:EFE=65535", "--trace-call", "05:A4D5"])
check("05:A4D5" in err, "the stage clear ran")
check(w2[ACTIVE] == 0 and w2[CLEARED] == 1, "the world map took the new stage out: not active, cleared")
check(w2[0x1723] == 1 and w2[0x1724] == 0, "the base stage's own flag is back ($1724 = %d)" % w2[0x1724])
check(w2[OBJ_STATE] == 2, "the new stage's marker shows cleared (7F:701D = 2)")
check(w2[0x412] == 40 and w2[0x15FC] == 1, "the world-map cursor sits on the new stage (label frame %d), $15FC is the base again" % w2[0x412])
srm = open(os.path.join(usr, "ogre.srm"), "rb").read() if os.path.exists(os.path.join(usr, "ogre.srm")) else b""
side = open(os.path.join(usr, "ogre.srm.mods")).read() if os.path.exists(os.path.join(usr, "ogre.srm.mods")) else ""
check(len(srm) == 8192 and srm[0xA5D] == 0xC0 and "slot 0 new_stage.played 1\n" in side,
      "the Data Save has both stage flags in the slot and the played number in the sidecar (OGRE-129; %r, A5D %02X)" % (side, srm[0xA5D] if srm else 0))
# Continue: title, Continue, slot 1
load_user = os.path.join(tmp, "user_load")
os.makedirs(load_user)
shutil.copy(os.path.join(usr, "ogre.srm"), os.path.join(load_user, "ogre.srm"))
shutil.copy(os.path.join(usr, "ogre.srm.mods"), os.path.join(load_user, "ogre.srm.mods"))
out = os.path.join(tmp, "load")
os.makedirs(out)
script = os.path.join(out, "script")
open(script, "w").write("1200 1230 START\n")
cmd = [exe, "--data", inst, "--user", load_user, "--headless", "4500", "--script", script, "--click", "1750:147,130",
       "--click", "2000:200,130", "--dump-wram", os.path.join(out, "wram")]
subprocess.run(cmd, capture_output=True, text=True, timeout=600)
w3 = open(os.path.join(out, "wram"), "rb").read()
check(w3[ACTIVE] == 0 and w3[CLEARED] == 1 and w3[0x1724] == 0, "Continue from the save: the new stage is cleared, base flag as before")
check(w3[OBJ_STATE] == 2, "Continue from the save: the world map shows the new stage cleared")

# 7. a save state during the stage (after the opening)
st = os.path.join(tmp, "stage.state")
run("midsave", 10000, flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--save-state", "9900:" + st])
out = os.path.join(tmp, "midload")
os.makedirs(out)
script = os.path.join(out, "script")
open(script, "w").write("7500 7503 A\n7800 7803 A\n")
cmd = [exe, "--data", inst, "--user", os.path.join(out, "user"), "--no-sram", "--headless", "9500", "--script", script,
       "--load-state", st, "--auto-dismiss", "--hold16", "1-6500:EFE=65535", "--dump-wram", os.path.join(out, "wram"),
       "--trace-call", "05:A4D5"]
p = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
w4 = open(os.path.join(out, "wram"), "rb").read()
check("05:A4D5" in p.stderr, "loaded save state: the stage clear ran")
check(w4[ACTIVE] == 0 and w4[CLEARED] == 1 and w4[0x1724] == 0 and w4[OBJ_STATE] == 2,
      "loaded save state: cleared, overlay flags and base flag as in the straight run (%d %d %d %d)" % (w4[ACTIVE], w4[CLEARED], w4[0x1724], w4[OBJ_STATE]))

# 9. a boss meeting with the mod's own script and dialogue (needs ogre.state: stage 0 just before the first battle). The test mod
# takes stage 0 as its base and the overlay is switched on by poke ($15FC is already 0): the meeting with enemy unit $14 runs the
# `stage_start` entry, here the mod's script, which shows lines 1..3 of the stage's dialogue block, here the mod's.
if state:
    bm = os.path.join(tmp, "boss")
    os.makedirs(os.path.join(bm, "mods", "t"))
    os.symlink(os.path.join(install, "data"), os.path.join(bm, "data"))
    open(os.path.join(bm, "mods", "t", "mod.ini"), "w").write("[mod]\nname = t\n\n[new_stage]\nfile = stage.ini\n")
    open(os.path.join(bm, "mods", "t", "stage.ini"), "w").write("[stage]\nbase = 0\ndialogue = d.tsv\nevents = e.txt\n")
    open(os.path.join(bm, "mods", "t", "d.tsv"), "w").write("id\ttext\n1\tOrrin:You waded all this way{NL}for a pile of wet stone?\n"
                                                             "2\tOrrin:The Keep floods when I{NL}pull the lever.\n3\tMira:Then we cross the water.\n")
    open(os.path.join(bm, "mods", "t", "e.txt"), "w").write("script boss_meeting\n    say 1\n    say 2\n    say 3\n    end\n\n"
                                                             "tables\nstage_start boss_meeting\n")
    for name, flags in (("boss_mod", ["--poke16", "1:8F1F=1", "--poke16", "1:1666=255"]), ("boss_base", [])):
        o = os.path.join(tmp, name)
        os.makedirs(o)
        cmd = [exe, "--data", bm, "--user", os.path.join(o, "user"), "--no-sram", "--headless", "900", "--load-state", state,
               "--auto-dismiss", "--poke16", "1:8F1C=1", "--dump-wram", os.path.join(o, "wram"), "--trace-call", "05:C132",
               "--trace-call", "05:BF93"] + flags
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
        wb = open(os.path.join(o, "wram"), "rb").read()
        if name == "boss_mod":
            check(scripts(p.stderr)[:1] == ["6001"] and says(p.stderr)[1:3] == [2, 3],
                  "boss meeting: the mod's script runs from the window and shows its lines (%s, %s)" % (scripts(p.stderr)[:1], says(p.stderr)[:3]))
            check(b"Orrin" in bytes(wb[0xD028:0xD028 + 9000]), "boss meeting: the dialogue block in memory is the mod's")
        else:
            check(scripts(p.stderr)[:1] == ["88E4"], "boss meeting without the overlay: the original script (%s)" % scripts(p.stderr)[:1])
            check(b"Orrin" not in bytes(wb[0xD028:0xD028 + 9000]), "boss meeting without the overlay: the original dialogue")
    # 9b. a dialogue over 8449 unpacked bytes (OGRE-88): stored uncompressed in the added area and served by the hook on 05:9E85.
    # String 1 is 9300 bytes, so string 2 starts past the game's unpack buffer; the lines are read with the game's own routine.
    lb = os.path.join(tmp, "longdlg")
    shutil.copytree(bm, lb, symlinks=True)
    filler = "".join(chr(97 + (i * 7 + i // 5) % 26) for i in range(9300))
    open(os.path.join(lb, "mods", "t", "d.tsv"), "w").write("id\ttext\n1\t%s\n2\tOrrin:You waded all this way{NL}for a pile of wet stone?\n"
                                                             "3\tMira:Then we cross the water.\n" % filler)
    o = os.path.join(tmp, "long_dlg")
    os.makedirs(o)
    cmd = [exe, "--data", lb, "--user", os.path.join(o, "user"), "--no-sram", "--interp", "--headless", "560", "--load-state", state,
           "--poke16", "1:8F1F=1", "--poke16", "1:1666=255", "--call", "300:05:9E85:0:1", "--poke16", "339:1666=255",
           "--call", "340:05:9E85:0:2", "--poke16", "379:1666=255", "--call", "380:05:9E85:0:3"]
    p = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
    rets = re.findall(r"call-ret A=(\w+) X=(\w+) .* mem:((?: \w\w){32})", p.stderr)
    check(len(rets) == 3, "long dialogue: three string lookups ran (%d)" % len(rets))
    if len(rets) == 3:
        b = [int(r[0], 16) & 0xFF for r in rets]
        x = [int(r[1], 16) for r in rets]
        m = [bytes.fromhex(r[2]) for r in rets]
        check(b[1] == b[0] >= 0x30 and x[1] - x[0] > 9300, "long dialogue: string 2 is served from the image, %d bytes after string 1 (bank %02X)" % (x[1] - x[0], b[1]))
        check(m[1].startswith(b"Orrin:You waded all this way") and m[2].startswith(b"Mira:Then we cross"), "long dialogue: strings past 8449 bytes read correctly")
else:
    print("skipped: ogre.state not given (the boss meeting check)")

# 10. recompiled equals interpreter
if recomp:
    hashes = []
    for extra in ([], ["--interp"]):
        w5, so, se, _ = run("hash%d" % len(extra), 10500, flags=["--poke16", "7250:1723=1", "--auto-dismiss", "--hash"] + extra,
                            exe_path=recomp, extra_script=MASH)
        hashes.append(so)
    check(hashes[0].count("\n") >= 10500 and hashes[0] == hashes[1],
          "recompiled and --interp hashes are identical (10500 frames: stage start, opening, town visit)")
else:
    print("skipped: recompiled build not given")

shutil.rmtree(tmp, ignore_errors=True)
print("FAILED" if fail else "all checks passed")
sys.exit(1 if fail else 0)
