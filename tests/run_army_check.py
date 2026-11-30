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
  formation the unit member order `$0E82..` changes
  class     exactly one class id of `$085A..` changes
About 3 minutes interpreted.
"""
import os
import re
import subprocess
import sys
import tempfile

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
    while w[i] != 0xFF and len(out) < 40:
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
    check("shop: 400 Goth paid (%d)" % u24(w, 0x1578), u24(w, 0x1578) == g0 - 400)
    check("shop: CURE (165) is in the item list", inventory(w).get(165) == 1)

    w = at("equipped")
    eq = [b for b in w[0xF5BC:0xF5BC + 32] if b]
    check("equip: SONIC (1) is on a character, one left in the item list", eq == [1] and inventory(w).get(1) == 1)
    w = at("swapped")
    eq = [b for b in w[0xF5BC:0xF5BC + 32] if b]
    inv = inventory(w)
    check("equip: DURANDAL (2) replaced it, SONIC is back (x2)", eq == [2] and inv.get(2) == 1 and inv.get(1) == 2)

    w = at("sold")
    check("sell: 200 Goth received (%d)" % u24(w, 0x1578), u24(w, 0x1578) == g0 - 400 + 200)
    check("sell: CURE is gone from the item list", 165 not in inventory(w))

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

    wb = at("before_formation")
    wa = at("formed")
    check("formation: the unit member order changed", wa[0x0E83:0x0EA4] != wb[0x0E83:0x0EA4])

    wb = at("before_class")
    wa = at("classed")
    diff = [i for i in range(100) if wa[0x085A + i] != wb[0x085A + i]]
    check("class: exactly one class id changed (character %s: %s -> %s)" % (
        diff, [wb[0x085A + i] for i in diff], [wa[0x085A + i] for i in diff]), len(diff) == 1)

    cmd = army_route.command(exe, inst, out, state, 10)
    check("only --click input after the start state (no --script, --auto-dismiss, --poke)", not any(
        a in cmd for a in ("--script", "--auto-dismiss", "--poke16", "--hold16")))

    # the command line path of the tool: army_route.py <ogre> <install> <out-dir> runs the whole route
    cli = subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(army_route.__file__)), "army_route.py"),
                          exe, inst, os.path.join(out, "cli")], capture_output=True, text=True, timeout=1800)
    check("army_route.py command line runs the route (%s)" % (cli.stdout.strip() or cli.stderr.strip()[-200:]),
          cli.returncode == 0 and cli.stdout.startswith("ok"))
sys.exit(1 if fail else 0)
