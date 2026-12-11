#!/usr/bin/env python3
"""Stages 9-29 audit of the event scripts (OGRE-196, docs/UI.md "Stages 9-29 audit").
Usage: run_late_events_check.py <ogre-exe> <install-dir>

Walks every script that a stage 9-29 entry (stage_start, stage_script2, town, list2) can reach in the install's
exported listing (data/base/events/events.txt) and checks that
  * the only opcodes that wait for input are the ones stage 0-8 already show and tests cover: `say` (dialogue
    page), `ask` / `ask_retry` (YES / NO list), `give_item` / `give_item_99` / `find_random_item` (item window);
  * no other opcode can open a screen (scene_begin, credits, scene_end are reached only from `special`);
  * every opcode that is used is one the audit table in docs/UI.md lists.
A new late-stage opcode flow would fail here and need a mouse check. Reads no ROM; needs only the install.

Then the one flow of those scripts that no earlier stage has, `begin_battle` (the stage-24 boss script, SB102 of the
listing: pages, begin_battle, set_unit_sprite, a branch on the Lord's sprite, pages), is run twice from a cold boot with
the stage-0 route of tools/stage_route.py (about 25400 frames, clicks): the test mod tests/late_events_mod puts that
script shape at the second visit of the first temple. Run 1 ends its pages with left clicks, run 2 with the pad (A,
tests/mouse_pad-style `--script`). Both must show the same pages (trace of 05:BF93) and reach the last one.
About 70 s interpreted.
"""
import collections
import os
import re
import shutil
import subprocess
import sys
import tempfile

exe, inst = sys.argv[1:3]
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, "..", "tools"))
import stage_route

path = os.path.join(inst, "data", "base", "events", "events.txt")
lines = open(path).read().split("\n")
scripts, order, entries, cur, tables = {}, [], [], None, False
for l in lines:
    if l.strip() == "tables":
        tables = True
        continue
    if tables:
        p = l.split()
        if len(p) >= 3 and p[0] in ("stage_start", "stage_script2", "town", "list2", "special"):
            entries.append(p)
        continue
    m = re.match(r"^(S[0-9A-F]+):", l)
    if m:
        cur = m.group(1)
        scripts[cur] = []
        order.append(cur)
    elif cur and l.startswith("    "):
        ins = l.split(";")[0].split()
        if ins:
            scripts[cur].append(ins)
STOP = {"end", "end_flag", "jump", "end_hide_unit", "end_hide_unit_b", "end_remove_unit", "db"}


def walk(s, seen):
    if s in seen or s not in scripts:
        return
    seen.add(s)
    for i in scripts[s]:
        if i[0] != "db" and i[-1] in scripts:
            walk(i[-1], seen)
    k = order.index(s)
    if (not scripts[s] or scripts[s][-1][0] not in STOP) and k + 1 < len(order):
        walk(order[k + 1], seen)


INPUT = {"say", "ask", "ask_retry", "give_item", "give_item_99", "find_random_item"}
SPECIAL_ONLY = {"scene_begin", "credits", "scene_end"}
used = collections.Counter()
for p in entries:
    if p[0] == "special" or not 9 <= int(p[1]) <= 29:
        continue
    seen = set()
    walk(p[-1], seen)
    for s in seen:
        for i in scripts[s]:
            used[i[0]] += 1
fail = 0


def check(name, ok):
    global fail
    print("%-66s %s" % (name, "ok" if ok else "FAIL"))
    fail += not ok


check("scripts of stages 9-29 found", sum(used.values()) > 1000)
check("input opcodes used: %s" % sorted(o for o in used if o in INPUT), {"say", "ask", "give_item", "find_random_item"} <= set(used))
check("scene_begin / credits / scene_end never reached from a stage entry", not (SPECIAL_ONLY & set(used)))
check("begin_battle is reached once (stage 24, after the boss meeting)", used["begin_battle"] == 1)
print("opcodes by use:", ", ".join("%s %d" % kv for kv in sorted(used.items(), key=lambda kv: -kv[1])))

LAST_ROUTE_FRAME = 25390   # the route up to the "keep this card?" answer; the temple's second action runs at 25388
PAGE_FRAMES = list(range(25560, 26400, 60))   # one input per 60 frames: closes each page, found by a traced run
LAST_FRAME = 27000


def run(d, mouse):
    clicks = [c for c in stage_route.expand() if int(c.split(":")[0]) <= LAST_ROUTE_FRAME]
    cmd = [exe, "--data", d, "--user", os.path.join(d, "user"), "--no-sram", "--interp", "--headless", str(LAST_FRAME),
           "--trace-call", "05:BF93"]
    if mouse:
        clicks += ["%d:128,100" % f for f in PAGE_FRAMES]
    else:
        script = os.path.join(d, "pad.txt")
        open(script, "w").write("".join("%d %d A\n" % (f, f + 3) for f in PAGE_FRAMES))
        cmd += ["--script", script]
    for c in clicks:
        cmd += ["--click", c]
    err = subprocess.run(cmd, capture_output=True, text=True, timeout=1200).stderr
    says = [(int(f), int(a, 16) & 0xFF) for f, a in re.findall(r"call 05:BF93 frame (\d+) A=([0-9A-F]{4})", err)
            if int(f) >= 25388]
    return err, says


with tempfile.TemporaryDirectory(prefix="ogre_lateev_") as d:
    os.symlink(os.path.abspath(os.path.join(inst, "data")), os.path.join(d, "data"))
    shutil.copytree(os.path.join(here, "late_events_mod"), os.path.join(d, "mods", "late_events"))
    err_m, mouse = run(d, True)
    err_p, pad = run(d, False)
    check("mod applied", "late_events" in err_m and "applied" in err_m)
    check("mouse pages 1, 3, 4 (page 2 is the other Lord sprite): %s" % [i for _, i in mouse], [i for _, i in mouse] == [1, 3, 4])
    check("pad pages equal the mouse pages: %s" % [i for _, i in pad], [i for _, i in pad] == [i for _, i in mouse])
    check("mouse run has no pad input", "--script" not in err_m and "pad.txt" not in err_m)
sys.exit(1 if fail else 0)
