#!/usr/bin/env python3
"""Write map.tsv: stage 0's map from YOUR install (data/base/maps/stage_00.tsv) with a pond (a 7 x 4
block of the map's most common tile, which is the open sea) cut into the meadow north of the south
castle. A stage map file must be complete, so it is made at run time and never stored in the repo.
Usage: gen.py OUT INSTALL_DIR      (INSTALL_DIR holds data/base; default: next to this script, two levels up)"""
import collections, os, sys

out = sys.argv[1] if len(sys.argv) > 1 else "map.tsv"
inst = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..")
src = os.path.join(inst, "data", "base", "maps", "stage_00.tsv")
lines = open(src).read().split("\n")
head = [l for l in lines if l.startswith("#")]
rows = [l.split("\t") for l in lines if l and not l.startswith("#")]
sea = collections.Counter(c for r in rows for c in r).most_common(1)[0][0]
for y in range(36, 40):
    for x in range(28, 35):
        rows[y][x] = sea
open(out, "w").write("\n".join(head + ["\t".join(r) for r in rows]) + "\n")
