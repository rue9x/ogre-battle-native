#include "res/brr.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    if (!err || !errlen) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

static int clamp16(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }

// One sample, as the DSP decodes it. p1, p2 = the two previous output values.
static int brr_step(int nyb, int shift, int filter, int p1, int p2) {
    int s = (int)((int8_t)(nyb << 4)) >> 4;
    s = shift >= 13 ? (s < 0 ? -2048 : 0) : (s * (1 << shift)) >> 1;   // shifts 13+ collapse the nibble
    int q2 = p2 >> 1;
    if (filter >= 2) {
        s += p1;
        s -= q2;
        if (filter == 2) { s += q2 >> 4; s += (p1 * -3) >> 6; }
        else { s += (p1 * -13) >> 7; s += (q2 * 3) >> 4; }
    } else if (filter == 1) {
        s += p1 >> 1;
        s += (-p1) >> 5;
    }
    return (int16_t)(clamp16(s) * 2);
}

int16_t *brr_decode(const uint8_t *brr, size_t len, size_t *n, int *loop, size_t *used, char *err, size_t errlen) {
    size_t blocks = 0;
    for (;; blocks++) {
        if ((blocks + 1) * 9 > len) { seterr(err, errlen, "no end block within %zu bytes", len); return NULL; }
        if (brr[blocks * 9] & 1) { blocks++; break; }
    }
    int16_t *pcm = malloc(blocks * 16 * sizeof *pcm);
    if (!pcm) { seterr(err, errlen, "out of memory"); return NULL; }
    int p1 = 0, p2 = 0;
    for (size_t b = 0; b < blocks; b++) {
        const uint8_t *p = brr + b * 9;
        int shift = p[0] >> 4, filter = (p[0] >> 2) & 3;
        for (int i = 0; i < 16; i++) {
            int nyb = (i & 1) ? (p[1 + i / 2] & 15) : (p[1 + i / 2] >> 4);
            int s = brr_step(nyb, shift, filter, p1, p2);
            pcm[b * 16 + (size_t)i] = (int16_t)s;
            p2 = p1;
            p1 = s;
        }
    }
    *n = blocks * 16;
    if (loop) *loop = (brr[(blocks - 1) * 9] >> 1) & 1;
    if (used) *used = blocks * 9;
    return pcm;
}

uint8_t *brr_encode(const int16_t *pcm, size_t n, long loop_start, size_t *outlen, char *err, size_t errlen) {
    if (n == 0) { seterr(err, errlen, "no samples"); return NULL; }
    size_t blocks = (n + 15) / 16;
    if (loop_start >= 0 && ((loop_start & 15) || (size_t)loop_start >= blocks * 16)) {
        seterr(err, errlen, "loop start %ld must be a multiple of 16 below %zu", loop_start, blocks * 16);
        return NULL;
    }
    uint8_t *out = calloc(blocks, 9);
    if (!out) { seterr(err, errlen, "out of memory"); return NULL; }
    int p1 = 0, p2 = 0;
    for (size_t b = 0; b < blocks; b++) {
        int tgt[16];
        for (int i = 0; i < 16; i++) tgt[i] = b * 16 + (size_t)i < n ? pcm[b * 16 + (size_t)i] : 0;
        int force0 = b == 0 || (loop_start >= 0 && b * 16 == (size_t)loop_start);
        long best = -1;
        uint8_t bnib[16];
        int bshift = 0, bfilter = 0, bp1 = 0, bp2 = 0;
        for (int f = 0; f < (force0 ? 1 : 4); f++)
            for (int sh = 0; sh <= 12; sh++) {
                long err2 = 0;
                int q1 = p1, q2 = p2;
                uint8_t nib[16];
                for (int i = 0; i < 16; i++) {
                    int bn = 0, bv = 0;
                    long be = -1;
                    for (int c = 0; c < 16; c++) {
                        int v = brr_step(c, sh, f, q1, q2);
                        long d = (long)v - tgt[i];
                        if (d < 0) d = -d;
                        if (be < 0 || d < be) { be = d; bn = c; bv = v; }
                    }
                    err2 += be * be;
                    nib[i] = (uint8_t)bn;
                    q2 = q1;
                    q1 = bv;
                }
                if (best < 0 || err2 < best) {
                    best = err2; bshift = sh; bfilter = f; bp1 = q1; bp2 = q2;
                    memcpy(bnib, nib, sizeof nib);
                }
            }
        uint8_t *o = out + b * 9;
        o[0] = (uint8_t)(bshift << 4 | bfilter << 2);
        for (int i = 0; i < 8; i++) o[1 + i] = (uint8_t)(bnib[2 * i] << 4 | bnib[2 * i + 1]);
        p1 = bp1; p2 = bp2;
    }
    out[(blocks - 1) * 9] |= (uint8_t)(loop_start >= 0 ? 3 : 1);
    *outlen = blocks * 9;
    return out;
}
