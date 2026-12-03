"""65816 instruction semantics, emitted as C.

The same generator produces the fallback interpreter (operands fetched at run time)
and the statically recompiled blocks (operands baked in as constants), so the two
execution paths are semantically identical by construction.
"""

OPS = {}
_tbl = """
00 BRK imm8|01 ORA dpxi|02 COP imm8|03 ORA sr|04 TSB dp|05 ORA dp|06 ASL dp|07 ORA dpil
08 PHP imp|09 ORA immm|0A ASL acc|0B PHD imp|0C TSB abs|0D ORA abs|0E ASL abs|0F ORA long
10 BPL rel|11 ORA dpiy|12 ORA dpi|13 ORA sriy|14 TRB dp|15 ORA dpx|16 ASL dpx|17 ORA dpily
18 CLC imp|19 ORA absy|1A INC acc|1B TCS imp|1C TRB abs|1D ORA absx|1E ASL absx|1F ORA longx
20 JSR absj|21 AND dpxi|22 JSL long|23 AND sr|24 BIT dp|25 AND dp|26 ROL dp|27 AND dpil
28 PLP imp|29 AND immm|2A ROL acc|2B PLD imp|2C BIT abs|2D AND abs|2E ROL abs|2F AND long
30 BMI rel|31 AND dpiy|32 AND dpi|33 AND sriy|34 BIT dpx|35 AND dpx|36 ROL dpx|37 AND dpily
38 SEC imp|39 AND absy|3A DEC acc|3B TSC imp|3C BIT absx|3D AND absx|3E ROL absx|3F AND longx
40 RTI imp|41 EOR dpxi|42 WDM imm8|43 EOR sr|44 MVP mv|45 EOR dp|46 LSR dp|47 EOR dpil
48 PHA imp|49 EOR immm|4A LSR acc|4B PHK imp|4C JMP absj|4D EOR abs|4E LSR abs|4F EOR long
50 BVC rel|51 EOR dpiy|52 EOR dpi|53 EOR sriy|54 MVN mv|55 EOR dpx|56 LSR dpx|57 EOR dpily
58 CLI imp|59 EOR absy|5A PHY imp|5B TCD imp|5C JML long|5D EOR absx|5E LSR absx|5F EOR longx
60 RTS imp|61 ADC dpxi|62 PER rel16|63 ADC sr|64 STZ dp|65 ADC dp|66 ROR dp|67 ADC dpil
68 PLA imp|69 ADC immm|6A ROR acc|6B RTL imp|6C JMP absi|6D ADC abs|6E ROR abs|6F ADC long
70 BVS rel|71 ADC dpiy|72 ADC dpi|73 ADC sriy|74 STZ dpx|75 ADC dpx|76 ROR dpx|77 ADC dpily
78 SEI imp|79 ADC absy|7A PLY imp|7B TDC imp|7C JMP absxi|7D ADC absx|7E ROR absx|7F ADC longx
80 BRA rel|81 STA dpxi|82 BRL rel16|83 STA sr|84 STY dp|85 STA dp|86 STX dp|87 STA dpil
88 DEY imp|89 BIT immm|8A TXA imp|8B PHB imp|8C STY abs|8D STA abs|8E STX abs|8F STA long
90 BCC rel|91 STA dpiy|92 STA dpi|93 STA sriy|94 STY dpx|95 STA dpx|96 STX dpy|97 STA dpily
98 TYA imp|99 STA absy|9A TXS imp|9B TXY imp|9C STZ abs|9D STA absx|9E STZ absx|9F STA longx
A0 LDY immx|A1 LDA dpxi|A2 LDX immx|A3 LDA sr|A4 LDY dp|A5 LDA dp|A6 LDX dp|A7 LDA dpil
A8 TAY imp|A9 LDA immm|AA TAX imp|AB PLB imp|AC LDY abs|AD LDA abs|AE LDX abs|AF LDA long
B0 BCS rel|B1 LDA dpiy|B2 LDA dpi|B3 LDA sriy|B4 LDY dpx|B5 LDA dpx|B6 LDX dpy|B7 LDA dpily
B8 CLV imp|B9 LDA absy|BA TSX imp|BB TYX imp|BC LDY absx|BD LDA absx|BE LDX absy|BF LDA longx
C0 CPY immx|C1 CMP dpxi|C2 REP imm8|C3 CMP sr|C4 CPY dp|C5 CMP dp|C6 DEC dp|C7 CMP dpil
C8 INY imp|C9 CMP immm|CA DEX imp|CB WAI imp|CC CPY abs|CD CMP abs|CE DEC abs|CF CMP long
D0 BNE rel|D1 CMP dpiy|D2 CMP dpi|D3 CMP sriy|D4 PEI dp|D5 CMP dpx|D6 DEC dpx|D7 CMP dpily
D8 CLD imp|D9 CMP absy|DA PHX imp|DB STP imp|DC JML absil|DD CMP absx|DE DEC absx|DF CMP longx
E0 CPX immx|E1 SBC dpxi|E2 SEP imm8|E3 SBC sr|E4 CPX dp|E5 SBC dp|E6 INC dp|E7 SBC dpil
E8 INX imp|E9 SBC immm|EA NOP imp|EB XBA imp|EC CPX abs|ED SBC abs|EE INC abs|EF SBC long
F0 BEQ rel|F1 SBC dpiy|F2 SBC dpi|F3 SBC sriy|F4 PEA abs|F5 SBC dpx|F6 INC dpx|F7 SBC dpily
F8 SED imp|F9 SBC absy|FA PLX imp|FB XCE imp|FC JSR absxi|FD SBC absx|FE INC absx|FF SBC longx
"""
for _line in _tbl.strip().splitlines():
    for _e in _line.split("|"):
        _o, _mn, _md = _e.split()
        OPS[int(_o, 16)] = (_mn, _md)
assert len(OPS) == 256

# Control-flow classification used by the recompiler and the interpreter.
BRANCH_COND = {"BPL": "!cpu.fn", "BMI": "cpu.fn", "BVC": "!cpu.fv", "BVS": "cpu.fv",
               "BCC": "!cpu.fc", "BCS": "cpu.fc", "BNE": "!cpu.fz", "BEQ": "cpu.fz"}
# instructions that end a block (control may go somewhere not statically fixed, or flags become unknown)
TERMINATORS = set(BRANCH_COND) | {"BRA", "BRL", "JMP", "JML", "JSR", "JSL", "RTS", "RTL", "RTI",
                                  "BRK", "COP", "WAI", "STP", "PLP", "XCE", "MVN", "MVP"}
# A block also ends after this many instructions (the next block starts at the following instruction). The
# runtime samples IRQ and NMI only between blocks, so this bounds interrupt latency to a few scanline dots;
# the interpreter and the recompiler both use it, so their runs stay identical.
MAX_BLOCK_INSNS = 4


def oplen(op, m, x):
    """operand byte count (excluding opcode)"""
    md = OPS[op][1]
    if md in ("imp", "acc"):
        return 0
    if md == "immm":
        return 1 if m else 2
    if md == "immx":
        return 1 if x else 2
    if md in ("imm8", "dp", "dpx", "dpy", "dpi", "dpil", "dpxi", "dpiy", "dpily", "sr", "sriy", "rel"):
        return 1
    if md in ("abs", "absx", "absy", "absj", "absi", "absxi", "absil", "rel16", "mv"):
        return 2
    if md in ("long", "longx"):
        return 3
    raise ValueError(md)


def _h(v):
    return v if isinstance(v, str) else "0x%X" % v


BANK0_MODES = {"dp", "dpx", "dpy", "sr"}


def ea_code(md, O):
    """C lines computing `ea` (24-bit) for a data addressing mode."""
    o = _h(O)
    db = "((uint32_t)cpu.db << 16)"
    if md == "dp":
        return ["DPIO();", f"ea = (cpu.d + {o}) & 0xffff;"]
    if md == "dpx":
        return ["DPIO(); IO();", f"ea = (cpu.d + {o} + cpu.x) & 0xffff;"]
    if md == "dpy":
        return ["DPIO(); IO();", f"ea = (cpu.d + {o} + cpu.y) & 0xffff;"]
    if md == "dpi":
        return ["DPIO();", f"ea = {db} | rd16_0(cpu.d + {o});"]
    if md == "dpil":
        return ["DPIO();", f"ea = rd24_0(cpu.d + {o});"]
    if md == "dpxi":
        return ["DPIO(); IO();", f"ea = {db} | rd16_0(cpu.d + {o} + cpu.x);"]
    if md == "dpiy":
        return ["DPIO();", f"ea = (({db} | rd16_0(cpu.d + {o})) + cpu.y) & 0xffffff;", "IO();"]
    if md == "dpily":
        return ["DPIO();", f"ea = (rd24_0(cpu.d + {o}) + cpu.y) & 0xffffff;"]
    if md == "abs":
        return [f"ea = {db} | {o};"]
    if md == "absx":
        return [f"ea = (({db} | {o}) + cpu.x) & 0xffffff;", "IO();"]
    if md == "absy":
        return [f"ea = (({db} | {o}) + cpu.y) & 0xffffff;", "IO();"]
    if md == "long":
        return [f"ea = {o};"]
    if md == "longx":
        return [f"ea = ({o} + cpu.x) & 0xffffff;"]
    if md == "sr":
        return ["IO();", f"ea = (cpu.s + {o}) & 0xffff;"]
    if md == "sriy":
        return ["IO(); IO();", f"ea = (({db} | rd16_0(cpu.s + {o})) + cpu.y) & 0xffffff;"]
    raise ValueError(md)


def emit(op, m, x, O, NEXT, THIS):
    """Return list of C statements implementing opcode `op` with flags m/x.

    O: operand (int constant or C expression string)
    NEXT: address of the following instruction (int or C expr, 16-bit, same bank)
    THIS: address of this instruction (int or C expr)
    Terminators set cpu.pc (and cpu.pb when needed).
    """
    mn, md = OPS[op]
    o = _h(O)
    nx = _h(NEXT)
    L = []
    w = 8 if m else 16
    wx = 8 if x else 16

    def NZ(width, e):
        return f"NZ{width}({e});"

    A = "(cpu.a & 0xff)" if m else "cpu.a"

    def setA(e):
        return f"SETA8({e});" if m else f"cpu.a = (uint16_t)({e});"

    def load(width):
        """load operand of given width into v"""
        if md in ("immm", "immx"):
            return [f"v = {o};"]
        out = ["uint32_t ea;"] + ea_code(md, O)
        if width == 8:
            out.append("v = rd8(ea);")
        elif md in BANK0_MODES:
            out.append("v = rd16_0(ea);")
        else:
            out.append("v = rd16(ea);")
        return out

    def store(width, e):
        out = ["uint32_t ea;"] + ea_code(md, O)
        if width == 8:
            out.append(f"wr8(ea, (uint8_t)({e}));")
        elif md in BANK0_MODES:
            out.append(f"wr16_0(ea, (uint16_t)({e}));")
        else:
            out.append(f"wr16(ea, (uint16_t)({e}));")
        return out

    def rmw(fn):
        """fn(width, 'v') -> list of C lines updating v; for acc or memory"""
        if md == "acc":
            return ["IO();", f"uint32_t v = {A};"] + fn(w) + [setA("v"), NZ(w, "v")]
        out = ["uint32_t v;"] + load(w) + ["IO();"] + fn(w)
        if w == 8:
            out.append("wr8(ea, (uint8_t)v);")
        elif md in BANK0_MODES:
            out.append("wr16_0(ea, (uint16_t)v);")
        else:
            out.append("wr16(ea, (uint16_t)v);")
        return out

    msk = "0xff" if m else "0xffff"
    sgn = 7 if m else 15

    if mn in ("LDA", "ORA", "AND", "EOR", "ADC", "SBC", "CMP", "BIT"):
        L += ["uint32_t v;"] + load(w)
        if mn == "LDA":
            L += [setA("v"), NZ(w, "v")]
        elif mn == "ORA":
            L += [setA(f"{A} | v"), NZ(w, A)]
        elif mn == "AND":
            L += [setA(f"{A} & v"), NZ(w, A)]
        elif mn == "EOR":
            L += [setA(f"{A} ^ v"), NZ(w, A)]
        elif mn == "ADC":
            L += [f"adc{w}(v);"]
        elif mn == "SBC":
            L += [f"sbc{w}(v);"]
        elif mn == "CMP":
            L += [f"cpu.fc = {A} >= v;", NZ(w, f"{A} - v")]
        elif mn == "BIT":
            L += [f"cpu.fz = ({A} & v) == 0;"]
            if md != "immm":
                L += [f"cpu.fn = (v >> {sgn}) & 1;", f"cpu.fv = (v >> {sgn - 1}) & 1;"]
        return L, False
    if mn in ("LDX", "LDY", "CPX", "CPY"):
        r = "cpu.x" if mn[-1] == "X" else "cpu.y"
        L += ["uint32_t v;"] + load(wx)
        if mn.startswith("LD"):
            L += [f"{r} = v;", NZ(wx, "v")]
        else:
            L += [f"cpu.fc = {r} >= v;", NZ(wx, f"{r} - v")]
        return L, False
    if mn == "STA":
        return store(w, A), False
    if mn == "STX":
        return store(wx, "cpu.x"), False
    if mn == "STY":
        return store(wx, "cpu.y"), False
    if mn == "STZ":
        return store(w, "0"), False
    if mn == "ASL":
        return rmw(lambda W: [f"cpu.fc = (v >> {W - 1}) & 1;", f"v = (v << 1) & {msk};"] + ([] if md == "acc" else [NZ(W, "v")])), False
    if mn == "LSR":
        return rmw(lambda W: ["cpu.fc = v & 1;", "v >>= 1;"] + ([] if md == "acc" else [NZ(W, "v")])), False
    if mn == "ROL":
        return rmw(lambda W: [f"v = (v << 1) | cpu.fc;", f"cpu.fc = (v >> {W}) & 1;", f"v &= {msk};"] + ([] if md == "acc" else [NZ(W, "v")])), False
    if mn == "ROR":
        return rmw(lambda W: [f"{{ uint32_t c = cpu.fc; cpu.fc = v & 1; v = (v >> 1) | (c << {W - 1}); }}"] + ([] if md == "acc" else [NZ(W, "v")])), False
    if mn == "INC":
        return rmw(lambda W: [f"v = (v + 1) & {msk};"] + ([] if md == "acc" else [NZ(W, "v")])), False
    if mn == "DEC":
        return rmw(lambda W: [f"v = (v - 1) & {msk};"] + ([] if md == "acc" else [NZ(W, "v")])), False
    if mn == "TSB":
        return rmw(lambda W: [f"cpu.fz = (v & {A}) == 0;", f"v |= {A};"]), False
    if mn == "TRB":
        return rmw(lambda W: [f"cpu.fz = (v & {A}) == 0;", f"v &= ~{A} & {msk};"]), False

    xm = "0xff" if x else "0xffff"
    # register / implied
    if mn in ("INX", "INY", "DEX", "DEY"):
        r = "cpu.x" if mn[2] == "X" else "cpu.y"
        d = "+ 1" if mn[0] == "I" else "- 1"
        return ["IO();", f"{r} = ({r} {d}) & {xm};", NZ(wx, r)], False
    if mn in ("TAX", "TAY"):
        r = "cpu.x" if mn[2] == "X" else "cpu.y"
        return ["IO();", f"{r} = cpu.a & {xm};", NZ(wx, r)], False
    if mn in ("TXA", "TYA"):
        r = "cpu.x" if mn[1] == "X" else "cpu.y"
        return ["IO();", setA(r), NZ(w, A)], False
    if mn == "TXY":
        return ["IO();", "cpu.y = cpu.x;", NZ(wx, "cpu.y")], False
    if mn == "TYX":
        return ["IO();", "cpu.x = cpu.y;", NZ(wx, "cpu.x")], False
    if mn == "TXS":
        return ["IO();", "cpu.s = cpu.e ? (0x100 | (cpu.x & 0xff)) : cpu.x;"], False
    if mn == "TSX":
        return ["IO();", f"cpu.x = cpu.s & {xm};", NZ(wx, "cpu.x")], False
    if mn == "TCD":
        return ["IO();", "cpu.d = cpu.a;", "NZ16(cpu.d);"], False
    if mn == "TDC":
        return ["IO();", "cpu.a = cpu.d;", "NZ16(cpu.a);"], False
    if mn == "TCS":
        return ["IO();", "cpu.s = cpu.e ? (0x100 | (cpu.a & 0xff)) : cpu.a;"], False
    if mn == "TSC":
        return ["IO();", "cpu.a = cpu.s;", "NZ16(cpu.a);"], False
    if mn == "XBA":
        return ["IO(); IO();", "cpu.a = (uint16_t)((cpu.a >> 8) | (cpu.a << 8));", "NZ8(cpu.a);"], False
    if mn in ("CLC", "SEC", "CLI", "SEI", "CLD", "SED", "CLV"):
        f = {"C": "fc", "I": "fi", "D": "fd", "V": "fv"}[mn[2]]
        return ["IO();", f"cpu.{f} = {1 if mn[0] == 'S' else 0};"], False
    if mn == "NOP":
        return ["IO();"], False
    if mn == "WDM":
        return [], False
    if mn == "PHA":
        return ["IO();", "push8(cpu.a);" if m else "push16(cpu.a);"], False
    if mn in ("PHX", "PHY"):
        r = "cpu.x" if mn[2] == "X" else "cpu.y"
        return ["IO();", f"push8({r});" if x else f"push16({r});"], False
    if mn == "PHP":
        return ["IO();", "push8(get_p());"], False
    if mn == "PHB":
        return ["IO();", "push8(cpu.db);"], False
    if mn == "PHK":
        return ["IO();", "push8(cpu.pb);"], False
    if mn == "PHD":
        return ["IO();", "push16(cpu.d);"], False
    if mn == "PLA":
        return ["IO(); IO();", setA("pull8()") if m else "cpu.a = pull16();", NZ(w, A)], False
    if mn in ("PLX", "PLY"):
        r = "cpu.x" if mn[2] == "X" else "cpu.y"
        return ["IO(); IO();", f"{r} = {'pull8()' if x else 'pull16()'};", NZ(wx, r)], False
    if mn == "PLB":
        return ["IO(); IO();", "cpu.db = pull8();", "NZ8(cpu.db);"], False
    if mn == "PLD":
        return ["IO(); IO();", "cpu.d = pull16();", "NZ16(cpu.d);"], False
    if mn == "PEA":
        return [f"push16({o});"], False
    if mn == "PEI":
        return ["DPIO();", f"push16(rd16_0(cpu.d + {o}));"], False
    if mn == "PER":
        if isinstance(O, int) and isinstance(NEXT, int):
            return ["IO();", f"push16(0x{(NEXT + O) & 0xffff:X});"], False
        return ["IO();", f"push16((uint16_t)({nx} + {o}));"], False
    if mn == "REP":
        L = ["IO();"]
        if isinstance(O, int):
            for bit, f in ((7, "fn"), (6, "fv"), (5, "fm"), (4, "fx"), (3, "fd"), (2, "fi"), (1, "fz"), (0, "fc")):
                if O >> bit & 1:
                    if f in ("fm", "fx"):
                        L.append(f"if (!cpu.e) cpu.{f} = 0;")
                    else:
                        L.append(f"cpu.{f} = 0;")
        else:
            L.append(f"set_p(get_p() & ~{o});")
        return L, False
    if mn == "SEP":
        L = ["IO();"]
        if isinstance(O, int):
            for bit, f in ((7, "fn"), (6, "fv"), (5, "fm"), (4, "fx"), (3, "fd"), (2, "fi"), (1, "fz"), (0, "fc")):
                if O >> bit & 1:
                    L.append(f"cpu.{f} = 1;")
            if O & 0x10:
                L.append("cpu.x &= 0xff; cpu.y &= 0xff;")
        else:
            L.append(f"set_p(get_p() | {o});")
        return L, False

    # ---- terminators
    if mn in BRANCH_COND or mn == "BRA":
        cond = BRANCH_COND.get(mn, "1")
        if isinstance(O, int) and isinstance(NEXT, int):
            tgt = "0x%X" % ((NEXT + (O - 256 if O & 0x80 else O)) & 0xffff)
        else:
            tgt = f"(uint16_t)({nx} + (int8_t){o})"
        if mn == "BRA":
            return ["IO();", f"cpu.pc = {tgt};"], True
        return [f"if ({cond}) {{ IO(); cpu.pc = {tgt}; }} else cpu.pc = {nx};"], True
    if mn == "BRL":
        if isinstance(O, int) and isinstance(NEXT, int):
            tgt = "0x%X" % ((NEXT + O) & 0xffff)
        else:
            tgt = f"(uint16_t)({nx} + {o})"
        return ["IO();", f"cpu.pc = {tgt};"], True
    if mn == "JMP":
        if md == "absj":
            return [f"cpu.pc = {o};"], True
        if md == "absi":
            return [f"cpu.pc = rd16_0({o});"], True
        if md == "absxi":
            return ["IO();", f"cpu.pc = rd16(((uint32_t)cpu.pb << 16) | (({o} + cpu.x) & 0xffff));"], True
    if mn == "JML":
        if md == "long":
            if isinstance(O, int):
                return [f"cpu.pb = 0x{O >> 16:X}; cpu.pc = 0x{O & 0xffff:X};"], True
            return [f"cpu.pb = {o} >> 16; cpu.pc = {o} & 0xffff;"], True
        if md == "absil":
            return [f"{{ uint32_t t = rd24_0({o}); cpu.pb = t >> 16; cpu.pc = t & 0xffff; }}"], True
    if mn == "JSR":
        ret = "0x%X" % ((NEXT - 1) & 0xffff) if isinstance(NEXT, int) else f"(uint16_t)({nx} - 1)"
        if md == "absj":
            return ["IO();", f"push16({ret});", f"cpu.pc = {o};"], True
        if md == "absxi":
            return [f"push16({ret});", "IO();", f"cpu.pc = rd16(((uint32_t)cpu.pb << 16) | (({o} + cpu.x) & 0xffff));"], True
    if mn == "JSL":
        ret = "0x%X" % ((NEXT - 1) & 0xffff) if isinstance(NEXT, int) else f"(uint16_t)({nx} - 1)"
        if isinstance(O, int):
            tgt = [f"cpu.pb = 0x{O >> 16:X}; cpu.pc = 0x{O & 0xffff:X};"]
        else:
            tgt = [f"cpu.pb = {o} >> 16; cpu.pc = {o} & 0xffff;"]
        return ["push8(cpu.pb);", "IO();", f"push16({ret});"] + tgt, True
    if mn == "RTS":
        return ["IO(); IO();", "cpu.pc = pull16() + 1;", "IO();"], True
    if mn == "RTL":
        return ["IO(); IO();", "cpu.pc = pull16() + 1;", "cpu.pb = pull8();"], True
    if mn == "RTI":
        return ["IO(); IO();", "set_p(pull8());", "cpu.pc = pull16();", "if (!cpu.e) cpu.pb = pull8();"], True
    if mn in ("BRK", "COP"):
        ret = "0x%X" % ((NEXT) & 0xffff) if isinstance(NEXT, int) else nx
        vec = ("0xFFE6", "0xFFFE") if mn == "BRK" else ("0xFFE4", "0xFFF4")
        return [f"cpu.pc = {ret};", f"cpu_interrupt({vec[0]}, {vec[1]});"], True
    if mn == "WAI":
        return ["IO(); IO();", "cpu.wai = 1;", f"cpu.pc = {nx};"], True
    if mn == "STP":
        return ["IO(); IO();", "cpu.stp = 1;", f"cpu.pc = {nx};"], True
    if mn == "PLP":
        return ["IO(); IO();", "set_p(pull8());", f"cpu.pc = {nx};"], True
    if mn == "XCE":
        return ["IO();",
                "{ uint8_t t = cpu.fc; cpu.fc = cpu.e; cpu.e = t; }",
                "if (cpu.e) { cpu.fm = 1; cpu.fx = 1; cpu.x &= 0xff; cpu.y &= 0xff; cpu.s = 0x100 | (cpu.s & 0xff); }",
                f"cpu.pc = {nx};"], True
    if mn in ("MVN", "MVP"):
        if isinstance(O, int):
            dst, src = "0x%X" % (O & 0xff), "0x%X" % (O >> 8)
        else:
            dst, src = f"({o} & 0xff)", f"({o} >> 8)"
        d = "+ 1" if mn == "MVN" else "- 1"
        return [f"cpu.db = {dst};",
                f"{{ uint8_t t = rd8(((uint32_t){src} << 16) | cpu.x); wr8(((uint32_t){dst} << 16) | cpu.y, t); }}",
                "IO(); IO();",
                f"cpu.x = (cpu.x {d}) & {xm}; cpu.y = (cpu.y {d}) & {xm};",
                "cpu.a--;",
                f"cpu.pc = (cpu.a != 0xffff) ? {_h(THIS)} : {nx};"], True
    raise ValueError(f"unhandled {mn} {md}")


def is_terminator(op):
    return OPS[op][0] in TERMINATORS
