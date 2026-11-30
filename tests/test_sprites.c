// New battle sheets and map sprites for mods (OGRE-69): added LZ blocks in the expansion area, map sprite rows, errors and
// the class check (synthetic image, no game data).
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "mod/mod.h"
#include "res/fsutil.h"
#include "res/classext.h"
#include "res/lz.h"
#include "res/lzblock.h"
#include "res/png.h"
#include "res/sprites.h"

#define IMG 0x180000u

static uint8_t *make_png(int w, int h, uint8_t (*f)(int x, int y), size_t *len) {
    uint8_t *px = malloc((size_t)w * h), *out;
    uint32_t pal[16];
    char e[200];
    for (int i = 0; i < 16; i++) pal[i] = (uint32_t)i * 0x111111u;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) px[y * w + x] = f(x, y);
    if (png_encode_indexed(&out, len, px, w, h, pal, 16, e, sizeof e) != 0) { free(px); return NULL; }
    free(px);
    return out;
}
static uint8_t pat_map(int x, int y) { return x == 0 && y == 0 ? 5 : x == 8 && y == 0 ? 3 : x == 0 && y == 8 ? 15 : x == 15 && y == 15 ? 1 : 0; }
static uint8_t pat_sheet(int x, int y) { return (uint8_t)(((x / 8) * 3 + (y / 8)) % 16); }
static uint8_t pat_sheet2(int x, int y) { return (uint8_t)(((x * 7 + y * 13) ^ (x >> 2)) % 16); }
static uint8_t pat_bust(int x, int y) { return (uint8_t)((x == 0 && y == 0) ? 1 : (x == 63 && y == 63) ? 9 : (x == 8 && y == 0) ? 3 : 0); }
static uint8_t pat_big(int x, int y) { return (uint8_t)(x * 31 + y * 17 + (x * y)) & 15; }

// decode the added block of sheet id from the image
static uint8_t *sheet_data(uint8_t *img, size_t size, int id, size_t *n) {
    uint32_t bank, addr;
    if (sprites_sheet_pointer(id, &bank, &addr) != 0) return NULL;
    size_t off = (size_t)bank * 0x8000 + (addr - 0x8000), used;
    char e[200];
    uint8_t *d = lz_decompress(img + off, size - off, n, &used, e, sizeof e);
    return d;
}

int main(int argc, char **argv) {
    (void)argc;
    uint8_t *img = calloc(1, IMG);
    size_t size = IMG, plen;
    char err[600];
    sprites_reset();
    CHECK(!sprites_any_sheet() && !sprites_sheet_defined(50) && !sprites_map_defined(52));

    // ---- map sprite 52 = sprite index 51: tile 0xC6 of the sheet at 0x52000
    uint8_t *png = make_png(16, 16, pat_map, &plen);
    CHECK(sprites_apply_map(&img, &size, 52, png, plen, "m.png", err, sizeof err) == 0);
    size_t o = 0x52000 + 0xC6 * 32;
    CHECK(o == 0x538C0);
    CHECK(img[o] == 0x80 && img[o + 1] == 0x00 && img[o + 16] == 0x80 && img[o + 17] == 0x00);   // pixel (0,0) = 5 = 0101
    CHECK(img[o + 32] == 0x80 && img[o + 32 + 1] == 0x80 && img[o + 32 + 16] == 0x00);           // pixel (8,0) = 3: planes 0 and 1
    CHECK(img[o + 0x200] == 0x80 && img[o + 0x200 + 1] == 0x80 && img[o + 0x200 + 16] == 0x80 && img[o + 0x200 + 17] == 0x80);   // (0,8) = 15
    CHECK(img[o + 0x200 + 32 + 14] == 0x01 && size == IMG);                                       // (15,15) = 1: bottom right tile row 7
    CHECK(sprites_map_defined(52) && !sprites_map_defined(53));
    CHECK(sprites_apply_map(&img, &size, 52, png, plen, "m.png", err, sizeof err) == 0);          // again: same slot is allowed
    CHECK(sprites_apply_map(&img, &size, 51, png, plen, "m.png", err, sizeof err) != 0 && strstr(err, "52..61"));
    CHECK(sprites_apply_map(&img, &size, 62, png, plen, "m.png", err, sizeof err) != 0);
    img[0x52000 + 0xC8 * 32 + 5] = 7;                                                             // slot 53 is not empty
    CHECK(sprites_apply_map(&img, &size, 53, png, plen, "m.png", err, sizeof err) != 0 && strstr(err, "not empty"));
    free(png);
    png = make_png(16, 8, pat_map, &plen);
    CHECK(sprites_apply_map(&img, &size, 54, png, plen, "m.png", err, sizeof err) != 0 && strstr(err, "16x16"));
    free(png);
    CHECK(sprites_apply_map(&img, &size, 54, (const uint8_t *)"not a png at all, no, not a png", 31, "m.png", err, sizeof err) != 0);
    uint8_t before[0x40];
    memcpy(before, img + 0x52000, sizeof before);

    // ---- battle sheet 50
    png = make_png(128, 64, pat_sheet, &plen);
    CHECK(sprites_apply_sheet(&img, &size, 50, png, plen, "s.png", err, sizeof err) == 0);
    CHECK(size == LZB_EXPANSION_END && sprites_any_sheet() && sprites_sheet_defined(50) && !sprites_sheet_defined(51));
    size_t n;
    uint8_t *d = sheet_data(img, size, 50, &n);
    CHECK(d && n == 4096);
    // tile 1 (x 8..15, y 0..7) has colour 3, tile 16 (x 0..7, y 8..15) colour 1: low plane bits of row 0
    CHECK(d && d[32] == 0xFF && d[33] == 0xFF && d[48] == 0x00 && d[32 + 16] == 0x00);
    CHECK(d && d[16 * 32] == 0xFF && d[16 * 32 + 1] == 0x00);
    free(d);
    uint32_t bank, addr;
    CHECK(sprites_sheet_pointer(50, &bank, &addr) == 0 && bank == 0x30 && addr >= 0x8000);
    CHECK(sprites_sheet_pointer(51, &bank, &addr) != 0);
    size_t off50, used;
    CHECK(lzblock_extra_offset(0, &off50) == 0 && off50 == 0x180000);
    free(png);

    // a second sheet follows the first; the first is replaced in place when it fits, moved when it does not
    png = make_png(128, 80, pat_sheet2, &plen);
    CHECK(sprites_apply_sheet(&img, &size, 52, png, plen, "s2.png", err, sizeof err) == 0);
    d = sheet_data(img, size, 52, &n);
    CHECK(d && n == 5120);
    free(d);
    size_t off52;
    CHECK(lzblock_extra_offset(1, &off52) == 0 && off52 > off50);
    free(png);
    png = make_png(128, 64, pat_sheet, &plen);
    CHECK(sprites_apply_sheet(&img, &size, 50, png, plen, "s.png", err, sizeof err) == 0);        // same data: stays
    size_t off_now;
    CHECK(lzblock_extra_offset(0, &off_now) == 0 && off_now == off50);
    free(png);
    png = make_png(128, 168, pat_big, &plen);                                                     // noisy and bigger: moves
    CHECK(sprites_apply_sheet(&img, &size, 50, png, plen, "big.png", err, sizeof err) == 0);
    CHECK(lzblock_extra_offset(0, &off_now) == 0 && off_now > off52);
    d = sheet_data(img, size, 50, &n);
    CHECK(d && n == 128 / 8 * (168 / 8) * 32);
    free(d);
    d = sheet_data(img, size, 52, &n);                                                            // the other sheet is intact
    CHECK(d && n == 5120);
    free(d);
    free(png);
    (void)used;

    // ---- errors leave the image as it was
    uint8_t *copy = malloc(size);
    memcpy(copy, img, size);
    png = make_png(128, 60, pat_sheet, &plen);
    CHECK(sprites_apply_sheet(&img, &size, 51, png, plen, "s.png", err, sizeof err) != 0 && strstr(err, "128 wide"));
    free(png);
    png = make_png(64, 64, pat_sheet, &plen);
    CHECK(sprites_apply_sheet(&img, &size, 51, png, plen, "s.png", err, sizeof err) != 0);
    free(png);
    png = make_png(128, 64, pat_sheet, &plen);
    CHECK(sprites_apply_sheet(&img, &size, 49, png, plen, "s.png", err, sizeof err) != 0 && strstr(err, "50..65"));
    CHECK(sprites_apply_sheet(&img, &size, 66, png, plen, "s.png", err, sizeof err) != 0);
    free(png);
    CHECK(memcmp(copy, img, size) == 0);
    free(copy);
    CHECK(memcmp(before, img + 0x52000, sizeof before) == 0);

    // ---- classes name sheets and map sprites: undefined ones are an error that names the row
    static ClassExt x;
    memset(&x, 0, sizeof x);
    x.n = 2;
    strcpy(x.src[0], "mods/a/classes.tsv:2");
    strcpy(x.src[1], "mods/a/classes.tsv:3");
    CHECK(sprites_check_classes(&x, err, sizeof err) == 0);
    x.has_own[CLASSEXT_OWN_SPRITE][0] = 1; x.own[CLASSEXT_OWN_SPRITE][0] = 12;                    // a game sheet
    x.has_own[CLASSEXT_OWN_MAPSPRITE][0] = 1; x.own[CLASSEXT_OWN_MAPSPRITE][0] = 13;
    CHECK(sprites_check_classes(&x, err, sizeof err) == 0);
    x.has_own[CLASSEXT_OWN_SPRITE][1] = 1; x.own[CLASSEXT_OWN_SPRITE][1] = 50;
    x.has_own[CLASSEXT_OWN_MAPSPRITE][1] = 1; x.own[CLASSEXT_OWN_MAPSPRITE][1] = 52;
    CHECK(sprites_check_classes(&x, err, sizeof err) == 0);
    x.own[CLASSEXT_OWN_SPRITE][1] = 53;
    CHECK(sprites_check_classes(&x, err, sizeof err) != 0 && strstr(err, "classes.tsv:3") && strstr(err, "sprite 53"));
    x.own[CLASSEXT_OWN_SPRITE][1] = 50;
    x.own[CLASSEXT_OWN_MAPSPRITE][1] = 55;
    CHECK(sprites_check_classes(&x, err, sizeof err) != 0 && strstr(err, "map_sprite 55"));

    // ---- reset forgets everything
    sprites_reset();
    CHECK(!sprites_any_sheet() && !sprites_sheet_defined(50) && !sprites_map_defined(52));
    CHECK(lzblock_extra_offset(0, &off_now) != 0);
    free(img);
    img = NULL;

    // ---- mod sections: [sprite_sheet] and [map_sprite] with a classes row that names them; --check-mods lists them
    {
        char root[1024], p[1300];
        snprintf(root, sizeof root, "%s.tmp", argv[0]);
        fs_rmtree(root);
        snprintf(p, sizeof p, "%s/m", root);
        fs_mkdir_p(p);
        uint8_t *a = make_png(128, 64, pat_sheet, &plen), *b = make_png(16, 16, pat_map, &plen);
        size_t alen;
        free(a);
        a = make_png(128, 64, pat_sheet, &alen);
        const struct { const char *name; const uint8_t *d; size_t n; } files[] = { { "sheet.png", a, alen }, { "map.png", b, plen } };
        for (int i = 0; i < 2; i++) {
            snprintf(p, sizeof p, "%s/m/%s", root, files[i].name);
            FILE *f = fopen(p, "wb");
            fwrite(files[i].d, 1, files[i].n, f);
            fclose(f);
        }
        free(a); free(b);
        const TableSchema *cs = schema_find("classes");
        const TableSchema *const sl[] = { cs };
        const char *ini = "[mod]\nname = m\n[table]\nfile = c.tsv\nschema = classes\n[sprite_sheet]\nid = 50\nfile = sheet.png\n[map_sprite]\nslot = 52\nfile = map.png\n";
        const char *row = "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tsprite\tmap_sprite\n126\tZOLA\t300\t5\t6\t7\t8\t9\t10\t1\t%d\t%d\n";
        char text[600];
        size_t csz = 0x90000;
        uint8_t *cp;
        const int cases[][2] = { { 50, 52 }, { 51, 52 }, { 50, 53 } };
        for (int k = 0; k < 3; k++) {
            snprintf(p, sizeof p, "%s/m/mod.ini", root);
            FILE *f = fopen(p, "wb");
            fputs(ini, f);
            fclose(f);
            snprintf(p, sizeof p, "%s/m/c.tsv", root);
            snprintf(text, sizeof text, row, cases[k][0], cases[k][1]);
            f = fopen(p, "wb");
            fputs(text, f);
            fclose(f);
            cp = calloc(1, csz = 0x90000);
            ModReport rep;
            int rc = mod_apply_all_report(root, sl, 1, &cp, &csz, &rep, err, sizeof err);
            if (k == 0) {
                CHECK(rc == 0 && sprites_sheet_defined(50) && sprites_map_defined(52) && g_classext.n == 1);
                CHECK(g_classext.own[CLASSEXT_OWN_SPRITE][0] == 50 && g_classext.own[CLASSEXT_OWN_MAPSPRITE][0] == 52);
                int sheet = 0, slot = 0;
                for (int i = 0; i < rep.nt; i++) {
                    sheet += !strcmp(rep.t[i].group, "sprite_sheet") && !strcmp(rep.t[i].item, "sheet 50");
                    slot += !strcmp(rep.t[i].group, "map_sprite") && !strcmp(rep.t[i].item, "slot 52");
                }
                CHECK(sheet == 1 && slot == 1);
            } else if (k == 1) {
                CHECK(rc == -1 && strstr(err, "c.tsv:2") && strstr(err, "sprite 51 is not defined"));
            } else {
                CHECK(rc == -1 && strstr(err, "map_sprite 53 is not defined"));
            }
            mod_report_free(&rep);
            free(cp);
        }
        snprintf(p, sizeof p, "%s/m/mod.ini", root);
        FILE *f = fopen(p, "wb");
        fputs("[mod]\nname = m\n[sprite_sheet]\nid = abc\nfile = sheet.png\n", f);
        fclose(f);
        cp = calloc(1, csz = 0x90000);
        ModReport rep;
        CHECK(mod_apply_all_report(root, sl, 1, &cp, &csz, &rep, err, sizeof err) == -1 && rep.nerr == 1 && strstr(rep.errors[0], "id must be a number"));
        mod_report_free(&rep);
        free(cp);
        fs_rmtree(root);
        sprites_reset();
    }

    // ---- portrait busts (OGRE-70): ids 80..127, 4 per sheet block, palette row from the PNG
    {
        uint8_t *bi = calloc(1, IMG);
        size_t bsz = IMG, blen, n2;
        sprites_reset();
        CHECK(!sprites_any_bust() && !sprites_bust_defined(80));
        uint8_t *bp = make_png(64, 64, pat_bust, &blen);
        CHECK(sprites_apply_bust(&bi, &bsz, 80, bp, blen, "b.png", err, sizeof err) == 0);
        CHECK(sprites_any_bust() && sprites_bust_defined(80) && !sprites_bust_defined(81) && !sprites_any_sheet());
        CHECK(sprites_apply_bust(&bi, &bsz, 83, bp, blen, "b.png", err, sizeof err) == 0);   // same sheet, quarter 3
        uint32_t bank, addr;
        CHECK(sprites_bust_pointer(80, &bank, &addr) == 0 && addr >= 0x8000 && bank == 0x30);
        uint32_t bank3, addr3;
        CHECK(sprites_bust_pointer(83, &bank3, &addr3) == 0 && bank3 == bank && addr3 == addr);   // one block for ids 80..83
        CHECK(sprites_bust_pointer(81, &bank3, &addr3) != 0);
        size_t off = (size_t)bank * 0x8000 + (addr - 0x8000), used;
        uint8_t *d = lz_decompress(bi + off, bsz - off, &n2, &used, err, sizeof err);
        CHECK(d && n2 == 8192);
        // quarter 0: pixel (0,0) = 1 in tile 0; pixel (8,0) = 3 in tile 1. Quarter 3 starts at tile row 8, column 8 = tile 136
        CHECK(d && d[0] == 0x80 && d[1] == 0x00 && d[32] == 0x80 && d[33] == 0x80);
        CHECK(d && d[136 * 32] == 0x80 && d[136 * 32 + 1] == 0x00);
        // pixel (63,63) of quarter 0 = 9 (1001): tile (7,7) of the sheet, last row, last pixel: planes 0 and 3
        CHECK(d && d[(7 * 16 + 7) * 32 + 14] == 0x01 && d[(7 * 16 + 7) * 32 + 15] == 0x00 && d[(7 * 16 + 7) * 32 + 30] == 0x00 &&
              d[(7 * 16 + 7) * 32 + 31] == 0x01);
        free(d);
        uint8_t row[32];
        CHECK(sprites_bust_palette(80, row) == 0 && row[0] == 0 && row[1] == 0 && row[2] == 0x42 && row[3] == 0x08);   // colour 1 = #111111
        CHECK(sprites_bust_palette(127, row) != 0);
        free(bp);
        // errors leave the image as it was
        uint8_t *copy = malloc(bsz);
        memcpy(copy, bi, bsz);
        bp = make_png(64, 32, pat_bust, &blen);
        CHECK(sprites_apply_bust(&bi, &bsz, 84, bp, blen, "b.png", err, sizeof err) != 0 && strstr(err, "b.png") && strstr(err, "64x64"));
        free(bp);
        bp = make_png(64, 64, pat_bust, &blen);
        CHECK(sprites_apply_bust(&bi, &bsz, 79, bp, blen, "b.png", err, sizeof err) != 0 && strstr(err, "80..127"));
        CHECK(sprites_apply_bust(&bi, &bsz, 128, bp, blen, "b.png", err, sizeof err) != 0);
        CHECK(sprites_apply_bust(&bi, &bsz, 84, (const uint8_t *)"not a png at all, no, not a png", 31, "b.png", err, sizeof err) != 0);
        CHECK(memcmp(copy, bi, bsz) == 0 && !sprites_bust_defined(84));
        free(copy);
        free(bp);

        // [bust] in mod.ini: the error names mod.ini and the line
        char root[1024], p[1300];
        snprintf(root, sizeof root, "%s.btmp", argv[0]);
        fs_rmtree(root);
        snprintf(p, sizeof p, "%s/m", root);
        fs_mkdir_p(p);
        bp = make_png(64, 64, pat_bust, &blen);
        uint8_t *small = make_png(32, 64, pat_bust, &n2);
        snprintf(p, sizeof p, "%s/m/bust.png", root);
        FILE *f = fopen(p, "wb");
        fwrite(bp, 1, blen, f);
        fclose(f);
        snprintf(p, sizeof p, "%s/m/small.png", root);
        f = fopen(p, "wb");
        fwrite(small, 1, n2, f);
        fclose(f);
        free(bp);
        free(small);
        const TableSchema *cs = schema_find("classes");
        const TableSchema *const sl[] = { cs };
        const struct { const char *ini; int ok; const char *msg; } cases[] = {
            { "[mod]\nname = m\n[bust]\nid = 81\nfile = bust.png\n", 1, NULL },
            { "[mod]\nname = m\n[bust]\nid = 200\nfile = bust.png\n", 0, "mod.ini:3: unknown bust id 200" },
            { "[mod]\nname = m\n\n[bust]\nid = 30\nfile = bust.png\n", 0, "mod.ini:4: unknown bust id 30" },
            { "[mod]\nname = m\n[bust]\nid = 82\nfile = small.png\n", 0, "mod.ini:3: mods/m/small.png: image is 32x64" },
            { "[mod]\nname = m\n[bust]\nid = x\nfile = bust.png\n", 0, "id must be a number" },
        };
        for (int k = 0; k < 5; k++) {
            snprintf(p, sizeof p, "%s/m/mod.ini", root);
            f = fopen(p, "wb");
            fputs(cases[k].ini, f);
            fclose(f);
            size_t csz = 0x90000;
            uint8_t *cp = calloc(1, csz);
            ModReport rep;
            int rc = mod_apply_all_report(root, sl, 1, &cp, &csz, &rep, err, sizeof err);
            if (cases[k].ok) {
                int listed = 0;
                for (int i = 0; i < rep.nt; i++) listed += !strcmp(rep.t[i].group, "bust") && !strcmp(rep.t[i].item, "bust 81");
                CHECK(rc == 0 && sprites_bust_defined(81) && listed == 1);
            } else {
                CHECK(rc == -1 && rep.nerr == 1 && strstr(rep.errors[0], cases[k].msg));
            }
            mod_report_free(&rep);
            free(cp);
        }
        fs_rmtree(root);
        sprites_reset();
        CHECK(!sprites_any_bust());
        free(bi);
    }
    return g_failures != 0;
}
