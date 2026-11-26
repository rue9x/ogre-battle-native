#include "res/lz.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MIN_LEN 3
#define MAX_LEN 34
#define MAX_DIST 0x800

uint8_t *lz_decompress(const uint8_t *src, size_t avail, size_t *out_len, size_t *used, char *err,
                       size_t errlen) {
    if (avail < 4) { snprintf(err, errlen, "lz: block header truncated"); return NULL; }
    size_t size = src[0] | src[1] << 8, csize = src[2] | src[3] << 8;
    uint8_t *out = malloc(size + 1);
    if (!out) { snprintf(err, errlen, "out of memory"); return NULL; }
    size_t p = 4, n = 0;
    if (csize == 0) {
        if (avail - 4 < size) { snprintf(err, errlen, "lz: raw block truncated"); free(out); return NULL; }
        memcpy(out, src + 4, size);
        p += size;
        n = size;
    } else {
        unsigned flags = 0;
        int nbits = 0;
        while (n < size) {
            if (nbits == 0) {
                if (p >= avail) goto trunc;
                flags = src[p++];
                nbits = 8;
            }
            int lit = flags & 1;
            flags >>= 1;
            nbits--;
            if (lit) {
                if (p >= avail) goto trunc;
                out[n++] = src[p++];
            } else {
                if (avail - p < 2) goto trunc;
                unsigned b1 = src[p], b2 = src[p + 1];
                p += 2;
                size_t len = (b1 >> 3) + MIN_LEN, dist = MAX_DIST - ((b1 & 7) << 8 | b2);
                if (dist > n) {
                    snprintf(err, errlen, "lz: reference before the start of the output (at %zu)", n);
                    free(out);
                    return NULL;
                }
                if (len > size - n) {
                    snprintf(err, errlen, "lz: reference runs past the block size (at %zu)", n);
                    free(out);
                    return NULL;
                }
                for (size_t i = 0; i < len; i++, n++) out[n] = out[n - dist];
            }
        }
    }
    *out_len = n;
    if (used) *used = p;
    return out;
trunc:
    snprintf(err, errlen, "lz: compressed data truncated");
    free(out);
    return NULL;
}

// Longest match for data[pos..] in the previous 0x800 bytes (at most max bytes); returns the length
// (0 if shorter than MIN_LEN) and its distance in *dist.
static size_t find_match(const uint8_t *data, size_t pos, size_t max, size_t *dist) {
    size_t best = 0, lo = pos > MAX_DIST ? pos - MAX_DIST : 0;
    for (size_t s = pos; s-- > lo;) {
        size_t l = 0;
        while (l < max && data[s + l] == data[pos + l]) l++;
        if (l > best) { best = l; *dist = pos - s; if (l == max) break; }
    }
    return best >= MIN_LEN ? best : 0;
}

uint8_t *lz_compress(const uint8_t *data, size_t len, size_t *out_len) {
    if (len == 0 || len > LZ_MAX_SIZE) return NULL; // the game's decoder cannot end an empty block
    // Worst case: all literals = len + len / 8 + 1 flag bytes.
    size_t cap = 4 + len + len / 8 + 2;
    uint8_t *out = malloc(cap + len + 4);
    if (!out) return NULL;
    size_t p = 4, pos = 0, flagpos = 0;
    int nbits = 0;
    while (pos < len) {
        if (nbits == 0) { flagpos = p++; out[flagpos] = 0; nbits = 8; }
        size_t max = len - pos < MAX_LEN ? len - pos : MAX_LEN, dist = 0;
        size_t l = find_match(data, pos, max, &dist);
        int bit = 8 - nbits;
        if (l) {
            unsigned off = (unsigned)(MAX_DIST - dist);
            out[p++] = (uint8_t)((l - MIN_LEN) << 3 | off >> 8);
            out[p++] = (uint8_t)off;
            pos += l;
        } else {
            out[flagpos] |= (uint8_t)(1 << bit);
            out[p++] = data[pos++];
        }
        nbits--;
    }
    size_t csize = p - 4;
    if (len == 0 || csize >= len) {   // stored raw (csize 0) when compression does not pay
        if (len) memcpy(out + 4, data, len);
        p = 4 + len;
        csize = 0;
    }
    out[0] = (uint8_t)len; out[1] = (uint8_t)(len >> 8);
    out[2] = (uint8_t)csize; out[3] = (uint8_t)(csize >> 8);
    *out_len = p;
    return out;
}
