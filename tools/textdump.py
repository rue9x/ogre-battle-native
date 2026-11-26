#!/usr/bin/env python3
"""Decode/encode Ogre Battle USA text-engine strings (engine at 00:E12B).

Markup: printable ASCII ($20-$7E except '{' '}') as-is, {NL} for $0D,
other control codes {NAME aa bb}, unknown/high bytes {XX}, braces {7B}/{7D}.
$00 terminator is written as {END}.  Usage:
  textdump.py ROM FILEOFFSET [COUNT]   decode COUNT strings from offset
  textdump.py ROM --table              dump system message table
  textdump.py ROM --stage N            decode stage-text block N (table index 117..152)
  textdump.py --selftest ROM
Stage text: pointer table 00:FD54 (file 0x7D54, 3-byte LoROM longs) -> block
[u16 size][u16 csize][LZ data]; see docs/TEXT.md.
"""
import re, sys

# code -> (name, number of argument bytes); table at 00:E2AE
CODES = {
    0x00: ("END", 0), 0x01: ("POS", 2), 0x02: ("WAITFLAG", 1), 0x03: ("NOP3", 0),
    0x04: ("BTNMASK", 4), 0x05: ("WAITBTN", 0), 0x06: ("WAITBTNCUR", 0),
    0x07: ("CALL", 3), 0x08: ("JUMP", 3), 0x09: ("TAB", 0), 0x0A: ("LF", 0),
    0x0B: ("HOME", 0), 0x0C: ("NOP12", 0), 0x0D: ("NL", 0), 0x0E: ("TALLOFF", 0),
    0x0F: ("TALLON", 0), 0x10: ("MARK", 0), 0x11: ("MARKAT", 2),
    0x12: ("CHOICES", 3), 0x13: ("SELECT", 0), 0x14: ("VAR", 1), 0x15: ("NUM", 1),
    0x16: ("NUMW", 2), 0x17: ("ATTR", 1), 0x18: ("RAW", 1), 0x19: ("RAW1", 1),
    0x1A: ("RAW2", 1), 0x1B: ("RAW3", 1), 0x1C: ("CURR", 0), 0x1D: ("CURL", 0),
    0x1E: ("CURU", 0), 0x1F: ("CURD", 0),
}
NAMES = {v[0]: k for k, v in CODES.items()}

def decode(data, off=0, end=None):
    """Decode one string starting at data[off]; returns (markup, next_offset).
    Stops after the terminating $00 (or at `end`)."""
    out = []; i = off
    end = len(data) if end is None else end
    while i < end:
        b = data[i]; i += 1
        if b < 0x20:
            name, n = CODES[b]
            args = data[i:i + n]; i += n
            if b == 0x00: out.append("{END}"); return "".join(out), i
            if b == 0x0D: out.append("{NL}"); continue
            out.append("{" + " ".join([name] + ["%02X" % a for a in args]) + "}")
        elif 0x20 <= b < 0x7F and b not in (0x7B, 0x7D):
            out.append(chr(b))
        else:
            out.append("{%02X}" % b)
    return "".join(out), i

_tok = re.compile(r"\{([^}]*)\}|([^{}])")
def encode(s):
    out = bytearray()
    for m in _tok.finditer(s):
        if m.group(2):
            out.append(ord(m.group(2))); continue
        parts = m.group(1).split()
        if parts[0] in NAMES:
            out.append(NAMES[parts[0]])
            out += bytes(int(p, 16) for p in parts[1:])
        elif len(parts) == 1 and re.fullmatch(r"[0-9A-Fa-f]{2}", parts[0]):
            out.append(int(parts[0], 16))
        else:
            raise ValueError("bad token " + m.group(0))
    return bytes(out)

TABLE = 0x8D32C; COUNT = 137; BASE = 0x88000

def msg_table(rom):
    return [rom[TABLE + 2*i] | rom[TABLE + 2*i + 1] << 8 for i in range(COUNT)]

def lz_decompress(rom, off):
    """Decompress the block at file offset `off` (the 00:9893 format).
    Returns (data, offset_after_block)."""
    size = rom[off] | rom[off+1] << 8
    csize = rom[off+2] | rom[off+3] << 8
    p = off + 4
    if csize == 0:                      # stored
        return bytes(rom[p:p+size]), p + size
    out = bytearray(); flags = 0; nbits = 0
    while len(out) < size:
        if nbits == 0:
            flags = rom[p]; p += 1; nbits = 8
        nbits -= 1; lit = flags & 1; flags >>= 1
        if lit:
            out.append(rom[p]); p += 1
        else:
            b1, b2 = rom[p], rom[p+1]; p += 2
            n = (b1 >> 3) + 3
            dist = 0x800 - ((b1 & 7) << 8 | b2)
            for _ in range(n):
                out.append(out[-dist])
    return bytes(out[:size]), p

def block_ptr(rom, idx):
    q = 0x7D54 + 3 * idx
    a = rom[q] | rom[q+1] << 8; b = rom[q+2]
    return (b & 0x7F) * 0x8000 + (a & 0x7FFF)

def stage_strings(rom, idx):
    """Decode text block idx: u16 offset table (first entry = table size)."""
    data, _ = lz_decompress(rom, block_ptr(rom, idx))
    n = (data[0] | data[1] << 8) // 2
    offs = [data[2*i] | data[2*i+1] << 8 for i in range(n)]
    return [decode(data, o)[0] for o in offs]

def selftest(rom=None):
    for b in (bytes(range(0x20)) , b"abc{}\x0d\x14\x00\x15\x01\x16\x80\x02\x07\x01\x02\x03\x04\x00"):
        # build a decodable blob: each control with proper args
        pass
    blob = bytearray()
    for c in range(0x20):
        blob.append(c)
        blob += bytes(range(0xA0, 0xA0 + CODES[c][1]))
    blob += bytes([0x41, 0x7B, 0x7D, 0x80, 0xFF, 0x00])
    text = "".join(decode(bytes(blob), 0)[0] for _ in [0])
    # decode stops at first $00; re-decode piecewise instead
    pos = 0; seg = []
    while pos < len(blob):
        t, pos = decode(bytes(blob), pos); seg.append(t)
    assert encode("".join(seg)) == bytes(blob), "synthetic roundtrip"
    if rom:
        p = msg_table(rom); ok = 0
        for i in range(COUNT):
            o = BASE + p[i] - 0x8000
            t, n = decode(rom, o)
            assert encode(t) == rom[o:n]
            if i + 1 < COUNT and p[i+1] > p[i]:
                ok += (n == BASE + p[i+1] - 0x8000)
        print("system messages roundtrip ok; end==next-pointer:", ok)
        tot = 0
        for idx in range(117, 153):
            data, _ = lz_decompress(rom, block_ptr(rom, idx))
            offs = [data[2*i] | data[2*i+1] << 8 for i in range((data[0] | data[1] << 8)//2)]
            for o in offs:
                t, n = decode(data, o); assert encode(t) == data[o:n]; tot += 1
        print("stage text blocks 117..152 roundtrip ok, strings:", tot)
    print("selftest ok")

if __name__ == "__main__":
    a = sys.argv[1:]
    if a and a[0] == "--selftest":
        selftest(open(a[1], "rb").read() if len(a) > 1 else None); sys.exit()
    rom = open(a[0], "rb").read()
    if a[1] == "--stage":
        for i, t in enumerate(stage_strings(rom, int(a[2]))): print(i, t)
    elif a[1] == "--table":
        p = msg_table(rom)
        for i, v in enumerate(p):
            print(i, "%04X" % v, decode(rom, BASE + v - 0x8000)[0])
    else:
        o = int(a[1], 16); n = int(a[2]) if len(a) > 2 else 1
        for _ in range(n):
            t, o2 = decode(rom, o); print("%X: %s" % (o, t)); o = o2
