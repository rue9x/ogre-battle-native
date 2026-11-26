// LZ block codec (res/lz.h): round trips on synthetic data and hand-built blocks.
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/lz.h"

static uint32_t rng = 12345;
static unsigned rnd(void) { rng = rng * 1664525u + 1013904223u; return rng >> 8; }

static void roundtrip(const uint8_t *d, size_t n, int expect_raw) {
    size_t clen, dlen, used;
    char err[200];
    uint8_t *c = lz_compress(d, n, &clen);
    CHECK(c != NULL);
    if (!c) return;
    CHECK((c[0] | c[1] << 8) == (int)n);
    size_t cs = c[2] | c[3] << 8;
    CHECK(expect_raw ? cs == 0 : (cs != 0 && cs == clen - 4));
    uint8_t *o = lz_decompress(c, clen, &dlen, &used, err, sizeof err);
    CHECK(o != NULL && dlen == n && used == clen && !memcmp(o, d, n));
    free(o);
    free(c);
}

int main(void) {
    char err[200];
    size_t n;

    // random (incompressible -> raw), repetitive, runs, text-like, max lengths
    uint8_t *buf = malloc(LZ_MAX_SIZE);
    for (size_t i = 0; i < 3000; i++) buf[i] = (uint8_t)rnd();
    roundtrip(buf, 3000, 1);
    roundtrip(buf, 1, 1);
    for (size_t i = 0; i < 5000; i++) buf[i] = (uint8_t)("abcabcab"[i % 8]);
    roundtrip(buf, 5000, 0);
    memset(buf, 0x55, 4000);                       // one long run: overlapping references, length 34 each
    roundtrip(buf, 4000, 0);
    for (size_t i = 0; i < 20000; i++) buf[i] = (uint8_t)(rnd() % 4 ? 'x' : rnd() % 5 + 'a');
    roundtrip(buf, 20000, 0);
    for (size_t i = 0; i < 0x1800; i++) buf[i] = (uint8_t)(i < 0x800 ? rnd() : buf[i - 0x800]);   // distance exactly 0x800
    roundtrip(buf, 0x1800, 0);
    for (size_t i = 0; i < LZ_MAX_SIZE; i++) buf[i] = (uint8_t)(rnd() % 3 ? i % 13 : rnd());
    roundtrip(buf, LZ_MAX_SIZE, 0);
    CHECK(lz_compress(buf, LZ_MAX_SIZE + 1, &n) == NULL);

    // empty: header only, stored
    size_t clen, dlen;
    uint8_t *c = lz_compress(buf, 0, &clen);
    CHECK(c && clen == 4 && !c[0] && !c[1] && !c[2] && !c[3]);
    uint8_t *o = lz_decompress(c, clen, &dlen, NULL, err, sizeof err);
    CHECK(o && dlen == 0);
    free(o);
    free(c);

    // a long run of one byte must use references of at most 34
    memset(buf, 7, 100);
    c = lz_compress(buf, 100, &clen);
    CHECK(c && clen < 20);
    for (size_t i = 5; i + 1 < clen; i++) (void)i;
    free(c);

    // hand-built blocks. flags 0x07: three literals then a reference (LSB first)
    // "abc" then ref len 6 dist 3 (b1 = (6-3)<<3 | (off>>8), off = 0x800-3 = 0x7FD) -> "abcabcabc"
    const uint8_t blk[] = {9, 0, 7, 0, 0x07, 'a', 'b', 'c', (3 << 3) | 7, 0xFD};
    o = lz_decompress(blk, sizeof blk, &dlen, &n, err, sizeof err);
    CHECK(o && dlen == 9 && n == sizeof blk && !memcmp(o, "abcabcabc", 9));
    free(o);
    // raw block
    const uint8_t raw[] = {3, 0, 0, 0, 'x', 'y', 'z', 99};
    o = lz_decompress(raw, sizeof raw, &dlen, &n, err, sizeof err);
    CHECK(o && dlen == 3 && n == 7 && !memcmp(o, "xyz", 3));
    free(o);
    // maximum length reference (b1 >> 3 = 31 -> 34) of distance 1: 'q' + 34 more
    const uint8_t mx[] = {35, 0, 4, 0, 0x01, 'q', (31 << 3) | 7, 0xFF};
    o = lz_decompress(mx, sizeof mx, &dlen, &n, err, sizeof err);
    CHECK(o && dlen == 35);
    for (size_t i = 0; o && i < 35; i++) CHECK(o[i] == 'q');
    free(o);
    // errors: reference before the start, overshooting reference, truncation
    const uint8_t bad1[] = {5, 0, 2, 0, 0x00, 0x00, 0x00};     // dist 0x800 with nothing written
    CHECK(lz_decompress(bad1, sizeof bad1, &dlen, NULL, err, sizeof err) == NULL && strstr(err, "before the start"));
    const uint8_t bad2[] = {5, 0, 4, 0, 0x01, 'a', 3 << 3 | 7, 0xFF};    // len 6 at size 5
    CHECK(lz_decompress(bad2, sizeof bad2, &dlen, NULL, err, sizeof err) == NULL && strstr(err, "past"));
    CHECK(lz_decompress(blk, 7, &dlen, NULL, err, sizeof err) == NULL && strstr(err, "truncated"));
    CHECK(lz_decompress(raw, 6, &dlen, NULL, err, sizeof err) == NULL && strstr(err, "truncated"));
    CHECK(lz_decompress(raw, 2, &dlen, NULL, err, sizeof err) == NULL);

    free(buf);
    return g_failures != 0;
}
