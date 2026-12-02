// Stage dialogue blocks: TSV decode, overlay, rebuild, in-place / relocated placement, limits,
// and the [dialogue] mod section (synthetic image, no game data).
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include "check.h"
#include "mod/mod.h"
#include "res/dialogue.h"
#include "res/fsutil.h"
#include "res/lz.h"
#include "res/lzblock.h"
#include "res/stageext.h"

#define IMG 0x180000u
#define PTR(b) (0x7D54u + 3 * (b))
#define SLOT(b) (0x100000u + (unsigned)((b) - 117) * 0x2000)   // where each block sits

// Block = offset array + strings (string 3 shares string 2's offset: an empty-looking shared string).
static uint8_t *make_block(const char *const *strs, int n, size_t *len) {
    uint8_t *b = calloc(1, 0x4000);
    size_t p = (size_t)n * 2;
    for (int i = 0; i < n; i++) {
        size_t l = strlen(strs[i]);
        if (i && !l && !strlen(strs[i - 1])) {      // empty strings share one offset
            b[2 * i] = b[2 * i - 2]; b[2 * i + 1] = b[2 * i - 1];
            continue;
        }
        b[2 * i] = (uint8_t)p; b[2 * i + 1] = (uint8_t)(p >> 8);
        memcpy(b + p, strs[i], l);
        p += l;
        b[p++] = 0;
    }
    *len = p;
    return b;
}

static void set_block(uint8_t *img, int blk, const uint8_t *data, size_t n, int compress) {
    size_t cl;
    uint8_t *c = lz_compress(data, n, &cl);
    (void)compress;
    memset(img + SLOT(blk), 0, 0x2000);
    memcpy(img + SLOT(blk), c, cl);
    free(c);
    unsigned o = SLOT(blk);
    img[PTR(blk)] = (uint8_t)o;
    img[PTR(blk) + 1] = (uint8_t)(0x80 | (o & 0x7FFF) >> 8);
    img[PTR(blk) + 2] = (uint8_t)(o >> 15);
}

static uint8_t *new_img(void) {
    uint8_t *img = calloc(1, IMG);
    // a block whose text repeats so that it compresses well
    const char *t[] = {"Hello hello hello hello hello hello hello hello", "Second line", "", ""};
    size_t n;
    uint8_t *b = make_block(t, 4, &n);
    set_block(img, 117, b, n, 1);
    free(b);
    return img;
}

static char *decode(uint8_t *img, size_t size, int blk) {
    char *t, err[300];
    size_t l;
    if (dialogue_decode(img, size, blk, &t, &l, err, sizeof err) != 0) { fprintf(stderr, "%s\n", err); return NULL; }
    return t;
}

int main(int argc, char **argv) {
    char err[400];
    size_t size = IMG;
    uint8_t *img = new_img();
    uint8_t *orig = malloc(IMG);
    memcpy(orig, img, IMG);

    char *t = decode(img, size, 117);
    CHECK(t && !strcmp(t, "id\ttext\n1\tHello hello hello hello hello hello hello hello\n2\tSecond line\n3\t\n4\t\n"));
    free(t);

    // overlay: replace 2 with something shorter-or-equal: in place, pointer unchanged
    CHECK(dialogue_apply(&img, &size, 117, "id\ttext\n2\tShort{NL}{VAR 01}{20}\n", "t.tsv", err, sizeof err) == 0);
    CHECK(size == IMG && !memcmp(img + PTR(117), orig + PTR(117), 3));
    t = decode(img, size, 117);
    CHECK(t && strstr(t, "\n2\tShort{NL}{VAR 01}{20}\n") && strstr(t, "1\tHello hello") && strstr(t, "\n3\t\n"));
    free(t);

    // shared empty offsets stay shared when untouched
    {
        size_t dl;
        char e[100];
        uint8_t *d = lz_decompress(img + SLOT(117), 0x2000, &dl, NULL, e, sizeof e);
        CHECK(d && d[4] == d[6] && d[5] == d[7]);   // strings 3 and 4 share their empty string
        free(d);
    }

    // a much longer text with distinct content cannot fit in place: relocated to 0x180000
    char big[6000];
    strcpy(big, "id\ttext\n1\t");
    size_t k = strlen(big);
    unsigned r = 99;
    for (int i = 0; i < 1500; i++) { r = r * 1103515245u + 12345u; big[k++] = (char)('a' + (r >> 16) % 26); if (i % 28 == 27) { memcpy(big + k, "{NL}", 4); k += 4; } }
    big[k++] = '\n'; big[k] = 0;
    CHECK(dialogue_apply(&img, &size, 117, big, "big.tsv", err, sizeof err) == 0);
    CHECK(size == 0x200000);
    CHECK(img[PTR(117) + 2] == 0x30 && img[PTR(117)] == 0 && img[PTR(117) + 1] == 0x80);
    CHECK(img[0x1FFFFF] == img[0x17FFFF]);       // untouched expansion area keeps the old mirror
    t = decode(img, size, 117);
    CHECK(t && strstr(t, "\n2\tShort{NL}{VAR 01}{20}\n") && strstr(t, "{NL}") != NULL && strlen(t) > 1500);
    free(t);

    // a second relocation goes after the first, never across a 0x8000 boundary
    uint8_t *b2 = NULL;
    {
        const char *t2[] = {"one", "two"};
        size_t n2;
        b2 = make_block(t2, 2, &n2);
        set_block(img, 118, b2, n2, 1);
    }
    free(b2);
    CHECK(dialogue_apply(&img, &size, 118, big, "big.tsv", err, sizeof err) == 0);
    unsigned a1 = (img[PTR(117) + 2] << 15) | (img[PTR(117) + 1] & 0x7F) << 8 | img[PTR(117)];
    unsigned a2 = (img[PTR(118) + 2] << 15) | (img[PTR(118) + 1] & 0x7F) << 8 | img[PTR(118)];
    CHECK(a1 == 0x180000 && a2 > a1 && (a2 >> 15) == ((a2 + 100) >> 15) && a2 >= 0x180000);
    t = decode(img, size, 118);
    CHECK(t && strstr(t, "\n2\ttwo\n"));
    free(t);

    // relocated block edited again: fits its current space -> in place at the same pointer
    unsigned p117 = img[PTR(117)] | img[PTR(117) + 1] << 8;
    CHECK(dialogue_apply(&img, &size, 117, "id\ttext\n2\tagain\n", "again.tsv", err, sizeof err) == 0);
    CHECK((img[PTR(117)] | img[PTR(117) + 1] << 8) == p117);
    t = decode(img, size, 117);
    CHECK(t && strstr(t, "\n2\tagain\n"));
    free(t);

    // a block past DLG_ORIG_MAX (8449 bytes) is stored uncompressed (csize 0) for the engine to serve; it reads back
    // the same and a later edit that brings it under the limit stores it compressed again
    {
        static char grown[16000];
        size_t g = (size_t)sprintf(grown, "id\ttext\n1\t");
        unsigned q = 7;
        for (int i = 0; i < 9300; i++) { q = q * 1103515245u + 12345u; grown[g++] = (char)('a' + (q >> 16) % 26); }
        g += (size_t)sprintf(grown + g, "\n2\tlast line\n");
        CHECK(dialogue_apply(&img, &size, 117, grown, "grown.tsv", err, sizeof err) == 0);
        unsigned at = (img[PTR(117) + 2] << 15) | (img[PTR(117) + 1] & 0x7F) << 8 | img[PTR(117)];
        unsigned sz = img[at] | img[at + 1] << 8;
        CHECK(sz > DLG_ORIG_MAX && img[at + 2] == 0 && img[at + 3] == 0 && (at & 0x7FFF) + 4 + sz <= 0x8000);
        t = decode(img, size, 117);
        CHECK(t && strstr(t, "\n2\tlast line\n") && strlen(t) > 9300);
        free(t);
        CHECK(dialogue_apply(&img, &size, 117, "id\ttext\n1\tsmall\n", "small.tsv", err, sizeof err) == 0);
        at = (img[PTR(117) + 2] << 15) | (img[PTR(117) + 1] & 0x7F) << 8 | img[PTR(117)];
        CHECK((img[at + 2] | img[at + 3]) != 0 || (img[at] | img[at + 1] << 8) <= DLG_ORIG_MAX);
        t = decode(img, size, 117);
        CHECK(t && strstr(t, "\n1\tsmall\n") && strstr(t, "\n2\tlast line\n"));
        free(t);
    }

    // OGRE-88: the dialogue of a [new_stage] over 8449 bytes is stored uncompressed in the added area; the block pointer
    // shadow points there; past the limit the error names the file and the bytes too many
    {
        static char big_dlg[40000];
        char dir[] = "/tmp/ogre_dlg88_XXXXXX", p[400];
        CHECK(mkdtemp(dir) != NULL);
        for (int pass = 0; pass < 2; pass++) {
            size_t g = (size_t)sprintf(big_dlg, "id\ttext\n1\t");
            unsigned q = 7;
            int n = pass ? 33000 : 9300;
            for (int i = 0; i < n; i++) { q = q * 1103515245u + 12345u; big_dlg[g++] = (char)('a' + (q >> 16) % 26); }
            g += (size_t)sprintf(big_dlg + g, "\n2\tlast line\n");
            snprintf(p, sizeof p, "%s/d.tsv", dir);
            FILE *f = fopen(p, "wb");
            CHECK(f != NULL);
            fputs(big_dlg, f);
            fclose(f);
            lzblock_extra_reset();
            stageext_reset();
            CHECK(stageext_load(dir, "mods/t/stage.ini", "[stage]\nbase = 0\ndialogue = d.tsv\n", 30, "mods/t/mod.ini:3", err, sizeof err) == 0);
            uint8_t *im2 = malloc(size);
            memcpy(im2, img, size);
            size_t sz2 = size;
            int rc = stageext_finalize(&g_stageext[0], &im2, &sz2, err, sizeof err);
            if (!pass) {
                uint8_t v[3];
                CHECK(rc == 0 && g_stageext[0].has_dlg_ptr);
                memcpy(v, g_stageext[0].dlg_ptr, 3);
                unsigned at = ((unsigned)v[2] << 15) | (v[1] & 0x7Fu) << 8 | v[0];
                unsigned bs = im2[at] | im2[at + 1] << 8;
                CHECK(v[2] >= 0x30 && (v[1] & 0x80) && bs > DLG_ORIG_MAX && im2[at + 2] == 0 && im2[at + 3] == 0);
            } else {
                CHECK(rc == -1 && strstr(err, "d.tsv") && strstr(err, "limit is 32764") && strstr(err, "bytes too many"));
            }
            free(im2);
        }
    }

    // errors leave the image untouched
    uint8_t *snap = malloc(size);
    memcpy(snap, img, size);
    CHECK(dialogue_apply(&img, &size, 117, "id\ttext\n9\tx\n", "e.tsv", err, sizeof err) == -1 && strstr(err, "e.tsv:2:") && strstr(err, "1..4"));
    CHECK(dialogue_apply(&img, &size, 117, "id\ttext\n1\tok\n2\t{BOGUS}\n", "e.tsv", err, sizeof err) == -1 && strstr(err, "e.tsv:3:"));
    CHECK(dialogue_apply(&img, &size, 117, "id\ttext\n1\ta{END}b\n", "e.tsv", err, sizeof err) == -1 && strstr(err, "e.tsv:2:") && strstr(err, "END"));
    CHECK(dialogue_apply(&img, &size, 117, "id\ttext\n1\ta\n1\tb\n", "e.tsv", err, sizeof err) == -1 && strstr(err, "e.tsv:3:") && strstr(err, "duplicate"));
    CHECK(dialogue_apply(&img, &size, 117, "id\tfoo\n", "e.tsv", err, sizeof err) == -1 && strstr(err, "e.tsv:1:") && strstr(err, "header"));
    CHECK(dialogue_apply(&img, &size, 116, "id\ttext\n", "e.tsv", err, sizeof err) == -1 && strstr(err, "117..152"));
    // too large: random text beyond the decompressed limit
    char *huge = malloc(DLG_MAX_SIZE * 8 + 100);
    strcpy(huge, "id\ttext\n1\t");
    k = strlen(huge);
    for (int i = 0; i < DLG_MAX_SIZE + 50; i++) huge[k++] = (char)('a' + i % 26);
    huge[k++] = '\n'; huge[k] = 0;
    CHECK(dialogue_apply(&img, &size, 117, huge, "huge.tsv", err, sizeof err) == -1 && strstr(err, "huge.tsv") && strstr(err, "limit") && strstr(err, "bytes too many"));
    CHECK(!memcmp(snap, img, size));
    free(huge);
    free(snap);

    // expansion area full: a fake block fills the end of it
    {
        img[PTR(120)] = 0x00; img[PTR(120) + 1] = 0xF8; img[PTR(120) + 2] = 0x3F;   // 0x1FF800
        img[0x1FF800] = 0xF0; img[0x1FF801] = 0x07; img[0x1FF802] = 0; img[0x1FF803] = 0;   // raw, 0x7F0 bytes
        const char *tt[] = {"a", "b"};
        size_t nn;
        uint8_t *bb = make_block(tt, 2, &nn);
        set_block(img, 121, bb, nn, 1);
        free(bb);
        CHECK(dialogue_apply(&img, &size, 121, big, "full.tsv", err, sizeof err) == -1 && strstr(err, "full.tsv") && strstr(err, "full"));
    }
    free(img);
    free(orig);

    // [dialogue] section in a mod
    char root[1024];
    snprintf(root, sizeof root, "%s.tmp", argv[0]);
    fs_rmtree(root);
    char d[1100];
    snprintf(d, sizeof d, "%s/m", root);
    fs_mkdir_p(d);
    char p[1200];
    snprintf(p, sizeof p, "%s/mod.ini", d);
    FILE *f = fopen(p, "wb");
    fputs("[mod]\n[dialogue]\nfile = d.tsv\nblock = 117\n", f);
    fclose(f);
    snprintf(p, sizeof p, "%s/d.tsv", d);
    f = fopen(p, "wb");
    fputs("id\ttext\n1\tFrom the mod\n", f);
    fclose(f);
    img = new_img();
    size = IMG;
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == 0);
    t = decode(img, size, 117);
    CHECK(t && strstr(t, "1\tFrom the mod\n2\tSecond line"));
    free(t);
    snprintf(p, sizeof p, "%s/mod.ini", d);
    f = fopen(p, "wb");
    fputs("[mod]\n[dialogue]\nfile = d.tsv\nblock = 500\n", f);
    fclose(f);
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "mod.ini:2:") && strstr(err, "block"));
    f = fopen(p, "wb");
    fputs("[mod]\n[dialogue]\nfile = d.tsv\n", f);
    fclose(f);
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "needs 'file' and 'block'"));
    free(img);
    fs_rmtree(root);
    return g_failures != 0;
}
