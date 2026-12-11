#!/usr/bin/env python3
"""The battle command bar by mouse during a fight (OGRE-118, OGRE-154 to OGRE-158, OGRE-166, docs/UI.md).
Usage: run_battle_menu_check.py <ogre-exe> <install-dir> <ogre.state>
       run_battle_menu_check.py <ogre-exe> <install-dir> <stage2-state> step
       run_battle_menu_check.py <ogre-exe> <install-dir> <stage2-state> neutral
       run_battle_menu_check.py <ogre-exe> <install-dir> <stage2-state> full
       run_battle_menu_check.py <ogre-exe> <install-dir> <stage2-state> full_stock
       run_battle_menu_check.py <ogre-exe> <install-dir> <stage2-state> full_other

With "step" the state is the stage-2 map (CTest fixture stage2_map). The script replays tools/stage_route.py ROUTE2 up to
a stage-2 fight, in which the game waits for A in the second fight state 03:8828 (checked by coverage: 03:8828 runs
before the bar opens, 03:86F4 does not), and runs only the TACTICS and RETREAT checks (6 and 7) there, 750 frames
earlier than below and without --auto-dismiss. The plan byte there is $7E:F904. About 3 minutes interpreted.

With "neutral" (OGRE-161) the state is the stage-2 map too. The script sends the units of ROUTE2 on their march and
then only closes message pages, until a neutral monster attacks one of them on a mountain (no poke; $7E:F93E is $23 in
the fight). BEFRIEND is then picked at two frames, one where the game's roll fails and one where it succeeds, each time
by mouse (right click, click or hover and click) and by pad (A, RIGHT x4, A):
  - failure: no message, the fight goes on; same screenshots and WRAM, F931 bit 1 set, same roster, and the bar opened
    again has four icons
  - success: "SUCCESS!", then on the stage map "You have recruited a neutral character"; same screenshots, F931, WRAM
    during the message and army data afterwards (the monster's class in the roster)
About 3 minutes interpreted.

With "full" (OGRE-166) the neutral fight is the same, with a full army: the 49 free character slots of the 100 in
$07BA (51 to 99) are poked to class 1 before the pick. BEFRIEND succeeds, then the map says "Sorry! No more characters
may join" and asks "Do you wish to erase this character?". The mouse (--click only, from opening the bar on) is compared
with the pad, screenshots after every step and WRAM at the end:
  - YES, erase a member of unit 8, leave: the monster takes the freed slot
  - YES, pick the unit leader ("You cannot erase a Unit Leader"), leave, then NO: nobody joins
  - YES, leave without erasing (the question returns), then NO
  - NO, and B / right click on the question: "The Neutral character was NOT added", nobody joins
About 3 minutes interpreted.

With "full_stock" and "full_other" (OGRE-176) the full-army question is answered YES and another character is erased,
mouse against pad: one of the stock (the picker scrolled to the stock panel), or a member of unit 9, which is not on the
map. In both the monster (74) takes the erased slot. About 3 minutes each.

Needs a real install and the repo-root save state (the user's own files), so CTest registers it only when
OGRE_TEST_INSTALL and OGRE_TEST_STATE are set. The state starts a stage-0 fight; with --auto-dismiss the fight
runs on its own and the game waits for A for a while (03:86F4). A on the pad sets the request $0420 = 2; the
mouse writes the same request (src/game/battle_menu.c). Every mouse run is compared with the same run on the
pad, frame by frame (--hash), leaving out the frames in which the input itself is visible (the pad registers).
  1. no input: no bar at frame 960
  2. A / right click at 850: same screenshot (bar open) and the same frame hashes
  3. then A on the first icon / left click on it: same screenshot (the Tarot card list) and hashes
  4. ANIMATION, the fourth icon: $D8 (0 = ON, 1 = OFF), copied to $165D. In this fight $7E:F93E is $19 and the game
     leaves the setting alone; with F93E poked to 0 the icon turns it OFF. From RIGHT x3 in both runs, a click equals A
     (screenshots, hashes outside the input and the banner, WRAM). The pointer alone (hover, click) gives the same
     setting, screenshots and WRAM apart from the sound count (a hover is silent, the pad beeps) and unused stack bytes
     A second click on the icon, after the banner, turns it ON again (OGRE-160): same comparisons, and the pointer alone
  5. right click equals B with ANIMATION selected (the bar closes) and while the "ANIMATION OFF" banner is up
  6. TACTICS, the second icon: for each plan (BEST, STRONG, LEADER, WEAK; plan byte $7E:F901) a click on the line equals
     A (byte, screenshots, WRAM; hashes outside the input for STRONG
     and LEADER: after BEST and WEAK unused stack bytes stay different; in the stage-2 fight BEST, STRONG and WEAK), and the pointer alone gives the same plan. Before BEST, which
     is the plan the fight starts with, F901 is poked to 3. Right click equals B with the list open and on the bar after it
  7. RETREAT, the third icon: never refused and never asks (state 03:DB30 reads no pad), the unit leaves the fight at
     once. A click equals A (screenshots and WRAM during the retreat and on the stage map; frame hashes before the input;
     in the stage-0 fight also with $AB set like the pad's for the first 24 frames of the retreat), and so does the pointer alone (OGRE-158). Right click equals B with RETREAT selected (the bar
     closes) and during the retreat (neither stops it)
  8. BEFRIEND, the fifth icon (stage-0 state only): shown only when $7E:F93E is $23 (a neutral monster fight) and bit 1
     of $7E:F931 is clear. F93E is poked to $23 before the bar opens; the icons then start 8 pixels further left. Hover
     selects it, a click equals A (screenshots and WRAM), and so does the pointer alone. Right click equals B with
     BEFRIEND selected and on the result message. With F931 bit 1 set, or without the poke, there is no fifth icon
  9. TAROT CARD, the first icon (OGRE-197; the stage-0 state holds cards, no poke): the first and the third card of the
     list are picked and used by click, like A (pad one frame early); right click on the card page equals B and keeps the card
 10. ANIMATION OFF (OGRE-197): set as in 4, the bar closed by B and the fight played on to frame 2000: click, and hover and
     click, give the pad's screenshots and WRAM, and the fight looks other than with ANIMATION ON
"""
import hashlib
import os
import subprocess
import sys
import tempfile
import zlib

from mouse_pad import PAD, SOUND, check, status, wram_diff
import stage_route    # tools/, on the path through mouse_pad

exe, inst, state = sys.argv[1:4]
STEP = sys.argv[4:] == ["step"]
NEUTRAL = sys.argv[4:] == ["neutral"]
FULL = sys.argv[4:5] == ["full"]
ONLY = {"full_stock": "stock", "full_other": "other unit"}.get(sys.argv[4] if len(sys.argv) > 4 else "")
FULL = FULL or ONLY is not None
T0 = -750 if STEP else 0    # frames of this fight's checks against those of the stage-0 fight
FRAMES = 1300 + T0
PLAN = 0xF904 if STEP else 0xF901    # the plan byte: $7E:F901 + unit id (0 in the stage-0 fight, 3 in the stage-2 one)
HASHED = ("BEST", "STRONG", "WEAK") if STEP else ("STRONG", "LEADER")    # plans after which no stack byte differs
STEP_FRAME = stage_route.BATTLE2_FRAME + 200    # ROUTE2 frame from which this fight only waits in 03:8828
PADS = PAD + (0x00AB,)    # also the high byte of the held buttons (A, B)
STACK = tuple(range(0x1F9B, 0x1FA0))    # leftovers below the stack pointer: a hook skips the pad branch's calls
# The neutral fight: ROUTE2 up to MARCH_FRAME (all units deployed and marching), then a click on the message place every
# 400 frames. A neutral monster attacks at frame 28848; its message is closed at 29000.
MARCH_FRAME, MESSAGE_FRAME, NEUTRAL_FRAME = 7302, 29000, 29300
ROSTER = range(0x85A, 0x85A + 125)    # class of each character
LIST_STACK = tuple(range(0x1F90, 0x1FA8))    # the same, after a plan list or the bar's B
MAP_STACK = tuple(range(0x1E00, 0x2000))    # the stack, on the way back to the stage map


def pixels(path):
    d = open(path, "rb").read()
    pos, idat = 8, b""
    while pos < len(d):
        n = int.from_bytes(d[pos:pos + 4], "big")
        if d[pos + 4:pos + 8] == b"IDAT":
            idat += d[pos + 8:pos + 8 + n]
        pos += 12 + n
    return hashlib.md5(zlib.decompress(idat)).hexdigest()


def shift(events):
    """(frame, what) events of the stage-0 fight, moved to this fight."""
    return [(t + T0, what) for t, what in events]


def run(tmp, tag, script=(), clicks=(), pokes=(), frames=FRAMES, at=(960 + T0, 1100 + T0)):
    cmd = [exe, "--data", inst, "--user", os.path.join(tmp, "u"), "--no-sram", "--no-mods", "--headless", str(frames),
           "--load-state", state, "--hash"] + ([] if STEP or NEUTRAL or FULL else ["--auto-dismiss"])
    if script:
        path = os.path.join(tmp, tag + ".scr")
        with open(path, "w") as f:
            f.write("".join("%d %d %s\n" % (t, t + 3, b) for t, b in script))
        cmd += ["--script", path]
    for t, xy in clicks:
        cmd += ["--click", "%d:%s" % (t, xy)]
    for p in pokes:
        cmd += ["--poke16", p]
    dump = os.path.join(tmp, tag + ".bin")
    cmd += ["--dump-wram", dump]
    shots = {f: "%s_%d.png" % (tag, f) for f in at + (frames - 1,)}
    for f, n in shots.items():
        cmd += ["--shot", "%d:%s" % (f, os.path.join(tmp, n))]
    err = subprocess.run(cmd, capture_output=True, text=True, timeout=300)
    err = err.stdout + err.stderr
    hashes = {}
    for line in err.splitlines():
        p = line.split()
        if len(p) > 2 and p[0].isdigit() and p[2].startswith("pc="):
            hashes[int(p[0])] = p[1]
    with open(dump, "rb") as fh:
        wram = fh.read()
    return {f: pixels(os.path.join(tmp, n)) for f, n in shots.items()}, hashes, wram


def setting(result):
    return result[2][0xD8], result[2][0x165D]


def same(name, mouse, pad, ignore=()):
    """Screenshots and the WRAM at the end."""
    diff = wram_diff(mouse[2], pad[2], PADS + ignore)
    shots = [f for f in mouse[0] if mouse[0][f] != pad[0][f]]
    check(name + (" (WRAM %s)" % " ".join(diff[:8]) if diff else "") + (" (screens at %s)" % shots if shots else ""),
          not shots and not diff)


def stage2_fight(tmp):
    """The state of a stage-2 fight, from the stage-2 map by the mouse route."""
    battle, cov = os.path.join(tmp, "battle.state"), os.path.join(tmp, "cov")
    clicks = [c for c in stage_route.expand(stage_route.ROUTE2) if int(c.split(":")[0]) < stage_route.BATTLE2_FRAME]
    stage_route.run(exe, inst, tmp, frames=STEP_FRAME + 1, clicks=clicks,
                    extra=["--load-state", state, "--save-state", "%d:%s" % (STEP_FRAME, battle)])
    check("the stage-2 fight state was saved", os.path.exists(battle))
    if os.path.exists(battle):
        subprocess.run([exe, "--data", inst, "--user", os.path.join(tmp, "u"), "--no-sram", "--no-mods", "--headless",
                        str(850 + T0), "--load-state", battle, "--interp", "--cov", cov], capture_output=True, timeout=300)
        with open(cov) as fh:
            ran = {line.strip()[2:] for line in fh}    # lines are flags, bank, address in hex
        check("the fight waits in 03:8828, not in 03:86F4", "038828" in ran and "0386F4" not in ran)
    return battle


def neutral_fight(tmp):
    """The state of the neutral monster fight, from the stage-2 map by mouse."""
    battle = os.path.join(tmp, "neutral.state")
    clicks = [c for c in stage_route.expand(stage_route.ROUTE2) if int(c.split(":")[0]) <= MARCH_FRAME]
    clicks += ["%d:90,175" % f for f in range(MARCH_FRAME + 200, MESSAGE_FRAME - 200, 400)] + ["%d:90,175" % MESSAGE_FRAME]
    stage_route.run(exe, inst, tmp, frames=NEUTRAL_FRAME + 1, clicks=clicks,
                    extra=["--load-state", state, "--save-state", "%d:%s" % (NEUTRAL_FRAME, battle)])
    check("the neutral fight state was saved", os.path.exists(battle))
    return battle


def neutral(tmp):
    # (name, bar opened, icon picked): the roll depends on the frame of the pick
    for name, o, p in (("failed", 50, 270), ("successful", 850, 1060)):
        right = [(o + 130 + 20 * i, "RIGHT") for i in range(4)]
        nav = [(o, "A")] + right
        hover = [(o, "128,100,r")] + [(t, "%d,119,h" % (112 + 16 * min(i, 3))) for i, (t, _) in enumerate(right)]
        kw = {"frames": p + 280, "at": (p - 5, p + 90)}
        idle = run(tmp, "ni", script=nav, **kw)
        a = run(tmp, "np", script=nav + [(p - 1, "A")], **kw)
        m = run(tmp, "nm", script=nav, clicks=[(p, "160,119")], **kw)    # opened by A, picked by mouse
        h = run(tmp, "nh", clicks=hover + [(p, "160,119")], **kw)
        # a real neutral fight: F93E = $23 and five icons from x = 88, without any poke
        check("%s: a neutral fight with five icons" % name,
              (idle[2][0xF93E], idle[2][0xF932], idle[2][0x460]) == (0x23, 0x1F, 88))
        check("%s BEFRIEND: A uses the icon" % name, a[2][0xF931] & 2 and not idle[2][0xF931] & 2)
        for how, got, ignore in (("click", m, LIST_STACK), ("pointer alone", h, SOUND + LIST_STACK)):
            same("%s BEFRIEND: %s equals the pad" % (name, how), got, a, ignore)
            check("%s BEFRIEND: %s gives the same F931 and roster" % (name, how),
                  got[2][0xF931] == a[2][0xF931] and all(got[2][i] == a[2][i] for i in ROSTER))
        # later in the fight (failed), or after it: the recruit message on the map, closed at p + 800 (A or a click)
        later = {"frames": p + 1000, "at": (p + 700,)}
        done = name == "successful"
        al = run(tmp, "npl", script=nav + [(p - 1, "A")] + ([(p + 799, "A")] if done else []), **later)
        ml = run(tmp, "nml", script=nav, clicks=[(p, "160,119")] + ([(p + 800, "90,175")] if done else []), **later)
        il = run(tmp, "nil", script=nav, **later)
        joined = [(al[2][i], il[2][i]) for i in ROSTER if al[2][i] != il[2][i]]
        if name == "successful":
            # one roster entry takes the monster's class (74, encounters row 2); the recruit message is on the map
            check("successful BEFRIEND: the monster joins %s" % joined, [j[0] for j in joined] == [74])
            check("successful BEFRIEND: the map with the recruit message differs from no pick", al[0] != il[0])
        else:
            check("failed BEFRIEND: nothing joins, still in the fight", not joined and al[2][0xF93E] == 0x23)
        diff = wram_diff(ml[2], al[2], PADS + MAP_STACK)
        check("%s BEFRIEND: later screenshots and WRAM equal the pad's %s" % (name, " ".join(diff[:60])),
              ml[0] == al[0] and not diff)
        if name == "failed":    # the icon is gone: the bar opened again has four icons, from x = 96
            again = {"frames": p + 350, "at": (p + 340,)}
            ar = run(tmp, "nrp", script=nav + [(p - 1, "A"), (p + 300, "A")], **again)
            mr = run(tmp, "nrm", script=nav, clicks=[(p, "160,119"), (p + 300, "128,100,r")], **again)
            check("failed BEFRIEND: the bar has four icons afterwards",
                  (ar[2][0xF932], ar[2][0x460]) == (0x1E, 96) == (mr[2][0xF932], mr[2][0x460]) and ar[0] == mr[0])


def full_army(tmp, only=None):
    # $07BA: raw class of the 100 character slots, 0 = free. The stage-2 army uses 0 to 50; 02:9430 looks for a free one.
    pokes = ["849:%x=257" % a for a in range(0x7ED, 0x81D, 2)] + ["849:81c=257"]    # slots 51 to 99 = class 1
    slots = range(0x7BA, 0x7BA + 100)
    # A step is (frame, pad button, click). A step with only a button or only a click is a cursor move: the pad's
    # arrows against a hover. The pad presses a frame early.
    pick = [(850, "A", "128,100,r")] + [(980 + 20 * i, "RIGHT", "%d,119,h" % (112 + 16 * i)) for i in range(4)]
    pick += [(1060, "A", "160,119")]
    page = "90,175"
    yes, no, back = "64,191", "89,191", "20,20,r"
    asked = pick + [(1860, "A", page), (2160, "A", page)]    # the recruit message, "No more characters may join"
    chosen = asked + [(2600, "A", yes)]    # YES; the page "Choose the character you wish to erase" follows    # YES, "Choose the character you wish to erase"
    unit8 = chosen + [(2900, "A", page), (3000, "RIGHT", None), (3030, "RIGHT", None), (3060, "DOWN", "200,125,h"), (3200, "A", "200,125")]
    flows = (
        ("erase", unit8 + [(3300, "DOWN", "62,80,h"), (3400, "A", "62,80"), (3600, "A", yes), (3900, "B", back)],
         (1750, 2050, 2350, 2550, 2850, 3150, 3270, 3380, 3550, 3850, 4150)),
        # a member of unit 9, not one of the units on the map (1, 3 and 5 show OUT): the pad's cursor starts on unit 1 (OGRE-176)
        ("other unit", chosen + [(2900, "A", page), (3000, "RIGHT", None), (3030, "RIGHT", None), (3060, "DOWN", None), (3090, "DOWN", "200,200,h"), (3200, "A", "200,200"),
                                 (3300, "DOWN", "22,78,h"), (3400, "A", "22,78"), (3600, "A", yes), (3900, "B", back)],
         (3150, 3270, 3380, 3550, 3850, 4150)),
        # a character of the stock: three RIGHT, the third scrolls the picker, against one turn of the wheel (OGRE-176)
        ("stock", chosen + [(2900, "A", page), (3000, "RIGHT", None), (3030, "RIGHT", None), (3060, "RIGHT", "128,100,d"),
                            (3120, None, "200,40,h"), (3200, "A", "200,40"), (3300, "RIGHT", "56,48,h"), (3400, "A", "56,48"), (3600, "A", yes),
                            # the stock list closes at once on a click; the pad's B has to come a frame after the click
                            (3900, None, back), (3902, "B", None)],
         (3150, 3270, 3380, 3550, 3850)),
        # the leader's refusal, back to the unit picker, back to the question (after the page again), NO
        ("leader", unit8 + [(3400, "A", "62,62"), (3600, "A", page), (3800, "B", back), (4000, "B", back),
                            (4400, "A", page), (4700, "RIGHT", None), (4730, "A", no)],
         (3270, 3550, 3750, 3950, 4300, 4600, 4900)),
        ("leave", chosen + [(2900, "A", "47,62"), (3000, "DOWN", "47,125,h"), (3200, "B", back), (3600, "A", page), (3900, "RIGHT", None),
                            (3930, "A", no)],
         (3150, 3500, 3800, 4100)),
        ("no", asked + [(2600, "RIGHT", None), (2630, "A", no)], (2550, 2850)),
        ("right click on the question", asked + [(2600, "B", back)], (2550, 2850)),
    )
    got = {}
    for name, steps, at in flows:
        if name in ("other unit", "stock") and name != only or only and name != only:
            continue
        kw = {"pokes": pokes, "frames": steps[-1][0] + 500, "at": at}
        a = run(tmp, "ap", script=[(t if t == 850 else t - 1, b) for t, b, _ in steps if b], **kw)
        m = run(tmp, "am", clicks=[(t, c) for t, _, c in steps if c], **kw)
        # in the stock flow the map is left in another frame of its main loop: scratch bytes $0A, $73, $0202, $04EE, $14E9
        same("full army, %s: mouse equals the pad" % name, m, a, SOUND + MAP_STACK + ((0xA, 0x73, 0x202, 0x4EE, 0x14E9) if name == "stock" else ()))
        check("full army, %s: each step changes the screen" % name, len(set(a[0][f] for f in at)) > 1)
        got[name] = a
    before = run(tmp, "ab", pokes=pokes, frames=900, at=())[2]
    check("full army: every one of the 100 slots is taken", all(before[i] for i in slots))
    for name in got:
        if name in ("erase", "other unit", "stock"):
            changed = [(i - 0x7BA, got[name][2][i]) for i in slots if got[name][2][i] != before[i]]
            check("full army, %s: the monster (74) takes the erased member's slot %s" % (name, changed),
                  [c for _, c in changed] == [74])
            # $0E82..$0F34 the unit lists, $0F35.. the stock list
            lists = got[name][2][0xE82:0xF35] != before[0xE82:0xF35]
            stock = got[name][2][0xF35:0xF9A] != before[0xF35:0xF9A]
            check("full army, %s: %s changed" % (name, "the stock list" if name == "stock" else "the unit lists"),
                  stock if name == "stock" else lists)
            if name == "stock":    # the recruit joins the stock list too, so only the unit lists can stay as they were
                check("full army, stock: the unit lists kept", not lists)
        else:
            check("full army, %s: nobody joins, nobody is erased" % name, all(got[name][2][i] == before[i] for i in slots))


def same_hashes(a, b, skip):
    bad = [f for f in range(100, FRAMES) if f not in skip and a.get(f) != b.get(f)]
    return not bad and len(a) > FRAMES - 10


def animation(tmp):
    """Checks 1 to 5: the stage-0 fight only."""
    none, _, _ = run(tmp, "none")
    pad, ph, _ = run(tmp, "pad", script=[(850, "A"), (1000, "A")])
    mouse, mh, _ = run(tmp, "mouse", clicks=[(850, "128,100,r"), (1000, "105,119")])
    check("no input: no command bar at frame 960", none[960] != pad[960])
    check("right click opens the bar: screenshot equals the pad's", mouse[960] == pad[960])
    check("click on the first icon: Tarot list, screenshot equals the pad's", mouse[1100] == pad[1100])
    check("click on the first icon: frame hashes equal the pad's", same_hashes(ph, mh, [f for s in (850, 1000) for f in range(s, s + 8)]))

    # ANIMATION: slot 3, centre (152, 119). The game sees a pad button a frame late, so the pad presses one frame early.
    nav = [(850, "A"), (980, "RIGHT"), (1000, "RIGHT"), (1020, "RIGHT")]
    hover = [(850, "128,100,r"), (980, "120,119,h"), (1000, "136,119,h"), (1020, "152,119,h")]
    free = ["1055:f93e=0"]
    busy = range(1059, 1130)    # the input, then the banner wait, in which the game does not re-read the pad
    for name, pokes, want in (("this fight", [], (0, 0)), ("F93E = 0", free, (1, 1))):
        tag = "free" if pokes else "forced"
        a = run(tmp, tag + "p", script=nav + [(1059, "A")], pokes=pokes)
        m = run(tmp, tag + "m", script=nav, clicks=[(1060, "152,119")], pokes=pokes)
        check("ANIMATION, %s: A sets $D8/$165D to %s" % (name, want), setting(a) == want)
        same("ANIMATION, %s: click equals A" % name, m, a)
        check("ANIMATION, %s: click equals A, frame hashes" % name, same_hashes(a[1], m[1], busy))
        h = run(tmp, tag + "h", clicks=hover + [(1060, "152,119")], pokes=pokes)
        same("ANIMATION, %s: hover and click equal the pad" % name, h, a, SOUND + STACK)
        one = run(tmp, tag + "o", clicks=[(850, "128,100,r"), (1060, "152,119")], pokes=pokes)
        check("ANIMATION, %s: one click without hover, same setting" % name, setting(one) == want)

    # Back ON: the banner returns to the bar with the icon still selected, so a second A / click flips it again.
    kw = {"pokes": free, "at": (1100, 1180)}    # the "OFF" and the "ON" banner
    a = run(tmp, "onp", script=nav + [(1059, "A"), (1139, "A")], **kw)
    m = run(tmp, "onm", script=nav, clicks=[(1060, "152,119"), (1140, "152,119")], **kw)
    h = run(tmp, "onh", clicks=hover + [(1060, "152,119"), (1140, "152,119")], **kw)
    off = run(tmp, "onf", script=nav + [(1059, "A")], **kw)
    check("ANIMATION back ON: one A leaves it OFF", setting(off) == (1, 1) and off[0][1180] != a[0][1180])
    for name, got in (("A", a), ("click", m), ("pointer alone", h)):
        check("ANIMATION back ON: second %s sets $D8/$165D to 0" % name, setting(got) == (0, 0))
    same("ANIMATION back ON: click equals A", m, a)
    check("ANIMATION back ON: click equals A, frame hashes", same_hashes(a[1], m[1], list(busy) + list(range(1139, 1210))))
    same("ANIMATION back ON: pointer alone equals the pad", h, a, SOUND + STACK)

    b = run(tmp, "bp", script=nav + [(1059, "B")], pokes=free)
    r = run(tmp, "bm", script=nav, clicks=[(1060, "20,20,r")], pokes=free)
    idle = run(tmp, "idle", script=nav, pokes=free)
    same("right click with ANIMATION selected equals B", r, b)
    check("B with ANIMATION selected closes the bar, setting unchanged", b[0][1100] != idle[0][1100] and setting(b) == (0, 0))
    b = run(tmp, "cp", script=nav + [(1059, "A"), (1089, "B")], pokes=free)
    r = run(tmp, "cm", script=nav, clicks=[(1060, "152,119"), (1090, "20,20,r")], pokes=free)
    same("right click during the banner equals B", r, b)
    check("right click during the banner equals B, frame hashes", same_hashes(b[1], r[1], busy))


def tactics(tmp):
    # TACTICS: slot 1, centre (120, 119). The list has one line per plan, 12 pixels apart from y = 36; a pick goes back
    # to the bar.
    open_list = shift([(850, "A"), (980, "RIGHT"), (999, "A")])
    tac_hover = shift([(850, "128,100,r"), (980, "120,119,h"), (1000, "120,119")])
    picked = range(1099 + T0, 1115 + T0)    # the input; the game does not re-read the pad until the list has closed
    for k, plan in enumerate(("BEST", "STRONG", "LEADER", "WEAK")):
        line = "48,%d" % (36 + 12 * k)
        nav = open_list + shift([(1030 + 20 * i, "DOWN") for i in range(k)])
        pokes = ["%d:%x=768" % (1090 + T0, PLAN - 1)] if k == 0 else []    # PLAN = 3, the byte before stays 0
        kw = {"pokes": pokes, "at": (1096 + T0, 1130 + T0)}
        a = run(tmp, "t%dp" % k, script=nav + shift([(1099, "A")]), **kw)
        m = run(tmp, "t%dm" % k, script=nav, clicks=shift([(1100, line)]), **kw)
        h = run(tmp, "t%dh" % k, clicks=tac_hover + shift([(1070, line + ",h"), (1100, line)]), **kw)
        check("TACTICS %s: A sets the plan byte to %d" % (plan, k), a[2][PLAN] == k)
        same("TACTICS %s: click equals A" % plan, m, a, LIST_STACK)
        if plan in HASHED:
            check("TACTICS %s: click equals A, frame hashes" % plan, same_hashes(a[1], m[1], picked))
        check("TACTICS %s: pointer alone sets the same plan" % plan, h[2][PLAN] == k)
        same("TACTICS %s: pointer alone equals the pad" % plan, h, a, SOUND + LIST_STACK)

    for name, script, clicks, at in (
            ("with the plan list open", [(1099, "B")], [(1100, "20,20,r")], (1096, 1130)),
            ("on the bar after a pick", [(1099, "A"), (1149, "B")], [(1100, "48,36"), (1150, "20,20,r")], (1130, 1180))):
        at = tuple(f + T0 for f in at)
        b = run(tmp, "tbp", script=open_list + shift(script), at=at)
        r = run(tmp, "tbm", script=open_list, clicks=shift(clicks), at=at)
        idle = run(tmp, "tbi", script=open_list + shift(script[:-1]), at=at)
        same("TACTICS: right click %s equals B" % name, r, b, LIST_STACK)
        check("TACTICS: B %s leaves that screen, plan unchanged" % name,
              b[0][at[1]] != idle[0][at[1]] and b[2][PLAN] == idle[2][PLAN])


def retreat(tmp):
    # RETREAT: slot 2, centre (136, 119). 1060 is the retreat in the fight, 2399 the stage map after it (both - 750
    # in the stage-2 fight).
    nav = shift([(850, "A"), (980, "RIGHT"), (1000, "RIGHT")])
    kw = {"frames": 2400 + T0, "at": (1060 + T0, 1200 + T0)}
    idle = run(tmp, "ri", script=nav, **kw)
    a = run(tmp, "rp", script=nav + shift([(1029, "A")]), **kw)
    check("RETREAT: A changes the fight and the stage map", all(a[0][f] != idle[0][f] for f in a[0]))
    # The one exit: $F928 = 1 (the player side left), $F92A = 1 (battle over); $F929, which would leave elsewhere, is 0.
    check("RETREAT: A ends the battle", tuple(a[2][0xF928:0xF92B]) == (1, 0, 1))
    m = run(tmp, "rm", script=nav, clicks=shift([(1030, "136,119")]), **kw)
    same("RETREAT: click equals A", m, a, MAP_STACK)
    # Per-frame hashes (WRAM, picture, A, X, S): equal up to the input. After it the pad's A stays in $AB, since the game
    # stops reading the pad. During the retreat nothing else in WRAM differs.
    check("RETREAT: click equals A, frame hashes before the input",
          all(a[1].get(f) and a[1].get(f) == m[1].get(f) for f in range(100, 1030 + T0)))
    for f in (1045, 1100):
        n = {"frames": f + T0, "at": ()}
        pm = run(tmp, "rwm", script=nav, clicks=shift([(1030, "136,119")]), **n)
        same("RETREAT: click equals A at frame %d" % (f + T0), pm, run(tmp, "rwp", script=nav + shift([(1029, "A")]), **n))
    if not STEP:    # in the stage-2 fight stack bytes, A and X differ in single frames as well
        held = run(tmp, "rk", script=nav, clicks=shift([(1030, "136,119")]), pokes=["1034:aa=32768"], **kw)
        check("RETREAT: click equals A, frame hashes with $AB set",
              all(a[1].get(f) and a[1].get(f) == held[1].get(f) for f in range(1034, 1058)))
    h = run(tmp, "rh", clicks=shift([(850, "128,100,r"), (980, "120,119,h"), (1000, "136,119,h"), (1030, "136,119")]), **kw)
    same("RETREAT: pointer alone equals the pad", h, a, SOUND + MAP_STACK)
    b = run(tmp, "rbp", script=nav + shift([(1029, "B")]), **kw)
    r = run(tmp, "rbm", script=nav, clicks=shift([(1030, "20,20,r")]), **kw)
    same("RETREAT: right click with the icon selected equals B", r, b, MAP_STACK)
    check("RETREAT: B closes the bar, no retreat", b[0][1060 + T0] != idle[0][1060 + T0] and b[0][2399 + T0] != a[0][2399 + T0])
    b = run(tmp, "rlp", script=nav + shift([(1029, "A"), (1059, "B")]), **kw)
    r = run(tmp, "rlm", script=nav, clicks=shift([(1030, "136,119"), (1060, "20,20,r")]), **kw)
    same("RETREAT: right click during the retreat equals B", r, b, MAP_STACK)
    check("RETREAT: B does not stop the retreat", b[0] == a[0])


def befriend(tmp):
    # BEFRIEND: slot 4, centre (160, 119). With five icons the bar starts at x = 88 instead of 96. 1055 is the bar with
    # the icon selected, 1150 the result message. WRAM is compared at 1339, still in the fight: later the
    # live stage map's scratch bytes differ, so there only the picture (1599) is compared.
    neutral = ["849:f93e=35"]    # $7E:F93E = $23, as 05:91BB passes it for a neutral monster fight
    nav = [(850, "A")] + [(980 + 20 * i, "RIGHT") for i in range(4)]
    hover = [(850, "128,100,r")] + [(980 + 20 * i, "%d,119,h" % (112 + 16 * min(i, 3))) for i in range(4)]
    kw = {"frames": 1340, "pokes": neutral, "at": (1055, 1150)}

    def icons(result):
        return result[2][0xF932] & 1, result[2][0x460], result[2][0x7A2]    # fifth slot, bar x, selection

    for name, pokes, want in (("a neutral fight", neutral, (1, 88)), ("this fight as it is", [], (0, 96)),
                              ("after it was used (F931 bit 1)", neutral + ["849:f931=2"], (0, 96))):
        got = run(tmp, "fc", script=[(850, "A")], pokes=pokes, frames=1000, at=(960,))
        check("BEFRIEND: %s: fifth icon %s" % (name, "shown" if want[0] else "absent"), icons(got)[:2] == want)

    # the pointer visits TACTICS, RETREAT, ANIMATION, BEFRIEND, as four RIGHT presses do
    p = run(tmp, "fvp", script=nav, **dict(kw, frames=1056, at=()))
    h = run(tmp, "fvh", clicks=hover, **dict(kw, frames=1056, at=()))
    check("BEFRIEND: hover selects the fifth icon", icons(h) == (1, 88, 4))
    same("BEFRIEND: hover equals RIGHT", h, p, SOUND + STACK)

    idle = run(tmp, "fi", script=nav, **kw)
    a = run(tmp, "fp", script=nav + [(1059, "A")], **kw)
    m = run(tmp, "fm", script=nav, clicks=[(1060, "160,119")], **kw)
    check("BEFRIEND: A uses the icon (F931 bit 1) and shows the result", a[2][0xF931] & 2 and a[0][1150] != idle[0][1150])
    same("BEFRIEND: click equals A", m, a, LIST_STACK)
    am = run(tmp, "fpm", script=nav + [(1059, "A")], pokes=neutral, frames=1600, at=())
    mm = run(tmp, "fmm", script=nav, clicks=[(1060, "160,119")], pokes=neutral, frames=1600, at=())
    check("BEFRIEND: click equals A on the stage map after it", am[0] == mm[0])
    same("BEFRIEND: pointer alone equals the pad",
         run(tmp, "fh", clicks=hover + [(1060, "160,119")], **kw), a, SOUND + LIST_STACK)
    one = run(tmp, "fo", clicks=[(850, "128,100,r"), (1060, "160,119")], **kw)
    check("BEFRIEND: one click without hover uses it", one[2][0xF931] & 2)

    b = run(tmp, "fbp", script=nav + [(1059, "B")], **kw)
    r = run(tmp, "fbm", script=nav, clicks=[(1060, "20,20,r")], **kw)
    same("BEFRIEND: right click with the icon selected equals B", r, b, LIST_STACK)
    check("BEFRIEND: B closes the bar, icon not used", b[0][1150] != idle[0][1150] and not b[2][0xF931] & 2)
    b = run(tmp, "frp", script=nav + [(1059, "A"), (1149, "B")], **kw)
    r = run(tmp, "frm", script=nav, clicks=[(1060, "160,119"), (1150, "20,20,r")], **kw)
    same("BEFRIEND: right click on the result message equals B", r, b, LIST_STACK)


def cards(tmp):
    """TAROT CARD, the first icon, in the stage-0 fight (the card stock $0DBE holds cards in this state, no poke).
    List lines are 12 pixels apart from y 36. Mouse (right click, click, click on a line, click) against pad (A, A, DOWN x n, A, A)."""
    for name, down, line in (("first card", 0, "80,36"), ("third card", 2, "80,60")):
        nav = [(850, "A"), (1000, "A")] + [(1100 + 20 * i, "DOWN") for i in range(down)]
        t = 1100 + 20 * down
        kw = {"at": (1090, t + 90), "frames": t + 300}
        a = run(tmp, "tp", script=nav + [(t - 1, "A"), (t + 99, "A")], **kw)
        hover = [(1100 + 20 * i, "80,%d,h" % (48 + 12 * i)) for i in range(down)]
        m = run(tmp, "tm", clicks=[(850, "128,100,r"), (1000, "105,119")] + hover + [(t, line), (t + 100, line)], **kw)
        same("TAROT CARD, %s: click, click equals A, A" % name, m, a, SOUND + STACK)
        check("TAROT CARD, %s: card stock equals the pad's" % name, m[2][0xDBE:0xDCE] == a[2][0xDBE:0xDCE])
        b = run(tmp, "tbp", script=nav + [(t - 1, "A"), (t + 99, "B")], **kw)
        r = run(tmp, "tbm", clicks=[(850, "128,100,r"), (1000, "105,119")] + hover + [(t, line), (t + 100, "20,20,r")], **kw)
        check("TAROT CARD, %s: A uses the card, B keeps it" % name, a[2][0xDBE:0xDCE] != b[2][0xDBE:0xDCE])
        same("TAROT CARD, %s: right click on the card page equals B" % name, r, b, SOUND + STACK)


def animation_off(tmp):
    """The fight goes on with ANIMATION OFF (F93E poked to 0 for setup only): mouse against pad, screenshots to the end."""
    nav = [(850, "A"), (980, "RIGHT"), (1000, "RIGHT"), (1020, "RIGHT")]
    hover = [(850, "128,100,r"), (980, "120,119,h"), (1000, "136,119,h"), (1020, "152,119,h")]
    kw = {"pokes": ["1055:f93e=0"], "frames": 2000, "at": (1300, 1500)}
    close = [(1200, "B")]    # the bar closes and the fight plays on
    a = run(tmp, "op", script=nav + [(1059, "A")] + close, **kw)
    m = run(tmp, "om", script=nav + close, clicks=[(1060, "152,119")], **kw)
    h = run(tmp, "oh", script=close, clicks=hover + [(1060, "152,119")], **kw)
    on = run(tmp, "on", script=nav + close, **{**kw, "pokes": []})
    check("ANIMATION OFF: the pad sets it", setting(a) == (1, 1))
    check("ANIMATION OFF: the fight looks other than with ANIMATION ON", any(a[0][f] != on[0][f] for f in kw["at"] + (1999,)))
    same("ANIMATION OFF, whole fight: click equals A", m, a, STACK)
    same("ANIMATION OFF, whole fight: pointer alone equals the pad", h, a, SOUND + STACK)


with tempfile.TemporaryDirectory() as tmp:
    if STEP:
        state = stage2_fight(tmp)
    elif NEUTRAL or FULL:
        state = neutral_fight(tmp)
        if os.path.exists(state):
            (full_army(tmp, ONLY) if FULL else neutral(tmp))
    else:
        animation(tmp)
        befriend(tmp)
        cards(tmp)
        animation_off(tmp)
    if not (NEUTRAL or FULL) and os.path.exists(state):
        tactics(tmp)
        retreat(tmp)

sys.exit(status())
