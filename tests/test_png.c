#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "res/crc32.h"
#include "res/png.h"
#include "png_data.h"

#define ERR char err[160] = ""
static int pixfn(int x, int y, int m) { return (x * 3 + y * 5 + ((x * y) >> 4) + (x >> 2) * (y & 1)) % m; }

static void check_indexed(const uint8_t *png, size_t n, int w, int h, int depth, const char *what) {
    ERR; uint8_t *idx = NULL; int rw = 0, rh = 0, nc = 0; uint32_t pal[256];
    int rc = png_read_indexed(png, n, &idx, &rw, &rh, pal, &nc, err, sizeof err);
    if (rc) printf("%s: %s\n", what, err);
    CHECK(rc == 0 && rw == w && rh == h && nc == (1 << depth));
    if (rc) return;
    int bad = 0;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) bad += idx[y * w + x] != pixfn(x, y, 1 << depth);
    CHECK(bad == 0);
    free(idx);
}

// Hand-assembled PNG with arbitrary IDAT payload.
static size_t make_png(uint8_t *out, uint32_t w, uint32_t h, int depth, int ct, int interlace,
                       const uint8_t *idat, size_t n) {
    uint8_t *p = out;
    memcpy(p, "\x89PNG\r\n\x1a\n", 8); p += 8;
    uint8_t ih[13] = { w >> 24, w >> 16, w >> 8, w, h >> 24, h >> 16, h >> 8, h, depth, ct, 0, 0, interlace };
    struct { const char *t; const uint8_t *d; size_t n; } ch[3] = { {"IHDR", ih, 13}, {"IDAT", idat, n}, {"IEND", 0, 0} };
    for (int i = 0; i < 3; i++) {
        size_t l = ch[i].n;
        p[0] = l >> 24; p[1] = l >> 16; p[2] = l >> 8; p[3] = l; memcpy(p + 4, ch[i].t, 4);
        if (l) memcpy(p + 8, ch[i].d, l);
        uint32_t c = crc32_buf(p + 4, l + 4);
        p[8 + l] = c >> 24; p[9 + l] = c >> 16; p[10 + l] = c >> 8; p[11 + l] = c;
        p += 12 + l;
    }
    return (size_t)(p - out);
}

// Tiny LSB-first bit writer for hand-built deflate streams.
typedef struct { uint8_t b[64]; int n; uint32_t acc; int cnt; } BW;
static void bits(BW *w, uint32_t v, int n) { for (int i = 0; i < n; i++) { w->acc |= ((v >> i) & 1u) << w->cnt; if (++w->cnt == 8) { w->b[w->n++] = w->acc; w->acc = 0; w->cnt = 0; } } }
static void code(BW *w, uint32_t c, int n) { for (int i = n - 1; i >= 0; i--) bits(w, (c >> i) & 1, 1); }
static size_t bw_zlib(BW *w, uint8_t *z) { if (w->cnt) { w->b[w->n++] = w->acc; w->acc = 0; w->cnt = 0; } z[0] = 0x78; z[1] = 1; memcpy(z + 2, w->b, w->n); return w->n + 2; }

static int expect_fail(const uint8_t *png, size_t n, const char *needle) {
    ERR; uint8_t *idx = NULL; int w, h, nc; uint32_t pal[256];
    int rc = png_read_indexed(png, n, &idx, &w, &h, pal, &nc, err, sizeof err);
    if (rc == 0) { free(idx); printf("expected failure containing '%s'\n", needle); return 0; }
    if (needle && !strstr(err, needle)) { printf("error '%s' lacks '%s'\n", err, needle); return 0; }
    return 1;
}

int main(void) {
    // --- write -> read round trip, including 256-colour palette
    {
        enum { W = 37, H = 29 };
        uint8_t px[W * H]; uint32_t pal[256];
        for (int i = 0; i < W * H; i++) px[i] = (uint8_t)(i * 7);
        for (int i = 0; i < 256; i++) pal[i] = (uint32_t)i << 16 | (uint32_t)(255 - i) << 8 | (i ^ 0x5a);
        ERR; uint8_t *png; size_t n;
        CHECK(png_encode_indexed(&png, &n, px, W, H, pal, 256, err, sizeof err) == 0);
        uint8_t *idx; int w, h, nc; uint32_t rp[256];
        CHECK(png_read_indexed(png, n, &idx, &w, &h, rp, &nc, err, sizeof err) == 0);
        CHECK(w == W && h == H && nc == 256 && memcmp(rp, pal, sizeof pal) == 0 && memcmp(idx, px, sizeof px) == 0);
        free(idx);
        // via file
        const char *path = "test_png_tmp.png";
        CHECK(png_write_indexed(path, px, W, H, pal, 256, err, sizeof err) == 0);
        FILE *f = fopen(path, "rb"); CHECK(f != NULL);
        if (f) { uint8_t *buf = malloc(n); size_t k = fread(buf, 1, n, f); CHECK(k == n && memcmp(buf, png, n) == 0); free(buf); fclose(f); remove(path); }
        free(png);
        // small palette, index out of range, bad args
        CHECK(png_encode_indexed(&png, &n, px, W, H, pal, 16, err, sizeof err) != 0 && strstr(err, "index"));
        CHECK(png_encode_indexed(&png, &n, px, 0, H, pal, 16, err, sizeof err) != 0);
        CHECK(png_encode_indexed(&png, &n, px, W, H, pal, 0, err, sizeof err) != 0);
        CHECK(png_encode_indexed(&png, &n, px, W, H, pal, 257, err, sizeof err) != 0);
        // image bigger than one stored block (>65535 bytes raw)
        static uint8_t big[300 * 300]; for (size_t i = 0; i < sizeof big; i++) big[i] = (uint8_t)(i * i >> 3) & 15;
        CHECK(png_encode_indexed(&png, &n, big, 300, 300, pal, 16, err, sizeof err) == 0);
        CHECK(png_read_indexed(png, n, &idx, &w, &h, rp, &nc, err, sizeof err) == 0 && memcmp(idx, big, sizeof big) == 0);
        free(idx); free(png);
    }
    // --- vectors made with Python zlib: stored (0), dynamic (1, 9; level 9 split over 3 IDATs), fixed (small depths)
    check_indexed(png_idx8_l0, sizeof png_idx8_l0, 64, 40, 4, "stored");
    check_indexed(png_idx8_l1, sizeof png_idx8_l1, 64, 40, 4, "level1");
    check_indexed(png_idx8_l9, sizeof png_idx8_l9, 64, 40, 4, "level9 multi-IDAT");
    check_indexed(png_idx4, sizeof png_idx4, 21, 9, 4, "4-bit");
    check_indexed(png_idx1, sizeof png_idx1, 13, 5, 1, "1-bit");
    check_indexed(png_idx2, sizeof png_idx2, 7, 6, 2, "2-bit");
    {   // small 8x4 image with a 4-entry palette: pix mod 4
        ERR; uint8_t *idx; int w, h, nc; uint32_t pal[256];
        CHECK(png_read_indexed(png_idx8_small, sizeof png_idx8_small, &idx, &w, &h, pal, &nc, err, sizeof err) == 0 && w == 8 && h == 4 && nc == 4);
        int bad = 0; for (int y = 0; y < 4; y++) for (int x = 0; x < 8; x++) bad += idx[y * 8 + x] != pixfn(x, y, 4);
        CHECK(bad == 0); free(idx);
    }
    // --- RGB / RGBA reading and palette mapping
    {
        static const uint32_t pal[4] = { 0xff0000, 0x00ff00, 0x0000ff, 0xffffff };
        ERR; uint8_t *rgba; int w, h; uint8_t out[32];
        CHECK(png_read_rgb(png_rgb, sizeof png_rgb, &rgba, &w, &h, err, sizeof err) == 0 && w == 8 && h == 4);
        CHECK(png_map_to_palette(rgba, w, h, pal, 4, out, err, sizeof err) == 0);
        int bad = 0; for (int y = 0; y < 4; y++) for (int x = 0; x < 8; x++) bad += out[y * 8 + x] != pixfn(x, y, 4);
        CHECK(bad == 0); free(rgba);
        CHECK(png_read_rgb(png_rgba, sizeof png_rgba, &rgba, &w, &h, err, sizeof err) == 0);
        CHECK(png_map_to_palette(rgba, w, h, pal, 4, out, err, sizeof err) == 0);
        CHECK(out[2 * 8 + 3] == 0);   // transparent pixel -> index 0
        bad = 0; for (int y = 0; y < 4; y++) for (int x = 0; x < 8; x++) if (x != 3 || y != 2) bad += out[y * 8 + x] != pixfn(x, y, 4);
        CHECK(bad == 0);
        rgba[3 * 4 + 3] = 128;   // partial alpha
        CHECK(png_map_to_palette(rgba, w, h, pal, 4, out, err, sizeof err) != 0 && strstr(err, "(3,0)"));
        free(rgba);
        CHECK(png_read_rgb(png_rgb_bad, sizeof png_rgb_bad, &rgba, &w, &h, err, sizeof err) == 0);
        CHECK(png_map_to_palette(rgba, w, h, pal, 4, out, err, sizeof err) != 0 && strstr(err, "(5,2)") && strstr(err, "010203"));
        free(rgba);
        // indexed reader refuses RGB; RGB reader accepts indexed
        CHECK(expect_fail(png_rgb, sizeof png_rgb, "not indexed"));
        CHECK(png_read_rgb(png_idx4, sizeof png_idx4, &rgba, &w, &h, err, sizeof err) == 0 && w == 21 && rgba[3] == 255);
        free(rgba);
    }
    // --- corruption: every single-byte flip must fail or decode, never crash (CRC makes nearly all fail)
    {
        size_t n = sizeof png_idx8_l1; uint8_t *c = malloc(n); int fails = 0;
        for (size_t i = 0; i < n; i++) {
            memcpy(c, png_idx8_l1, n); c[i] ^= 0x40;
            ERR; uint8_t *idx; int w, h, nc; uint32_t pal[256];
            if (png_read_indexed(c, n, &idx, &w, &h, pal, &nc, err, sizeof err)) fails++; else free(idx);
        }
        CHECK(fails > (int)n - 8);
        // truncation at every length
        int tf = 0;
        for (size_t k = 0; k < n; k++) {
            ERR; uint8_t *idx; int w, h, nc; uint32_t pal[256];
            if (png_read_indexed(png_idx8_l1, k, &idx, &w, &h, pal, &nc, err, sizeof err)) tf++; else free(idx);
        }
        CHECK(tf == (int)n);
        // targeted: bad CRC in IDAT
        memcpy(c, png_idx8_l1, n); c[n - 12 - 5] ^= 1;   // last data byte before IEND's chunk (inside IDAT CRC/data)
        CHECK(expect_fail(c, n, "CRC"));
        free(c);
        CHECK(expect_fail(png_idx8_l1, 8, NULL));
        CHECK(expect_fail((const uint8_t *)"not a png at all", 16, "not a PNG"));
    }
    // --- bad deflate streams, headers and sizes
    {
        uint8_t z[80], pngb[256]; BW w;
        uint8_t zero[1] = {0};
        size_t zn, n;
        // invalid block type 3
        memset(&w, 0, sizeof w); bits(&w, 1, 1); bits(&w, 3, 2); zn = bw_zlib(&w, z);
        n = make_png(pngb, 1, 1, 8, 2, 0, z, zn); CHECK(expect_fail(pngb, n, "block type"));
        // over-subscribed code-length code (all 19 lengths = 1)
        memset(&w, 0, sizeof w); bits(&w, 1, 1); bits(&w, 2, 2); bits(&w, 0, 5); bits(&w, 0, 5); bits(&w, 15, 4);
        for (int i = 0; i < 19; i++) bits(&w, 1, 3);
        zn = bw_zlib(&w, z); n = make_png(pngb, 1, 1, 8, 2, 0, z, zn); CHECK(expect_fail(pngb, n, "Huffman"));
        // too many literal codes (HLIT=31 -> 288)
        memset(&w, 0, sizeof w); bits(&w, 1, 1); bits(&w, 2, 2); bits(&w, 31, 5); bits(&w, 0, 5); bits(&w, 0, 4);
        zn = bw_zlib(&w, z); n = make_png(pngb, 1, 1, 8, 2, 0, z, zn); CHECK(expect_fail(pngb, n, "Huffman"));
        // stored block, LEN/NLEN mismatch
        { uint8_t s[] = {0x78, 1, 1, 1, 0, 0, 0, 0}; n = make_png(pngb, 1, 1, 8, 2, 0, s, sizeof s); CHECK(expect_fail(pngb, n, "stored")); }
        // fixed block: match with distance beyond output
        memset(&w, 0, sizeof w); bits(&w, 1, 1); bits(&w, 1, 2); code(&w, 1, 7) /* sym 257 */; code(&w, 0, 5);
        zn = bw_zlib(&w, z); n = make_png(pngb, 1, 1, 8, 2, 0, z, zn); CHECK(expect_fail(pngb, n, "too far"));
        // valid fixed stream (2 literals 0,0 = a 1x1 image: filter 0, pixel 0) but bad adler
        memset(&w, 0, sizeof w); bits(&w, 1, 1); bits(&w, 1, 2); code(&w, 0x30, 8); code(&w, 0x30, 8); code(&w, 0, 7);
        zn = bw_zlib(&w, z); z[zn++] = 0; z[zn++] = 0; z[zn++] = 0; z[zn++] = 0;   // adler of {0,0} is 0x00020001: zeros are wrong
        n = make_png(pngb, 1, 1, 8, 2, 0, z, zn); CHECK(expect_fail(pngb, n, "adler"));
        z[zn - 4] = 0; z[zn - 3] = 2; z[zn - 2] = 0; z[zn - 1] = 1;   // right adler, but no PLTE chunk
        n = make_png(pngb, 1, 1, 8, 3, 0, z, zn); CHECK(expect_fail(pngb, n, "PLTE"));
        // bad zlib header
        { uint8_t s[] = {0x79, 1, 3, 0, 0, 0, 0, 1}; n = make_png(pngb, 1, 1, 8, 2, 0, s, sizeof s); CHECK(expect_fail(pngb, n, "header")); }
        // huge / zero dimensions, interlace, grayscale, 16-bit, unknown type
        n = make_png(pngb, 100000, 100000, 8, 3, 0, zero, 1); CHECK(expect_fail(pngb, n, "out of range"));
        n = make_png(pngb, 0xffffffffu, 0xffffffffu, 8, 6, 0, zero, 1); CHECK(expect_fail(pngb, n, "out of range"));
        n = make_png(pngb, 4097, 1, 8, 3, 0, zero, 1); CHECK(expect_fail(pngb, n, "out of range"));
        n = make_png(pngb, 0, 5, 8, 3, 0, zero, 1); CHECK(expect_fail(pngb, n, "out of range"));
        n = make_png(pngb, 4096, 4096, 8, 3, 0, zero, 1); CHECK(expect_fail(pngb, n, NULL));   // legal size, bogus data
        n = make_png(pngb, 4, 4, 8, 3, 1, zero, 1); CHECK(expect_fail(pngb, n, "nterlace"));
        n = make_png(pngb, 4, 4, 8, 0, 0, zero, 1); CHECK(expect_fail(pngb, n, "grayscale"));
        n = make_png(pngb, 4, 4, 16, 2, 0, zero, 1); CHECK(expect_fail(pngb, n, "bit depth"));
        n = make_png(pngb, 4, 4, 8, 5, 0, zero, 1); CHECK(expect_fail(pngb, n, "colour type"));
    }
    // --- deflate encoder: round trips of random / repetitive / smooth images, many sizes
    {
        static const int dims[][2] = { {1,1},{2,1},{1,2},{3,5},{7,7},{16,16},{31,17},{64,64},{100,3},{255,256},{257,2},
                                       {300,300},{512,512},{1000,70},{1024,1024} };
        uint32_t seed = 12345;
        for (size_t di = 0; di < sizeof dims / sizeof dims[0]; di++) {
            int w = dims[di][0], h = dims[di][1];
            size_t np = (size_t)w * h;
            uint8_t *px = malloc(np); uint32_t *rgb = malloc(np * 4);
            uint32_t pal[256]; for (int i = 0; i < 256; i++) pal[i] = (uint32_t)i * 0x010203u & 0xffffff;
            for (int kind = 0; kind < 4; kind++) {
                for (size_t i = 0; i < np; i++) {
                    seed = seed * 1664525u + 1013904223u;
                    int x = (int)(i % w), y = (int)(i / w);
                    uint8_t v = kind == 0 ? (uint8_t)(seed >> 24) : kind == 1 ? 7 : kind == 2 ? (uint8_t)((x / 8 + y / 8) & 3) : (uint8_t)(((seed >> 24) & 3) + x / 16);
                    px[i] = v;
                    rgb[i] = kind == 0 ? (seed & 0xffffff) : kind == 1 ? 0x123456 : (uint32_t)(v * 40) << 16 | (uint32_t)(x + y) << 8 | (uint32_t)v;
                }
                // indexed, 256 colours
                { ERR; uint8_t *png; size_t n; uint8_t *r = NULL; int rw, rh, nc; uint32_t rp[256];
                  CHECK(png_encode_indexed(&png, &n, px, w, h, pal, 256, err, sizeof err) == 0);
                  CHECK(png_read_indexed(png, n, &r, &rw, &rh, rp, &nc, err, sizeof err) == 0);
                  CHECK(r && rw == w && rh == h && nc == 256 && !memcmp(r, px, np) && !memcmp(rp, pal, sizeof pal));
                  if (kind == 1 && np >= 4096) CHECK(n < 1100 + np / 100);   // highly repetitive data must shrink a lot
                  free(r); free(png); }
                // RGB via write_png
                { char path[] = "/tmp/ogre_test_png_XXXXXX"; int fd = mkstemp(path); CHECK(fd >= 0);
                  if (fd < 0) continue;
                  close(fd);
                  write_png(path, rgb, w, h);
                  FILE *f = fopen(path, "rb"); CHECK(f != NULL);
                  if (f) {
                      fseek(f, 0, SEEK_END); long fl = ftell(f); fseek(f, 0, SEEK_SET);
                      uint8_t *d = malloc((size_t)fl); CHECK(fread(d, 1, (size_t)fl, f) == (size_t)fl); fclose(f);
                      ERR; uint8_t *r = NULL; int rw, rh;
                      CHECK(png_read_rgb(d, (size_t)fl, &r, &rw, &rh, err, sizeof err) == 0);
                      int bad = !r || rw != w || rh != h;
                      for (size_t i = 0; !bad && i < np; i++)
                          bad = r[i*4] != (rgb[i] >> 16 & 255) || r[i*4+1] != (rgb[i] >> 8 & 255) || r[i*4+2] != (rgb[i] & 255) || r[i*4+3] != 255;
                      CHECK(!bad);
                      free(r); free(d);
                  }
                  remove(path); }
            }
            free(px); free(rgb);
        }
        // small palettes (2 and 16 colours) and a single-colour image with ncolors 1
        { uint8_t px[64 * 64]; uint32_t pal[16]; for (int i = 0; i < 16; i++) pal[i] = (uint32_t)i * 0x111111u;
          for (int nc = 1; nc <= 16; nc += (nc == 1 ? 1 : 14)) {
              for (int i = 0; i < 64 * 64; i++) px[i] = (uint8_t)(((i * 7) ^ (i >> 5)) % nc);
              ERR; uint8_t *png, *r = NULL; size_t n; int rw, rh, rnc; uint32_t rp[256];
              CHECK(png_encode_indexed(&png, &n, px, 64, 64, pal, nc, err, sizeof err) == 0);
              CHECK(png_read_indexed(png, n, &r, &rw, &rh, rp, &rnc, err, sizeof err) == 0);
              CHECK(r && rnc == nc && !memcmp(r, px, sizeof px));
              free(r); free(png);
          } }
    }
    return g_failures != 0;
}
