// PNG reader/writer. No zlib: the writer emits stored deflate blocks, the reader has its own inflate.
#include "res/png.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/crc32.h"

static void seterr(char *err, size_t n, const char *fmt, ...) {
    if (!err || !n) return;
    va_list ap; va_start(ap, fmt); vsnprintf(err, n, fmt, ap); va_end(ap);
}

// ---------------------------------------------------------------- writer

static void be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static uint32_t adler32(const uint8_t *p, size_t n) {
    uint32_t a = 1, b = 0;
    while (n) {
        size_t k = n < 5552 ? n : 5552;
        n -= k;
        while (k--) { a += *p++; b += a; }
        a %= 65521; b %= 65521;
    }
    return b << 16 | a;
}

// Append a chunk at *q (caller sized the buffer).
static uint8_t *put_chunk(uint8_t *q, const char *type, const uint8_t *d, uint32_t n) {
    be32(q, n); memcpy(q + 4, type, 4);
    if (n) memcpy(q + 8, d, n);
    be32(q + 8 + n, crc32_buf(q + 4, (size_t)n + 4));
    return q + 12 + n;
}

// Build a PNG from raw scanlines (each already prefixed with a filter byte). plte: ncol*3 bytes or NULL.
static int build_png(uint8_t **out, size_t *outlen, const uint8_t *raw, size_t raw_n, int w, int h,
                     int ctype, const uint8_t *plte, int ncol) {
    size_t nblk = (raw_n + 65534) / 65535;
    if (!nblk) nblk = 1;
    size_t zn = 2 + raw_n + nblk * 5 + 4;
    size_t total = 8 + 25 + (plte ? 12 + (size_t)ncol * 3 : 0) + 12 + zn + 12;
    uint8_t *buf = malloc(total + 16), *z = malloc(zn);
    if (!buf || !z) { free(buf); free(z); return -1; }
    uint8_t *q = z;
    *q++ = 0x78; *q++ = 0x01;
    size_t off = 0;
    do {
        size_t len = raw_n - off < 65535 ? raw_n - off : 65535;
        *q++ = off + len >= raw_n;
        *q++ = len & 0xff; *q++ = len >> 8; *q++ = ~len & 0xff; *q++ = (~len >> 8) & 0xff;
        if (len) memcpy(q, raw + off, len);
        q += len; off += len;
    } while (off < raw_n);
    be32(q, adler32(raw, raw_n)); q += 4;
    uint8_t *p = buf;
    memcpy(p, "\x89PNG\r\n\x1a\n", 8); p += 8;
    uint8_t ih[13]; be32(ih, (uint32_t)w); be32(ih + 4, (uint32_t)h);
    ih[8] = 8; ih[9] = (uint8_t)ctype; ih[10] = ih[11] = ih[12] = 0;
    p = put_chunk(p, "IHDR", ih, 13);
    if (plte) p = put_chunk(p, "PLTE", plte, (uint32_t)ncol * 3);
    p = put_chunk(p, "IDAT", z, (uint32_t)(q - z));
    p = put_chunk(p, "IEND", NULL, 0);
    free(z);
    *out = buf; *outlen = (size_t)(p - buf);
    return 0;
}

static int save_file(const char *path, const uint8_t *d, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    size_t k = fwrite(d, 1, n, f);
    return (fclose(f) == 0 && k == n) ? 0 : -1;
}

void write_png(const char *path, const uint32_t *px, int w, int h) {
    if (w < 1 || h < 1 || w > PNG_MAX_DIM || h > PNG_MAX_DIM) return;
    size_t stride = (size_t)w * 3 + 1, raw_n = stride * (size_t)h;
    uint8_t *raw = malloc(raw_n);
    if (!raw) return;
    for (int y = 0; y < h; y++) {
        uint8_t *r = raw + (size_t)y * stride;
        r[0] = 0;
        for (int x = 0; x < w; x++) {
            uint32_t c = px[(size_t)y * w + x];
            r[1 + x * 3] = c >> 16; r[2 + x * 3] = c >> 8; r[3 + x * 3] = c;
        }
    }
    uint8_t *png; size_t n;
    if (build_png(&png, &n, raw, raw_n, w, h, 2, NULL, 0) == 0) { save_file(path, png, n); free(png); }
    free(raw);
}

int png_encode_indexed(uint8_t **out, size_t *outlen, const uint8_t *idx, int w, int h,
                       const uint32_t *pal, int ncolors, char *err, size_t errlen) {
    if (w < 1 || h < 1 || w > PNG_MAX_DIM || h > PNG_MAX_DIM) { seterr(err, errlen, "bad image size %dx%d", w, h); return -1; }
    if (ncolors < 1 || ncolors > 256) { seterr(err, errlen, "bad palette size %d", ncolors); return -1; }
    size_t stride = (size_t)w + 1, raw_n = stride * (size_t)h;
    uint8_t *raw = malloc(raw_n);
    if (!raw) { seterr(err, errlen, "out of memory"); return -1; }
    for (int y = 0; y < h; y++) {
        uint8_t *r = raw + (size_t)y * stride;
        r[0] = 0;
        for (int x = 0; x < w; x++) {
            uint8_t v = idx[(size_t)y * w + x];
            if (v >= ncolors) { seterr(err, errlen, "pixel (%d,%d) index %u >= %d colors", x, y, v, ncolors); free(raw); return -1; }
            r[1 + x] = v;
        }
    }
    uint8_t plte[768];
    for (int i = 0; i < ncolors; i++) { plte[i * 3] = pal[i] >> 16; plte[i * 3 + 1] = pal[i] >> 8; plte[i * 3 + 2] = pal[i]; }
    int rc = build_png(out, outlen, raw, raw_n, w, h, 3, plte, ncolors);
    free(raw);
    if (rc) seterr(err, errlen, "out of memory");
    return rc;
}

int png_write_indexed(const char *path, const uint8_t *idx, int w, int h,
                      const uint32_t *pal, int ncolors, char *err, size_t errlen) {
    uint8_t *png; size_t n;
    if (png_encode_indexed(&png, &n, idx, w, h, pal, ncolors, err, errlen)) return -1;
    int rc = save_file(path, png, n);
    free(png);
    if (rc) seterr(err, errlen, "cannot write %s", path);
    return rc;
}

// ---------------------------------------------------------------- inflate

typedef struct { const uint8_t *in; size_t len, pos; uint32_t buf; int cnt; } Bits;
typedef struct { uint16_t count[16]; uint16_t sym[288]; } Huff;

static int getbits(Bits *b, int n) {   // n <= 13; -1 on end of input
    while (b->cnt < n) {
        if (b->pos >= b->len) return -1;
        b->buf |= (uint32_t)b->in[b->pos++] << b->cnt;
        b->cnt += 8;
    }
    int v = (int)(b->buf & ((1u << n) - 1));
    b->buf >>= n; b->cnt -= n;
    return v;
}

// Returns >0 if incomplete, 0 if complete, <0 if over-subscribed.
static int huff_build(Huff *h, const uint8_t *lens, int n) {
    memset(h->count, 0, sizeof h->count);
    for (int i = 0; i < n; i++) h->count[lens[i]]++;
    if (h->count[0] == n) return 0;
    int left = 1;
    for (int l = 1; l < 16; l++) { left <<= 1; left -= h->count[l]; if (left < 0) return left; }
    uint16_t offs[16]; offs[1] = 0;
    for (int l = 1; l < 15; l++) offs[l + 1] = offs[l] + h->count[l];
    for (int i = 0; i < n; i++) if (lens[i]) h->sym[offs[lens[i]]++] = (uint16_t)i;
    return left;
}

static int huff_decode(Bits *b, const Huff *h) {   // symbol, or -1 bad code, -2 out of input
    int code = 0, first = 0, index = 0;
    for (int l = 1; l < 16; l++) {
        int bit = getbits(b, 1);
        if (bit < 0) return -2;
        code |= bit;
        int c = h->count[l];
        if (code - c < first) return h->sym[index + (code - first)];
        index += c; first += c; first <<= 1; code <<= 1;
    }
    return -1;
}

static const uint16_t LBASE[29] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
static const uint8_t LEXT[29] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
static const uint16_t DBASE[30] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
static const uint8_t DEXT[30] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};

typedef struct { uint8_t *out; size_t cap, pos; } Out;

static const char *codes_block(Bits *b, Out *o, const Huff *lc, const Huff *dc) {
    for (;;) {
        int s = huff_decode(b, lc);
        if (s == -2) return "truncated deflate data";
        if (s < 0) return "invalid Huffman code";
        if (s < 256) {
            if (o->pos >= o->cap) return "image data larger than expected";
            o->out[o->pos++] = (uint8_t)s;
        } else if (s == 256) {
            return NULL;
        } else {
            s -= 257;
            if (s >= 29) return "invalid length symbol";
            int e = getbits(b, LEXT[s]);
            if (e < 0) return "truncated deflate data";
            size_t len = LBASE[s] + (size_t)e;
            int ds = huff_decode(b, dc);
            if (ds == -2) return "truncated deflate data";
            if (ds < 0 || ds >= 30) return "invalid distance code";
            e = getbits(b, DEXT[ds]);
            if (e < 0) return "truncated deflate data";
            size_t dist = DBASE[ds] + (size_t)e;
            if (dist > o->pos) return "deflate distance too far back";
            if (len > o->cap - o->pos) return "image data larger than expected";
            for (size_t i = 0; i < len; i++) { o->out[o->pos] = o->out[o->pos - dist]; o->pos++; }
        }
    }
}

static int incomplete_bad(int r, const Huff *h, int n) { return r < 0 || (r > 0 && n != h->count[0] + h->count[1]); }

// Inflate a zlib stream into exactly outcap bytes.
static int zlib_inflate(const uint8_t *in, size_t len, uint8_t *out, size_t outcap, char *err, size_t errlen) {
    if (len < 2) { seterr(err, errlen, "truncated zlib stream"); return -1; }
    if ((in[0] & 15) != 8 || (in[0] >> 4) > 7 || ((in[0] << 8) | in[1]) % 31) { seterr(err, errlen, "bad zlib header"); return -1; }
    if (in[1] & 0x20) { seterr(err, errlen, "zlib preset dictionary not supported"); return -1; }
    Bits b = { in + 2, len - 2, 0, 0, 0 };
    Out o = { out, outcap, 0 };
    const char *e = NULL;
    int last;
    do {
        last = getbits(&b, 1);
        int type = getbits(&b, 2);
        if (last < 0 || type < 0) { e = "truncated deflate data"; break; }
        if (type == 0) {
            b.buf = 0; b.cnt = 0;
            if (b.len - b.pos < 4) { e = "truncated deflate data"; break; }
            uint32_t n = b.in[b.pos] | b.in[b.pos + 1] << 8, nn = b.in[b.pos + 2] | b.in[b.pos + 3] << 8;
            b.pos += 4;
            if (n != (~nn & 0xffff)) { e = "bad stored block length"; break; }
            if (n > b.len - b.pos) { e = "truncated deflate data"; break; }
            if (n > o.cap - o.pos) { e = "image data larger than expected"; break; }
            memcpy(o.out + o.pos, b.in + b.pos, n); o.pos += n; b.pos += n;
        } else if (type == 1) {
            static Huff lc, dc; static int init;   // fixed tables are constant, so sharing is benign
            if (!init) {
                uint8_t l[288];
                int i = 0;
                for (; i < 144; i++) l[i] = 8;
                for (; i < 256; i++) l[i] = 9;
                for (; i < 280; i++) l[i] = 7;
                for (; i < 288; i++) l[i] = 8;
                huff_build(&lc, l, 288);
                for (i = 0; i < 30; i++) l[i] = 5;
                huff_build(&dc, l, 30);
                init = 1;
            }
            e = codes_block(&b, &o, &lc, &dc);
            if (e) break;
        } else if (type == 2) {
            static const uint8_t ORDER[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
            uint8_t lens[320];
            int nlen = getbits(&b, 5), ndist = getbits(&b, 5), ncode = getbits(&b, 4);
            if (nlen < 0 || ndist < 0 || ncode < 0) { e = "truncated deflate data"; break; }
            nlen += 257; ndist += 1; ncode += 4;
            if (nlen > 286 || ndist > 30) { e = "bad Huffman table sizes"; break; }
            int i;
            for (i = 0; i < ncode; i++) { int v = getbits(&b, 3); if (v < 0) { e = "truncated deflate data"; break; } lens[ORDER[i]] = (uint8_t)v; }
            if (e) break;
            for (; i < 19; i++) lens[ORDER[i]] = 0;
            Huff lc, dc;
            if (huff_build(&lc, lens, 19) != 0) { e = "bad Huffman code-length table"; break; }
            for (i = 0; i < nlen + ndist;) {
                int s = huff_decode(&b, &lc);
                if (s == -2) { e = "truncated deflate data"; break; }
                if (s < 0) { e = "bad Huffman code-length table"; break; }
                if (s < 16) { lens[i++] = (uint8_t)s; continue; }
                int prev = 0, rep;
                if (s == 16) {
                    if (i == 0) { e = "bad Huffman lengths (repeat with no previous)"; break; }
                    prev = lens[i - 1]; rep = getbits(&b, 2); if (rep >= 0) rep += 3;
                } else if (s == 17) { rep = getbits(&b, 3); if (rep >= 0) rep += 3; }
                else { rep = getbits(&b, 7); if (rep >= 0) rep += 11; }
                if (rep < 0) { e = "truncated deflate data"; break; }
                if (i + rep > nlen + ndist) { e = "bad Huffman lengths (overrun)"; break; }
                while (rep--) lens[i++] = (uint8_t)prev;
            }
            if (e) break;
            if (lens[256] == 0) { e = "Huffman table has no end-of-block code"; break; }
            int r = huff_build(&lc, lens, nlen);
            if (incomplete_bad(r, &lc, nlen)) { e = "bad literal/length Huffman table"; break; }
            r = huff_build(&dc, lens + nlen, ndist);
            if (incomplete_bad(r, &dc, ndist)) { e = "bad distance Huffman table"; break; }
            e = codes_block(&b, &o, &lc, &dc);
            if (e) break;
        } else { e = "invalid deflate block type"; break; }
    } while (!last);
    if (e) { seterr(err, errlen, "%s", e); return -1; }
    b.buf = 0; b.cnt = 0;
    if (b.len - b.pos < 4) { seterr(err, errlen, "truncated zlib stream (no adler32)"); return -1; }
    if (rd32(b.in + b.pos) != adler32(out, o.pos)) { seterr(err, errlen, "zlib adler32 mismatch"); return -1; }
    if (o.pos != outcap) { seterr(err, errlen, "image data smaller than expected"); return -1; }
    return 0;
}

// ---------------------------------------------------------------- reader

typedef struct {
    int w, h, ctype, depth, bpp_bits;
    uint32_t pal[256]; int npal;
    size_t stride;      // bytes per row, without filter byte
    uint8_t *raw;       // h * stride unfiltered bytes
} Dec;

static int paeth(int a, int b, int c) {
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    return (pa <= pb && pa <= pc) ? a : (pb <= pc ? b : c);
}

static int png_decode(const uint8_t *d, size_t n, Dec *D, char *err, size_t errlen) {
    memset(D, 0, sizeof *D);
    uint8_t *idat = NULL; size_t idat_n = 0, idat_cap = 0, idat_max = 0;
    uint8_t *img = NULL;
    int have_ihdr = 0, have_plte = 0, have_end = 0;
    if (!d || n < 8 || memcmp(d, "\x89PNG\r\n\x1a\n", 8)) { seterr(err, errlen, "not a PNG file"); return -1; }
    size_t pos = 8;
    while (pos < n) {
        if (n - pos < 12) { seterr(err, errlen, "truncated PNG (partial chunk header)"); goto fail; }
        uint32_t cl = rd32(d + pos);
        const uint8_t *type = d + pos + 4, *cd = d + pos + 8;
        if (cl > 0x7fffffffu || cl > n - pos - 12) { seterr(err, errlen, "truncated PNG (chunk %.4s overruns file)", (const char *)type); goto fail; }
        if (rd32(cd + cl) != crc32_buf(type, (size_t)cl + 4)) { seterr(err, errlen, "bad CRC in %.4s chunk", (const char *)type); goto fail; }
        if (!have_ihdr) {
            if (memcmp(type, "IHDR", 4) || cl != 13) { seterr(err, errlen, "first chunk is not IHDR"); goto fail; }
            uint32_t w = rd32(cd), h = rd32(cd + 4);
            int depth = cd[8], ct = cd[9];
            if (w < 1 || h < 1 || w > PNG_MAX_DIM || h > PNG_MAX_DIM) { seterr(err, errlen, "image size %ux%u out of range (max %d)", w, h, PNG_MAX_DIM); goto fail; }
            if (cd[10] != 0 || cd[11] != 0) { seterr(err, errlen, "unknown PNG compression/filter method"); goto fail; }
            if (cd[12] != 0) { seterr(err, errlen, "interlaced (Adam7) PNG not supported; save without interlacing"); goto fail; }
            int ok, bits;
            if (ct == 3) { ok = depth == 1 || depth == 2 || depth == 4 || depth == 8; bits = depth; }
            else if (ct == 2) { ok = depth == 8; bits = 24; }
            else if (ct == 6) { ok = depth == 8; bits = 32; }
            else if (ct == 0 || ct == 4) { seterr(err, errlen, "grayscale PNG not supported (use indexed or RGB)"); goto fail; }
            else { seterr(err, errlen, "bad PNG colour type %d", ct); goto fail; }
            if (!ok) { seterr(err, errlen, "unsupported bit depth %d for colour type %d", depth, ct); goto fail; }
            D->w = (int)w; D->h = (int)h; D->ctype = ct; D->depth = depth; D->bpp_bits = bits;
            D->stride = ((size_t)w * bits + 7) / 8;
            idat_max = (D->stride + 1) * h * 2 + 1024;
            have_ihdr = 1;
        } else if (!memcmp(type, "IHDR", 4)) {
            seterr(err, errlen, "duplicate IHDR"); goto fail;
        } else if (!memcmp(type, "PLTE", 4)) {
            if (idat_n) { seterr(err, errlen, "PLTE after IDAT"); goto fail; }
            if (cl % 3 || cl == 0 || cl > 768 || cl / 3 > (D->ctype == 3 ? (size_t)1 << D->depth : 256)) { seterr(err, errlen, "bad PLTE length %u", cl); goto fail; }
            if (D->ctype == 3) {
                D->npal = (int)(cl / 3);
                for (int i = 0; i < D->npal; i++) D->pal[i] = (uint32_t)cd[i * 3] << 16 | cd[i * 3 + 1] << 8 | cd[i * 3 + 2];
                have_plte = 1;
            }
        } else if (!memcmp(type, "IDAT", 4)) {
            if (idat_n + cl > idat_max) { seterr(err, errlen, "compressed image data larger than expected"); goto fail; }
            if (idat_n + cl > idat_cap) {
                size_t nc = idat_cap ? idat_cap : 4096;
                while (nc < idat_n + cl) nc *= 2;
                if (nc > idat_max) nc = idat_max;
                uint8_t *t = realloc(idat, nc);
                if (!t) { seterr(err, errlen, "out of memory"); goto fail; }
                idat = t; idat_cap = nc;
            }
            memcpy(idat + idat_n, cd, cl); idat_n += cl;
        } else if (!memcmp(type, "IEND", 4)) {
            have_end = 1; break;
        } else if (!(type[0] & 0x20)) {
            seterr(err, errlen, "unsupported critical chunk %.4s", (const char *)type); goto fail;
        }
        pos += 12 + cl;
    }
    if (!have_ihdr) { seterr(err, errlen, "missing IHDR"); goto fail; }
    if (!have_end) { seterr(err, errlen, "truncated PNG (no IEND)"); goto fail; }
    if (D->ctype == 3 && !have_plte) { seterr(err, errlen, "indexed PNG has no PLTE"); goto fail; }
    if (!idat_n) { seterr(err, errlen, "no IDAT data"); goto fail; }

    size_t rowb = D->stride + 1, total = rowb * (size_t)D->h;
    img = malloc(total);
    if (!img) { seterr(err, errlen, "out of memory"); goto fail; }
    if (zlib_inflate(idat, idat_n, img, total, err, errlen)) goto fail;
    free(idat); idat = NULL;

    size_t bpp = (size_t)(D->bpp_bits + 7) / 8;
    for (int y = 0; y < D->h; y++) {
        uint8_t *row = img + (size_t)y * rowb + 1, *up = y ? row - rowb : NULL;
        int f = row[-1];
        if (f > 4) { seterr(err, errlen, "bad scanline filter %d at row %d", f, y); goto fail; }
        for (size_t i = 0; i < D->stride; i++) {
            int a = i >= bpp ? row[i - bpp] : 0, b = up ? up[i] : 0, c = (up && i >= bpp) ? up[i - bpp] : 0;
            switch (f) {
            case 1: row[i] += a; break;
            case 2: row[i] += b; break;
            case 3: row[i] += (a + b) >> 1; break;
            case 4: row[i] += paeth(a, b, c); break;
            }
        }
    }
    // Compact rows (drop filter bytes) in place.
    for (int y = 0; y < D->h; y++) memmove(img + (size_t)y * D->stride, img + (size_t)y * rowb + 1, D->stride);
    D->raw = img;
    return 0;
fail:
    free(idat); free(img);
    return -1;
}

static int unpack_index(const Dec *D, int x, int y) {   // pixel index for depth <= 8
    const uint8_t *row = D->raw + (size_t)y * D->stride;
    if (D->depth == 8) return row[x];
    int per = 8 / D->depth, sh = 8 - D->depth * (x % per + 1);
    return (row[x / per] >> sh) & ((1 << D->depth) - 1);
}

int png_read_indexed(const uint8_t *data, size_t len, uint8_t **idx, int *w, int *h,
                     uint32_t *pal, int *ncolors, char *err, size_t errlen) {
    Dec D;
    *idx = NULL;
    if (png_decode(data, len, &D, err, errlen)) return -1;
    if (D.ctype != 3) { free(D.raw); seterr(err, errlen, "PNG is not indexed (colour type %d)", D.ctype); return -1; }
    uint8_t *o = malloc((size_t)D.w * D.h);
    if (!o) { free(D.raw); seterr(err, errlen, "out of memory"); return -1; }
    for (int y = 0; y < D.h; y++)
        for (int x = 0; x < D.w; x++) {
            int v = unpack_index(&D, x, y);
            if (v >= D.npal) { seterr(err, errlen, "pixel (%d,%d) index %d >= palette size %d", x, y, v, D.npal); free(o); free(D.raw); return -1; }
            o[(size_t)y * D.w + x] = (uint8_t)v;
        }
    free(D.raw);
    memcpy(pal, D.pal, sizeof D.pal);
    *idx = o; *w = D.w; *h = D.h; *ncolors = D.npal;
    return 0;
}

int png_read_rgb(const uint8_t *data, size_t len, uint8_t **rgba, int *w, int *h, char *err, size_t errlen) {
    Dec D;
    *rgba = NULL;
    if (png_decode(data, len, &D, err, errlen)) return -1;
    size_t np = (size_t)D.w * D.h;
    uint8_t *o = malloc(np * 4);
    if (!o) { free(D.raw); seterr(err, errlen, "out of memory"); return -1; }
    for (int y = 0; y < D.h; y++)
        for (int x = 0; x < D.w; x++) {
            uint8_t *p = o + ((size_t)y * D.w + x) * 4;
            const uint8_t *s = D.raw + (size_t)y * D.stride;
            if (D.ctype == 3) {
                int v = unpack_index(&D, x, y);
                if (v >= D.npal) { seterr(err, errlen, "pixel (%d,%d) index %d >= palette size %d", x, y, v, D.npal); free(o); free(D.raw); return -1; }
                p[0] = D.pal[v] >> 16; p[1] = D.pal[v] >> 8; p[2] = D.pal[v]; p[3] = 255;
            } else if (D.ctype == 2) {
                s += (size_t)x * 3; p[0] = s[0]; p[1] = s[1]; p[2] = s[2]; p[3] = 255;
            } else {
                s += (size_t)x * 4; memcpy(p, s, 4);
            }
        }
    free(D.raw);
    *rgba = o; *w = D.w; *h = D.h;
    return 0;
}

int png_map_to_palette(const uint8_t *rgba, int w, int h, const uint32_t *pal, int ncolors,
                       uint8_t *out, char *err, size_t errlen) {
    if (w < 1 || h < 1 || ncolors < 1 || ncolors > 256) { seterr(err, errlen, "bad arguments"); return -1; }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            const uint8_t *p = rgba + ((size_t)y * w + x) * 4;
            size_t o = (size_t)y * w + x;
            if (p[3] == 0) { out[o] = 0; continue; }
            if (p[3] != 255) { seterr(err, errlen, "pixel (%d,%d) is partially transparent (alpha %u)", x, y, p[3]); return -1; }
            uint32_t c = (uint32_t)p[0] << 16 | p[1] << 8 | p[2];
            int i = 0;
            while (i < ncolors && pal[i] != c) i++;
            if (i == ncolors) { seterr(err, errlen, "pixel (%d,%d) colour #%06X is not in the palette", x, y, c); return -1; }
            out[o] = (uint8_t)i;
        }
    return 0;
}
