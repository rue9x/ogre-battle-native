#include "res/tilemap.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/fsutil.h"
#include "res/lzblock.h"

// Blocks come from tools/gfxdump.py --list: the "tilemap" kinds (master 72..126 and the 20 stage layouts at 0x2105E..),
// the tarot frame tilemap and unclassified blocks of the same shape. Which screen draws which block is documented in
// docs/GRAPHICS.md 3.12 (traced with --trace-lz).
static const TilemapBlock builtin[] = {
    { "tilemap_000", -1, 0x2105E, 694 },
    { "tilemap_001", -1, 0x2118C, 694 },
    { "tilemap_002", -1, 0x212BA, 694 },
    { "tilemap_003", -1, 0x213E8, 694 },
    { "tilemap_004", -1, 0x21560, 694 },
    { "tilemap_005", -1, 0x216CB, 694 },
    { "tilemap_006", -1, 0x21892, 694 },
    { "tilemap_007", -1, 0x219DD, 694 },
    { "tilemap_008", -1, 0x21B0B, 758 },
    { "tilemap_009", -1, 0x21CCD, 694 },
    { "tilemap_010", -1, 0x21E14, 694 },
    { "tilemap_011", -1, 0x21F42, 694 },
    { "tilemap_012", -1, 0x22070, 694 },
    { "tilemap_013", -1, 0x221CB, 702 },
    { "tilemap_014", -1, 0x2232F, 694 },
    { "tilemap_015", -1, 0x2245D, 694 },
    { "tilemap_016", -1, 0x225AF, 694 },
    { "tilemap_017", -1, 0x22740, 694 },
    { "tilemap_018", -1, 0x22885, 694 },
    { "tilemap_019", -1, 0x229BA, 702 },
    { "tilemap_020", -1, 0x5A67B, 256 },
    { "tilemap_021", -1, 0xC2EF9, 2048 },
    { "tilemap_022", -1, 0xC3419, 800 },
    { "tilemap_023", -1, 0xC3547, 4096 },
    { "tilemap_024", -1, 0xCB58F, 1586 },
    { "tilemap_025", -1, 0xCB981, 4608 },
    { "tilemap_026", -1, 0xD6742, 4096 },
    { "tilemap_027", 72, 0x0, 768 },
    { "tilemap_028", 73, 0x0, 2688 },
    { "tilemap_029", 74, 0x0, 1024 },
    { "tilemap_030", 75, 0x0, 1536 },
    { "tilemap_031", 76, 0x0, 512 },
    { "tilemap_032", 77, 0x0, 1280 },
    { "tilemap_033", 78, 0x0, 1280 },
    { "tilemap_034", 79, 0x0, 512 },
    { "tilemap_035", 80, 0x0, 512 },
    { "tilemap_036", 81, 0x0, 608 },
    { "tilemap_037", 82, 0x0, 1792 },
    { "tilemap_038", 83, 0x0, 1024 },
    { "tilemap_039", 84, 0x0, 1024 },
    { "tilemap_040", 85, 0x0, 1024 },
    { "tilemap_041", 86, 0x0, 1024 },
    { "tilemap_042", 87, 0x0, 384 },
    { "tilemap_043", 88, 0x0, 128 },
    { "tilemap_044", 89, 0x0, 7680 },
    { "tilemap_045", 90, 0x0, 6000 },
    { "tilemap_046", 91, 0x0, 1024 },
    { "tilemap_047", 92, 0x0, 1024 },
    { "tilemap_048", 93, 0x0, 50 },
    { "tilemap_049", 94, 0x0, 50 },
    { "tilemap_050", 95, 0x0, 128 },
    { "tilemap_051", 96, 0x0, 1024 },
    { "tilemap_052", 97, 0x0, 1024 },
    { "tilemap_053", 98, 0x0, 1024 },
    { "tilemap_054", 99, 0x0, 576 },
    { "tilemap_055", 100, 0x0, 1024 },
    { "tilemap_056", 101, 0x0, 1024 },
    { "tilemap_057", 102, 0x0, 8192 },
    { "tilemap_058", 103, 0x0, 400 },
    { "tilemap_059", 104, 0x0, 400 },
    { "tilemap_060", 105, 0x0, 324 },
    { "tilemap_061", 106, 0x0, 960 },
    { "tilemap_062", 107, 0x0, 280 },
    { "tilemap_063", 108, 0x0, 324 },
    { "tilemap_064", 109, 0x0, 3360 },
    { "tilemap_065", 110, 0x0, 704 },
    { "tilemap_066", 111, 0x0, 360 },
    { "tilemap_067", 112, 0x0, 1040 },
    { "tilemap_068", 113, 0x0, 456 },
    { "tilemap_069", 114, 0x0, 384 },
    { "tilemap_070", 115, 0x0, 12288 },
    { "tilemap_071", 116, 0x0, 380 },
    { "tilemap_072", 117, 0x0, 2356 },
    { "tilemap_073", 118, 0x0, 1056 },
    { "tilemap_074", 119, 0x0, 1024 },
    { "tilemap_075", 120, 0x0, 1024 },
    { "tilemap_076", 121, 0x0, 1024 },
    { "tilemap_077", 122, 0x0, 1024 },
    { "tilemap_078", 123, 0x0, 1024 },
    { "tilemap_079", 124, 0x0, 1024 },
    { "tilemap_080", 125, 0x0, 12288 },
    { "tilemap_081", 126, 0x0, 512 },
};

#define NBLOCKS ((int)(sizeof builtin / sizeof builtin[0]))

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

const TilemapBlock *tilemap_blocks(int *count) {
    *count = NBLOCKS;
    return builtin;
}

const TilemapBlock *tilemap_find(const char *name) {
    for (int i = 0; i < NBLOCKS; i++)
        if (!strcmp(builtin[i].name, name)) return &builtin[i];
    return NULL;
}

static LzRef ref_of(const TilemapBlock *t) { return t->master >= 0 ? LZREF_MASTER(t->master) : LZREF_OFFSET(t->offset); }

const TilemapBlock *tilemap_at_offset(const uint8_t *img, size_t size, size_t off) {
    for (int i = 0; i < NBLOCKS; i++) {
        size_t o;
        if (lzblock_offset(img, size, ref_of(&builtin[i]), &o, NULL, 0) == 0 && o == off) return &builtin[i];
    }
    return NULL;
}

static uint8_t *load(const TilemapBlock *t, const uint8_t *img, size_t size, char *err, size_t errlen) {
    char e[300];
    size_t dlen;
    uint8_t *d = lzblock_load(img, size, ref_of(t), NULL, &dlen, NULL, e, sizeof e);
    if (!d) { seterr(err, errlen, "%s: %s", t->name, e); return NULL; }
    if (dlen != t->size) {
        seterr(err, errlen, "%s: block is %zu bytes, expected %u", t->name, dlen, t->size);
        free(d);
        return NULL;
    }
    return d;
}

int tilemap_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen) {
    char dir[1300], path[1400];
    snprintf(dir, sizeof dir, "%s/tilemaps", pack_dir);
    if (fs_mkdir_p(dir) != 0) { seterr(err, errlen, "cannot create %s", dir); return -1; }
    snprintf(path, sizeof path, "%s/tilemaps.ini", dir);
    FILE *ini = fopen(path, "wb");
    if (!ini) { seterr(err, errlen, "cannot write %s", path); return -1; }
    fprintf(ini, "; Tilemap and layout blocks exported as TSV (4 hex digit cells). Mods replace one with\n"
                 "; [tilemap] file = x.tsv / name = <section name> (docs/MODDING.md).\n");
    int rc = -1;
    for (int i = 0; i < NBLOCKS; i++) {
        const TilemapBlock *t = &builtin[i];
        uint8_t *d = load(t, img, size, err, errlen);
        if (!d) goto done;
        snprintf(path, sizeof path, "%s/%s.tsv", dir, t->name);
        FILE *f = fopen(path, "wb");
        int ok = f != NULL;
        if (ok) {
            int n = (int)(t->size / 2);
            fprintf(f, "# %s: %d cells (u16 words, 4 hex digits), %d per row.\n", t->name, n, TILEMAP_COLS);
            for (int c = 0; c < n; c++) {
                fprintf(f, "%04X%c", d[2 * c] | d[2 * c + 1] << 8, c % TILEMAP_COLS == TILEMAP_COLS - 1 || c == n - 1 ? '\n' : '\t');
            }
            if (fclose(f) != 0) ok = 0;
        }
        free(d);
        if (!ok) { seterr(err, errlen, "cannot write %s", path); goto done; }
        char src[40];
        if (t->master >= 0) snprintf(src, sizeof src, "master %d", t->master);
        else snprintf(src, sizeof src, "offset 0x%X", t->offset);
        fprintf(ini, "\n[%s]\nsize = %u\ncells = %u\nsource = %s\n", t->name, t->size, t->size / 2, src);
    }
    rc = 0;
done:
    if (fclose(ini) != 0 && rc == 0) { seterr(err, errlen, "cannot write tilemaps.ini"); rc = -1; }
    return rc;
}

int tilemap_apply(uint8_t **img, size_t *size, const TilemapBlock *t, const char *text, const char *label, char *err,
                  size_t errlen) {
    char e[400], what[700];
    uint8_t *d = load(t, *img, *size, e, sizeof e);
    if (!d) { seterr(err, errlen, "%s: %s", label, e); return -1; }
    uint32_t want = t->size / 2, got = 0;
    int line = 1;
    const char *p = text, *ls = text;
    while (*p) {
        if (*p == '\n') { line++; ls = ++p; continue; }
        if (*p == '#' && p == ls) { while (*p && *p != '\n') p++; continue; }
        if (*p == '\t' || *p == ' ' || *p == '\r') { p++; continue; }
        int col = (int)(p - ls) + 1, n = 0;
        unsigned v = 0;
        while (isxdigit((unsigned char)p[n]) && n < 5) {
            v = v << 4 | (unsigned)(isdigit((unsigned char)p[n]) ? p[n] - '0' : (tolower((unsigned char)p[n]) - 'a' + 10));
            n++;
        }
        if (n != 4 || (p[n] && p[n] != '\t' && p[n] != ' ' && p[n] != '\r' && p[n] != '\n')) {
            int len = 0;
            while (p[len] && !strchr("\t \r\n", p[len]) && len < 20) len++;
            seterr(err, errlen, "%s:%d:%d: bad cell '%.*s' (4 hex digits expected)", label, line, col, len, p);
            free(d);
            return -1;
        }
        if (got >= want) {
            seterr(err, errlen, "%s:%d:%d: too many cells (%s has %u)", label, line, col, t->name, want);
            free(d);
            return -1;
        }
        d[2 * got] = (uint8_t)v;
        d[2 * got + 1] = (uint8_t)(v >> 8);
        got++;
        p += n;
    }
    if (got != want) {
        seterr(err, errlen, "%s:%d: %u cells found, %s has %u", label, line, got, t->name, want);
        free(d);
        return -1;
    }
    snprintf(what, sizeof what, "%s: tilemap %s", label, t->name);
    int rc = lzblock_store(img, size, ref_of(t), d, t->size, what, err, errlen);
    free(d);
    return rc;
}
