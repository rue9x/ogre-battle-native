#!/usr/bin/env python3
"""Write map.tsv and units.tsv from YOUR install: stage 1's map (data/base/maps/stage_01.tsv) with a pond of sea tiles cut
into the meadow, and the first three enemy squads of stage 1 (rows 11..13 of data/base/tables/stage_units.tsv, the first one led by class 24). The files are
complete copies of game data, so they are made at run time and never stored in the repo.
Usage: gen.py OUT_MAP OUT_UNITS INSTALL_DIR      (INSTALL_DIR holds data/base; default: two levels above this script)"""
import os, sys

out_map = sys.argv[1] if len(sys.argv) > 1 else "map.tsv"
out_units = sys.argv[2] if len(sys.argv) > 2 else "units.tsv"
inst = sys.argv[3] if len(sys.argv) > 3 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..")
base = os.path.join(inst, "data", "base")

lines = open(os.path.join(base, "maps", "stage_01.tsv")).read().split("\n")
head = [l for l in lines if l.startswith("#")]
rows = [l.split("\t") for l in lines if l and not l.startswith("#")]
sea = "01"   # the sea tile of this stage (the top left corner of the map)
for y in range(28, 31):
    for x in range(20, 25):
        rows[y][x] = sea
open(out_map, "w").write("\n".join(head + ["\t".join(r) for r in rows]) + "\n")

units = [l.split("\t") for l in open(os.path.join(base, "tables", "stage_units.tsv")).read().split("\n") if l]
cls = units[0].index("class")
squads = units[11:14]            # ids 11..13 = stage 1, records 0..2
squads[0][cls] = "24"            # the first squad (unit slot 100) leads with class 24 instead of 111
with open(out_units, "w") as f:
    for r in [units[0]] + squads:
        f.write("\t".join(r) + "\n")
