#include "res/wav.h"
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

static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, v & 0xFFFF); put16(p + 2, v >> 16); }
static unsigned get16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t get32(const uint8_t *p) { return get16(p) | (uint32_t)get16(p + 2) << 16; }

int wav_write(const char *path, const int16_t *pcm, size_t n, int rate, char *err, size_t errlen) {
    if (n > 0x7FFFFFFFu / 2 - 64) { seterr(err, errlen, "too many samples"); return -1; }
    uint8_t *buf = malloc(44 + n * 2);
    if (!buf) { seterr(err, errlen, "out of memory"); return -1; }
    memcpy(buf, "RIFF", 4);
    put32(buf + 4, (uint32_t)(36 + n * 2));
    memcpy(buf + 8, "WAVEfmt ", 8);
    put32(buf + 16, 16);
    put16(buf + 20, 1);                  // PCM
    put16(buf + 22, 1);                  // mono
    put32(buf + 24, (uint32_t)rate);
    put32(buf + 28, (uint32_t)rate * 2);
    put16(buf + 32, 2);
    put16(buf + 34, 16);
    memcpy(buf + 36, "data", 4);
    put32(buf + 40, (uint32_t)(n * 2));
    for (size_t i = 0; i < n; i++) put16(buf + 44 + 2 * i, (uint16_t)pcm[i]);
    FILE *f = fopen(path, "wb");
    int ok = f && fwrite(buf, 1, 44 + n * 2, f) == 44 + n * 2;
    if (f && fclose(f) != 0) ok = 0;
    free(buf);
    if (!ok) { seterr(err, errlen, "cannot write %s", path); return -1; }
    return 0;
}

int wav_read(const uint8_t *d, size_t len, int16_t **pcm, size_t *n, int *rate, char *err, size_t errlen) {
    if (len < 12 || memcmp(d, "RIFF", 4) != 0 || memcmp(d + 8, "WAVE", 4) != 0) {
        seterr(err, errlen, "not a RIFF WAVE file");
        return -1;
    }
    int have_fmt = 0, ch = 0, bits = 0, hz = 0;
    size_t pos = 12;
    const uint8_t *data = NULL;
    size_t dlen = 0;
    while (pos + 8 <= len) {
        uint32_t sz = get32(d + pos + 4);
        const uint8_t *body = d + pos + 8;
        size_t avail = len - pos - 8;
        if (!memcmp(d + pos, "fmt ", 4)) {
            if (sz < 16 || sz > avail) { seterr(err, errlen, "truncated or short fmt chunk"); return -1; }
            unsigned tag = get16(body);
            if (tag == 0xFFFE && sz >= 26) tag = get16(body + 24);   // WAVE_FORMAT_EXTENSIBLE sub format
            ch = (int)get16(body + 2);
            hz = (int)get32(body + 4);
            bits = (int)get16(body + 14);
            if (tag != 1) { seterr(err, errlen, "unsupported format %u (only PCM)", tag); return -1; }
            if (bits != 8 && bits != 16) { seterr(err, errlen, "unsupported bit depth %d (need 8 or 16)", bits); return -1; }
            if (ch != 1 && ch != 2) { seterr(err, errlen, "unsupported channel count %d (need 1 or 2)", ch); return -1; }
            if (hz <= 0) { seterr(err, errlen, "bad sample rate"); return -1; }
            have_fmt = 1;
        } else if (!memcmp(d + pos, "data", 4)) {
            if (sz > avail) { seterr(err, errlen, "truncated data chunk (%u bytes declared, %zu present)", sz, avail); return -1; }
            data = body;
            dlen = sz;
            break;
        }
        if (sz > avail) { seterr(err, errlen, "truncated chunk '%.4s'", d + pos); return -1; }
        pos += 8 + (size_t)sz + (sz & 1);
    }
    if (!have_fmt) { seterr(err, errlen, "no fmt chunk"); return -1; }
    if (!data) { seterr(err, errlen, "no data chunk"); return -1; }
    size_t frame = (size_t)ch * (size_t)(bits / 8), cnt = dlen / frame;
    if (cnt == 0) { seterr(err, errlen, "no samples"); return -1; }
    int16_t *out = malloc(cnt * sizeof *out);
    if (!out) { seterr(err, errlen, "out of memory"); return -1; }
    for (size_t i = 0; i < cnt; i++) {
        int sum = 0;
        for (int c = 0; c < ch; c++) {
            const uint8_t *p = data + i * frame + (size_t)c * (size_t)(bits / 8);
            sum += bits == 16 ? (int16_t)get16(p) : ((int)p[0] - 128) * 256;
        }
        out[i] = (int16_t)(sum / ch);
    }
    *pcm = out;
    *n = cnt;
    *rate = hz;
    return 0;
}
