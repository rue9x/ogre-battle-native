"""Disassemble the ROM: disasm.py ROM ADDR(hex, 24-bit) [count] [m x]
M/X default to the state recorded in coverage/ for that address if known."""
import sys, os
sys.path.insert(0, os.path.dirname(__file__))
from ops65816 import OPS, oplen
from recomp import Rom
rom = Rom(sys.argv[1]); a = int(sys.argv[2], 16); n = int(sys.argv[3]) if len(sys.argv) > 3 else 40
known = {}
cov = os.path.join(os.path.dirname(__file__), '..', 'coverage', 'coverage.txt')
for l in open(cov):
    k = int(l, 16); known[k & 0xffffff] = ((k >> 24) & 1, (k >> 25) & 1)
m, x = known.get(a, (1, 1))
if len(sys.argv) > 5: m, x = int(sys.argv[4]), int(sys.argv[5])
for _ in range(n):
    if a in known: m, x = known[a]
    op = rom.byte(a); mn, md = OPS[op]; l = oplen(op, m, x)
    opnd = 0
    for i in range(l): opnd |= rom.byte(a + 1 + i) << (8 * i)
    s = f"{a >> 16:02X}:{a & 0xffff:04X}  m{m}x{x}  {mn} {md}"
    if l: s += f" ${opnd:0{2*l}X}"
    if md == 'rel': s += f"  -> {((a & 0xffff) + 2 + (opnd - 256 if opnd & 0x80 else opnd)) & 0xffff:04X}"
    print(s)
    if mn == 'REP': m = 0 if opnd & 0x20 else m; x = 0 if opnd & 0x10 else x
    if mn == 'SEP': m = 1 if opnd & 0x20 else m; x = 1 if opnd & 0x10 else x
    a = (a & 0xff0000) | ((a + 1 + l) & 0xffff)
