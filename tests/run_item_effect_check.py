#!/usr/bin/env python3
"""New items with an own use effect (columns `effect` and `amount`, OGRE-85), in game.
Usage: run_item_effect_check.py <ogre-exe> <install-dir> <state-dir>   (state-dir holds stage0-start.state)

Needs a real install (never the ROM) and stage0-start.state; CTest registers it only when both exist. The mod is the
example examples/mods/new-item: item 203 HEAL 37 (heal_hp, amount 37) and item 204 STR 7 (raise_str, amount 7).
Same menu flow as run_item_like_check.py (map menu, ITEMS, USE ITEM, the item, the unit, a character). The characters'
current HP ($099A..) is set to 10 and the maximum ($0ADA..) to 200, the strength bytes are 7E:F24C.. ; the checks:
  * HEAL (166) restores 100 to one character; HEAL 37 restores exactly 37 to one (the others rise equally by themselves) and is used up;
  * STR. (159) raises one strength byte by 5..10; STR 7 raises one by exactly 7 and is used up;
  * STR DOWN 4 (lower_str 4) lowers one by exactly 4; STR DOWN MAX (lower_str 255) stops it at 1 (OGRE-94).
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


def run(d, word, dead=False, rng=None):
    wram = os.path.join(d, "w.bin")
    script = os.path.join(d, "s.txt")
    with open(script, "w") as f:
        f.write("5 7 A\n")
    cmd = [exe, "--data", d, "--user", os.path.join(d, "user"), "--no-sram", "--interp", "--headless", "4500",
           "--load-state", os.path.join(states, "stage0-start.state"), "--script", script, "--dump-wram", wram]
    for f in range(20, 2900, 40):
        cmd += ["--click", "%d:128,100" % f]
    cmd += ["--poke16", "2900:157E=%d" % word]
    if rng is not None:      # the game's random generator: index into its table at 00:11C8 (OGRE-111)
        cmd += ["--poke16", "2900:11C6=%d" % rng]
    for a in (0x099A, 0x099C, 0x099E, 0x09A0, 0x09A2):
        cmd += ["--poke16", "2900:%04X=10" % a]
    for a in (0x0ADA, 0x0ADC, 0x0ADE, 0x0AE0, 0x0AE2):
        cmd += ["--poke16", "2900:%04X=200" % a]
    if dead:      # characters 1..4 dead (status bit 0 of $08FA+n, HP 0) so REVIVE has something to do
        for n in range(1, 5):
            cmd += ["--poke16", "2900:%04X=0" % (0x099A + 2 * n)]
        cmd += ["--poke16", "2900:08FB=1", "--poke16", "2900:08FC=1", "--poke16", "2900:08FD=1"]
    for f, x, y, k in USE_CLICKS:
        cmd += ["--click", "%d:%d,%d%s" % (f, x, y, "," + k if k else "")]
    r = subprocess.run(cmd, capture_output=True, text=True, timeout=900)
    if "error" in r.stderr.lower() and "applied" not in r.stderr:
        print(r.stderr[-400:])
    w = open(wram, "rb").read()
    hp = [w[0x099A + 2 * n] | w[0x099B + 2 * n] << 8 for n in range(5)]
    return w[0x157E:0x1582], hp, w[0xF24C:0xF24C + 20], w


with tempfile.TemporaryDirectory(prefix="ogre_itemeffect_") as d:
    os.symlink(os.path.join(os.path.abspath(inst), "data"), os.path.join(d, "data"))
    mod = os.path.join(d, "mods", "new-item")
    shutil.copytree(os.path.join(here, "..", "examples", "mods", "new-item"), mod)
    os.remove(os.path.join(mod, "shops.tsv"))
    ini = open(os.path.join(mod, "mod.ini")).read()
    open(os.path.join(mod, "mod.ini"), "w").write(ini.replace("[table]\nfile = shops.tsv\nschema = shops\n", ""))

    heal = run(d, 166 + 256)
    hp = sorted(heal[1])
    check("HEAL (166) heals one character by 100 over the others: %s" % heal[1], hp[-1] - hp[0] == 100 and hp[0] == hp[3] and heal[0][:2] == b"\0\0")
    own = run(d, 203 + 256)
    hp = sorted(own[1])
    check("HEAL 37 (own heal_hp 37): exactly one character 37 over the others: %s" % own[1], hp[-1] - hp[0] == 37 and hp[0] == hp[3])
    check("HEAL 37 is used up: %s" % own[0].hex(), own[0][:2] == b"\0\0")
    plain = run(d, 159 + 256)
    dl = [b - a for a, b in zip(own[2], plain[2]) if a != b]
    check("STR. (159) raises one strength byte by 5..10: %s" % dl, len(dl) == 1 and 5 <= dl[0] <= 10)
    stat = run(d, 204 + 256)
    dl = [b - a for a, b in zip(own[2], stat[2]) if a != b]
    check("STR 7 (own raise_str 7) raises one strength byte by exactly 7: %s" % dl, dl == [7])
    check("STR 7 is used up: %s" % stat[0].hex(), stat[0][:2] == b"\0\0")

    # OGRE-94: lower_str lowers one strength byte by exactly the amount; at the floor the byte stops at 1.
    # base = no use: the one byte that differs is the one the item hit.
    base = run(d, 0)
    lo = run(d, 208 + 256)
    dl = [b - a for a, b in zip(base[2], lo[2]) if a != b]
    check("STR DOWN 4 (own lower_str 4) lowers one strength byte by exactly 4: %s" % dl, dl == [-4])
    check("STR DOWN 4 is used up: %s" % lo[0].hex(), lo[0][:2] == b"\0\0")
    fl = run(d, 209 + 256)
    ch = [(i, a, b) for i, (a, b) in enumerate(zip(base[2], fl[2])) if a != b]
    check("STR DOWN MAX (lower_str 255) stops the byte at the floor 1: %s" % ch, len(ch) == 1 and ch[0][2] == 1 and ch[0][1] > 1)
    check("STR DOWN MAX is used up: %s" % fl[0].hex(), fl[0][:2] == b"\0\0")

    # OGRE-111: a range amount is a random value in A..B from the game's routine; different random states give more than one value.
    ups, downs = [], []
    for rng in (0, 6, 12, 20, 34, 50, 70, 90):
        up = run(d, 210 + 256, rng=rng)
        dl = [b - a for a, b in zip(base[2], up[2]) if a != b]
        ups.append(dl[0] if len(dl) == 1 else None)
        dn = run(d, 211 + 256, rng=rng)
        dl = [b - a for a, b in zip(base[2], dn[2]) if a != b]
        downs.append(-dl[0] if len(dl) == 1 else None)
    check("STR 5-10 (raise_str 5..10) raises one byte by a value in 5..10: %s" % ups, all(v is not None and 5 <= v <= 10 for v in ups))
    check("STR 5-10 gives more than one value over the random states", len(set(ups)) > 1)
    check("STR DOWN 2-6 (lower_str 2..6) lowers one byte by a value in 2..6: %s" % downs, all(v is not None and 2 <= v <= 6 for v in downs))
    check("STR DOWN 2-6 gives more than one value over the random states", len(set(downs)) > 1)

    # OGRE-87: kinds without an amount do exactly what the original item does: the same run with the template item gives
    # the same unit and army state ($0700..$14FF; the item name text differs), the item is used up, and the use changed something against not using one.
    for name, own_id, tpl_id, dead in (("HP UP X (hp_up)", 205, 158, False), ("CURE X (cure)", 206, 165, False),
                                       ("REVIVE X (revive)", 207, 167, True)):
        a = run(d, own_id + 256, dead)
        t = run(d, tpl_id + 256, dead)
        n = run(d, 0, dead)
        ndiff = [i for i in range(0x700, 0x1500) if a[3][i] != t[3][i]]
        check("%s: same unit and army state as the original item (differing bytes: %s)" % (name, ndiff[:8]), not ndiff)
        check("%s is used up: %s" % (name, a[0].hex()), a[0][:2] == b"\0\0")
        check("%s changes the game state against no use" % name, a[3][0x700:0x1500] != n[3][0x700:0x1500])

sys.exit(1 if fail else 0)
