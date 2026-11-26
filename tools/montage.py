"""Tile several PNG screenshots (256x224) into one image for quick review. usage: montage.py out.png in1.png ..."""
import sys, zlib, struct

def load(p):
    d = open(p, 'rb').read(); i = 8; idat = b''; w = h = 0
    while i < len(d):
        n = struct.unpack('>I', d[i:i+4])[0]; t = d[i+4:i+8]
        if t == b'IHDR': w, h = struct.unpack('>II', d[i+8:i+16])
        if t == b'IDAT': idat += d[i+8:i+8+n]
        i += 12 + n
    r = zlib.decompress(idat); rows = []
    for y in range(h):
        rows.append(r[y*(w*3+1)+1:(y+1)*(w*3+1)])
    return w, h, rows

def save(p, w, h, rows):
    raw = b''.join(b'\0' + r for r in rows)
    def ch(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
    open(p, 'wb').write(b'\x89PNG\r\n\x1a\n' + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + ch(b'IDAT', zlib.compress(raw)) + ch(b'IEND', b''))

out, ins = sys.argv[1], sys.argv[2:]
cols = 4 if len(ins) > 4 else len(ins)
imgs = [load(p) for p in ins]
W, H = 256, 224
nrows = (len(imgs) + cols - 1) // cols
rows = [bytearray(W * cols * 3) for _ in range(H * nrows)]
for k, (w, h, r) in enumerate(imgs):
    cx, cy = (k % cols) * W, (k // cols) * H
    for y in range(min(h, H)):
        rows[cy + y][cx*3:cx*3 + min(w, W)*3] = r[y][:min(w, W)*3]
save(out, W * cols, H * nrows, [bytes(r) for r in rows])
