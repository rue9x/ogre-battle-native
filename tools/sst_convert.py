"""Convert (possibly truncated) SingleStepTests 65816 JSON files into a compact text format
for tools/cputest.c.  usage: sst_convert.py OUT DIR [max_per_opcode]"""
import json, os, sys
out, d = sys.argv[1], sys.argv[2]
mx = int(sys.argv[3]) if len(sys.argv) > 3 else 2000
K = ["pc", "s", "p", "a", "x", "y", "dbr", "d", "pbr", "e"]
with open(out, "w") as o:
    for fn in sorted(os.listdir(d)):
        if not fn.endswith(".n.json"):
            continue
        txt = open(os.path.join(d, fn)).read()
        parts = txt.split('\n{ "name"')
        n = 0
        for i, p in enumerate(parts):
            if i == 0:
                p = p.lstrip("[")
            else:
                p = '{ "name"' + p
            p = p.rstrip().rstrip(",").rstrip("]").rstrip()
            try:
                t = json.loads(p)
            except Exception:
                continue
            ini, fin = t["initial"], t["final"]
            o.write(" ".join(str(ini[k]) for k in K) + " %d " % len(ini["ram"]) +
                    " ".join("%d %d" % (a, v) for a, v in ini["ram"]) + " | " +
                    " ".join(str(fin[k]) for k in K) + " %d " % len(fin["ram"]) +
                    " ".join("%d %d" % (a, v) for a, v in fin["ram"]) + "\n")
            n += 1
            if n >= mx:
                break
