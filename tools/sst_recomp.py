"""Emit each SingleStepTests vector as a statically recompiled block (constant operands), to
validate the recompiler's code path. usage: sst_recomp.py TESTS.txt OUT.c [per_opcode]"""
import sys, os
sys.path.insert(0, os.path.dirname(__file__))
from ops65816 import emit, oplen
src, out = sys.argv[1], sys.argv[2]
per = int(sys.argv[3]) if len(sys.argv) > 3 else 40
cnt = {}
fns = []
lines_out = []
with open(out, "w") as o:
    o.write('#include "cpu.h"\n')
    for line in open(src):
        a, b = line.split("|")
        v = list(map(int, a.split()))
        pc, s, p, A, X, Y, dbr, d, pbr, e = v[:10]
        n = v[10]
        ram = dict(zip(v[11:11 + 2 * n:2], v[12:12 + 2 * n:2]))
        op = ram.get((pbr << 16) | pc)
        if op is None:
            continue
        m, x = (p >> 5) & 1, (p >> 4) & 1
        k = (op, m, x)
        if cnt.get(k, 0) >= per:
            continue
        cnt[k] = cnt.get(k, 0) + 1
        ln = oplen(op, m, x)
        operand = 0
        try:
            for i in range(ln):
                operand |= ram[(pbr << 16) | ((pc + 1 + i) & 0xffff)] << (8 * i)
        except KeyError:
            cnt[k] -= 1
            continue
        nxt = (pc + 1 + ln) & 0xffff
        body, term = emit(op, m, x, operand, nxt, pc)
        name = "t%d" % len(fns)
        o.write("static void %s(void) {\n  {\n    %s\n  }\n%s}\n" % (name, "\n    ".join(body), "" if term else "  cpu.pc = 0x%X;\n" % nxt))
        fns.append(name)
        lines_out.append(line)
    o.write("void (*const rc_tests[])(void) = {%s, 0};\n" % ", ".join(fns))
with open(out + ".txt", "w") as f:
    f.writelines(lines_out)
print(len(fns), "recompiled test blocks")
