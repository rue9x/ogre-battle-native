#!/usr/bin/env python3
"""SPC700 disassembler for the sound driver in ARAM.
usage: spc700.py FILE ADDR [LEN]   FILE = an `ogre --dump-apu F:file` dump (ARAM first), a 64 KB ARAM image, or
an SPC file; ADDR/LEN in hex. Operands: $nn = direct page byte, !$nnnn = absolute, [..] indirect, branch targets
are absolute addresses."""
import sys

# op -> (format, operand byte count). {0},{1} = operand bytes, {a} = absolute word, {r} = branch target
# (relative byte first), {r2} = branch target (relative byte second), {m} = membit operand.
T = {}


def d(op, fmt, n):
    T[op] = (fmt, n)


ALU = {0x00: "OR", 0x20: "AND", 0x40: "EOR", 0x60: "CMP", 0x80: "ADC", 0xA0: "SBC"}
for b, m in ALU.items():
    d(b + 0x04, m + " A,${0:02X}", 1); d(b + 0x05, m + " A,!${a:04X}", 2); d(b + 0x06, m + " A,(X)", 0)
    d(b + 0x07, m + " A,[${0:02X}+X]", 1); d(b + 0x08, m + " A,#${0:02X}", 1)
    d(b + 0x09, m + " ${1:02X},${0:02X}", 2); d(b + 0x14, m + " A,${0:02X}+X", 1)
    d(b + 0x15, m + " A,!${a:04X}+X", 2); d(b + 0x16, m + " A,!${a:04X}+Y", 2)
    d(b + 0x17, m + " A,[${0:02X}]+Y", 1); d(b + 0x18, m + " ${1:02X},#${0:02X}", 2)
    d(b + 0x19, m + " (X),(Y)", 0)
for op, m in {0x0A: "OR1 C,", 0x2A: "OR1 C,/", 0x4A: "AND1 C,", 0x6A: "AND1 C,/", 0x8A: "EOR1 C,", 0xAA: "MOV1 C,",
              0xEA: "NOT1 "}.items():
    d(op, m + "{m}", 2)
d(0xCA, "MOV1 {m},C", 2)
for op, m in {0x0B: "ASL", 0x2B: "ROL", 0x4B: "LSR", 0x6B: "ROR", 0x8B: "DEC", 0xAB: "INC"}.items():
    d(op, m + " ${0:02X}", 1); d(op + 1, m + " !${a:04X}", 2)
    d(op + 0x10, m + " ${0:02X}+X", 1)
for op, m in {0x1C: "ASL", 0x3C: "ROL", 0x5C: "LSR", 0x7C: "ROR", 0x9C: "DEC", 0xBC: "INC"}.items():
    d(op, m + " A", 0)
for op, s in {0x0D: "PUSH PSW", 0x2D: "PUSH A", 0x4D: "PUSH X", 0x6D: "PUSH Y", 0x8E: "POP PSW", 0xAE: "POP A",
              0xCE: "POP X", 0xEE: "POP Y", 0x00: "NOP", 0x20: "CLRP", 0x40: "SETP", 0x60: "CLRC", 0x80: "SETC",
              0xA0: "EI", 0xC0: "DI", 0xE0: "CLRV", 0xED: "NOTC", 0xEF: "SLEEP", 0xFF: "STOP", 0x0F: "BRK",
              0x6F: "RET", 0x7F: "RETI", 0x9F: "XCN A", 0xCF: "MUL YA", 0x9E: "DIV YA,X", 0xBE: "DAS A",
              0xDF: "DAA A", 0x1D: "DEC X", 0x3D: "INC X", 0xDC: "DEC Y", 0xFC: "INC Y", 0x5D: "MOV X,A",
              0x7D: "MOV A,X", 0x9D: "MOV X,SP", 0xBD: "MOV SP,X", 0xDD: "MOV A,Y", 0xFD: "MOV Y,A",
              0xAF: "MOV (X)+,A", 0xBF: "MOV A,(X)+"}.items():
    d(op, s, 0)
d(0x8D, "MOV Y,#${0:02X}", 1); d(0xAD, "CMP Y,#${0:02X}", 1); d(0xCD, "MOV X,#${0:02X}", 1)
d(0xC8, "CMP X,#${0:02X}", 1)
d(0x1E, "CMP X,!${a:04X}", 2); d(0x3E, "CMP X,${0:02X}", 1); d(0x5E, "CMP Y,!${a:04X}", 2)
d(0x7E, "CMP Y,${0:02X}", 1)
d(0x0E, "TSET1 !${a:04X}", 2); d(0x4E, "TCLR1 !${a:04X}", 2)
d(0x1F, "JMP [!${a:04X}+X]", 2); d(0x3F, "CALL !${a:04X}", 2); d(0x5F, "JMP !${a:04X}", 2)
d(0x4F, "PCALL $FF{0:02X}", 1)
for op, m in {0x10: "BPL", 0x30: "BMI", 0x50: "BVC", 0x70: "BVS", 0x90: "BCC", 0xB0: "BCS", 0xD0: "BNE",
              0xF0: "BEQ", 0x2F: "BRA"}.items():
    d(op, m + " {r:04X}", 1)
d(0x2E, "CBNE ${0:02X},{r2:04X}", 2); d(0xDE, "CBNE ${0:02X}+X,{r2:04X}", 2)
d(0x6E, "DBNZ ${0:02X},{r2:04X}", 2); d(0xFE, "DBNZ Y,{r:04X}", 1)
d(0x1A, "DECW ${0:02X}", 1); d(0x3A, "INCW ${0:02X}", 1); d(0x5A, "CMPW YA,${0:02X}", 1)
d(0x7A, "ADDW YA,${0:02X}", 1); d(0x9A, "SUBW YA,${0:02X}", 1); d(0xBA, "MOVW YA,${0:02X}", 1)
d(0xDA, "MOVW ${0:02X},YA", 1)
d(0xFA, "MOV ${1:02X},${0:02X}", 2); d(0x8F, "MOV ${1:02X},#${0:02X}", 2)
d(0xC4, "MOV ${0:02X},A", 1); d(0xC5, "MOV !${a:04X},A", 2); d(0xC6, "MOV (X),A", 0)
d(0xC7, "MOV [${0:02X}+X],A", 1); d(0xC9, "MOV !${a:04X},X", 2); d(0xCB, "MOV ${0:02X},Y", 1)
d(0xCC, "MOV !${a:04X},Y", 2)
d(0xD4, "MOV ${0:02X}+X,A", 1); d(0xD5, "MOV !${a:04X}+X,A", 2); d(0xD6, "MOV !${a:04X}+Y,A", 2)
d(0xD7, "MOV [${0:02X}]+Y,A", 1); d(0xD8, "MOV ${0:02X},X", 1); d(0xD9, "MOV ${0:02X}+Y,X", 1)
d(0xDB, "MOV ${0:02X}+X,Y", 1)
d(0xE4, "MOV A,${0:02X}", 1); d(0xE5, "MOV A,!${a:04X}", 2); d(0xE6, "MOV A,(X)", 0)
d(0xE7, "MOV A,[${0:02X}+X]", 1); d(0xE8, "MOV A,#${0:02X}", 1); d(0xE9, "MOV X,!${a:04X}", 2)
d(0xEB, "MOV Y,${0:02X}", 1); d(0xEC, "MOV Y,!${a:04X}", 2)
d(0xF4, "MOV A,${0:02X}+X", 1); d(0xF5, "MOV A,!${a:04X}+X", 2); d(0xF6, "MOV A,!${a:04X}+Y", 2)
d(0xF7, "MOV A,[${0:02X}]+Y", 1); d(0xF8, "MOV X,${0:02X}", 1); d(0xF9, "MOV X,${0:02X}+Y", 1)
d(0xFB, "MOV Y,${0:02X}+X", 1)
for i in range(16):
    d(0x01 + 0x10 * i, "TCALL %d" % i, 0)
for b in range(8):
    d(0x02 + 0x20 * b, "SET1 ${0:02X}.%d" % b, 1); d(0x12 + 0x20 * b, "CLR1 ${0:02X}.%d" % b, 1)
    d(0x03 + 0x20 * b, "BBS ${0:02X}.%d,{r2:04X}" % b, 2); d(0x13 + 0x20 * b, "BBC ${0:02X}.%d,{r2:04X}" % b, 2)
assert len(T) == 256, 256 - len(T)


def load(path):
    b = open(path, "rb").read()
    if b[:3] == b"SNE":
        b = b[0x100:]  # SPC file
    return b


def dis(mem, a):
    """Disassemble the instruction at a: (text, length, bytes)."""
    fmt, n = T[mem[a]]
    o = [mem[(a + 1 + i) & 0xFFFF] for i in range(n)]
    absw = o[0] | o[1] << 8 if n == 2 else 0
    m = "!$%04X.%d" % (absw & 0x1FFF, absw >> 13) if n == 2 else ""

    def rel(v):
        return (a + 1 + n + (v - 256 if v >= 128 else v)) & 0xFFFF

    txt = fmt.format(*o, a=absw, m=m, r=rel(o[0]) if n else 0, r2=rel(o[1]) if n == 2 else 0)
    return txt, n + 1, bytes(mem[a:a + n + 1])


if __name__ == "__main__":
    mem = load(sys.argv[1])
    a = int(sys.argv[2], 16)
    end = a + (int(sys.argv[3], 16) if len(sys.argv) > 3 else 0x40)
    while a < end:
        t, n, raw = dis(mem, a)
        print("%04X  %-8s %s" % (a, raw.hex(), t))
        a += n
