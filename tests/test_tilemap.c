// Tilemap blocks: export, [tilemap] apply (in place for an offset block, relocated for a master block) and the errors
// with file and line (synthetic image, no game data).
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/fsutil.h"
#include "res/lz.h"
#include "res/lzblock.h"
#include "res/tilemap.h"

#define IMG 0x180000u

static void put_stored(uint8_t *img, size_t off, size_t len) {   // an uncompressed block (csize 0): edits that fit stay in place
    img[off] = (uint8_t)len;
    img[off + 1] = (uint8_t)(len >> 8);
    for (size_t i = 0; i < len; i++) img[off + 4 + i] = (uint8_t)(i / 2 % 5);
}

static uint8_t *new_img(const TilemapBlock *a, const TilemapBlock *m) {
    uint8_t *img = calloc(1, IMG);
    put_stored(img, a->offset, a->size);
    size_t mo = 0x110000;
    uint8_t *flat = calloc(1, m->size);   // a real compressed block, so a noisy replacement does not fit its space
    size_t cl;
    uint8_t *c = lz_compress(flat, m->size, &cl);
    memcpy(img + mo, c, cl);
    free(c);
    free(flat);
    size_t e = LZB_MASTER_TABLE + 3 * (size_t)m->master;
    img[e] = (uint8_t)mo;
    img[e + 1] = (uint8_t)(0x80 | (mo & 0x7FFF) >> 8);
    img[e + 2] = (uint8_t)(0x80 | mo >> 15);
    return img;
}

int main(void) {
    char err[600], root[1024], p[1300];
    snprintf(root, sizeof root, "%s/ogre_test_tilemap_%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", (int)(size_t)&root % 1000);
    fs_rmtree(root);
    fs_mkdir_p(root);
    const TilemapBlock *a = tilemap_find("tilemap_000"), *m = tilemap_find("tilemap_027");
    CHECK(a && m && a->master < 0 && m->master == 72 && !tilemap_find("tilemap_999"));
    int n;
    tilemap_blocks(&n);
    CHECK(n >= 80);
    uint8_t *img = new_img(a, m);
    size_t size = IMG;

    // the export of a synthetic image fails on the first missing block, naming it
    CHECK(tilemap_write_pack(root, img, size, err, sizeof err) != 0 && strstr(err, "tilemap_"));

    // apply: an offset block, text with comments, blank lines, any layout
    char *tsv = malloc(a->size * 3), *w = tsv;
    w += sprintf(w, "# own\n\n");
    for (uint32_t i = 0; i < a->size / 2; i++) w += sprintf(w, "%04x%c", 0x1000 + i, i % 7 == 6 ? '\n' : '\t');
    CHECK(tilemap_apply(&img, &size, a, tsv, "mods/x/a.tsv", err, sizeof err) == 0 && size == IMG);
    uint8_t *d = lzblock_load(img, size, LZREF_OFFSET(a->offset), NULL, NULL, NULL, err, sizeof err);
    CHECK(d && d[0] == 0x00 && d[1] == 0x10 && d[2] == 0x01 && d[3] == 0x10);
    free(d);

    // errors name the file and the line
    CHECK(tilemap_apply(&img, &size, a, "0000\t00G0\n", "mods/x/b.tsv", err, sizeof err) != 0 && strstr(err, "mods/x/b.tsv:1:6: bad cell '00G0'"));
    CHECK(tilemap_apply(&img, &size, a, "# c\n0000\n12345\n", "mods/x/b.tsv", err, sizeof err) != 0 && strstr(err, "mods/x/b.tsv:3:1: bad cell '12345'"));
    CHECK(tilemap_apply(&img, &size, a, "0000\n0001\n", "mods/x/b.tsv", err, sizeof err) != 0 && strstr(err, "mods/x/b.tsv:3: 2 cells found, tilemap_000 has 347"));
    strcat(tsv, "0000\n");
    CHECK(tilemap_apply(&img, &size, a, tsv, "mods/x/b.tsv", err, sizeof err) != 0 && strstr(err, "too many cells"));
    // an error leaves the image unchanged
    d = lzblock_load(img, size, LZREF_OFFSET(a->offset), NULL, NULL, NULL, err, sizeof err);
    CHECK(d && d[0] == 0x00 && d[1] == 0x10);
    free(d);

    // a master block: a bigger (incompressible) text moves it into the expansion area
    free(tsv);
    uint32_t cells = m->size / 2;
    tsv = malloc(cells * 6 + 8);
    w = tsv;
    unsigned rs = 99;
    for (uint32_t i = 0; i < cells; i++) { rs = rs * 1103515245u + 12345u; w += sprintf(w, "%04X\n", (rs >> 8) & 0xFFFF); }
    CHECK(tilemap_apply(&img, &size, m, tsv, "mods/x/m.tsv", err, sizeof err) == 0 && size == 0x200000);
    size_t e = LZB_MASTER_TABLE + 3 * (size_t)m->master;
    size_t mo = (size_t)(img[e + 2] & 0x7F) * 0x8000 + ((img[e] | img[e + 1] << 8) & 0x7FFF);
    CHECK(mo >= 0x180000);
    d = lzblock_load(img, size, LZREF_MASTER(m->master), NULL, NULL, NULL, err, sizeof err);
    unsigned v = 0;
    rs = 99;
    rs = rs * 1103515245u + 12345u;
    v = (rs >> 8) & 0xFFFF;
    CHECK(d && (d[0] | d[1] << 8) == (int)v);
    free(d);
    free(tsv);
    free(img);
    fs_rmtree(root);
    (void)p;
    return g_failures != 0;
}
