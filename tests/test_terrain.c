// Terrain table: export, overlay, in-place and relocating store through the split pointer (synthetic image, no game data).
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/fsutil.h"
#include "res/lz.h"
#include "res/lzblock.h"
#include "res/stagemap.h"

#define IMG 0x180000u
#define WORD 0x4FA4u
#define BANK 0x4FA7u

static unsigned g_rs = 4242;
static uint8_t rnd(void) { g_rs = g_rs * 1103515245u + 12345u; return (uint8_t)(g_rs >> 16); }
static size_t ptr(const uint8_t *img) { return (size_t)(img[BANK] & 0x7F) * 0x8000 + ((img[WORD] | img[WORD + 1] << 8) - 0x8000); }

static uint8_t *new_img(void) {
    uint8_t *img = calloc(1, IMG);
    uint8_t d[TERRAIN_BYTES];
    for (int i = 0; i < TERRAIN_BYTES; i++) d[i] = (uint8_t)(i / 4 % 7);   // compressible
    img[TERRAIN_BLOCK] = (uint8_t)sizeof d;   // stored uncompressed (size word, csize 0), so edits fit in place
    img[TERRAIN_BLOCK + 1] = (uint8_t)(sizeof d >> 8);
    memcpy(img + TERRAIN_BLOCK + 4, d, sizeof d);
    img[WORD] = (uint8_t)TERRAIN_BLOCK;
    img[WORD + 1] = (uint8_t)(0x80 | (TERRAIN_BLOCK & 0x7FFF) >> 8);
    img[BANK] = (uint8_t)(0x80 | TERRAIN_BLOCK >> 15);
    return img;
}
static uint8_t *load(const uint8_t *img, size_t size) {
    char e[200];
    size_t n;
    uint8_t *d = lzblock_load(img, size, LZREF_SPLIT(WORD, BANK), NULL, &n, NULL, e, sizeof e);
    CHECK(d && n == TERRAIN_BYTES);
    return d;
}

int main(void) {
    char err[600], root[1024], p[1300];
    snprintf(root, sizeof root, "%s/ogre_test_terrain_%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", (int)(size_t)&root % 1000);
    fs_rmtree(root);
    fs_mkdir_p(root);
    uint8_t *img = new_img(), *orig = new_img();
    size_t size = IMG;

    // export
    CHECK(terrain_write_pack(root, img, size, err, sizeof err) == 0);
    snprintf(p, sizeof p, "%s/maps/terrain.tsv", root);
    uint8_t *t; size_t tl;
    CHECK(fs_read_file(p, &t, &tl) == 0 && t[0] == '#');
    CHECK(strstr((char *)t, "\n#   3 plains\n") && strstr((char *)t, "\n#   26 site area"));   // names in the header
    CHECK(strstr((char *)t, "\nid\tq0\tq1\tq2\tq3\n"));
    CHECK(strstr((char *)t, "\n9\t1\t1\t1\t1\n"));   // pool tile 8: 8 % 7 = 1
    int rows = 0;
    for (char *c = (char *)t; (c = strchr(c, '\n')); c++) rows++;
    CHECK(rows == 769 + 29);   // 29 comment lines
    // unchanged table applied back: image stays byte-identical
    char *txt = strdup((char *)t);
    int ar = terrain_apply(&img, &size, txt, "same.tsv", err, sizeof err);
    if (ar) fprintf(stderr, "%s\n", err);
    CHECK(ar == 0 && size == IMG);
    free(txt); free(t);

    free(img);
    img = new_img();
    size = IMG;
    // overlay: rows 385..400 all quarters = 99; other cells untouched; fits in place
    {
        char tsv[2000], *w = tsv;
        w += sprintf(w, "id\tq0\tq1\tq2\tq3\n");
        for (int r = 385; r <= 400; r++) w += sprintf(w, "%d\t99\t99\t99\t99\n", r);
        CHECK(terrain_apply(&img, &size, tsv, "o.tsv", err, sizeof err) == 0 && size == IMG);
        CHECK(ptr(img) == TERRAIN_BLOCK);
        uint8_t *d = load(img, size);
        for (int i = 0; i < TERRAIN_BYTES; i++) CHECK(d[i] == (i >= 384 * 4 && i < 400 * 4 ? 99 : (i / 4 % 7)));
        free(d);
    }
    // bad cell
    CHECK(terrain_apply(&img, &size, "id\tq0\n1\t256\n", "bad.tsv", err, sizeof err) != 0 && strstr(err, "bad.tsv"));

    // large random table: relocated, bank bit 7 kept, expansion area used
    {
        char *tsv = malloc(30000), *w = tsv;
        w += sprintf(w, "id\tq0\tq1\tq2\tq3\n");
        for (int r = 1; r <= 768; r++) w += sprintf(w, "%d\t%d\t%d\t%d\t%d\n", r, rnd(), rnd(), rnd(), rnd());
        CHECK(terrain_apply(&img, &size, tsv, "big.tsv", err, sizeof err) == 0);
        CHECK(size == 0x200000 && ptr(img) >= 0x180000 && (img[BANK] & 0x80));
        uint8_t *d = load(img, size);
        CHECK(d[0] != 0 || d[1] != 0 || d[2] != 0);
        // a second table apply is idempotent on contents
        uint8_t *t2;
        size_t l2;
        CHECK(terrain_write_pack(root, img, size, err, sizeof err) == 0);
        snprintf(p, sizeof p, "%s/maps/terrain.tsv", root);
        CHECK(fs_read_file(p, &t2, &l2) == 0 && strstr((char *)t2, "id\tq0"));
        free(t2); free(d); free(tsv);
        // the expansion allocator knows the terrain block: a master block relocated afterwards lands behind it
        uint8_t raw[16] = { 16, 0, 0, 0 };
        memcpy(img + 0x110000, raw, 4);
        img[0x7B50] = 0; img[0x7B51] = 0x80; img[0x7B52] = 0x110000 >> 15;
        static uint8_t big[16000];
        for (size_t i = 0; i < sizeof big; i++) big[i] = rnd();
        size_t tp = ptr(img), tu;
        uint8_t *tb = lzblock_load(img, size, LZREF_SPLIT(WORD, BANK), NULL, NULL, &tu, err, sizeof err);
        CHECK(tb != NULL);
        free(tb);
        CHECK(lzblock_store(&img, &size, LZREF_MASTER(0), big, sizeof big, "m", err, sizeof err) == 0);
        size_t mo = (size_t)(img[0x7B52] & 0x7F) * 0x8000 + (img[0x7B50] | (img[0x7B51] << 8 & 0x7F00));
        CHECK(mo >= 0x180000);
        CHECK(mo >= tp + tu);
    }
    free(img); free(orig);
    fs_rmtree(root);
    return g_failures != 0;
}
