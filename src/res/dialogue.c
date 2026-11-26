#include "res/dialogue.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/fsutil.h"
#include "res/lz.h"
#include "res/table.h"
#include "res/textcodec.h"

#define PTR_TABLE 0x7D54u

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

// Image offset of the block's data (header) from its pointer; 0 on error.
static int block_offset(const uint8_t *img, size_t size, int block, size_t *off, char *err, size_t errlen) {
    if (block < DLG_FIRST_BLOCK || block > DLG_LAST_BLOCK) {
        seterr(err, errlen, "block %d is not in %d..%d", block, DLG_FIRST_BLOCK, DLG_LAST_BLOCK);
        return -1;
    }
    size_t q = PTR_TABLE + 3 * (size_t)block;
    if (q + 3 > size) { seterr(err, errlen, "image too small for the block table"); return -1; }
    size_t o = (size_t)(img[q + 2] & 0x7F) * 0x8000 + (img[q] | (img[q + 1] << 8 & 0x7F00));
    if (o + 4 > size) { seterr(err, errlen, "block %d: pointer outside the image", block); return -1; }
    *off = o;
    return 0;
}

// Decompress the block; *used = bytes of the stored block (header included).
static uint8_t *load_block(const uint8_t *img, size_t size, int block, size_t *off, size_t *dlen, size_t *used,
                           char *err, size_t errlen) {
    if (block_offset(img, size, block, off, err, errlen) != 0) return NULL;
    char e[200];
    uint8_t *d = lz_decompress(img + *off, size - *off, dlen, used, e, sizeof e);
    if (!d) seterr(err, errlen, "block %d: %s", block, e);
    return d;
}

int dialogue_parse(const uint8_t *data, size_t len, int *n, uint16_t **offs, size_t **lens, char *err,
                   size_t errlen) {
    *offs = NULL;
    *lens = NULL;
    if (len < 2) { seterr(err, errlen, "text block too short"); return -1; }
    size_t first = data[0] | data[1] << 8;
    if (first < 2 || (first & 1) || first > len) { seterr(err, errlen, "bad offset array size %zu", first); return -1; }
    int cnt = (int)(first / 2);
    uint16_t *o = malloc((size_t)cnt * sizeof *o);
    size_t *l = malloc((size_t)cnt * sizeof *l);
    if (!o || !l) { free(o); free(l); seterr(err, errlen, "out of memory"); return -1; }
    for (int i = 0; i < cnt; i++) {
        o[i] = (uint16_t)(data[2 * i] | data[2 * i + 1] << 8);
        size_t tl = o[i] < len ? text_string_length(data, len, o[i]) : 0;
        if (!tl) { free(o); free(l); seterr(err, errlen, "string %d is not terminated in its block", i + 1); return -1; }
        l[i] = tl - 1;
    }
    *n = cnt;
    *offs = o;
    *lens = l;
    return 0;
}

int dialogue_decode(const uint8_t *img, size_t size, int block, char **out, size_t *len, char *err,
                    size_t errlen) {
    size_t off, dlen, used;
    uint8_t *d = load_block(img, size, block, &off, &dlen, &used, err, errlen);
    if (!d) return -1;
    int n;
    uint16_t *offs;
    size_t *lens;
    if (dialogue_parse(d, dlen, &n, &offs, &lens, err, errlen) != 0) { free(d); return -1; }
    size_t cap = 64;
    for (int i = 0; i < n; i++) cap += lens[i] * 13 + 16;
    char *t = malloc(cap), *p;
    if (!t) { free(d); free(offs); free(lens); seterr(err, errlen, "out of memory"); return -1; }
    p = t + sprintf(t, "id\ttext\n");
    for (int i = 0; i < n; i++) {
        char *m = table_msg_cell(d + offs[i], lens[i]);
        if (!m) { free(t); free(d); free(offs); free(lens); seterr(err, errlen, "out of memory"); return -1; }
        p += sprintf(p, "%d\t%s\n", i + 1, m);
        free(m);
    }
    free(d); free(offs); free(lens);
    *out = t;
    *len = (size_t)(p - t);
    return 0;
}

// Overlay: replacement string per id (NULL = keep).
typedef struct { uint8_t *data; size_t len; } Repl;

static void free_repl(Repl *r, int n) {
    if (r) for (int i = 0; i < n; i++) free(r[i].data);
    free(r);
}

// Parse the TSV into r[0..n-1]. Same cell rules as message tables.
static int parse_tsv(const char *text, const char *fname, int n, Repl *r, char *err, size_t errlen) {
    char *buf = strdup(text);
    if (!buf) { seterr(err, errlen, "out of memory"); return -1; }
    char *pos = buf;
    int lineno = 0, hdr = 0, rc = -1;
    while (*pos) {
        char *line = pos, *nl = strchr(pos, '\n');
        if (nl) { *nl = 0; pos = nl + 1; } else pos += strlen(pos);
        size_t ll = strlen(line);
        if (ll && line[ll - 1] == '\r') line[--ll] = 0;
        lineno++;
        if (!ll || line[0] == '#') continue;
        char *tab = strchr(line, '\t');
        if (!hdr) {
            hdr = 1;
            if (!tab || strcmp(tab + 1, "text") != 0 || strncmp(line, "id", 2) != 0 || tab != line + 2) {
                seterr(err, errlen, "%s:%d: header must be 'id<TAB>text'", fname, lineno);
                goto done;
            }
            continue;
        }
        if (!tab || strchr(tab + 1, '\t')) { seterr(err, errlen, "%s:%d: expected 2 cells (id, text)", fname, lineno); goto done; }
        *tab = 0;
        char *end;
        long id = strtol(line, &end, 10);
        if (end == line || *end || id < 1 || id > n) {
            seterr(err, errlen, "%s:%d: id '%s' is not in 1..%d", fname, lineno, line, n);
            goto done;
        }
        if (r[id - 1].data) { seterr(err, errlen, "%s:%d: duplicate id %ld", fname, lineno, id); goto done; }
        const char *cell = tab + 1;
        if (!*cell) continue;
        char e2[200];
        size_t len;
        uint8_t *d = text_markup_encode(cell, &len, e2, sizeof e2);
        if (!d) { seterr(err, errlen, "%s:%d: %s", fname, lineno, e2); goto done; }
        d[len] = 0;
        if (text_string_length(d, len + 1, 0) != len + 1) {
            seterr(err, errlen, "%s:%d: END inside the text (it is added automatically) or truncated arguments", fname, lineno);
            free(d);
            goto done;
        }
        r[id - 1].data = d;
        r[id - 1].len = len;
    }
    if (!hdr) { seterr(err, errlen, "%s: no header line", fname); goto done; }
    rc = 0;
done:
    free(buf);
    return rc;
}

// Rebuild the block: offset array, then the strings in id order. Strings that shared an offset in
// the original and were not replaced keep sharing. Returns malloc'd block, *outlen its size.
static uint8_t *rebuild(const uint8_t *d, int n, const uint16_t *offs, const size_t *lens, const Repl *r,
                        size_t *outlen) {
    size_t total = (size_t)n * 2;
    for (int i = 0; i < n; i++) total += (r[i].data ? r[i].len : lens[i]) + 1;
    uint8_t *o = malloc(total);
    int *newoff = malloc((size_t)n * sizeof *newoff);
    if (!o || !newoff) { free(o); free(newoff); return NULL; }
    size_t p = (size_t)n * 2;
    for (int i = 0; i < n; i++) {
        int share = -1;
        if (!r[i].data)
            for (int k = 0; k < i; k++)
                if (!r[k].data && offs[k] == offs[i]) { share = k; break; }
        if (share >= 0) { newoff[i] = newoff[share]; continue; }
        newoff[i] = (int)p;
        const uint8_t *s = r[i].data ? r[i].data : d + offs[i];
        size_t l = r[i].data ? r[i].len : lens[i];
        memcpy(o + p, s, l);
        p += l;
        o[p++] = 0;
    }
    for (int i = 0; i < n; i++) { o[2 * i] = (uint8_t)newoff[i]; o[2 * i + 1] = (uint8_t)(newoff[i] >> 8); }
    free(newoff);
    *outlen = p;
    return o;
}

// End of the highest relocated block in the expansion area (or DLG_EXPANSION_START).
static size_t expansion_next(const uint8_t *img, size_t size) {
    size_t next = DLG_EXPANSION_START;
    for (int b = DLG_FIRST_BLOCK; b <= DLG_LAST_BLOCK; b++) {
        size_t off;
        char e[64];
        if (block_offset(img, size, b, &off, e, sizeof e) != 0 || off < DLG_EXPANSION_START) continue;
        size_t csize = img[off + 2] | img[off + 3] << 8, sz = img[off] | img[off + 1] << 8;
        size_t end = off + 4 + (csize ? csize : sz);
        if (end > next) next = end;
    }
    return next;
}

int dialogue_apply(uint8_t **img, size_t *size, int block, const char *tsv, const char *fname, char *err,
                   size_t errlen) {
    size_t off, dlen, used;
    uint8_t *d = load_block(*img, *size, block, &off, &dlen, &used, err, errlen);
    if (!d) return -1;
    int n = 0, rc = -1;
    uint16_t *offs = NULL;
    size_t *lens = NULL;
    Repl *r = NULL;
    uint8_t *nb = NULL, *cb = NULL;
    char e[300];
    if (dialogue_parse(d, dlen, &n, &offs, &lens, e, sizeof e) != 0) { seterr(err, errlen, "block %d: %s", block, e); goto done; }
    r = calloc((size_t)n, sizeof *r);
    if (!r) { seterr(err, errlen, "out of memory"); goto done; }
    if (parse_tsv(tsv, fname, n, r, err, errlen) != 0) goto done;
    size_t nlen;
    nb = rebuild(d, n, offs, lens, r, &nlen);
    if (!nb) { seterr(err, errlen, "out of memory"); goto done; }
    if (nlen > DLG_MAX_SIZE) {
        seterr(err, errlen, "%s: block %d is %zu bytes decompressed, the limit is %d (cut %zu bytes)", fname, block, nlen,
               DLG_MAX_SIZE, nlen - DLG_MAX_SIZE);
        goto done;
    }
    size_t clen;
    cb = lz_compress(nb, nlen, &clen);
    if (!cb) { seterr(err, errlen, "out of memory"); goto done; }
    for (int b = DLG_FIRST_BLOCK; b <= DLG_LAST_BLOCK; b++) {  // an in-place write must not change another block
        size_t o2;
        if (b != block && block_offset(*img, *size, b, &o2, e, sizeof e) == 0 && o2 == off) {
            seterr(err, errlen, "%s: block %d shares its data with block %d", fname, block, b);
            goto done;
        }
    }
    if (clen <= used) {
        memcpy(*img + off, cb, clen);          // in place
    } else {
        if (clen > 0x8000) { seterr(err, errlen, "%s: block %d does not fit a bank (%zu bytes)", fname, block, clen); goto done; }
        size_t at = expansion_next(*img, *size);
        if ((at & 0x7FFF) + clen > 0x8000) at = (at | 0x7FFF) + 1;
        if (at + clen > DLG_EXPANSION_END) {
            seterr(err, errlen, "%s: block %d: expansion area is full (%zu bytes needed)", fname, block, clen);
            goto done;
        }
        if (*size < DLG_EXPANSION_END) {
            uint8_t *g = realloc(*img, DLG_EXPANSION_END);
            if (!g) { seterr(err, errlen, "out of memory"); goto done; }
            // Fill the new area with what the original 12 Mbit image showed there through LoROM
            // mirroring (0x180000.. mirrors 0x100000..), so every address outside the relocated
            // blocks reads the same bytes as before (see rom_offset in src/core/snes.c).
            if (*size == 0x180000) memcpy(g + 0x180000, g + 0x100000, DLG_EXPANSION_END - 0x180000);
            else memset(g + *size, 0xFF, DLG_EXPANSION_END - *size);
            *img = g;
            *size = DLG_EXPANSION_END;
        }
        memcpy(*img + at, cb, clen);
        size_t q = PTR_TABLE + 3 * (size_t)block;
        (*img)[q] = (uint8_t)at;
        (*img)[q + 1] = (uint8_t)(0x80 | (at & 0x7FFF) >> 8);
        (*img)[q + 2] = (uint8_t)(((*img)[q + 2] & 0x80) | (at >> 15));
    }
    rc = 0;
done:
    free(d); free(offs); free(lens); free_repl(r, n); free(nb); free(cb);
    return rc;
}

int dialogue_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen) {
    char dir[1300];
    snprintf(dir, sizeof dir, "%s/dialogue", pack_dir);
    if (fs_mkdir_p(dir) != 0) { seterr(err, errlen, "cannot create %s", dir); return -1; }
    for (int b = DLG_FIRST_BLOCK; b <= DLG_LAST_BLOCK; b++) {
        char *t;
        size_t len;
        if (dialogue_decode(img, size, b, &t, &len, err, errlen) != 0) return -1;
        char path[1400];
        snprintf(path, sizeof path, "%s/%03d.tsv", dir, b);
        FILE *f = fopen(path, "wb");
        int ok = f && fwrite(t, 1, len, f) == len;
        if (f && fclose(f) != 0) ok = 0;
        free(t);
        if (!ok) { seterr(err, errlen, "cannot write %s", path); return -1; }
    }
    return 0;
}
