#!/usr/bin/env python3
"""Inspect / export Ogre Battle USA graphics from the original ROM (research tool).

Standard library only.  Needs the user's own ROM; nothing here is distributed.

  gfxdump.py ROM --list                       inventory of every compressed block (scan)
  gfxdump.py ROM --block N  [opts] -o X.png   table block N (pointer table 00:FD54, 0..152)
  gfxdump.py ROM --master N [opts] -o X.png   master table 00:FB50 entry N (0..324; N>=172 is --block N-172)
  gfxdump.py ROM --offset 0x1022D5 [opts] -o X.png   block at a ROM file offset
  gfxdump.py ROM --raw 0xOFF --size N [opts] -o X.png  uncompressed data
  gfxdump.py ROM --sheet DIR [opts]           every block of the inventory to DIR/*.png (+ index.txt)

Options:
  --fmt {2bpp,4bpp,8bpp,mode7,1bpp,raw}  tile format (default 4bpp; with --sheet/--list default = per-kind guess).
                    mode7 = 8bpp linear 8x8 tiles; raw = one byte per pixel, --cols*8 pixels wide (maps, data)
  --cols N          tiles per row in the PNG (default 16)
  --pal OFF[:N]     N (default 2^bpp, max 256) r5g5b5 colours at ROM file offset OFF (default grayscale)
  --pal-index K     with --pal and 4bpp/2bpp: use sub palette K (16/4 colours each) at OFF
  --scale N         integer upscale of the PNG (default 1)
  --unit-pal N      palette for battle sprites: descriptor N of 01:E723 -> 3 five-colour ramps of 04:DDAD (guess)
Block format (00:9893): u16 size, u16 csize (bytes after header), LZ data; csize==0: stored.
Tile formats: SNES planar. 2bpp: 16 B/tile (planes 0,1 interleaved per row).
4bpp: 32 B/tile (rows planes0,1 then 16 B later planes 2,3).  8bpp: 64 B/tile (4bpp pairs).
mode7: 64 B/tile, one byte per pixel, row-major.
"""
import argparse, os, struct, sys, zlib


def snes_to_off(addr):
    return (((addr >> 16) & 0x7F) * 0x8000) + ((addr & 0xFFFF) - 0x8000)


def off_to_snes(off):
    return ((off >> 15) << 16) | ((off & 0x7FFF) | 0x8000)


def lz_block(rom, off, strict=True):
    """Decode block at file offset. Returns (data, end_offset) or None if invalid."""
    if off + 4 > len(rom):
        return None
    size = rom[off] | rom[off + 1] << 8
    csize = rom[off + 2] | rom[off + 3] << 8
    p = off + 4
    if csize == 0:
        return bytes(rom[p:p + size]), p + size
    end = p + csize
    out = bytearray()
    nb = 0
    flags = 0
    while len(out) < size:
        if nb == 0:
            if p >= end:
                return None
            flags = rom[p]; p += 1; nb = 8
        nb -= 1
        lit = flags & 1
        flags >>= 1
        if lit:
            if p >= end:
                return None
            out.append(rom[p]); p += 1
        else:
            if p + 1 >= end:
                return None
            b1, b2 = rom[p], rom[p + 1]; p += 2
            n = (b1 >> 3) + 3
            dist = 0x800 - ((b1 & 7) << 8 | b2)
            if dist > len(out):
                return None
            for _ in range(n):
                out.append(out[-dist])
    if len(out) != size:
        return None
    if strict and p != end:
        return None
    return bytes(out), end


def table_ptr(rom, idx):
    q = 0x7D54 + 3 * idx
    return snes_to_off(rom[q] | rom[q + 1] << 8 | rom[q + 2] << 16)


TABLE_COUNT = 153


def scan_blocks(rom):
    """Find every valid compressed block (exact-fit scan, same filter as the inventory in docs/GRAPHICS.md)."""
    res = []
    o = 0
    n = len(rom)
    while o < n - 8:
        size = rom[o] | rom[o + 1] << 8
        cs = rom[o + 2] | rom[o + 3] << 8
        if size >= 16 and 8 <= cs <= size + size // 8 + 16 and cs >= size // 40:
            r = lz_block(rom, o)
            if r:
                res.append((o, size, cs + 4))
                o += cs + 4
                continue
        o += 1
    return res


def all_blocks(rom):
    """scan_blocks() plus stored (csize==0) blocks referenced from the master pointer table."""
    blocks = scan_blocks(rom)
    have = {b[0] for b in blocks}
    for i in range(MASTER_COUNT):
        o = master_ptr(rom, i)
        if o not in have and rom[o + 2] == 0 and rom[o + 3] == 0:
            blocks.append((o, rom[o] | rom[o + 1] << 8, 4))
    return sorted(blocks)


def decode_planar(data, bpp, ntiles=None):
    """Return list of tiles; each tile = 64 pixel values (row-major)."""
    bt = 8 * bpp
    n = len(data) // bt
    tiles = []
    for t in range(n):
        base = t * bt
        px = [0] * 64
        for y in range(8):
            for pl in range(bpp):
                b = data[base + (pl >> 1) * 16 + y * 2 + (pl & 1)]
                for x in range(8):
                    px[y * 8 + x] |= ((b >> (7 - x)) & 1) << pl
        tiles.append(px)
    return tiles


def decode_mode7(data):
    return [list(data[t * 64:t * 64 + 64]) for t in range(len(data) // 64)]


def decode_1bpp(data):
    out = []
    for t in range(len(data) // 8):
        px = []
        for y in range(8):
            b = data[t * 8 + y]
            px += [(b >> (7 - x)) & 1 for x in range(8)]
        out.append(px)
    return out


def tiles_for(data, fmt):
    if fmt == 'raw':
        return None
    if fmt == 'mode7':
        return decode_mode7(data)
    if fmt == '1bpp':
        return decode_1bpp(data)
    return decode_planar(data, {'2bpp': 2, '4bpp': 4, '8bpp': 8}[fmt])


def image_from_tiles(tiles, cols):
    if not tiles:
        return 8, 8, bytes(64)
    rows = (len(tiles) + cols - 1) // cols
    w, h = cols * 8, rows * 8
    img = bytearray(w * h)
    for i, t in enumerate(tiles):
        tx, ty = (i % cols) * 8, (i // cols) * 8
        for y in range(8):
            o = (ty + y) * w + tx
            img[o:o + 8] = bytes(t[y * 8:y * 8 + 8])
    return w, h, bytes(img)


def read_palette(rom, off, n):
    pal = []
    for i in range(n):
        v = rom[off + 2 * i] | rom[off + 2 * i + 1] << 8
        r, g, b = v & 31, (v >> 5) & 31, (v >> 10) & 31
        pal.append(((r << 3) | (r >> 2), (g << 3) | (g >> 2), (b << 3) | (b >> 2)))
    return pal


def gray_palette(n):
    return [(v * 255 // (n - 1),) * 3 for v in range(n)] if n > 1 else [(0, 0, 0)]


def write_png(path, w, h, pixels, palette):
    """8-bit indexed PNG."""
    def chunk(tag, d):
        c = struct.pack('>I', len(d)) + tag + d
        return c + struct.pack('>I', zlib.crc32(tag + d) & 0xFFFFFFFF)
    raw = bytearray()
    for y in range(h):
        raw.append(0)
        raw += pixels[y * w:(y + 1) * w]
    plte = b''.join(bytes(c) for c in palette)
    png = b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 3, 0, 0, 0))
    png += chunk(b'PLTE', plte) + chunk(b'IDAT', zlib.compress(bytes(raw), 9)) + chunk(b'IEND', b'')
    with open(path, 'wb') as f:
        f.write(png)


BPP = {'1bpp': 1, '2bpp': 2, '4bpp': 4, '8bpp': 8, 'mode7': 8, 'raw': 8}


def render(data, fmt, cols, pal_off=None, pal_n=None, pal_index=0, rom=None, path=None, scale=1):
    bpp = BPP[fmt]
    tiles = tiles_for(data, fmt)
    if tiles is None:                      # raw bytes, row-major
        w = cols * 8
        h = max(1, (len(data) + w - 1) // w)
        img = bytes(data) + bytes(w * h - len(data))
    else:
        w, h, img = image_from_tiles(tiles, cols)
    n = 1 << bpp
    if pal_off is not None:
        cnt = pal_n or n
        pal = read_palette(rom, pal_off + pal_index * 2 * (1 << bpp if bpp < 8 else 256), cnt)
        pal += [(0, 0, 0)] * (256 - len(pal))
    else:
        pal = gray_palette(n) + [(0, 0, 0)] * (256 - n)
    if scale > 1:
        rows = []
        for y in range(h):
            r = b''.join(bytes([v]) * scale for v in img[y * w:(y + 1) * w])
            rows += [r] * scale
        img = b''.join(rows)
        w, h = w * scale, h * scale
    if path:
        write_png(path, w, h, img, pal[:256])
    return w, h


MASTER_BASE = 0x7B50
MASTER_COUNT = 325            # 172 entries before 00:FD54 + 153 after


def master_ptr(rom, idx):
    q = MASTER_BASE + 3 * idx
    return snes_to_off(rom[q] | rom[q + 1] << 8 | rom[q + 2] << 16)


def unit_palette(rom, desc_index):
    """Battle sprite palette guess: 16-bit descriptor at 01:E723+2n = three 5-bit indices into the
    32 five-colour ramps at 04:DDAD (file 0x25DAD, 10 bytes each).  Slot order unverified."""
    d = rom[0xE723 + 2 * desc_index] | rom[0xE723 + 2 * desc_index + 1] << 8
    pal = [(0, 0, 0)]
    for k in (d & 31, (d >> 5) & 31, (d >> 10) & 31):
        pal += read_palette(rom, 0x25DAD + 10 * k, 5)
    return pal


# (first master index, last master index, kind, default fmt, cols)
MASTER_KINDS = [
    (0, 49, 'battle sprite sheet', '4bpp', 16),
    (50, 71, 'tarot card (tiles; layout via tilemap, see GRAPHICS.md)', '4bpp', 16),
    (72, 126, 'tilemap / layout data', 'raw', 16),
    (127, 154, 'battle effect graphics', '4bpp', 16),
    (155, 174, 'terrain tileset (stage 0..19)', '4bpp', 16),
    (175, 270, 'stage map 64x64 u8', 'raw', 8),
    (271, 273, 'scene backdrop', '4bpp', 16),
    (274, 288, 'bust portrait sheet (4 busts, 8x8 tiles each)', '4bpp', 16),
    (289, 324, 'stage dialogue text (not graphics)', 'raw', 16),
]
# non-master blocks identified visually: file offset -> (kind, fmt)
OFFSET_KINDS = {
    0x0EDD9: ('small sprites', '4bpp'),
    0x5A220: ('tarot frame tiles (5 tiles)', '4bpp'),
    0x5A67B: ('tarot frame tilemap 16x8 u16', 'raw'),
    0x90000: ('system font (ASCII+kana)', '2bpp'),
    0xBDF18: ('digits / HUD tiles', '4bpp'),
    0xBE1DA: ('battle UI / effect tiles', '4bpp'),
    0xC0BFF: ('menu book / panel tiles', '4bpp'),
    0xC3C54: ('overview map / title art', '4bpp'),
    0xCA5C4: ('alphabet + misc tiles', '4bpp'),
    0xCBD35: ('character / monster sprites', '4bpp'),
    0xCE3F4: ('command icons', '4bpp'),
    0xCFF3B: ('stained glass / gradient art', '4bpp'),
    0xD3C92: ('common isometric terrain tiles', '4bpp'),
    0xD6EF7: ('foliage / misc tiles', '4bpp'),
    0x1022D5: ('mode 7 overworld tiles (768 x 8x8)', 'mode7'),
    0x10846B: ('speech burst text tiles', '4bpp'),
    0x109045: ('location name frame', '4bpp'),
    0x10A72C: ('digits / icons', '4bpp'),
    0x14C227: ('item / command icons', '4bpp'),
    0x14D4DF: ('icons / sparkles', '4bpp'),
    0x14E66A: ('alphabet + stat labels', '4bpp'),
    0x14FD42: ('cloud backdrop', '4bpp'),
    0x170B33: ('fireworks (ending)', '4bpp'),
    0x172093: ('game over text', '4bpp'),
    0x1726C0: ('ornate letters', '4bpp'),
    0x173745: ('title screen tiles + logo', '4bpp'),
    0x175FC4: ('light ray effects', '4bpp'),
    0x176FC5: ('lightning / tree effects', '4bpp'),
    0x17840E: ('Quest / Enix logo + alphabet', '4bpp'),
    0x1797EA: ('castle backdrop', '4bpp'),
    0x17A2A6: ('town backdrop', '4bpp'),
    0x17BD10: ('mode 7 intro art (8bpp linear)', 'mode7'),
}


def classify(off, master_of):
    """(kind, default fmt, cols) for a block."""
    m = master_of.get(off)
    if m is not None:
        for lo, hi, kind, fmt, cols in MASTER_KINDS:
            if lo <= m <= hi:
                return kind, fmt, cols
    if off in OFFSET_KINDS:
        k, f = OFFSET_KINDS[off]
        return k, f, 16
    if 0x70000 <= off < 0x7C890:
        return 'audio data (music sequence?)', 'raw', 16
    if 0x2105E <= off < 0x22AC0:
        return 'tilemap u16 (694 B)', 'raw', 16
    return 'unclassified', '4bpp', 16


def parse_int(s):
    return int(s, 0)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('rom')
    ap.add_argument('--list', action='store_true')
    ap.add_argument('--block', type=int)
    ap.add_argument('--master', type=int)
    ap.add_argument('--unit-pal', type=int)
    ap.add_argument('--offset', type=parse_int)
    ap.add_argument('--raw', type=parse_int)
    ap.add_argument('--size', type=parse_int)
    ap.add_argument('--sheet')
    ap.add_argument('--fmt', choices=list(BPP))
    ap.add_argument('--cols', type=int)
    ap.add_argument('--pal')
    ap.add_argument('--pal-index', type=int, default=0)
    ap.add_argument('--scale', type=int, default=1, help='integer nearest-neighbour upscale')
    ap.add_argument('-o', '--out')
    a = ap.parse_args()
    rom = open(a.rom, 'rb').read()
    tab = {table_ptr(rom, i): i for i in range(TABLE_COUNT)}
    pal_off = pal_n = None
    if a.pal:
        p = a.pal.split(':')
        pal_off = int(p[0], 0)
        pal_n = int(p[1], 0) if len(p) > 1 else None
    master_of = {master_ptr(rom, i): i for i in range(MASTER_COUNT)}
    if a.list or a.sheet:
        blocks = all_blocks(rom)
        if a.list:
            print('#   file_off  snes      size   clen  master table kind')
            for i, (o, sz, cl) in enumerate(blocks):
                print('%-3d 0x%06X  %06X  %-6d %-5d %-6s %-5s %s' % (i, o, off_to_snes(o), sz, cl,
                      master_of.get(o, ''), tab.get(o, ''), classify(o, master_of)[0]))
        if a.sheet:
            os.makedirs(a.sheet, exist_ok=True)
            with open(os.path.join(a.sheet, 'index.txt'), 'w') as ix:
                for i, (o, sz, cl) in enumerate(blocks):
                    d, _ = lz_block(rom, o)
                    kind, fmt, cols = classify(o, master_of)
                    if 'text' in kind:
                        continue
                    fmt = a.fmt or fmt
                    cols = a.cols or cols
                    name = 'm%03d' % master_of[o] if o in master_of else 'x%06X' % o
                    fn = '%s_%06X_%s.png' % (name, o, fmt)
                    render(d, fmt, cols, pal_off, pal_n, a.pal_index, rom, os.path.join(a.sheet, fn), a.scale)
                    ix.write('%s\t%d\t%d\t%s\n' % (fn, sz, cl, kind))
        return
    if a.master is not None:
        d, _ = lz_block(rom, master_ptr(rom, a.master))
        kind, dfmt, dcols = classify(master_ptr(rom, a.master), master_of)
    elif a.block is not None:
        d, _ = lz_block(rom, table_ptr(rom, a.block))
    elif a.offset is not None:
        r = lz_block(rom, a.offset, strict=False)
        if r is None:
            sys.exit('no valid block at 0x%X' % a.offset)
        d = r[0]
    elif a.raw is not None:
        d = rom[a.raw:a.raw + (a.size or 4096)]
    else:
        ap.error('need --list, --block, --offset, --raw or --sheet')
    if not a.out:
        ap.error('-o required')
    fmt, cols = a.fmt or '4bpp', a.cols or 16
    if a.unit_pal is not None:
        pal = unit_palette(rom, a.unit_pal)
        tiles = tiles_for(d, fmt)
        w, h, img = image_from_tiles(tiles, cols)
        pal += [(0, 0, 0)] * (256 - len(pal))
        write_png(a.out, w, h, img, pal)
        print('%d bytes -> %dx%d %s' % (len(d), w, h, a.out))
        return
    w, h = render(d, fmt, cols, pal_off, pal_n, a.pal_index, rom, a.out, a.scale)
    print('%d bytes -> %dx%d %s' % (len(d), w, h, a.out))


if __name__ == '__main__':
    main()
