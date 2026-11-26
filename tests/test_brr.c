// BRR codec and WAV files (no game data).
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/brr.h"
#include "res/wav.h"

static unsigned g_rs = 777;
static int rnd(void) { g_rs = g_rs * 1103515245u + 12345u; return (int)(g_rs >> 16) & 0x7FFF; }

static void put(uint8_t *b, int v, int off) { b[off] = (uint8_t)v; b[off + 1] = (uint8_t)(v >> 8); }

static double rms_err(const int16_t *a, const int16_t *b, size_t n) {
    double e = 0;
    for (size_t i = 0; i < n; i++) e += ((double)a[i] - b[i]) * ((double)a[i] - b[i]);
    return sqrt(e / (double)n);
}

int main(void) {
    char err[300];
    size_t n, used;
    int loop;

    // Known blocks. Nibbles 1,2,... in a block with shift 4: output = nibble << 4 (DSP 16-bit scale).
    uint8_t blk[9] = { 0x41, 0x12, 0x34, 0x56, 0x78, 0x9A, 0xBC, 0xDE, 0xF0 };   // shift 4 filter 0 end
    int16_t *p = brr_decode(blk, 9, &n, &loop, &used, err, sizeof err);
    CHECK(p && n == 16 && used == 9 && loop == 0);
    if (p) {
        CHECK(p[0] == 16 && p[1] == 32 && p[7] == -128 && p[8] == -112 && p[14] == -16 && p[15] == 0);
        free(p);
    }
    // filter 1: block 0 (shift 4, last sample 7 << 4 = 112), block 1 (shift 0, filter 1, end, all nibbles 0)
    uint8_t two[18];
    memset(two, 0, sizeof two);
    two[0] = 0x40; two[8] = 0x07;
    two[9] = 0x05;
    p = brr_decode(two, 17, &n, &loop, &used, err, sizeof err);
    CHECK(p == NULL);                                // second block cut short
    p = brr_decode(two, 18, &n, &loop, &used, err, sizeof err);
    CHECK(p && n == 32 && used == 18);
    if (p) {
        CHECK(p[15] == 112);
        // block 1: shift 0, filter 1, all nibbles 0: out = p1/2 - (p1... ) (112>>1)=56 plus (-112)>>5 = -4 => 52 -> *2 = 104
        CHECK(p[16] == 104);
        free(p);
    }
    // filter 2 and 3 against a direct evaluation of the DSP formulas
    for (int f = 2; f <= 3; f++) {
        uint8_t b[27] = { 0x70, 0x70, 0, 0, 0, 0, 0, 0, 0, 0x08 | (uint8_t)(f << 2) | 1 };
        b[1] = 0x70;                                 // block 0: shift 7, nibbles 7 0 ...; last sample 0
        b[8] = 0x07;                                 // last nibble 7
        b[0] = 0x70;
        b[9] = (uint8_t)(0x00 | f << 2 | 1);
        // expected sample 16: p1 = out15, p2 = out14 (14 is 0)
        p = brr_decode(b, 18, &n, &loop, &used, err, sizeof err);
        CHECK(p && n == 32);
        if (p) {
            int p1 = p[15], p2 = p[14], q2 = p2 >> 1, s = 0;
            s += p1 - q2;
            if (f == 2) { s += q2 >> 4; s += (p1 * -3) >> 6; }
            else { s += (p1 * -13) >> 7; s += (q2 * 3) >> 4; }
            CHECK(p[16] == (int16_t)(s * 2));
            CHECK(p[15] == 896);                     // 7 << 7
            free(p);
        }
    }
    // loop and end flags, missing end
    uint8_t lb[18] = { 0x40, 0, 0, 0, 0, 0, 0, 0, 0, 0x43 };
    p = brr_decode(lb, 18, &n, &loop, &used, err, sizeof err);
    CHECK(p && loop == 1 && n == 32);
    free(p);
    p = brr_decode(lb, 17, &n, &loop, &used, err, sizeof err);
    CHECK(p == NULL && strstr(err, "no end block"));

    // Round trip: sine and noise.
    enum { N = 4000 };
    static int16_t src[N];
    for (int i = 0; i < N; i++) src[i] = (int16_t)(12000 * sin(i * 0.05) + 3000 * sin(i * 0.31));
    size_t blen;
    uint8_t *e = brr_encode(src, N, -1, &blen, err, sizeof err);
    CHECK(e && blen == (N + 15) / 16 * 9);
    if (e) {
        CHECK((e[0] >> 2 & 3) == 0);                 // first block filter 0
        CHECK((e[blen - 9] & 3) == 1);               // end, no loop
        for (size_t b = 0; b + 1 < blen / 9; b++) CHECK(!(e[b * 9] & 1));
        p = brr_decode(e, blen, &n, &loop, &used, err, sizeof err);
        CHECK(p && n == (N + 15) / 16 * 16 && loop == 0);
        if (p) { CHECK(rms_err(src, p, N) < 250.0); free(p); }
        free(e);
    }
    for (int i = 0; i < N; i++) src[i] = (int16_t)(rnd() - 16384);
    e = brr_encode(src, N, 64, &blen, err, sizeof err);
    CHECK(e != NULL);
    if (e) {
        CHECK((e[blen - 9] & 3) == 3);               // end + loop
        CHECK((e[4 * 9] >> 2 & 3) == 0);             // loop start block (sample 64) filter 0
        p = brr_decode(e, blen, &n, &loop, &used, err, sizeof err);
        CHECK(p && loop == 1);
        if (p) { CHECK(rms_err(src, p, N) < 2500.0); free(p); }
        free(e);
    }
    CHECK(brr_encode(src, N, 10, &blen, err, sizeof err) == NULL);        // not a multiple of 16
    CHECK(brr_encode(src, 32, 32, &blen, err, sizeof err) == NULL);       // beyond the end
    CHECK(brr_encode(src, 0, -1, &blen, err, sizeof err) == NULL);
    // silence encodes to silence
    int16_t zero[16] = { 0 };
    e = brr_encode(zero, 16, -1, &blen, err, sizeof err);
    CHECK(e && blen == 9);
    if (e) { p = brr_decode(e, blen, &n, NULL, NULL, err, sizeof err); CHECK(p && !memcmp(p, zero, sizeof zero)); free(p); free(e); }

    // WAV round trip
    char path[] = "test_brr_tmp.wav";
    CHECK(wav_write(path, src, 100, 32000, err, sizeof err) == 0);
    FILE *f = fopen(path, "rb");
    uint8_t buf[4096];
    size_t len = f ? fread(buf, 1, sizeof buf, f) : 0;
    if (f) fclose(f);
    remove(path);
    CHECK(len == 44 + 200);
    int16_t *w;
    int rate;
    CHECK(wav_read(buf, len, &w, &n, &rate, err, sizeof err) == 0 && n == 100 && rate == 32000);
    if (w) { CHECK(!memcmp(w, src, 200)); free(w); }

    // stereo 8-bit: hand-made file, 2 frames, rate 11025
    uint8_t st[44 + 4] = { 'R', 'I', 'F', 'F', 40, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0,
                           0x11, 0x2B, 0, 0, 0x22, 0x56, 0, 0, 2, 0, 8, 0, 'd', 'a', 't', 'a', 4, 0, 0, 0, 128, 128, 255, 1 };
    CHECK(wav_read(st, sizeof st, &w, &n, &rate, err, sizeof err) == 0 && n == 2 && rate == 11025);
    if (w) { CHECK(w[0] == 0 && w[1] == ((255 - 128) * 256 + (1 - 128) * 256) / 2); free(w); }

    // malformed files
    memcpy(buf + 0, "RIFX", 4);
    CHECK(wav_read(buf, len, &w, &n, &rate, err, sizeof err) != 0 && strstr(err, "RIFF"));
    CHECK(wav_read(buf, 5, &w, &n, &rate, err, sizeof err) != 0);
    memcpy(buf, "RIFF", 4);
    uint8_t m[256];
    memcpy(m, buf, len);
    memcpy(m + 36, "junk", 4);                            // data chunk renamed: no data chunk
    CHECK(wav_read(m, len, &w, &n, &rate, err, sizeof err) != 0 && strstr(err, "no data"));
    memcpy(m, buf, 44);
    CHECK(wav_read(m, 44, &w, &n, &rate, err, sizeof err) != 0);   // header only: empty data chunk
    memcpy(m, buf, 36);
    CHECK(wav_read(m, 36, &w, &n, &rate, err, sizeof err) != 0 && strstr(err, "no data") );
    memcpy(m, buf, 244);
    memcpy(m + 12, "LIST", 4);
    CHECK(wav_read(m, 244, &w, &n, &rate, err, sizeof err) != 0 && strstr(err, "no fmt"));
    memcpy(m, buf, 44); put(m + 20, 3, 0);                // float
    CHECK(wav_read(m, 44 + 4, &w, &n, &rate, err, sizeof err) != 0 && strstr(err, "unsupported format"));
    memcpy(m, buf, 44); put(m + 34, 24, 0);
    CHECK(wav_read(m, 44 + 4, &w, &n, &rate, err, sizeof err) != 0 && strstr(err, "bit depth"));
    memcpy(m, buf, 44); put(m + 22, 6, 0);
    CHECK(wav_read(m, 44 + 4, &w, &n, &rate, err, sizeof err) != 0 && strstr(err, "channel"));
    memcpy(buf, "RIFF", 4);
    CHECK(wav_read(buf, 100, &w, &n, &rate, err, sizeof err) != 0 && strstr(err, "truncated"));   // data chunk cut short
    memcpy(m, buf, 244); put(m + 16, 100, 0);              // fmt chunk larger than the file allows
    CHECK(wav_read(m, 40, &w, &n, &rate, err, sizeof err) != 0 && strstr(err, "truncated"));

    return g_failures != 0;
}
