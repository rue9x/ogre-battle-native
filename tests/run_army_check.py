#!/usr/bin/env python3
"""Army management by mouse only (OGRE-72). Usage: run_army_check.py <ogre-exe> <install-dir>

Needs a real install (never the ROM); CTest registers it only when OGRE_TEST_INSTALL is set. tools/army_route.py builds the
start state from a cold boot with clicks (name FIRESEAL, stage 29) plus one preparation (a shop on every town, two
equipment items in the item list), then the route is clicks only. Each action is checked in the game's RAM at a
checkpoint frame (the route is run up to that frame, WRAM is dumped) or by a routine hit:

  shop      money -400, item 165 (CURE) in the item list `$157E`
  equip     SONIC (1) in the equipment list `$F5BC`, one less in `$157E`; then DURANDAL (2): SONIC back in `$157E`
  sell      money +200, CURE gone from `$157E`
  info page a character of the map unit window opens the unit info page (02:D293), which waits at 02:EC3B / EC3E
            for a click; the click closes it
  remove    the stock list `$0F35..` grows by one
  pages     with a stock of 50 characters (three pages) a click low in the panel of page 2 opens it like the pad's RIGHT, A
  add       ADD CHARACTER by clicks: unit 2 gets the character back (members `$0E82..`, stock `$0F35..`), equal to the
            same add with the pad; a right click at each of its steps leaves the same state as B
  use       USE ITEM (STR on a character) by clicks equals the pad: item list, characters, screen; a right click at
            each step equals B
  dispose   DISPOSE ITEM (2 STR, wheel) likewise
  formation the unit member order `$0E82..` changes
  class     exactly one class id of `$085A..` changes
  world     VIEW STATUS, REMOVE CHARACTER, FORMATION and CHANGE LEADER on the army screen of the world-map scroll menu
            (no unit deployed), with 8 icons and with 7 (empty stock): clicks equal the pad; right click equals B.
            ERASE CHARACTER likewise (unit, Unit Leader refusal, stock), right click at each step in both
  deployed  a unit that is out on the stage map ("OUT") cannot be picked for REMOVE CHARACTER, by click as by pad
  leader    CHANGE LEADER by clicks: the leader flag (bit 7 of `$08FA..`) moves to another character of unit 2; roster
            and flags equal the pad's; a right click at each step from the unit pick leaves the same state as B
  erase     ERASE CHARACTER by clicks, a character of a unit and one of the stock (reached by scrolling the picker): one
            character is gone, the army data `$0800..$0F90` equals the pad's; a right click at each step (icon, panel,
            character, confirmation) leaves the roster unchanged, like B
  picker    the edge of the screen scrolls the picker both ways; a click registers in every frame of its 5-frame loop
About 10 minutes interpreted.
"""
import os
import re
import subprocess
import sys
import tempfile
from collections import Counter

exe, inst = sys.argv[1:3]
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
import army_route

fail = 0


def check(name, ok):
    global fail
    print("%-70s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


def u24(w, a):
    return w[a] | w[a + 1] << 8 | w[a + 2] << 16


def inventory(w):
    """{item id: count} of the 62 (id, count) slots at $157E."""
    return {w[0x157E + 2 * i]: w[0x157F + 2 * i] for i in range(62) if w[0x157E + 2 * i]}


def stock(w):
    out, i = [], 0x0F35
    while w[i] != 0xFF and len(out) < 64:
        out.append(w[i])
        i += 1
    return out


with tempfile.TemporaryDirectory() as out:
    route = army_route.build_route()
    m = route.marks
    state = army_route.build_start(exe, inst, out)
    check("start state was built", os.path.exists(state))

    def at(name, extra=0):
        w, _ = army_route.run(exe, inst, out, state, m[name] + extra)
        return w

    w0, _ = army_route.run(exe, inst, out, state, 5)
    g0, inv0 = u24(w0, 0x1578), inventory(w0)
    check("start: 300000 Goth, SONIC x2 and DURANDAL x2, nothing equipped", g0 == 300000 and inv0 == {1: 2, 2: 2} and
          not any(w0[0xF5BC:0xF5BC + 32]))

    w = at("bought")
    check("shop: 1200 Goth paid for 3 (%d)" % u24(w, 0x1578), u24(w, 0x1578) == g0 - 1200)
    check("shop: 3 CURE (165) are in the item list", inventory(w).get(165) == 3)

    # the same purchase with the pad: down, down (down = more), A, A (Yes). Gold and inventory must match the wheel + click route
    pre_buy = os.path.join(out, "pre_buy.state")
    army_route.run(exe, inst, out, state, m["before_amount"] + 1,
                   extra=["--save-state", "%d:%s" % (m["before_amount"], pre_buy)])
    sp = os.path.join(out, "buy_pad.txt")
    with open(sp, "w") as fh:
        fh.write("80 83 DOWN\n100 103 DOWN\n120 123 A\n200 203 A\n")
    subprocess.run([exe, "--data", inst, "--user", os.path.join(out, "user"), "--no-sram", "--no-mods", "--headless",
                    "420", "--load-state", pre_buy, "--script", sp, "--dump-wram", os.path.join(out, "wp.bin")],
                   capture_output=True, text=True, timeout=1200)
    with open(os.path.join(out, "wp.bin"), "rb") as fh:
        wp = fh.read()
    check("shop: pad path pays the same (%d) and gets the same items" % u24(wp, 0x1578),
          u24(wp, 0x1578) == u24(w, 0x1578) and inventory(wp) == inventory(w))

    w = at("equipped")
    eq = [b for b in w[0xF5BC:0xF5BC + 32] if b]
    check("equip: SONIC (1) is on a character, one left in the item list", eq == [1] and inventory(w).get(1) == 1)
    w = at("swapped")
    eq = [b for b in w[0xF5BC:0xF5BC + 32] if b]
    inv = inventory(w)
    check("equip: DURANDAL (2) replaced it, SONIC is back (x2)", eq == [2] and inv.get(2) == 1 and inv.get(1) == 2)

    w = at("sold")
    check("sell: 200 Goth received (%d)" % u24(w, 0x1578), u24(w, 0x1578) == g0 - 1200 + 200)
    check("sell: 2 CURE are left in the item list", inventory(w).get(165) == 2)

    # the unit info page of a character (map unit window): opened (02:D293), it waits at 02:EC3B (the wait loop of
    # 02:EC3E) and the click closes it, so the route goes on
    _, err = army_route.run(exe, inst, out, state, m["info_page"] + 260, traces=["02:D293", "02:EC3B"])
    d293 = [int(f) for f in re.findall(r"call 02:D293 frame (\d+)", err)]
    ec3b = [int(f) for f in re.findall(r"call 02:EC3B frame (\d+)", err)]
    page = [f for f in ec3b if f < d293[0] + 200] if d293 else []
    check("info page: opens (02:D293 x%d)" % len(d293), len(d293) >= 1)
    check("info page: it waits for a click (02:EC3B x%d)" % len(page), len(page) >= 30)
    check("info page: the click closes it (it waits %d frames, not for ever)" % len(page), 0 < len(page) < 110)

    wb = at("removed", -100)
    wa = at("removed")
    check("remove: the stock list grows by one (%d -> %d)" % (len(stock(wb)), len(stock(wa))),
          len(stock(wa)) == len(stock(wb)) + 1)

    # ADD CHARACTER: from the state before it, the click route and the pad script must leave the same roster
    def save_at(mark):
        path = os.path.join(out, mark + ".state")
        army_route.run(exe, inst, out, state, m[mark] + 1, extra=["--save-state", "%d:%s" % (m[mark], path)])
        return path

    pre = save_at("before_add")
    SETTLE = 70      # frames the army screen needs after a state load before it takes input

    def from_pre(frames, clicks=(), script=(), pokes=(), pre=pre):
        cmd = [exe, "--data", inst, "--user", os.path.join(out, "user"), "--no-sram", "--no-mods", "--headless",
               str(frames), "--load-state", pre, "--dump-wram", os.path.join(out, "w.bin")]
        for f, a, v in pokes:
            cmd += ["--poke16", "%d:%X=%d" % (f, a, v)]
        for c in clicks:
            cmd += ["--click", c]
        if script:
            sp = os.path.join(out, "pad.txt")
            with open(sp, "w") as fh:
                fh.write("\n".join(script) + "\n")
            cmd += ["--script", sp]
        subprocess.run(cmd, capture_output=True, text=True, timeout=1200)
        with open(os.path.join(out, "w.bin"), "rb") as fh:
            return fh.read()

    def pad(steps, cancel=None):
        """The pad script of `steps`, shifted by SETTLE."""
        return ["%d %d %s" % (SETTLE + int(f), SETTLE + int(t), k)
                for f, t, k in (l.split() for l in army_route.step_script(steps, cancel))]

    def screen(w):
        """roster, stock list and the widget table of the picker"""
        return (bytes(w[0x0E82:0x0EA4]), bytes(w[0x0F35:0x0F60]), bytes(w[0x004A:0x004C]), bytes(w[0x0424:0x0426]),
                bytes(w[0x0474:0x0476]), bytes(w[0x0426:0x0426 + 96]))

    end = SETTLE + army_route.ADD_DONE + 20
    w_before = from_pre(SETTLE + 10)
    w_click = from_pre(end, army_route.step_clicks(SETTLE, army_route.ADD_STEPS))
    w_pad = from_pre(end, script=pad(army_route.ADD_STEPS))
    check("add: the stock list shrinks by one (%d -> %d)" % (len(stock(w_before)), len(stock(w_click))),
          len(stock(w_click)) == len(stock(w_before)) - 1)
    check("add: unit 2 has one more member", w_click[0x0E83:0x0EA4] != w_before[0x0E83:0x0EA4])
    check("add: the click route gives the same roster, stock and screen as the pad", screen(w_click) == screen(w_pad))
    check("add: the pad run really added (not an identical no-op)", screen(w_pad) != screen(w_before))
    for i in range(3, len(army_route.ADD_STEPS)):
        cs = from_pre(end, army_route.step_clicks(SETTLE, army_route.ADD_STEPS, i))
        ps = from_pre(end, script=pad(army_route.ADD_STEPS, i))
        check("add: right click at step %d (%s) is the same as B" % (i, army_route.ADD_STEPS[i][1]),
              screen(cs) == screen(ps))

    # a stock of 50 characters is shown as three pages (22 + 22 + 6): the 2nd and 3rd are panels of the picker too, as
    # high as their rows. The click route points low in page 2, opens it and adds its first character
    ids = [i % 48 + 1 for i in range(army_route.ADD_PAGES_STOCK)] + [0xFF, 0xFF]
    pokes = [(SETTLE + 100, 0x0F35 + i, ids[i] | ids[i + 1] << 8) for i in range(0, len(ids), 2)]
    steps = army_route.ADD_PAGES_STEPS
    end = SETTLE + army_route.ADD_PAGES_DONE + 20
    w_before = from_pre(SETTLE + 150, pokes=pokes)
    w_click = from_pre(end, army_route.step_clicks(SETTLE, steps), pokes=pokes)
    w_pad = from_pre(end, script=pad(steps), pokes=pokes)
    check("pages: the stock list has %d characters" % len(stock(w_before)), len(stock(w_before)) == 50)
    gone = list(stock(w_before))
    for c in stock(w_click):
        if c in gone:
            gone.remove(c)
    check("pages: the stock shrinks by one (%d -> %d): character %s is added to unit 2" % (
        len(stock(w_before)), len(stock(w_click)), gone), len(stock(w_click)) == 49 and len(gone) == 1)
    check("pages: unit 2 has one more member", w_click[0x0E83:0x0EA4] != w_before[0x0E83:0x0EA4])
    check("pages: the click route gives the same roster, stock and screen as the pad", screen(w_click) == screen(w_pad))

    # USE ITEM and DISPOSE ITEM: from the same state, clicks and pad must leave the same items, characters and screen;
    # a right click at any step must equal B there
    rows = {a: army_route.build_item_state(exe, inst, out, state, a) for a in (False, True)}

    def from_items(items, frames, clicks=(), script=()):
        dump, shot = os.path.join(out, "w.bin"), os.path.join(out, "item.png")
        cmd = [exe, "--data", inst, "--user", os.path.join(out, "user"), "--no-sram", "--no-mods", "--headless",
               str(frames), "--load-state", items, "--dump-wram", dump, "--shot", "%d:%s" % (frames - 1, shot)]
        for c in clicks:
            cmd += ["--click", c]
        if script:
            sp = os.path.join(out, "pad.txt")
            with open(sp, "w") as fh:
                fh.write("\n".join(script) + "\n")
            cmd += ["--script", sp]
        subprocess.run(cmd, capture_output=True, text=True, timeout=1200)
        with open(dump, "rb") as fh, open(shot, "rb") as sh:
            return fh.read(), sh.read()

    def pad(steps, cancel=None):
        return ["%d %d %s" % (SETTLE + int(l.split()[0]), SETTLE + int(l.split()[1]), l.split()[2])
                for l in army_route.step_script(steps, cancel)]

    def army(w):
        """item list, character arrays ($0700..: HP, class, ...), strength / agility / intelligence and equipment"""
        return bytes(w[0x157E:0x15FA]), bytes(w[0x085A:0x0F35]), bytes(w[0xF24C:0xF5E0])

    for name, items, steps, done, left in (
            ("use", rows[False], army_route.USE_STEPS, army_route.USE_DONE, 2),
            ("use (army screen)", rows[True], army_route.USE_ARMY_STEPS, army_route.USE_ARMY_DONE, 2),
            ("dispose", rows[False], army_route.DISPOSE_STEPS, army_route.DISPOSE_DONE, 1)):
        w_before, _ = from_items(items, SETTLE)
        end = SETTLE + done
        w_click, p_click = from_items(items, end, army_route.step_clicks(SETTLE, steps))
        w_pad, p_pad = from_items(items, end, script=pad(steps))
        check("%s: %d of 3 STR are left (clicks %s, pad %s)" % (name, left, inventory(w_click).get(159),
              inventory(w_pad).get(159)), inventory(w_click).get(159) == left and inventory(w_pad).get(159) == left)
        up = [(i, w_before[0xF24C + i], w_click[0xF24C + i]) for i in range(100) if w_before[0xF24C + i] != w_click[0xF24C + i]]
        if left == 2:
            check("%s: one character's strength went up (%s)" % (name, up), len(up) == 1 and up[0][2] > up[0][1])
        else:
            check("dispose: no character changed", army(w_click)[1:] == army(w_before)[1:])
        check("%s: clicks and pad give the same items and characters" % name, army(w_click) == army(w_pad))
        check("%s: clicks and pad end on the same screen" % name, p_click == p_pad)
        for i, (_, key, _) in enumerate(steps):
            wc, pc = from_items(items, end, army_route.step_clicks(SETTLE, steps, i))
            wp, pp = from_items(items, end, script=pad(steps, cancel=i))
            check("%s: right click at step %d (%s) is the same as B" % (name, i, key),
                  army(wc) == army(wp) and pc == pp)

    # the army screen's unit picker reads input once every 5 frames: a lone right click must land at every phase
    for k in range(5):
        steps = army_route.USE_ARMY_STEPS[:4] + [(280 + k, "B", [(280 + k, 128, 100, "r")])]
        end = SETTLE + 400
        wc, pc = from_items(rows[True], end, army_route.step_clicks(SETTLE, steps))
        wp, pp = from_items(rows[True], end, script=pad(steps))
        check("use (army screen): a right click %d frames later still leaves the unit picker" % k,
              army(wc) == army(wp) and pc == pp)

    wb = at("before_formation")
    wa = at("formed")
    check("formation: the unit member order changed", wa[0x0E83:0x0EA4] != wb[0x0E83:0x0EA4])

    wb = at("before_class")
    wa = at("classed")
    diff = [i for i in range(100) if wa[0x085A + i] != wb[0x085A + i]]
    check("class: exactly one class id changed (character %s: %s -> %s)" % (
        diff, [wb[0x085A + i] for i in diff], [wa[0x085A + i] for i in diff]), len(diff) == 1)

    # CHANGE LEADER: same comparison; the leader of a unit is the member with bit 7 of $08FA[character] set
    pre = save_at("before_leader")
    steps = army_route.CHANGE_LEADER_STEPS

    def result(w):
        return screen(w) + (bytes(w[0x08FA:0x095E]),)

    def leaders(w):
        return {i for i in range(100) if w[0x08FA + i] & 0x80}

    end = SETTLE + army_route.CHANGE_LEADER_DONE + 20
    w_before = from_pre(SETTLE + 10, pre=pre)
    w_click = from_pre(end, army_route.step_clicks(SETTLE, steps), pre=pre)
    w_pad = from_pre(end, script=pad(steps), pre=pre)
    old, new = leaders(w_before) - leaders(w_click), leaders(w_click) - leaders(w_before)
    check("leader: the leader flag moves from character %s to %s" % (sorted(old), sorted(new)), len(old) == len(new) == 1)
    check("leader: the click route gives the same roster, leader flags and screen as the pad",
          result(w_click) == result(w_pad))
    for i in range(3, len(steps)):
        cs = from_pre(end, army_route.step_clicks(SETTLE, steps, i), pre=pre)
        ps = from_pre(end, script=pad(steps, i), pre=pre)
        check("leader: right click at step %d (%s) is the same as B" % (i, steps[i][1]),
              result(cs) == result(ps) and leaders(cs) == leaders(w_before))
    wa = at("led")
    check("leader: the whole route ends with the same leaders", leaders(wa) == leaders(w_click))

    # ERASE CHARACTER, from a unit and from the stock. `army` is everything the army is made of: characters, units, stock
    pre = save_at("before_erase")

    def army_data(w):
        return bytes(w[0x0800:0x0F90])

    def members(w):
        """every character id of the unit list and the stock"""
        return Counter(b for b in w[0x0E82:0x0F35] if b != 0xFF) + Counter(stock(w))

    w_before = from_pre(SETTLE + 10, pre=pre)
    for name, steps, done in (("erase", army_route.ERASE_STEPS, army_route.ERASE_DONE),
                              ("erase stock", army_route.ERASE_STOCK_STEPS, army_route.ERASE_STOCK_DONE)):
        end = SETTLE + done + 20
        w_click = from_pre(end, army_route.step_clicks(SETTLE, steps), pre=pre)
        w_pad = from_pre(end, script=pad(steps), pre=pre)
        gone = members(w_before) - members(w_click)
        check("%s: one character is gone (id %s)" % (name, sorted(gone)), sum(gone.values()) == 1 and
              not members(w_click) - members(w_before))
        check("%s: it came from the %s" % (name, "stock" if "stock" in name else "unit"),
              (len(stock(w_click)) == len(stock(w_before)) - 1) == ("stock" in name))
        check("%s: the click route gives the same army data as the pad" % name, army_data(w_click) == army_data(w_pad))
        # cancel at every step. After a cancel at the Yes the character list is still open: close it, so that a
        # roster change would be stored
        yes, close = len(steps) - 2, steps[-1]
        for i in range(len(steps) - 1):
            if not steps[i][2]:
                continue
            clicks = army_route.step_clicks(SETTLE, steps, i)
            script = pad(steps, i)
            if i == yes:
                clicks += army_route.step_clicks(SETTLE, [close])
                script += pad([close])
            cs = from_pre(end, clicks, pre=pre)
            ps = from_pre(end, script=script, pre=pre)
            check("%s: right click at step %d leaves the army unchanged, like B" % (name, i),
                  members(cs) == members(w_before) and army_data(cs) == army_data(ps))
    # refused for a Unit Leader: one click closes the message, so the right click after it reaches the icon bar
    end = SETTLE + army_route.ERASE_DONE + 20
    cs = from_pre(end, army_route.step_clicks(SETTLE, army_route.ERASE_LEADER_STEPS), pre=pre)
    back = army_route.step_clicks(SETTLE, army_route.ERASE_STEPS[:5] + [army_route.ERASE_STEPS[-1]])
    ref = from_pre(end, back, pre=pre)
    check("erase: a Unit Leader is refused and a click closes the message",
          members(cs) == members(w_before) and screen(cs) == screen(ref))
    wa = at("erased")
    check("erase: the whole route ends one character short", sum((members(w_before) - members(wa)).values()) == 1)

    # the picker's edges (the column peeking in) and its slow loop: $1777 is the first shown panel
    open_picker = army_route.step_clicks(SETTLE, army_route.ERASE_ICON_STEPS)
    w = from_pre(SETTLE + 260, open_picker + ["%d:253,100" % (SETTLE + 160)], pre=pre)
    check("picker: a click at the right edge scrolls a column (%d)" % w[0x1777], w[0x1777] == 3)
    w = from_pre(SETTLE + 360, open_picker + ["%d:253,100" % (SETTLE + 160), "%d:3,100" % (SETTLE + 260)], pre=pre)
    check("picker: a click at the left edge scrolls back (%d)" % w[0x1777], w[0x1777] == 0)
    taken = [from_pre(SETTLE + 260, open_picker + ["%d:253,100" % (SETTLE + 160 + k)], pre=pre)[0x1777] == 3
             for k in range(5)]
    check("picker: a click in any of 5 successive frames is taken %s" % taken, all(taken))

    # the army screen of the world-map scroll menu: no unit is deployed. Clicks and pad must leave the same army data
    # and screen; with 8 icons a right click at each step from the unit pick must equal B
    def roster(w):
        return army(w) + (bytes(w[0x0F35:0x0F60]),)

    world = army_route.build_world_states(exe, inst, out)
    for seven in (False, True):
        for flow in ("view", "remove", "formation", "leader"):
            name = "world %d icons, %s" % (7 if seven else 8, flow)
            steps, done = army_route.world_flow(flow, seven)
            items, end = world[seven], SETTLE + done
            w_before, _ = from_items(items, SETTLE)
            w_click, p_click = from_items(items, end, army_route.step_clicks(SETTLE, steps))
            w_pad, p_pad = from_items(items, end, script=pad(steps))
            check("%s: clicks and pad give the same army data" % name, roster(w_click) == roster(w_pad))
            check("%s: clicks and pad end on the same screen" % name, p_click == p_pad)
            if flow == "view":
                # the status page is up before the two right clicks / B presses
                shown = SETTLE + steps[-2][0] - 10
                _, sc = from_items(items, shown, army_route.step_clicks(SETTLE, steps[:-2]))
                _, sp = from_items(items, shown, script=pad(steps[:-2]))
                _, bar = from_items(items, SETTLE)
                check("%s: the same status page, left again" % name, sc == sp and sc != bar and sc != p_click)
                check("%s: no army data changed" % name, roster(w_click) == roster(w_before))
            elif flow == "remove":
                check("%s: the stock grows by one" % name, len(stock(w_click)) == len(stock(w_before)) + 1)
            elif flow == "formation":
                check("%s: the unit member order changed" % name, w_click[0x0E83:0x0EA4] != w_before[0x0E83:0x0EA4])
            else:
                check("%s: the leader flag moved" % name, len(leaders(w_before) - leaders(w_click)) == 1 and
                      len(leaders(w_click) - leaders(w_before)) == 1)
            if seven:
                continue
            first = next(i for i, step in enumerate(steps) if step[1] == "A") + 1
            # a unit panel under the pointer takes the picker's cursor, so right click on the unit the flow uses
            panel = (120, 120) if flow == "formation" else (30, 115)
            for i in range(first, len(steps)):
                wc, pc = from_items(items, end, army_route.step_clicks(SETTLE, steps, i, panel))
                wp, pp = from_items(items, end, script=pad(steps, cancel=i))
                check("%s: right click at step %d (%s) is the same as B" % (name, i, steps[i][1]),
                      roster(wc) == roster(wp) and pc == pp)

    # ERASE CHARACTER on the same screen: a character of unit 2, its leader (refused) and, with 8 icons only (7 means an
    # empty stock), a character of the stock. Army data and screen equal the pad's; so does a right click at each step
    # from the icon, compared with B there
    for seven, flow in ((s, f) for s in (False, True) for f in ("erase", "erase leader", "erase stock")
                        if not (s and f == "erase stock")):
        name = "world %d icons, %s" % (7 if seven else 8, flow)
        steps, done = army_route.world_flow(flow, seven)
        items, end = world[seven], SETTLE + done
        w_before, _ = from_items(items, SETTLE)
        w_click, p_click = from_items(items, end, army_route.step_clicks(SETTLE, steps))
        w_pad, p_pad = from_items(items, end, script=pad(steps))
        check("%s: clicks and pad give the same army data" % name, army_data(w_click) == army_data(w_pad))
        check("%s: clicks and pad end on the same screen" % name, p_click == p_pad)
        gone = members(w_before) - members(w_click)
        if flow == "erase leader":
            check("%s: no army data changed" % name, army_data(w_click) == army_data(w_before))
            shown = SETTLE + steps[-2][0] - 10     # "You cannot erase a Unit Leader." is up
            _, mc = from_items(items, shown, army_route.step_clicks(SETTLE, steps[:-2]))
            _, mp = from_items(items, shown, script=pad(steps[:-2]))
            check("%s: the same refusal message, closed by the click" % name, mc == mp and mc != p_click)
        else:
            check("%s: one character is gone from the %s (id %s)" % (
                name, "stock" if "stock" in flow else "unit", sorted(gone)),
                sum(gone.values()) == 1 and not members(w_click) - members(w_before) and
                (len(stock(w_click)) == len(stock(w_before)) - 1) == ("stock" in flow))
        # the stock panel shows where the pointer clicked it; a unit panel under the pointer takes the picker's cursor
        panel = (200, 40) if flow == "erase stock" else (30, 115)
        first = next(i for i, step in enumerate(steps) if step[1] == "A")
        for i in range(first, len(steps) - 1):     # the last step is the right click that closes the list
            if not steps[i][2]:
                continue
            clicks, script = army_route.step_clicks(SETTLE, steps, i, panel), pad(steps, cancel=i)
            if flow != "erase leader" and i == len(steps) - 2:     # No at the question: close the list too
                clicks += army_route.step_clicks(SETTLE, steps[-1:])
                script += pad(steps[-1:])
            wc, pc = from_items(items, end, clicks)
            wp, pp = from_items(items, end, script=script)
            check("%s: right click at step %d (%s) is the same as B" % (name, i, steps[i][1]),
                  army_data(wc) == army_data(wp) == army_data(w_before) and pc == pp)

    # the stage map's army screen: unit 1 is deployed ("OUT") and cannot be picked, by click as by pad
    steps = army_route.OUT_UNIT_STEPS
    stage = save_at("before_view")
    end = SETTLE + army_route.OUT_UNIT_DONE
    w_before, _ = from_items(stage, SETTLE)
    _, p_picker = from_items(stage, SETTLE + steps[-1][0] - 20, army_route.step_clicks(SETTLE, steps[:-1]))
    w_click, p_click = from_items(stage, end, army_route.step_clicks(SETTLE, steps))
    w_pad, p_pad = from_items(stage, end, script=pad(steps))
    check("deployed unit: clicks and pad stay in the unit picker, nothing changes",
          p_click == p_pad == p_picker and roster(w_click) == roster(w_pad) == roster(w_before))

    cmd = army_route.command(exe, inst, out, state, 10)
    check("only --click input after the start state (no --script, --auto-dismiss, --poke)", not any(
        a in cmd for a in ("--script", "--auto-dismiss", "--poke16", "--hold16")))

    # the command line path of the tool: army_route.py <ogre> <install> <out-dir> runs the whole route
    cli = subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(army_route.__file__)), "army_route.py"),
                          exe, inst, os.path.join(out, "cli")], capture_output=True, text=True, timeout=1800)
    check("army_route.py command line runs the route (%s)" % (cli.stdout.strip() or cli.stderr.strip()[-200:]),
          cli.returncode == 0 and cli.stdout.startswith("ok"))
sys.exit(1 if fail else 0)
