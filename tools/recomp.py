"""Static recompiler: 65816 (Ogre Battle, LoROM) -> C.

Discovers code by recursive descent from the interrupt vectors and from a
coverage file (block entry keys recorded by the runtime when it had to fall back
to the interpreter), tracking the M/X register-width flags through REP/SEP.
Each discovered block (entry pc + M/X state) becomes one C function that runs
straight-line code up to a control-flow instruction and leaves the next pc in
cpu.pc. The runtime dispatcher chains blocks and services hardware events
between them.

usage: recomp.py ROM OUTDIR [coverage.txt ...]
"""
import sys
import os
import struct
sys.path.insert(0, os.path.dirname(__file__))
from ops65816 import OPS, emit, oplen, is_terminator, BRANCH_COND

MAX_BLOCK_INSNS = 600
REJECT = {"BRK", "COP", "STP", "WDM"}


class Rom:
    def __init__(self, path):
        self.d = open(path, "rb").read()

    def off(self, addr):
        bank, a = addr >> 16, addr & 0xffff
        if a < 0x8000:
            return None
        b = bank & 0x7f
        if 0x70 <= b <= 0x7f:
            if b >= 0x7e:
                return None
        o = (b << 15) | (a & 0x7fff)
        n = len(self.d)
        if o >= n:
            # 12 Mbit: mirror upper 512KB
            if n == 0x180000 and o < 0x200000:
                o = 0x100000 + ((o - 0x100000) % 0x80000)
            else:
                o %= n
        return o

    def byte(self, addr):
        o = self.off(addr)
        return None if o is None else self.d[o]


def decode_block(rom, pc24, m, x):
    """Return (insns, successors, ok). insns = [(addr, op, operand, m, x, len)]."""
    insns = []
    succ = []
    bank = pc24 & 0xff0000
    pc = pc24 & 0xffff
    for _ in range(MAX_BLOCK_INSNS):
        a = bank | pc
        op = rom.byte(a)
        if op is None:
            return insns, succ, False
        mn, md = OPS[op]
        if mn in REJECT:
            return insns, succ, False
        n = oplen(op, m, x)
        if pc + n > 0xffff:
            return insns, succ, False
        operand = 0
        for i in range(n):
            b = rom.byte(bank | (pc + 1 + i))
            if b is None:
                return insns, succ, False
            operand |= b << (8 * i)
        insns.append((a, op, operand, m, x, n + 1))
        nxt = (pc + n + 1) & 0xffff
        if mn == "REP":
            if operand & 0x20: m = 0
            if operand & 0x10: x = 0
        elif mn == "SEP":
            if operand & 0x20: m = 1
            if operand & 0x10: x = 1
        if is_terminator(op):
            if mn in BRANCH_COND:
                t = (nxt + (operand - 256 if operand & 0x80 else operand)) & 0xffff
                succ += [(bank | t, m, x), (bank | nxt, m, x)]
            elif mn == "BRA":
                t = (nxt + (operand - 256 if operand & 0x80 else operand)) & 0xffff
                succ.append((bank | t, m, x))
            elif mn == "BRL":
                succ.append((bank | ((nxt + operand) & 0xffff), m, x))
            elif mn == "JMP" and md == "absj":
                succ.append((bank | operand, m, x))
            elif mn == "JML" and md == "long":
                succ.append((operand, m, x))
            elif mn == "JSR" and md == "absj":
                succ += [(bank | operand, m, x), ("ret", bank | nxt, m, x)]
            elif mn == "JSR":
                succ.append(("ret", bank | nxt, m, x))
                succ += [("tbl", t, m, x) for t in jump_table(rom, bank, operand)]
            elif mn == "JSL":
                succ += [(operand, m, x), ("ret", bank | nxt, m, x)]
            elif mn in ("MVN", "MVP"):
                succ += [(a, m, x), (bank | nxt, m, x)]
            elif mn == "JMP" and md == "absxi":
                succ += [("tbl", t, m, x) for t in jump_table(rom, bank, operand)]
            elif mn == "WAI":
                succ.append((bank | nxt, m, x))
            return insns, succ, True
        pc = nxt
    # too long: end the block without a terminator
    return insns, succ + [(bank | pc, m, x)], True


def jump_table(rom, bank, base, limit=128):
    """Heuristically read a table of 16-bit code pointers at bank:base."""
    out = []
    if base < 0x8000:
        return out
    lo_target = 0x10000
    for i in range(limit):
        a = base + 2 * i
        if a + 1 > 0xffff or a >= lo_target:
            break
        l, h = rom.byte(bank | a), rom.byte(bank | (a + 1))
        if l is None or h is None:
            break
        t = l | (h << 8)
        if t < 0x8000:
            break
        out.append(bank | t)
        if t > base:
            lo_target = min(lo_target, t)
    return out


def disasm(op, operand, n):
    mn, md = OPS[op]
    if n == 1:
        return mn
    return f"{mn} {md} ${operand:0{2 * (n - 1)}X}"


def main():
    rom = Rom(sys.argv[1])
    outdir = sys.argv[2]
    covfiles = sys.argv[3:]
    d = rom.d
    vec = struct.unpack("<16H", d[0x7fe0:0x8000])
    seeds = []
    # native NMI, IRQ, BRK, COP entry with any M/X
    for v in (vec[5], vec[7]):
        for m in (0, 1):
            for x in (0, 1):
                seeds.append((v, m, x, True))
    for cf in covfiles:
        if not os.path.exists(cf):
            continue
        for line in open(cf):
            line = line.strip()
            if not line:
                continue
            k = int(line, 16)
            if (k >> 26) & 1:
                continue  # emulation mode: interpreter only
            seeds.append((k & 0xffffff, (k >> 24) & 1, (k >> 25) & 1, True))
    blocks = {}
    work = list(seeds)
    sure = set()
    while work:
        a, m, x, firm = work.pop()
        key = (a, m, x)
        if firm:
            sure.add(key)
        if key in blocks:
            continue
        if rom.off(a) is None:
            continue
        insns, succ, ok = decode_block(rom, a, m, x)
        if not ok or not insns:
            blocks[key] = None
            continue
        blocks[key] = insns
        for s in succ:
            if s[0] in ("ret", "tbl"):
                work.append((s[1], s[2], s[3], False))
            else:
                work.append((s[0], s[1], s[2], firm))
    good = {k: v for k, v in blocks.items() if v}
    print(f"blocks: {len(good)} (firm {len(sure & set(good))}), rejected {len(blocks) - len(good)}")

    # emit, grouped by bank
    bybank = {}
    for k in sorted(good):
        bybank.setdefault(k[0] >> 16, []).append(k)
    os.makedirs(outdir, exist_ok=True)
    tables = []
    for bank, keys in sorted(bybank.items()):
        fn = os.path.join(outdir, f"rc_{bank:02X}.c")
        with open(fn, "w") as f:
            f.write("// GENERATED by tools/recomp.py from the original ROM - do not edit\n")
            f.write('#include "cpu.h"\n#include "recomp.h"\n\n')
            names = []
            for key in keys:
                a, m, x = key
                name = f"B_{a:06X}_{m}{x}"
                names.append((key, name))
                f.write(f"static void {name}(void) {{\n")
                insns = good[key]
                last_term = False
                for (ia, op, operand, im, ix, ln) in insns:
                    f.write(f"  // {ia >> 16:02X}:{ia & 0xffff:04X}  {disasm(op, operand, ln)}\n")
                    f.write(f"  FETCH_CYC(0x{ia:06X}, {ln});\n")
                    nxt = ((ia & 0xffff) + ln) & 0xffff
                    body, term = emit(op, im, ix, operand, nxt, ia & 0xffff)
                    if OPS[op][1] in ("long", "longx") and (operand >> 16) & 0x7f == 7 and 0xBD44 <= (operand & 0xffff) <= 0xCA65:
                        # item table reader (src/core/itemov.c): the item overlay recognises the reader by the
                        # address after the instruction, which the interpreter has in cpu.pc at that point
                        f.write(f"  cpu.pc = 0x{nxt:X};\n")
                    f.write("  {\n    " + "\n    ".join(body) + "\n  }\n")
                    last_term = term
                if not last_term:
                    ia, op, operand, im, ix, ln = insns[-1]
                    f.write(f"  cpu.pc = 0x{((ia & 0xffff) + ln) & 0xffff:X};\n")
                f.write("}\n\n")
            f.write(f"const RecompEntry rc_table_{bank:02X}[] = {{\n")
            for (a, m, x), name in names:
                f.write(f"  {{0x{(a | m << 24 | x << 25):08X}u, {name}}},\n")
            f.write("  {0, 0}\n};\n")
        tables.append(bank)
    with open(os.path.join(outdir, "rc_tables.c"), "w") as f:
        f.write('// GENERATED\n#include "recomp.h"\n')
        for b in tables:
            f.write(f"extern const RecompEntry rc_table_{b:02X}[];\n")
        f.write("const RecompEntry *const rc_tables[] = {\n")
        for b in tables:
            f.write(f"  rc_table_{b:02X},\n")
        f.write("  0\n};\n")
    with open(os.path.join(outdir, "rc_files.txt"), "w") as f:
        for b in tables:
            f.write(f"rc_{b:02X}.c\n")


if __name__ == "__main__":
    main()
