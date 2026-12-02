#include "res/lzblock.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/lz.h"

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

static int master_offset(const uint8_t *img, size_t size, int i, size_t *off) {
    size_t q = LZB_MASTER_TABLE + 3 * (size_t)i;
    if (i < 0 || i >= LZB_MASTER_COUNT || q + 3 > size) return -1;
    *off = (size_t)(img[q + 2] & 0x7F) * 0x8000 + (img[q] | (img[q + 1] << 8 & 0x7F00));
    return 0;
}

static int audio_offset(const uint8_t *img, size_t size, int i, size_t *off) {
    if (i < 0 || i >= LZB_AUDIO_COUNT || LZB_AUDIO_BANKS + LZB_AUDIO_COUNT > size) return -1;
    unsigned word = img[LZB_AUDIO_TABLE + 2 * (size_t)i] | (unsigned)img[LZB_AUDIO_TABLE + 2 * (size_t)i + 1] << 8;
    if (word < 0x8000) return -1;
    *off = (size_t)(img[LZB_AUDIO_BANKS + i] & 0x7F) * 0x8000 + (word - 0x8000);
    return 0;
}

// Added blocks: image offset of each header (0 = none).
static size_t g_extra[LZB_EXTRA_MAX];
static int g_nextra;
void lzblock_extra_reset(void) { memset(g_extra, 0, sizeof g_extra); g_nextra = 0; }
int lzblock_extra_offset(int i, size_t *off) {
    if (i < 0 || i >= g_nextra) return -1;
    *off = g_extra[i];
    return 0;
}

const size_t LZB_BUST_PAL_SITES[LZB_BUST_PAL_SITE_COUNT] = { 0x2BB82, 0x2BE1C };
const size_t LZB_CREDITS_SITES[LZB_CREDITS_SITE_COUNT] = { 0x2C873 };

// Split site: word at w, bank byte at b.
static int split_offset(const uint8_t *img, size_t size, size_t w, size_t b, size_t *off) {
    if (w + 2 > size || b + 1 > size) return -1;
    unsigned word = img[w] | (unsigned)img[w + 1] << 8;
    if (word < 0x8000) return -1;
    *off = (size_t)(img[b] & 0x7F) * 0x8000 + (word - 0x8000);
    return 0;
}

// Every known list of code pointer sites; expansion_next must see their blocks.
static const struct { const size_t *sites; int n; } site_registry[] = {
    { LZB_BUST_PAL_SITES, LZB_BUST_PAL_SITE_COUNT },
    { LZB_CREDITS_SITES, LZB_CREDITS_SITE_COUNT },
};

static int site_ptr(const uint8_t *img, size_t size, size_t q, size_t *off) {
    if (q + 3 > size) return -1;
    *off = (size_t)(img[q + 2] & 0x7F) * 0x8000 + (img[q] | (img[q + 1] << 8 & 0x7F00));
    return 0;
}

// Block offset from the sites; all must agree.
static int sites_offset(const uint8_t *img, size_t size, const size_t *sites, int n, size_t *off) {
    if (!sites || n <= 0) return -1;
    size_t first = 0;
    for (int i = 0; i < n; i++) {
        size_t o;
        if (site_ptr(img, size, sites[i], &o) != 0) return -1;
        if (i == 0) first = o;
        else if (o != first) return -2;
    }
    *off = first;
    return 0;
}

int lzblock_offset(const uint8_t *img, size_t size, LzRef ref, size_t *off, char *err, size_t errlen) {
    size_t o;
    if (ref.master >= 0) {
        if (master_offset(img, size, ref.master, &o) != 0) {
            seterr(err, errlen, ref.master >= LZB_MASTER_COUNT ? "master entry %d does not exist"
                                                               : "image too small for the block table", ref.master);
            return -1;
        }
    } else if (ref.split_word) {
        if (split_offset(img, size, ref.split_word, ref.split_bank, &o) != 0) {
            seterr(err, errlen, "split code pointer at 0x%zX is outside the image or has a bad address", ref.split_word);
            return -1;
        }
    } else if (ref.sites) {
        int r = sites_offset(img, size, ref.sites, ref.nsites, &o);
        if (r != 0) {
            seterr(err, errlen, r == -2 ? "code pointers to the block at 0x%zX disagree" : "code pointer at 0x%zX is outside the image",
                   ref.nsites > 0 ? ref.sites[0] : (size_t)0);
            return -1;
        }
    } else if (ref.extra1) {
        if (lzblock_extra_offset(ref.extra1 - 1, &o) != 0) {
            seterr(err, errlen, "added block %d does not exist", ref.extra1 - 1);
            return -1;
        }
    } else if (ref.audio >= 0) {
        if (audio_offset(img, size, ref.audio, &o) != 0) {
            seterr(err, errlen, "audio upload entry %d does not exist or has a bad address", ref.audio);
            return -1;
        }
    } else {
        o = ref.offset;
    }
    if (o + 4 > size) {
        if (ref.master >= 0) seterr(err, errlen, "block %d: pointer outside the image", ref.master);
        else if (ref.audio >= 0) seterr(err, errlen, "audio upload entry %d: pointer outside the image", ref.audio);
        else if (ref.extra1) seterr(err, errlen, "added block %d: pointer outside the image", ref.extra1 - 1);
        else if (ref.sites) seterr(err, errlen, "block at 0x%zX is outside the image", o);
        else seterr(err, errlen, "block at 0x%zX is outside the image", o);
        return -1;
    }
    *off = o;
    return 0;
}

uint8_t *lzblock_load(const uint8_t *img, size_t size, LzRef ref, size_t *off, size_t *dlen, size_t *used,
                      char *err, size_t errlen) {
    size_t o, dl, u;
    if (lzblock_offset(img, size, ref, &o, err, errlen) != 0) return NULL;
    char e[200];
    uint8_t *d = lz_decompress(img + o, size - o, &dl, &u, e, sizeof e);
    if (!d) {
        if (ref.master >= 0) seterr(err, errlen, "block %d: %s", ref.master, e);
        else if (ref.audio >= 0) seterr(err, errlen, "audio upload entry %d: %s", ref.audio, e);
        else if (ref.extra1) seterr(err, errlen, "added block %d: %s", ref.extra1 - 1, e);
        else seterr(err, errlen, "block at 0x%zX: %s", o, e);
        return NULL;
    }
    if (off) *off = o;
    if (dlen) *dlen = dl;
    if (used) *used = u;
    return d;
}

// Length of the raw upload chain at off (blocks and the terminator), or 0 when it runs past the image.
static size_t chain_length(const uint8_t *img, size_t size, size_t off) {
    size_t p = off;
    for (;;) {
        if (p + 4 > size) return 0;
        size_t len = img[p] | (size_t)img[p + 1] << 8;
        p += 4;
        if (len == 0) return p - off;
        p += len;
    }
}

// Audio upload entries 4..24 are LZ blocks (songs); the others are raw chains.
static int audio_entry_is_chain(int i) { return i < 4 || i > 24; }

// End of the highest relocated block in the expansion area (or LZB_EXPANSION_START), over the master
// table and the audio upload table.
static size_t expansion_next(const uint8_t *img, size_t size) {
    size_t next = LZB_EXPANSION_START;
    for (int b = 0; b < LZB_MASTER_COUNT + LZB_AUDIO_COUNT; b++) {
        size_t off;
        int bad = b < LZB_MASTER_COUNT ? master_offset(img, size, b, &off) : audio_offset(img, size, b - LZB_MASTER_COUNT, &off);
        if (bad != 0 || off < LZB_EXPANSION_START || off + 4 > size) continue;
        size_t csize = img[off + 2] | img[off + 3] << 8, sz = img[off] | img[off + 1] << 8;
        size_t end = off + 4 + (csize ? csize : sz);
        if (b >= LZB_MASTER_COUNT && audio_entry_is_chain(b - LZB_MASTER_COUNT)) end = off + chain_length(img, size, off);
        if (end > next) next = end;
    }
    for (size_t r = 0; r < sizeof site_registry / sizeof *site_registry; r++) {
        size_t off;
        if (sites_offset(img, size, site_registry[r].sites, site_registry[r].n, &off) != 0) continue;
        if (off < LZB_EXPANSION_START || off + 4 > size) continue;
        size_t csize = img[off + 2] | img[off + 3] << 8, sz = img[off] | img[off + 1] << 8;
        size_t end = off + 4 + (csize ? csize : sz);
        if (end > next) next = end;
    }
    for (int i = 0; i < g_nextra; i++) {
        size_t o = g_extra[i];
        if (o < LZB_EXPANSION_START || o + 4 > size) continue;
        size_t csize = img[o + 2] | img[o + 3] << 8, sz = img[o] | img[o + 1] << 8;
        size_t end = o + 4 + (csize ? csize : sz);
        if (end > next) next = end;
    }
    size_t off;
    if (split_offset(img, size, LZB_TERRAIN_WORD, LZB_TERRAIN_BANK, &off) == 0 && off >= LZB_EXPANSION_START && off + 4 <= size) {
        size_t csize = img[off + 2] | img[off + 3] << 8, sz = img[off] | img[off + 1] << 8;
        size_t end = off + 4 + (csize ? csize : sz);
        if (end > next) next = end;
    }
    return next;
}

// Copy a compressed block to the next free spot of the expansion area (never across a 0x8000 boundary), growing the
// image to LZB_EXPANSION_END first. Sets *at. On error the image is unchanged.
static int expansion_place(uint8_t **img, size_t *size, const uint8_t *cb, size_t clen, const char *what, size_t *at_out,
                           char *err, size_t errlen) {
    if (clen > 0x8000) { seterr(err, errlen, "%s: does not fit a bank (%zu bytes)", what, clen); return -1; }
    size_t at = expansion_next(*img, *size);
    if ((at & 0x7FFF) + clen > 0x8000) at = (at | 0x7FFF) + 1;
    if (at + clen > LZB_EXPANSION_END) {
        seterr(err, errlen, "%s: expansion area is full (%zu bytes needed)", what, clen);
        return -1;
    }
    if (*size < LZB_EXPANSION_END) {
        uint8_t *g = realloc(*img, LZB_EXPANSION_END);
        if (!g) { seterr(err, errlen, "out of memory"); return -1; }
        // Fill the new area with what the original 12 Mbit image showed there through LoROM
        // mirroring (0x180000.. mirrors 0x100000..), so every address outside the relocated
        // blocks reads the same bytes as before (see rom_offset in src/core/snes.c).
        if (*size == 0x180000) memcpy(g + 0x180000, g + 0x100000, LZB_EXPANSION_END - 0x180000);
        else memset(g + *size, 0xFF, LZB_EXPANSION_END - *size);
        *img = g;
        *size = LZB_EXPANSION_END;
    }
    memcpy(*img + at, cb, clen);
    *at_out = at;
    return 0;
}

static int store(uint8_t **img, size_t *size, LzRef ref, const uint8_t *data, size_t len, int raw, const char *what,
                 char *err, size_t errlen) {
    size_t off, dlen, used;
    uint8_t *old = lzblock_load(*img, *size, ref, &off, &dlen, &used, err, errlen);
    if (!old) return -1;
    free(old);
    if (len == 0 || len > LZ_MAX_SIZE) {
        seterr(err, errlen, "%s: %zu bytes cannot be stored in a block", what, len);
        return -1;
    }
    for (int b = 0; b < LZB_MASTER_COUNT; b++) {   // an in-place write must not change another block
        size_t o2;
        if (b != ref.master && master_offset(*img, *size, b, &o2) == 0 && o2 == off) {
            seterr(err, errlen, "%s: shares its data with block %d", what, b);
            return -1;
        }
    }
    for (int b = 0; b < LZB_AUDIO_COUNT; b++) {
        size_t o2;
        if (b != ref.audio && audio_offset(*img, *size, b, &o2) == 0 && o2 == off) {
            seterr(err, errlen, "%s: shares its data with audio upload entry %d", what, b);
            return -1;
        }
    }
    size_t clen;
    uint8_t *cb;
    if (raw) {                                 // header with csize 0, then the bytes as they are
        clen = 4 + len;
        cb = malloc(clen);
        if (cb) {
            cb[0] = (uint8_t)len; cb[1] = (uint8_t)(len >> 8); cb[2] = cb[3] = 0;
            memcpy(cb + 4, data, len);
        }
    } else {
        cb = lz_compress(data, len, &clen);
    }
    if (!cb) { seterr(err, errlen, "out of memory"); return -1; }
    if (clen <= used) {
        memcpy(*img + off, cb, clen);          // in place
        free(cb);
        return 0;
    }
    int rc = -1;
    if (ref.master < 0 && ref.audio < 0 && !ref.sites && !ref.split_word && !ref.extra1) {
        seterr(err, errlen, "%s: block grew from %zu to %zu bytes and is referenced from code; it must stay in place",
               what, used, clen);
        goto done;
    }
    size_t at;
    if (expansion_place(img, size, cb, clen, what, &at, err, errlen) != 0) goto done;
    if (ref.master >= 0) {
        size_t q = LZB_MASTER_TABLE + 3 * (size_t)ref.master;
        (*img)[q] = (uint8_t)at;
        (*img)[q + 1] = (uint8_t)(0x80 | (at & 0x7FFF) >> 8);
        (*img)[q + 2] = (uint8_t)(((*img)[q + 2] & 0x80) | (at >> 15));
    } else if (ref.split_word) {
        (*img)[ref.split_word] = (uint8_t)at;
        (*img)[ref.split_word + 1] = (uint8_t)(0x80 | (at & 0x7FFF) >> 8);
        (*img)[ref.split_bank] = (uint8_t)(((*img)[ref.split_bank] & 0x80) | (at >> 15));
    } else if (ref.sites) {
        for (int i = 0; i < ref.nsites; i++) {
            size_t q = ref.sites[i];
            (*img)[q] = (uint8_t)at;
            (*img)[q + 1] = (uint8_t)(0x80 | (at & 0x7FFF) >> 8);
            (*img)[q + 2] = (uint8_t)(((*img)[q + 2] & 0x80) | (at >> 15));
        }
    } else if (ref.extra1) {
        g_extra[ref.extra1 - 1] = at;
    } else {
        size_t q = LZB_AUDIO_TABLE + 2 * (size_t)ref.audio, b = LZB_AUDIO_BANKS + (size_t)ref.audio;
        (*img)[q] = (uint8_t)at;
        (*img)[q + 1] = (uint8_t)(0x80 | (at & 0x7FFF) >> 8);
        (*img)[b] = (uint8_t)(((*img)[b] & 0x80) | (at >> 15));
    }
    rc = 0;
done:
    free(cb);
    return rc;
}

static int extra_add(uint8_t **img, size_t *size, const uint8_t *data, size_t len, int raw, const char *what, char *err,
                     size_t errlen) {
    if (g_nextra >= LZB_EXTRA_MAX) { seterr(err, errlen, "%s: too many added blocks (%d)", what, LZB_EXTRA_MAX); return -1; }
    if (len == 0 || len > LZ_MAX_SIZE) { seterr(err, errlen, "%s: %zu bytes cannot be stored in a block", what, len); return -1; }
    size_t clen, at;
    uint8_t *cb;
    if (raw) {                                 // header with csize 0, then the bytes as they are
        clen = 4 + len;
        cb = malloc(clen);
        if (cb) {
            cb[0] = (uint8_t)len; cb[1] = (uint8_t)(len >> 8); cb[2] = cb[3] = 0;
            memcpy(cb + 4, data, len);
        }
    } else {
        cb = lz_compress(data, len, &clen);
    }
    if (!cb) { seterr(err, errlen, "out of memory"); return -1; }
    int rc = expansion_place(img, size, cb, clen, what, &at, err, errlen);
    free(cb);
    if (rc != 0) return -1;
    g_extra[g_nextra] = at;
    return g_nextra++;
}

int lzblock_extra_add(uint8_t **img, size_t *size, const uint8_t *data, size_t len, const char *what, char *err, size_t errlen) {
    return extra_add(img, size, data, len, 0, what, err, errlen);
}

int lzblock_extra_add_raw(uint8_t **img, size_t *size, const uint8_t *data, size_t len, const char *what, char *err,
                          size_t errlen) {
    return extra_add(img, size, data, len, 1, what, err, errlen);
}

int lzblock_store(uint8_t **img, size_t *size, LzRef ref, const uint8_t *data, size_t len, const char *what,
                  char *err, size_t errlen) {
    return store(img, size, ref, data, len, 0, what, err, errlen);
}

int lzblock_store_raw(uint8_t **img, size_t *size, LzRef ref, const uint8_t *data, size_t len, const char *what,
                      char *err, size_t errlen) {
    return store(img, size, ref, data, len, 1, what, err, errlen);
}

int lzblock_audio_chain_store(uint8_t **img, size_t *size, int entry, const uint8_t *chain, size_t len, const char *what,
                              char *err, size_t errlen) {
    size_t off, at;
    if (entry < 0 || !audio_entry_is_chain(entry) || audio_offset(*img, *size, entry, &off) != 0) {
        seterr(err, errlen, "%s: audio upload entry %d is not an upload chain", what, entry);
        return -1;
    }
    if (off >= LZB_EXPANSION_START && chain_length(*img, *size, off) >= len) {   // already moved and it fits
        memcpy(*img + off, chain, len);
        return 0;
    }
    if (expansion_place(img, size, chain, len, what, &at, err, errlen) != 0) return -1;
    size_t q = LZB_AUDIO_TABLE + 2 * (size_t)entry, b = LZB_AUDIO_BANKS + (size_t)entry;
    (*img)[q] = (uint8_t)at;
    (*img)[q + 1] = (uint8_t)(0x80 | (at & 0x7FFF) >> 8);
    (*img)[b] = (uint8_t)(((*img)[b] & 0x80) | (at >> 15));
    return 0;
}
