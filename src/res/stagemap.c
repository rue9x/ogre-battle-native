#include "res/stagemap.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/fsutil.h"
#include "res/lz.h"
#include "res/lzblock.h"
#include "res/png.h"
#include "res/table.h"

#define BLOCK_BYTES 4096
#define BLOCK_DIM 64
#define POOL_TILES 768
#define POOL_BYTES (POOL_TILES * 64)

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

int stagemap_info(const uint8_t *img, size_t size, int stage, StageMapInfo *out, char *err, size_t errlen) {
    if (stage < 0 || stage >= STAGEMAP_COUNT) { seterr(err, errlen, "stage %d does not exist", stage); return -1; }
    size_t q = STAGEMAP_TABLE + 4 * (size_t)stage;
    if (q + 4 > size) { seterr(err, errlen, "image too small for the stage table"); return -1; }
    int w = img[q], h = img[q + 1];
    unsigned word = img[q + 2] | (unsigned)img[q + 3] << 8;
    if (w < 1 || w > 4 || h < 1 || h > 4) { seterr(err, errlen, "stage %d: bad size %dx%d", stage, w, h); return -1; }
    if (word < STAGEMAP_MASTER_BASE || (word - STAGEMAP_MASTER_BASE) % 3) {
        seterr(err, errlen, "stage %d: bad master table address 0x%04X", stage, word);
        return -1;
    }
    StageMapInfo m = { w, h, (w + 1) / 2, (h + 1) / 2, (int)((word - STAGEMAP_MASTER_BASE) / 3) };
    if (m.master + m.cols * m.rows > LZB_MASTER_COUNT) {
        seterr(err, errlen, "stage %d: blocks outside the master table", stage);
        return -1;
    }
    *out = m;
    return 0;
}

// Load the stage's blocks into one buffer of cols*rows*4096 bytes (block after block).
static uint8_t *load_blocks(const uint8_t *img, size_t size, const StageMapInfo *m, char *err, size_t errlen) {
    int n = m->cols * m->rows;
    uint8_t *all = malloc((size_t)n * BLOCK_BYTES);
    if (!all) { seterr(err, errlen, "out of memory"); return NULL; }
    for (int i = 0; i < n; i++) {
        size_t dl;
        char e[300];
        uint8_t *d = lzblock_load(img, size, LZREF_MASTER(m->master + i), NULL, &dl, NULL, e, sizeof e);
        if (!d) { seterr(err, errlen, "%s", e); free(all); return NULL; }
        if (dl != BLOCK_BYTES) {
            seterr(err, errlen, "block %d is %zu bytes, expected %d", m->master + i, dl, BLOCK_BYTES);
            free(d); free(all);
            return NULL;
        }
        memcpy(all + (size_t)i * BLOCK_BYTES, d, BLOCK_BYTES);
        free(d);
    }
    return all;
}

static uint8_t *tile_at(uint8_t *all, const StageMapInfo *m, int x, int y) {
    int blk = (y / BLOCK_DIM) * m->cols + x / BLOCK_DIM;
    return all + (size_t)blk * BLOCK_BYTES + (size_t)(y % BLOCK_DIM) * BLOCK_DIM + x % BLOCK_DIM;
}

#define MODE7_PAL 0x56000u   // 0A:E000, set 0 of the pal_mode7 table

static uint32_t viewing(int i) {
    unsigned r = (unsigned)(i >> 5) * 255 / 7, g = (unsigned)((i >> 2) & 7) * 255 / 7, b = (unsigned)(i & 3) * 255 / 3;
    return r << 16 | g << 8 | b;
}

int stagemap_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen) {
    char dir[1300], path[1400], e[300];
    snprintf(dir, sizeof dir, "%s/maps", pack_dir);
    if (fs_mkdir_p(dir) != 0) { seterr(err, errlen, "cannot create %s", dir); return -1; }
    snprintf(path, sizeof path, "%s/maps.ini", dir);
    FILE *ini = fopen(path, "wb");
    if (!ini) { seterr(err, errlen, "cannot write %s", path); return -1; }
    fprintf(ini, "; Stage maps: stage_NN.tsv (tile numbers, hex) and stage_NN.png (preview). Mods replace a map with\n"
                 "; [stage_map] file = x.tsv / stage = N (docs/MODDING.md). width/height are in tiles.\n");
    uint32_t pal[256];
    for (int i = 0; i < 256; i++) pal[i] = viewing(i);
    // Mode 7 palette set 0 (0A:E000, schema pal_mode7) when the image holds it: the real colours of the map.
    if (size >= MODE7_PAL + 512)
        for (int i = 0; i < 256; i++) {
            unsigned c = img[MODE7_PAL + 2 * i] | img[MODE7_PAL + 2 * i + 1] << 8;
            unsigned r = c & 31, g = c >> 5 & 31, b = c >> 10 & 31;
            pal[i] = (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
        }
    int rc = -1;
    size_t pdl;
    uint8_t *pool = lzblock_load(img, size, LZREF_OFFSET(STAGEMAP_POOL), NULL, &pdl, NULL, e, sizeof e);
    if (!pool) { seterr(err, errlen, "tile pool: %s", e); goto done; }
    if (pdl != POOL_BYTES) { seterr(err, errlen, "tile pool is %zu bytes, expected %d", pdl, POOL_BYTES); goto done; }
    for (int s = 0; s < STAGEMAP_COUNT; s++) {
        StageMapInfo m;
        if (stagemap_info(img, size, s, &m, err, errlen) != 0) goto done;
        uint8_t *all = load_blocks(img, size, &m, err, errlen);
        if (!all) goto done;
        int W = 32 * m.w, H = 32 * m.h;
        size_t cap = (size_t)H * W * 3 + 400;
        char *tsv = malloc(cap), *w = tsv;
        uint8_t *px = calloc((size_t)64 * W * H, 1);
        // character record of the stage
        uint8_t rec[32] = { 0 };
        size_t ri = STAGEMAP_INDEX + (size_t)s;
        if (ri < size) {
            size_t ro = STAGEMAP_RECORDS + 32 * (size_t)img[ri];
            if (ro + 32 <= size) memcpy(rec, img + ro, 32);
            else memset(rec, 0xFF, 32);
        }
        if (!tsv || !px) { free(tsv); free(px); free(all); seterr(err, errlen, "out of memory"); goto done; }
        w += sprintf(w, "# stage %d: %d x %d tiles, master blocks %d..%d (%d x %d, x first)\n", s, W, H, m.master,
                     m.master + m.cols * m.rows - 1, m.cols, m.rows);
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                int t = *tile_at(all, &m, x, y);
                w += sprintf(w, x ? "\t%02X" : "%02X", t);
                int pt = rec[t / 8] * 8 + t % 8;
                if (pt >= POOL_TILES) continue;
                const uint8_t *src = pool + (size_t)pt * 64;
                for (int py = 0; py < 8; py++) memcpy(px + (size_t)(y * 8 + py) * (8 * W) + x * 8, src + py * 8, 8);
            }
            *w++ = '\n';
        }
        snprintf(path, sizeof path, "%s/stage_%02d.tsv", dir, s);
        FILE *f = fopen(path, "wb");
        int ok = f && fwrite(tsv, 1, (size_t)(w - tsv), f) == (size_t)(w - tsv);
        if (f && fclose(f) != 0) ok = 0;
        if (!ok) seterr(err, errlen, "cannot write %s", path);
        else {
            snprintf(path, sizeof path, "%s/stage_%02d.png", dir, s);
            if (png_write_indexed(path, px, 8 * W, 8 * H, pal, 256, e, sizeof e) != 0) {
                seterr(err, errlen, "%s: %s", path, e);
                ok = 0;
            }
        }
        fprintf(ini, "\n[stage_%02d]\nwidth = %d\nheight = %d\nblocks = %d..%d\n", s, W, H, m.master,
                m.master + m.cols * m.rows - 1);
        free(tsv); free(px); free(all);
        if (!ok) goto done;
    }
    rc = 0;
done:
    free(pool);
    if (fclose(ini) != 0 && rc == 0) { seterr(err, errlen, "cannot write maps.ini"); rc = -1; }
    return rc;
}

static int hexv(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Parse the TSV text (H rows of W two digit hex cells) into the block buffer. 0, or -1 with a message naming label:line:column.
static int parse_cells(uint8_t *all, const StageMapInfo *m, const char *text, const char *label, char *err, size_t errlen) {
    int W = 32 * m->w, H = 32 * m->h, line = 0, y = 0;
    const char *p = text;
    while (*p) {
        const char *nl = strchr(p, '\n');
        const char *end = nl ? nl : p + strlen(p);
        const char *lend = end;
        line++;
        if (lend > p && lend[-1] == '\r') lend--;
        if (lend == p || *p == '#') { p = nl ? nl + 1 : end; continue; }
        if (y >= H) { seterr(err, errlen, "%s:%d: more than %d rows", label, line, H); return -1; }
        int x = 0;
        const char *c = p;
        for (;;) {
            const char *t = c;
            while (t < lend && *t != '\t') t++;
            int col = x + 1;
            if (x >= W) { seterr(err, errlen, "%s:%d:%d: more than %d columns", label, line, col, W); return -1; }
            int h1 = t - c == 2 ? hexv(c[0]) : -1, h2 = t - c == 2 ? hexv(c[1]) : -1;
            if (h1 < 0 || h2 < 0) {
                seterr(err, errlen, "%s:%d:%d: bad tile number '%.*s' (two hex digits)", label, line, col, (int)(t - c), c);
                return -1;
            }
            *tile_at(all, m, x, y) = (uint8_t)(h1 << 4 | h2);
            x++;
            if (t >= lend) break;
            c = t + 1;
        }
        if (x != W) { seterr(err, errlen, "%s:%d:%d: expected %d columns, found %d", label, line, x + 1, W, x); return -1; }
        y++;
        p = nl ? nl + 1 : end;
    }
    if (y != H) { seterr(err, errlen, "%s:%d: expected %d rows, found %d", label, line, H, y); return -1; }
    return 0;
}

int stagemap_apply(uint8_t **img, size_t *size, int stage, const char *text, const char *label, char *err,
                   size_t errlen) {
    StageMapInfo m;
    char e[300];
    if (stagemap_info(*img, *size, stage, &m, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); return -1; }
    uint8_t *all = load_blocks(*img, *size, &m, e, sizeof e);
    if (!all) { seterr(err, errlen, "%s: stage %d: %s", label, stage, e); return -1; }
    uint8_t *orig = malloc((size_t)m.cols * m.rows * BLOCK_BYTES);
    if (!orig) { free(all); seterr(err, errlen, "out of memory"); return -1; }
    memcpy(orig, all, (size_t)m.cols * m.rows * BLOCK_BYTES);
    int rc = -1;
    if (parse_cells(all, &m, text, label, err, errlen) != 0) goto done;
    // Store into a copy of the image so a failure leaves it unchanged.
    uint8_t *cp = malloc(*size);
    if (!cp) { seterr(err, errlen, "out of memory"); goto done; }
    memcpy(cp, *img, *size);
    size_t csize = *size;
    for (int i = 0; i < m.cols * m.rows; i++) {
        if (!memcmp(all + (size_t)i * BLOCK_BYTES, orig + (size_t)i * BLOCK_BYTES, BLOCK_BYTES)) continue;
        char what[700];
        snprintf(what, sizeof what, "%s: stage %d map block %d", label, stage, m.master + i);
        if (lzblock_store(&cp, &csize, LZREF_MASTER(m.master + i), all + (size_t)i * BLOCK_BYTES, BLOCK_BYTES, what,
                          err, errlen) != 0) {
            free(cp);
            goto done;
        }
    }
    free(*img);
    *img = cp;
    *size = csize;
    rc = 0;
done:
    free(all); free(orig);
    return rc;
}

// Terrain table: a plain TSV through the table codec on the decompressed block.
#define TQ(n) { .name = "q" #n, .kind = COL_U8, .offset = (n), .count = 768, .stride = 4 }
static const TableColumn terrain_cols[] = { TQ(0), TQ(1), TQ(2), TQ(3) };
static const TableSchema terrain_schema = { "terrain", 768, terrain_cols, 4 };

static uint8_t *terrain_load(const uint8_t *img, size_t size, char *err, size_t errlen) {
    char e[300];
    size_t dlen;
    uint8_t *d = lzblock_load(img, size, LZREF_SPLIT(LZB_TERRAIN_WORD, LZB_TERRAIN_BANK), NULL, &dlen, NULL, e, sizeof e);
    if (!d) { seterr(err, errlen, "terrain: %s", e); return NULL; }
    if (dlen != TERRAIN_BYTES) {
        seterr(err, errlen, "terrain: block is %zu bytes, expected %d", dlen, TERRAIN_BYTES);
        free(d);
        return NULL;
    }
    return d;
}

// Names of the terrain values 0..26 (docs/GRAPHICS.md 3.9 grades each one); written as a comment header of terrain.tsv.
static const char *const terrain_names[27] = {
    "light water", "dark water", "shoals", "plains", "snowfield", "forest", "snowy forest", "ruins", "marsh",
    "mountain", "mountain base", "snowy mountain", "volcano", "cliff", "desert", "road", "snowy road",
    "sky (no ground)", "wall", "town", "headquarters", "headquarters gate", "walled town (pink roofs)",
    "walled town gate", "walled site (orange roofs)", "walled site gate", "site area (patched at run time)",
};

int terrain_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen) {
    char dir[1300], path[1400];
    snprintf(dir, sizeof dir, "%s/maps", pack_dir);
    if (fs_mkdir_p(dir) != 0) { seterr(err, errlen, "cannot create %s", dir); return -1; }
    uint8_t *d = terrain_load(img, size, err, errlen);
    if (!d) return -1;
    char *tsv;
    size_t tl;
    int rc = -1;
    if (table_decode(&terrain_schema, d, TERRAIN_BYTES, &tsv, &tl, err, errlen) == 0) {
        snprintf(path, sizeof path, "%s/terrain.tsv", dir);
        FILE *f = fopen(path, "wb");
        int ok = f != NULL;
        if (ok) {
            fputs("# Terrain value of each quarter (4x4 part) of the 768 Mode 7 pool tiles; id = pool tile + 1.\n"
                  "# Values (docs/GRAPHICS.md 3.9 has the evidence):\n", f);
            for (int v = 0; v < 27; v++) fprintf(f, "#   %d %s\n", v, terrain_names[v]);
            ok = fwrite(tsv, 1, tl, f) == tl;
            if (fclose(f) != 0) ok = 0;
        }
        if (ok) rc = 0;
        else seterr(err, errlen, "cannot write %s", path);
        free(tsv);
    }
    free(d);
    return rc;
}

int terrain_apply(uint8_t **img, size_t *size, const char *text, const char *label, char *err, size_t errlen) {
    char e[400], what[700];
    uint8_t *d = terrain_load(*img, *size, e, sizeof e);
    if (!d) { seterr(err, errlen, "%s: %s", label, e); return -1; }
    int rc = -1;
    if (table_encode(&terrain_schema, text, label, d, TERRAIN_BYTES, 1, err, errlen) == 0) {
        snprintf(what, sizeof what, "%s: terrain", label);
        rc = lzblock_store(img, size, LZREF_SPLIT(LZB_TERRAIN_WORD, LZB_TERRAIN_BANK), d, TERRAIN_BYTES, what, err, errlen);
    }
    free(d);
    return rc;
}

// A map for a new stage (OGRE-68): the TSV text has the size of the map (W x H cells, each 64, 96 or 128) and is cut into
// 64x64 blocks (x first, cells outside W x H are 0), each LZ compressed.
int stagemap_new(const char *text, const char *label, StageMapNew *out, char *err, size_t errlen) {
    int W = 0, H = 0;
    for (const char *p = text; *p;) {            // size: columns of the first data row, number of data rows
        const char *nl = strchr(p, '\n');
        const char *end = nl ? nl : p + strlen(p);
        const char *lend = end;
        if (lend > p && lend[-1] == '\r') lend--;
        if (lend != p && *p != '#') {
            if (!H) { W = 1; for (const char *c = p; c < lend; c++) if (*c == '\t') W++; }
            H++;
        }
        p = nl ? nl + 1 : end;
    }
    if (W < 64 || W > 128 || W % 32 || H < 64 || H > 128 || H % 32) {
        seterr(err, errlen, "%s: the map is %d x %d cells; its width and height must each be 64, 96 or 128", label, W, H);
        return -1;
    }
    StageMapInfo m = { W / 32, H / 32, (W / 32 + 1) / 2, (H / 32 + 1) / 2, 0 };
    uint8_t *all = calloc((size_t)m.cols * m.rows, BLOCK_BYTES);
    if (!all) { seterr(err, errlen, "out of memory"); return -1; }
    if (parse_cells(all, &m, text, label, err, errlen) != 0) { free(all); return -1; }
    memset(out, 0, sizeof *out);
    out->w = m.w;
    out->h = m.h;
    out->nblocks = m.cols * m.rows;
    for (int i = 0; i < out->nblocks; i++) {
        out->blocks[i] = lz_compress(all + (size_t)i * BLOCK_BYTES, BLOCK_BYTES, &out->len[i]);
        if (!out->blocks[i]) { seterr(err, errlen, "out of memory"); stagemap_new_free(out); free(all); return -1; }
    }
    free(all);
    return 0;
}

void stagemap_new_free(StageMapNew *m) {
    for (int i = 0; i < 4; i++) free(m->blocks[i]);
    memset(m, 0, sizeof *m);
}
