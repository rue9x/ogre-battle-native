#!/usr/bin/env python3
"""New items that copy an original item (column `like`, OGRE-75), in game.
Usage: run_item_like_check.py <ogre-exe> <install-dir> <state-dir>   (state-dir holds stage0-start.state)

Needs a real install (never the ROM) and stage0-start.state; CTest registers it only when both exist. The mod is the
example examples/mods/new-item: item 201 NEW SWORD (like 1, a weapon), item 202 NEW HEAL (like 166, HEAL).
From the stage-0 start the run clicks through the map menu (right click, ITEMS, then USE ITEM or EQUIP ITEM, the item,
the unit on the map, a character of the unit), pokes one item into the army list ($157E) and the characters' HP
($099A.. is the current HP, $0ADA.. the maximum), then reads the WRAM dump:
  * use: HEAL (166) and NEW HEAL (202) give the same HP words and the same inventory ($157E empty, the item was used);
    without `like` the new item is not usable (still in the list);
  * equip: SONIC (1) and NEW SWORD (201) are both in the unit's equipment list (7E:F5BC..) and used up from the army
    list, in the same slot;
  * NEW HEAL (like 166, not equipment) cannot be equipped: it stays in the army list and is not in the equipment list.
About 30 s interpreted.
"""
import os
import shutil
import subprocess
import sys
import tempfile

exe, inst, states = sys.argv[1:4]
here = os.path.dirname(os.path.abspath(__file__))
fail = 0


def check(name, ok):
    global fail
    print("%-72s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def clicks(first_icon, item_click):
    """map menu -> ITEMS -> <icon> -> the item -> the unit on the map (two clicks: the message, the pick) ->
    a character (two clicks: focus, confirm)."""
    return [(3000, 128, 100, "h"), (3010, 128, 100, "r"), (3060, 94, 119, ""), (3150, first_icon, 121, ""),
            (3250, item_click[0], item_click[1], ""), (3340, 131, 116, "h"), (3380, 131, 116, ""), (3480, 131, 116, ""),
            (3600, 104, 63, ""), (3700, 104, 63, "")]


USE_CLICKS = clicks(87, (100, 28)) + [(3800, 104, 63, "")]
EQUIP_CLICKS = clicks(104, (100, 28))


def run(d, word, click_list, equip, mod):
    """Returns (army list bytes $157E.., HP words $099A.., equipment list 7E:F5BC.., strength word of the unit slots)."""
    wram = os.path.join(d, "w.bin")
    script = os.path.join(d, "s.txt")
    with open(script, "w") as f:
        f.write("5 7 A\n")
        if equip:    # the A press that confirms the equipment on the unit window
            f.write("3800 3806 A\n3900 3906 A\n4000 4006 A\n")
    cmd = [exe, "--data", d, "--user", os.path.join(d, "user"), "--no-sram", "--interp", "--headless", "4500",
           "--load-state", os.path.join(states, "stage0-start.state"), "--script", script, "--dump-wram", wram]
    # let the opening dialogue finish
    for f in range(20, 2900, 40):
        cmd += ["--click", "%d:128,100" % f]
    cmd += ["--poke16", "2900:157E=%d" % word]
    for a in (0x099A, 0x099C, 0x099E, 0x09A0, 0x09A2):
        cmd += ["--poke16", "2900:%04X=10" % a]
    for f, x, y, k in click_list:
        cmd += ["--click", "%d:%d,%d%s" % (f, x, y, "," + k if k else "")]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
    if "error" in r.stderr.lower() and "applied" not in r.stderr:
        print(r.stderr[-400:])
    w = open(wram, "rb").read()
    return w[0x157E:0x1582], w[0x099A:0x09A4], w[0xF5BC:0xF5C4], w[0x0DCD:0x0DD0]


with tempfile.TemporaryDirectory(prefix="ogre_itemlike_") as d:
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(d, "data"))
    mod = os.path.join(d, "mods", "new-item")
    shutil.copytree(os.path.join(here, "..", "examples", "mods", "new-item"), mod)
    os.remove(os.path.join(mod, "shops.tsv"))
    ini = open(os.path.join(mod, "mod.ini")).read()
    open(os.path.join(mod, "mod.ini"), "w").write(ini.replace("[table]\nfile = shops.tsv\nschema = shops\n", ""))

    # use
    heal = run(d, 166 + 256, USE_CLICKS, False, True)
    new_heal = run(d, 202 + 256, USE_CLICKS, False, True)
    check("HEAL is used up from the army list: %s" % heal[0].hex(), heal[0][:2] == b"\0\0")
    check("one character got healed by HEAL: HP words %s" % heal[1].hex(), heal[1] != bytes([10, 0] * 5))
    check("NEW HEAL (like 166) same army list, same HP words as HEAL", new_heal[:2] == heal[:2])
    # without `like` the item can not be used
    items = open(os.path.join(mod, "items.tsv")).read().splitlines()
    open(os.path.join(mod, "items.tsv"), "w").write("\n".join(l[:l.rfind("\t")] + "\t" if l.startswith("202") else l for l in items) + "\n")
    plain = run(d, 202 + 256, USE_CLICKS, False, True)
    check("without like NEW HEAL is not used: %s" % plain[0].hex(), plain[0][:2] == bytes([202, 1]))
    open(os.path.join(mod, "items.tsv"), "w").write("\n".join(items) + "\n")

    # equip
    sonic = run(d, 1 + 256, EQUIP_CLICKS, True, True)
    sword = run(d, 201 + 256, EQUIP_CLICKS, True, True)
    check("SONIC is equipped: list %s army %s" % (sonic[2].hex(), sonic[0].hex()), 1 in sonic[2] and sonic[0][:2] == b"\0\0")
    check("NEW SWORD (like 1) is equipped: list %s army %s" % (sword[2].hex(), sword[0].hex()), 201 in sword[2] and sword[0][:2] == b"\0\0")
    check("NEW SWORD takes the same unit slot as SONIC", [i for i, b in enumerate(sonic[2]) if b == 1] == [i for i, b in enumerate(sword[2]) if b == 201])
    nope = run(d, 202 + 256, EQUIP_CLICKS, True, True)
    check("NEW HEAL (like 166) is not equipment: stays in the army list, not equipped: %s %s" % (nope[0].hex(), nope[2].hex()),
          nope[0][:2] == bytes([202, 1]) and 202 not in nope[2])

sys.exit(1 if fail else 0)
