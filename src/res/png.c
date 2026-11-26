// PNG reader/writer. No zlib: the writer has its own deflate encoder (LZ77 + Huffman), the reader its own inflate.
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

static uint8_t *zlib_deflate(const uint8_t *in, size_t n, size_t *outn);

// Build a PNG from raw scanlines (each already prefixed with a filter byte). plte: ncol*3 bytes or NULL.
static int build_png(uint8_t **out, size_t *outlen, const uint8_t *raw, size_t raw_n, int w, int h,
                     int ctype, const uint8_t *plte, int ncol) {
    size_t zn;
    uint8_t *z = zlib_deflate(raw, raw_n, &zn);
    if (!z) return -1;
    size_t total = 8 + 25 + (plte ? 12 + (size_t)ncol * 3 : 0) + 12 + zn + 12;
    uint8_t *buf = malloc(total + 16);
    if (!buf) { free(z); return -1; }
    uint8_t *q = z + zn;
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

// Pick per row the filter with the smallest sum of absolute (signed) residuals. src rows carry a
// leading 0 filter byte and are unfiltered; dst gets the filtered rows.
static int paeth_pred(int a, int b, int c);
static void filter_rows(uint8_t *dst, const uint8_t *src, size_t stride, int h, int bpp) {
    size_t n = stride - 1;
    uint8_t tmp[5][4097 * 4];
    for (int y = 0; y < h; y++) {
        const uint8_t *r = src + (size_t)y * stride + 1, *u = y ? r - stride : NULL;
        long best = -1; int bf = 0;
        for (int f = 0; f < 5; f++) {
            long sum = 0;
            for (size_t i = 0; i < n; i++) {
                int a = i >= (size_t)bpp ? r[i - bpp] : 0, b = u ? u[i] : 0, c = (u && i >= (size_t)bpp) ? u[i - bpp] : 0, p;
                switch (f) { case 1: p = a; break; case 2: p = b; break; case 3: p = (a + b) >> 1; break; case 4: p = paeth_pred(a, b, c); break; default: p = 0; }
                int v = (uint8_t)(r[i] - p);
                tmp[f][i] = (uint8_t)v;
                sum += v < 128 ? v : 256 - v;
            }
            if (best < 0 || sum < best) { best = sum; bf = f; }
        }
        uint8_t *o = dst + (size_t)y * stride;
        o[0] = (uint8_t)bf; memcpy(o + 1, tmp[bf], n);
    }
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
    uint8_t *flt = malloc(raw_n);
    if (flt) { filter_rows(flt, raw, stride, h, 3); free(raw); raw = flt; }   // on failure keep unfiltered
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

// ---------------------------------------------------------------- deflate encoder
// LZ77 (hash chains, one-step lazy matching) + per-block choice of stored / fixed / dynamic Huffman.

typedef struct { uint8_t *p; size_t n, cap; uint64_t acc; int cnt, oom; } BW;

static void bw_byte(BW *w, uint8_t v) {
    if (w->n == w->cap) {
        size_t nc = w->cap ? w->cap * 2 : 4096;
        uint8_t *t = realloc(w->p, nc);
        if (!t) { w->oom = 1; w->n = 0; return; }
        w->p = t; w->cap = nc;
    }
    w->p[w->n++] = v;
}
static void bw_put(BW *w, uint32_t v, int n) {   // LSB first
    w->acc |= (uint64_t)v << w->cnt; w->cnt += n;
    while (w->cnt >= 8) { bw_byte(w, (uint8_t)w->acc); w->acc >>= 8; w->cnt -= 8; }
}
static void bw_align(BW *w) { if (w->cnt) bw_put(w, 0, 8 - w->cnt); }

static uint32_t rev_bits(uint32_t v, int n) { uint32_t r = 0; while (n--) { r = r << 1 | (v & 1); v >>= 1; } return r; }

// Canonical codes (already bit-reversed for LSB-first output).
static void make_codes(const uint8_t *len, int n, uint16_t *code) {
    uint16_t cnt[16] = {0}, next[16];
    for (int i = 0; i < n; i++) cnt[len[i]]++;
    cnt[0] = 0;
    uint32_t c = 0;
    for (int l = 1; l < 16; l++) { c = (c + cnt[l - 1]) << 1; next[l] = (uint16_t)c; }
    for (int i = 0; i < n; i++) code[i] = len[i] ? (uint16_t)rev_bits(next[len[i]]++, len[i]) : 0;
}

// Length-limited Huffman code lengths: build a plain tree, flatten frequencies and retry if too deep.
static void huff_lengths(const uint32_t *freq, int n, int maxlen, uint8_t *len) {
    uint32_t f[288];
    for (int i = 0; i < n; i++) { f[i] = freq[i]; len[i] = 0; }
    int used = 0, last = 0;
    for (int i = 0; i < n; i++) if (f[i]) { used++; last = i; }
    if (!used) return;
    if (used == 1) { len[last] = 1; return; }
    for (;;) {
        uint64_t w[576]; int par[576], act[288], na = 0, nn = n;
        for (int i = 0; i < n; i++) { w[i] = f[i]; par[i] = -1; if (f[i]) act[na++] = i; }
        while (na > 1) {
            int a = 0, b = 1;
            if (w[act[b]] < w[act[a]]) { a = 1; b = 0; }
            for (int i = 2; i < na; i++) {
                if (w[act[i]] < w[act[a]]) { b = a; a = i; }
                else if (w[act[i]] < w[act[b]]) b = i;
            }
            int x = act[a], y = act[b];
            w[nn] = w[x] + w[y]; par[nn] = -1; par[x] = par[y] = nn;
            if (a > b) { int t = a; a = b; b = t; }
            act[a] = nn++;
            act[b] = act[--na];
        }
        int deep = 0;
        for (int i = 0; i < n; i++) {
            if (!f[i]) continue;
            int d = 0;
            for (int k = i; par[k] >= 0; k = par[k]) d++;
            len[i] = (uint8_t)d;
            if (d > maxlen) deep = 1;
        }
        if (!deep) return;
        for (int i = 0; i < n; i++) if (f[i]) f[i] = (f[i] + 1) >> 1;
    }
}

typedef struct {
    uint8_t ll[288], dl[30];
    uint16_t lc[288], dc[30];
} Codes;

static void fixed_codes(Codes *c) {
    int i = 0;
    for (; i < 144; i++) c->ll[i] = 8;
    for (; i < 256; i++) c->ll[i] = 9;
    for (; i < 280; i++) c->ll[i] = 7;
    for (; i < 288; i++) c->ll[i] = 8;
    for (i = 0; i < 30; i++) c->dl[i] = 5;
    make_codes(c->ll, 288, c->lc); make_codes(c->dl, 30, c->dc);
}

static int len_sym(int len) { int s = 28; while (LBASE[s] > len) s--; return s; }
static int dist_sym(int d) { int s = 29; while (DBASE[s] > d) s--; return s; }

#define TOK_MATCH(l, d) (((uint32_t)(l) << 16) | (uint32_t)(d))

static void emit_tokens(BW *w, const uint32_t *tok, int nt, const Codes *c) {
    for (int i = 0; i < nt; i++) {
        uint32_t t = tok[i], l = t >> 16;
        if (!l) { bw_put(w, c->lc[t], c->ll[t]); continue; }
        int d = (int)(t & 0xffff), ls = len_sym((int)l), ds = dist_sym(d);
        bw_put(w, c->lc[257 + ls], c->ll[257 + ls]);
        if (LEXT[ls]) bw_put(w, l - LBASE[ls], LEXT[ls]);
        bw_put(w, c->dc[ds], c->dl[ds]);
        if (DEXT[ds]) bw_put(w, (uint32_t)(d - DBASE[ds]), DEXT[ds]);
    }
    bw_put(w, c->lc[256], c->ll[256]);
}

// One block: pick the smallest of stored / fixed / dynamic.
static void emit_block(BW *w, const uint32_t *tok, int nt, const uint8_t *raw, size_t rawn, int last) {
    uint32_t lf[288] = {0}, df[30] = {0};
    uint64_t extra = 0;
    for (int i = 0; i < nt; i++) {
        uint32_t t = tok[i], l = t >> 16;
        if (!l) { lf[t]++; continue; }
        int ls = len_sym((int)l), ds = dist_sym((int)(t & 0xffff));
        lf[257 + ls]++; df[ds]++;
        extra += LEXT[ls] + DEXT[ds];
    }
    lf[256] = 1;
    Codes dyn, fix;
    fixed_codes(&fix);
    huff_lengths(lf, 286, 15, dyn.ll);
    memset(dyn.ll + 286, 0, 2);
    huff_lengths(df, 30, 15, dyn.dl);
    int nd = 0; for (int i = 0; i < 30; i++) if (df[i]) nd++;
    if (!nd) dyn.dl[0] = 1;
    int nlen = 286; while (nlen > 257 && !dyn.ll[nlen - 1]) nlen--;
    int ndist = 30; while (ndist > 1 && !dyn.dl[ndist - 1]) ndist--;
    // run-length encode the code lengths
    uint8_t seq[320], all[320]; int ns = 0, na = 0;
    uint8_t xb[320];
    memcpy(all, dyn.ll, (size_t)nlen); memcpy(all + nlen, dyn.dl, (size_t)ndist); na = nlen + ndist;
    for (int i = 0; i < na;) {
        int v = all[i], r = 1;
        while (i + r < na && all[i + r] == v) r++;
        if (v == 0 && r >= 3) { int k = r > 138 ? 138 : r; if (k >= 11) { seq[ns] = 18; xb[ns++] = (uint8_t)(k - 11); } else { seq[ns] = 17; xb[ns++] = (uint8_t)(k - 3); } i += k; }
        else if (v != 0 && r >= 4) {
            seq[ns] = (uint8_t)v; xb[ns++] = 0; i++; r--;
            int k = r > 6 ? 6 : r; seq[ns] = 16; xb[ns++] = (uint8_t)(k - 3); i += k;
        } else { seq[ns] = (uint8_t)v; xb[ns++] = 0; i++; }
    }
    uint32_t cf[19] = {0};
    for (int i = 0; i < ns; i++) cf[seq[i]]++;
    uint8_t cl[19]; uint16_t cc[19];
    huff_lengths(cf, 19, 7, cl);
    make_codes(cl, 19, cc);
    static const uint8_t ORD[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
    int ncl = 19; while (ncl > 4 && !cl[ORD[ncl - 1]]) ncl--;
    uint64_t hdr = 14 + 3 * (uint64_t)ncl;
    for (int i = 0; i < ns; i++) hdr += cl[seq[i]] + (seq[i] == 16 ? 2 : seq[i] == 17 ? 3 : seq[i] == 18 ? 7 : 0);
    make_codes(dyn.ll, 288, dyn.lc); make_codes(dyn.dl, 30, dyn.dc);
    uint64_t dbits = 3 + hdr + extra, fbits = 3 + extra;
    for (int i = 0; i < 286; i++) { dbits += (uint64_t)lf[i] * dyn.ll[i]; fbits += (uint64_t)lf[i] * fix.ll[i]; }
    for (int i = 0; i < 30; i++) { dbits += (uint64_t)df[i] * dyn.dl[i]; fbits += (uint64_t)df[i] * 5; }
    uint64_t sbits = (uint64_t)((rawn + 65534) / 65535 + (rawn == 0)) * 40 + rawn * 8 + 8;
    if (sbits <= dbits && sbits <= fbits) {
        size_t off = 0;
        do {
            size_t n = rawn - off < 65535 ? rawn - off : 65535;
            bw_put(w, (last && off + n >= rawn) ? 1 : 0, 1); bw_put(w, 0, 2); bw_align(w);
            bw_put(w, (uint32_t)n, 16); bw_put(w, ~(uint32_t)n & 0xffff, 16);
            for (size_t i = 0; i < n; i++) bw_byte(w, raw[off + i]);
            off += n;
        } while (off < rawn);
    } else if (fbits <= dbits) {
        bw_put(w, last ? 1 : 0, 1); bw_put(w, 1, 2);
        emit_tokens(w, tok, nt, &fix);
    } else {
        bw_put(w, last ? 1 : 0, 1); bw_put(w, 2, 2);
        bw_put(w, (uint32_t)(nlen - 257), 5); bw_put(w, (uint32_t)(ndist - 1), 5); bw_put(w, (uint32_t)(ncl - 4), 4);
        for (int i = 0; i < ncl; i++) bw_put(w, cl[ORD[i]], 3);
        for (int i = 0; i < ns; i++) {
            bw_put(w, cc[seq[i]], cl[seq[i]]);
            if (seq[i] == 16) bw_put(w, xb[i], 2);
            else if (seq[i] == 17) bw_put(w, xb[i], 3);
            else if (seq[i] == 18) bw_put(w, xb[i], 7);
        }
        emit_tokens(w, tok, nt, &dyn);
    }
}

#define LZ_WIN 32768
#define LZ_HASH 15
#define LZ_CHAIN 96
#define LZ_BLOCK_TOKENS 32768

static uint32_t lz_hash(const uint8_t *p) { return ((uint32_t)p[0] * 506832829u ^ (uint32_t)p[1] * 2654435761u ^ (uint32_t)p[2] * 40503u) * 2246822519u >> (32 - LZ_HASH); }

typedef struct { const uint8_t *d; size_t n; int32_t *head; int32_t *prev; } LZ;

static void lz_insert(LZ *z, size_t i) {
    if (i + 3 > z->n) return;
    uint32_t h = lz_hash(z->d + i);
    z->prev[i & (LZ_WIN - 1)] = z->head[h];
    z->head[h] = (int32_t)(i + 1);
}

static int lz_find(const LZ *z, size_t i, int *dist) {
    if (i + 3 > z->n) return 0;
    size_t maxl = z->n - i < 258 ? z->n - i : 258;
    int best = 0, chain = LZ_CHAIN;
    int32_t c = z->head[lz_hash(z->d + i)];
    while (c > 0 && chain--) {
        size_t p = (size_t)c - 1;
        if (i - p > LZ_WIN) break;
        if (z->d[p + best] == z->d[i + best] || best == 0) {
            size_t l = 0;
            while (l < maxl && z->d[p + l] == z->d[i + l]) l++;
            if ((int)l > best) { best = (int)l; *dist = (int)(i - p); if (l >= maxl) break; }
        }
        int32_t nx = z->prev[p & (LZ_WIN - 1)];
        if (nx <= 0 || (size_t)nx - 1 >= p) break;
        c = nx;
    }
    return best >= 3 ? best : 0;
}

// zlib stream (header, deflate, adler32) in a malloc'd buffer; NULL on out of memory.
static uint8_t *zlib_deflate(const uint8_t *in, size_t n, size_t *outn) {
    BW w = {0};
    LZ z = { in, n, malloc(sizeof(int32_t) << LZ_HASH), malloc(sizeof(int32_t) * LZ_WIN) };
    uint32_t *tok = malloc(sizeof(uint32_t) * LZ_BLOCK_TOKENS);
    if (!z.head || !z.prev || !tok) { free(z.head); free(z.prev); free(tok); return NULL; }
    memset(z.head, 0, sizeof(int32_t) << LZ_HASH);
    bw_byte(&w, 0x78); bw_byte(&w, 0x9c);
    int nt = 0;
    size_t i = 0, bstart = 0;
    while (i < n) {
        int dist = 0, len = lz_find(&z, i, &dist);
        if (len && len < 32 && i + 1 < n) {   // lazy: is the next position clearly better?
            lz_insert(&z, i);
            int d2 = 0, l2 = lz_find(&z, i + 1, &d2);
            if (l2 > len + 1) { tok[nt++] = in[i]; i++; len = 0; }
            else { for (size_t k = i + 1; k < i + (size_t)len; k++) lz_insert(&z, k); tok[nt++] = TOK_MATCH(len, dist); i += (size_t)len; }
        } else if (len) {
            for (size_t k = i; k < i + (size_t)len; k++) lz_insert(&z, k);
            tok[nt++] = TOK_MATCH(len, dist); i += (size_t)len;
        } else { lz_insert(&z, i); tok[nt++] = in[i]; i++; }
        if (nt >= LZ_BLOCK_TOKENS - 1 && i < n) { emit_block(&w, tok, nt, in + bstart, i - bstart, 0); nt = 0; bstart = i; }
    }
    emit_block(&w, tok, nt, in + bstart, i - bstart, 1);
    bw_align(&w);
    uint32_t ad = adler32(in, n);
    for (int s = 24; s >= 0; s -= 8) bw_byte(&w, (uint8_t)(ad >> s));
    free(z.head); free(z.prev); free(tok);
    if (w.oom) { free(w.p); return NULL; }
    *outn = w.n;
    return w.p;
}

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

static int paeth_pred(int a, int b, int c) {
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
            case 4: row[i] += paeth_pred(a, b, c); break;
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
