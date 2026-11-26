// Graphics blocks: tile conversion, palettes, pack export, PNG import, LZ block storage and the
// [graphics] mod section (synthetic image, no game data).
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "mod/mod.h"
#include "res/fsutil.h"
#include "res/gfx.h"
#include "res/lz.h"
#include "res/lzblock.h"
#include "res/png.h"

#define IMG 0x180000u

enum { A4, B2, C4, M7, E8, CLS, BAD, NBLK };
static const GfxBlock tbl[NBLK] = {
    { "a4", 0, 0, GFX_4BPP, 640, GFX_PAL_NONE, 0, 0 },                 // master 0, 20 tiles (sheet 128x16)
    { "b2", -1, 0x90000, GFX_2BPP, 53, GFX_PAL_NONE, 0, 0 },           // offset block, partial last tile
    { "c4", 1, 0, GFX_4BPP, 128, GFX_PAL_ROM, 0x2000, 3 },            // master 1, 4 tiles, ROM palette
    { "m7", 3, 0, GFX_MODE7, 138, GFX_PAL_NONE, 0, 0 },                // 3 tiles, partial
    { "e8", 4, 0, GFX_8BPP, 17 * 64, GFX_PAL_NONE, 0, 0 },             // 17 tiles
    { "cls", 1, 0, GFX_4BPP, 128, GFX_PAL_CLASS, 0, 0 },  // master 1: palette of the lowest class using it
    { "bad", 1, 0, GFX_4BPP, 128, GFX_PAL_ROM, 0x17FFFF, 3 },         // palette outside the image
};

static unsigned g_rs = 12345;
static uint8_t rnd(void) { g_rs = g_rs * 1103515245u + 12345u; return (uint8_t)(g_rs >> 16); }

static size_t blk_off(int i) { return 0x100000u + (size_t)i * 0x10000; }
static void set_ptr(uint8_t *img, int m, size_t o) {
    img[0x7B50 + 3 * m] = (uint8_t)o;
    img[0x7B50 + 3 * m + 1] = (uint8_t)(0x80 | (o & 0x7FFF) >> 8);
    img[0x7B50 + 3 * m + 2] = (uint8_t)(o >> 15);
}
// raw=1: random data stored uncompressed (csize 0); raw=0: zeros, compressed.
static void put_block(uint8_t *img, size_t off, size_t n, int raw) {
    if (raw) {
        img[off] = (uint8_t)n; img[off + 1] = (uint8_t)(n >> 8); img[off + 2] = img[off + 3] = 0;
        for (size_t i = 0; i < n; i++) img[off + 4 + i] = rnd();
    } else {
        uint8_t *z = calloc(1, n);
        size_t cl;
        uint8_t *c = lz_compress(z, n, &cl);
        memcpy(img + off, c, cl);
        free(c); free(z);
    }
}
static uint8_t *new_img(int raw) {
    uint8_t *img = calloc(1, IMG);
    for (size_t i = 0x100000; i < IMG; i++) img[i] = rnd();     // mirrored area content
    put_block(img, blk_off(0), 640, raw);  set_ptr(img, 0, blk_off(0));
    put_block(img, blk_off(1), 128, raw);  set_ptr(img, 1, blk_off(1));
    put_block(img, blk_off(3), 138, raw);  set_ptr(img, 3, blk_off(3));
    put_block(img, blk_off(4), 17 * 64, raw); set_ptr(img, 4, blk_off(4));
    put_block(img, 0x90000, 53, raw);
    img[0x2000] = 0x1F; img[0x2001] = 0x00;       // red
    img[0x2002] = 0xE0; img[0x2003] = 0x03;       // green
    img[0x2004] = 0x00; img[0x2005] = 0x7C;       // blue
    // class palettes: classes 5 and 3 use sheet 1 (3 is lower); class 3 = set 1, ramp b 2, ramp a 3
    img[0xE357 + 3] = 1; img[0xE357 + 5] = 1; img[0xE357 + 4] = 9;
    img[0xE523 + 2 * 2] = (uint8_t)(1 | 2 << 5); img[0xE523 + 2 * 2 + 1] = (uint8_t)((1 | 2 << 5 | 3 << 10) >> 8);
    for (int i = 0; i < 5; i++) {
        img[0x25DAD + 10 * 3 + 2 * i] = (uint8_t)(i + 1);          // ramp a: red 1..5
        img[0x25DAD + 10 * 2 + 2 * i] = 0xE0; img[0x25DAD + 10 * 2 + 2 * i + 1] = 0x03;   // ramp b: green
    }
    for (int i = 0; i < 3; i++) { img[0x25EED + 6 * 1 + 2 * i] = 0x00; img[0x25EED + 6 * 1 + 2 * i + 1] = 0x7C; }   // set: blue
    return img;
}
static uint8_t *load(const uint8_t *img, size_t size, LzRef r, size_t *n) {
    char e[200];
    uint8_t *d = lzblock_load(img, size, r, NULL, n, NULL, e, sizeof e);
    if (!d) fprintf(stderr, "load: %s\n", e);
    return d;
}
static uint8_t *encode_png(const GfxBlock *g, const uint8_t *idx, size_t *len) {
    uint32_t pal[256];
    int n, w, h;
    char e[200];
    uint8_t *img0 = calloc(1, IMG), *out = NULL;
    img0[0x2000] = 0x1F;
    gfx_sheet_size(g, &w, &h);
    (void)gfx_palette(g, img0, IMG, pal, &n, e, sizeof e);
    CHECK(png_encode_indexed(&out, len, idx, w, h, pal, n, e, sizeof e) == 0);
    free(img0);
    return out;
}

static void roundtrip(const GfxBlock *g) {
    char e[200];
    int w, h;
    gfx_sheet_size(g, &w, &h);
    uint8_t *t = malloc(g->size), *t2 = malloc(g->size), *idx = malloc((size_t)w * h);
    for (uint32_t i = 0; i < g->size; i++) t[i] = rnd();
    gfx_tiles_to_image(g, t, idx);
    memset(t2, 0xAA, g->size);
    CHECK(gfx_image_to_tiles(g, idx, t2, e, sizeof e) == 0);
    CHECK(!memcmp(t, t2, g->size));
    free(t); free(t2); free(idx);
}

int main(int argc, char **argv) {
    char err[600];
    int w, h;
    gfx_set_table(tbl, NBLK);

    // sheet sizes, format helpers
    gfx_sheet_size(&tbl[A4], &w, &h); CHECK(w == 128 && h == 16);
    gfx_sheet_size(&tbl[B2], &w, &h); CHECK(w == 32 && h == 8);
    gfx_sheet_size(&tbl[M7], &w, &h); CHECK(w == 24 && h == 8);
    gfx_sheet_size(&tbl[E8], &w, &h); CHECK(w == 128 && h == 16);
    CHECK(gfx_bpp(GFX_2BPP) == 2 && gfx_bpp(GFX_4BPP) == 4 && gfx_bpp(GFX_8BPP) == 8 && gfx_bpp(GFX_MODE7) == 8);
    CHECK(gfx_tile_bytes(GFX_2BPP) == 16 && gfx_tile_bytes(GFX_4BPP) == 32 && gfx_tile_bytes(GFX_MODE7) == 64);
    CHECK(gfx_find("c4") == &tbl[C4] && !gfx_find("nope"));
    { int n; CHECK(gfx_blocks(&n) == tbl && n == NBLK); }

    // 1. round trips (incl. partial last tile, < 16 tiles)
    for (int i = 0; i < NBLK; i++) roundtrip(&tbl[i]);
    {   // multi-row sheet, whole tiles
        GfxBlock g2 = { "x", -1, 0, GFX_2BPP, 16 * 40, GFX_PAL_NONE, 0, 0 };
        roundtrip(&g2);
        GfxBlock g7 = { "y", -1, 0, GFX_MODE7, 64 * 33, GFX_PAL_NONE, 0, 0 };
        roundtrip(&g7);
    }
    {   // known 2bpp tile: pixel0 = plane0 bit7 | plane1 bit7 ... ; row 1 all 3
        uint8_t t[53] = {0}, idx[32 * 8];
        t[0] = 0x80; t[1] = 0x40; t[2] = 0xFF; t[3] = 0xFF;
        gfx_tiles_to_image(&tbl[B2], t, idx);
        CHECK(idx[0] == 1 && idx[1] == 2 && idx[2] == 0 && idx[7] == 0);
        for (int x = 0; x < 8; x++) CHECK(idx[32 + x] == 3);
        CHECK(idx[64] == 0 && idx[8] == 0);     // next tile untouched
    }
    {   // known 4bpp tile: planes 2,3 at +16
        uint8_t t[640] = {0}, idx[128 * 16];
        t[0] = 0x80; t[16] = 0x01; t[17] = 0x80; t[18] = 0x40; t[19] = 0x20;   // row0: p2 px7, p3 px0; row1: p2 px1, p3 px2
        gfx_tiles_to_image(&tbl[A4], t, idx);
        CHECK(idx[0] == (1 | 8) && idx[7] == 4 && idx[1] == 0);
        CHECK(idx[128 + 1] == 4 && idx[128 + 2] == 8);
        t[0] = 0; memset(idx, 0, sizeof idx);
        idx[3] = 15; idx[128 * 7 + 7] = 5;
        uint8_t o[640];
        CHECK(gfx_image_to_tiles(&tbl[A4], idx, o, err, sizeof err) == 0);
        CHECK(o[0] == 0x10 && o[16] == 0x10 && o[17] == 0x10 && o[0 + 14] == 0x01 && o[14 + 16] == 0x01 && o[15] == 0 && o[0 + 14 + 0] == 0x01);
    }

    // 2. index too large
    {
        uint8_t idx[32 * 8] = {0}, t[53];
        idx[2 * 32 + 3] = 4;
        CHECK(gfx_image_to_tiles(&tbl[B2], idx, t, err, sizeof err) == -1 && strstr(err, "pixel (3,2)") && strstr(err, "index 4"));
        idx[2 * 32 + 3] = 3;
        CHECK(gfx_image_to_tiles(&tbl[B2], idx, t, err, sizeof err) == 0);
    }

    // 3. palette
    {
        uint8_t *img = new_img(0);
        uint32_t pal[256];
        int n;
        CHECK(gfx_palette(&tbl[C4], img, IMG, pal, &n, err, sizeof err) == 0 && n == 16);
        CHECK(pal[0] == 0xFF00FF && pal[1] == 0xFF0000 && pal[2] == 0x00FF00 && pal[3] == 0x0000FF);
        CHECK(gfx_palette(&tbl[A4], img, IMG, pal, &n, err, sizeof err) == 0 && n == 16 && pal[0] != 0xFF00FF);
        CHECK(gfx_palette(&tbl[B2], img, IMG, pal, &n, err, sizeof err) == 0 && n == 4);
        CHECK(gfx_palette(&tbl[E8], img, IMG, pal, &n, err, sizeof err) == 0 && n == 256);
        CHECK(gfx_sheet_class(&tbl[CLS], img, IMG) == 3 && gfx_sheet_class(&tbl[C4], img, IMG) == 0);
        CHECK(gfx_palette(&tbl[CLS], img, IMG, pal, &n, err, sizeof err) == 0 && n == 16);
        CHECK(pal[0] == 0xFF00FF && pal[1] == 0x101010);
        CHECK(pal[2] == 0x080000 && pal[6] == 0x290000 && pal[7] == 0x00FF00 && pal[11] == 0x00FF00);
        CHECK(pal[12] == 0x0000FF && pal[14] == 0x0000FF && pal[15] == 0xFFFFFF);
        // a sheet no class uses keeps the viewing palette; a modded image changes the result
        img[0xE357 + 3] = 7; img[0xE357 + 5] = 7;
        CHECK(gfx_sheet_class(&tbl[CLS], img, IMG) == 0);
        CHECK(gfx_palette(&tbl[CLS], img, IMG, pal, &n, err, sizeof err) == 0 && pal[0] != 0xFF00FF && n == 16);
        img[0xE357 + 5] = 1;
        CHECK(gfx_sheet_class(&tbl[CLS], img, IMG) == 5);
        CHECK(gfx_palette(&tbl[BAD], img, IMG, pal, &n, err, sizeof err) == -1 && strstr(err, "bad") && strstr(err, "outside"));
        free(img);
    }

    // 4. pack export
    char root[1024];
    snprintf(root, sizeof root, "%s.tmp", argv[0]);
    fs_rmtree(root);
    fs_mkdir_p(root);
    {
        uint8_t *img = new_img(1);
        gfx_set_table(tbl, NBLK - 1);          // without the broken palette block
        CHECK(gfx_write_pack(root, img, IMG, err, sizeof err) == 0);
        char p[1200];
        snprintf(p, sizeof p, "%s/graphics/graphics.ini", root);
        CHECK(fs_exists(p));
        uint8_t *txt; size_t tl;
        CHECK(fs_read_file(p, &txt, &tl) == 0 && strstr((char *)txt, "[a4]") && strstr((char *)txt, "format = 4bpp") &&
              strstr((char *)txt, "source = master 0") && strstr((char *)txt, "source = offset 0x90000") &&
              strstr((char *)txt, "sheet = 128x16") && strstr((char *)txt, "rom 0x2000"));
        free(txt);
        for (int i = 0; i < NBLK - 1; i++) {
            snprintf(p, sizeof p, "%s/graphics/%s.png", root, tbl[i].name);
            CHECK(fs_exists(p));
            uint8_t *png, *got, *want, *d;
            size_t pl, dl;
            uint32_t pal[256];
            int pw, ph, nc, ww, wh;
            CHECK(fs_read_file(p, &png, &pl) == 0);
            CHECK(png_read_indexed(png, pl, &got, &pw, &ph, pal, &nc, err, sizeof err) == 0);
            gfx_sheet_size(&tbl[i], &ww, &wh);
            CHECK(pw == ww && ph == wh);
            LzRef r = tbl[i].master >= 0 ? LZREF_MASTER(tbl[i].master) : LZREF_OFFSET(tbl[i].offset);
            d = load(img, IMG, r, &dl);
            want = malloc((size_t)ww * wh);
            gfx_tiles_to_image(&tbl[i], d, want);
            CHECK(!memcmp(got, want, (size_t)ww * wh));
            if (i == C4) CHECK(pal[1] == 0xFF0000 && pal[0] == 0xFF00FF);
            free(png); free(got); free(want); free(d);
        }
        // a block of the wrong size is rejected
        GfxBlock wrong[1] = { { "w", 0, 0, GFX_4BPP, 100, GFX_PAL_NONE, 0, 0 } };
        gfx_set_table(wrong, 1);
        CHECK(gfx_write_pack(root, img, IMG, err, sizeof err) == -1 && strstr(err, "w:") && strstr(err, "expected 100"));
        gfx_set_table(tbl, NBLK);
        free(img);
    }

    // 5. gfx_apply_png
    {
        uint8_t *img = new_img(1), *snap = malloc(IMG);
        size_t size = IMG, dl;
        memcpy(snap, img, IMG);
        // unchanged export
        for (int i = 0; i < 3; i++) {
            if (i == M7) continue;
            const GfxBlock *g = &tbl[i];
            LzRef r = g->master >= 0 ? LZREF_MASTER(g->master) : LZREF_OFFSET(g->offset);
            uint8_t *d = load(img, size, r, &dl), *idx;
            gfx_sheet_size(g, &w, &h);
            idx = malloc((size_t)w * h);
            gfx_tiles_to_image(g, d, idx);
            size_t pl;
            uint8_t *png = encode_png(g, idx, &pl);
            CHECK(gfx_apply_png(&img, &size, g, png, pl, "t.png", err, sizeof err) == 0);
            uint8_t *d2 = load(img, size, r, &dl);
            CHECK(d2 && !memcmp(d, d2, g->size));
            free(d); free(d2); free(idx); free(png);
        }
        printf("unchanged export: image %s byte for byte\n", memcmp(img, snap, IMG) ? "differs (recompressed in place)" : "identical");
        CHECK(size == IMG);
        memcpy(img, snap, IMG);

        // modified indexed PNG
        {
            const GfxBlock *g = &tbl[A4];
            uint8_t *idx = malloc(128 * 16), *want = malloc(640), *d;
            for (int i = 0; i < 128 * 16; i++) idx[i] = rnd() & 15;
            size_t pl;
            uint8_t *png = encode_png(g, idx, &pl);
            CHECK(gfx_apply_png(&img, &size, g, png, pl, "t.png", err, sizeof err) == 0);
            CHECK(gfx_image_to_tiles(g, idx, want, err, sizeof err) == 0);
            d = load(img, size, LZREF_MASTER(0), &dl);
            CHECK(d && dl == 640 && !memcmp(d, want, 640));
            CHECK(size == IMG && !memcmp(img + 0x7B50, snap + 0x7B50, 3 * 5));   // fits in place: pointer same
            free(d); free(want); free(idx); free(png);
        }

        // RGB PNG mapped through the ROM palette
        {
            const GfxBlock *g = &tbl[C4];
            uint32_t pal[256], px[32 * 8];
            uint8_t idx[32 * 8], *want = malloc(128), *d;
            int n;
            CHECK(gfx_palette(g, img, size, pal, &n, err, sizeof err) == 0);
            for (int i = 0; i < 32 * 8; i++) { idx[i] = rnd() & 3; px[i] = pal[idx[i]]; }
            char p[1200];
            snprintf(p, sizeof p, "%s/rgb.png", root);
            write_png(p, px, 32, 8);
            uint8_t *png; size_t pl;
            CHECK(fs_read_file(p, &png, &pl) == 0);
            CHECK(gfx_apply_png(&img, &size, g, png, pl, "rgb.png", err, sizeof err) == 0);
            CHECK(gfx_image_to_tiles(g, idx, want, err, sizeof err) == 0);
            d = load(img, size, LZREF_MASTER(1), &dl);
            CHECK(d && dl == 128 && !memcmp(d, want, 128));
            free(d); free(want); free(png);
            // colour not in the palette
            px[5 * 32 + 9] = 0x123456;
            write_png(p, px, 32, 8);
            CHECK(fs_read_file(p, &png, &pl) == 0);
            memcpy(snap, img, IMG);
            CHECK(gfx_apply_png(&img, &size, g, png, pl, "rgb.png", err, sizeof err) == -1);
            printf("rgb bad colour error: %s\n", err);
            CHECK(strstr(err, "rgb.png") && strstr(err, "(9,5)") && strstr(err, "palette"));
            CHECK(!memcmp(img, snap, IMG));
            free(png);
        }

        // wrong dimensions, malformed bytes, index out of range: image unchanged
        {
            uint8_t small[64] = {0}, *png;
            size_t pl;
            uint32_t pal[2] = { 0, 0xFFFFFF };
            char e[200];
            CHECK(png_encode_indexed(&png, &pl, small, 8, 8, pal, 2, e, sizeof e) == 0);
            memcpy(snap, img, IMG);
            CHECK(gfx_apply_png(&img, &size, &tbl[A4], png, pl, "dim.png", err, sizeof err) == -1 && strstr(err, "image is 8x8") && strstr(err, "dim.png"));
            CHECK(!memcmp(img, snap, IMG));
            uint8_t *good; size_t gl;
            uint8_t *idx = calloc(1, 128 * 16);
            good = encode_png(&tbl[A4], idx, &gl);
            CHECK(gfx_apply_png(&img, &size, &tbl[A4], good, gl / 2, "trunc.png", err, sizeof err) == -1 && strstr(err, "trunc.png"));
            CHECK(!memcmp(img, snap, IMG));
            CHECK(gfx_apply_png(&img, &size, &tbl[A4], good, 10, "tiny.png", err, sizeof err) == -1 && strstr(err, "tiny.png"));
            CHECK(!memcmp(img, snap, IMG));
            good[1] = 'X';
            CHECK(gfx_apply_png(&img, &size, &tbl[A4], good, gl, "sig.png", err, sizeof err) == -1 && strstr(err, "sig.png"));
            CHECK(!memcmp(img, snap, IMG));
            // 2bpp block, 4bpp-range index
            uint8_t i2[32 * 8] = {0};
            i2[10] = 7;
            uint32_t p16[16] = {0};
            for (int i = 0; i < 16; i++) p16[i] = (uint32_t)i * 0x101010;
            uint8_t *bp; size_t bl;
            CHECK(png_encode_indexed(&bp, &bl, i2, 32, 8, p16, 16, e, sizeof e) == 0);
            CHECK(gfx_apply_png(&img, &size, &tbl[B2], bp, bl, "idx.png", err, sizeof err) == -1 && strstr(err, "idx.png") && strstr(err, "(10,0)"));
            CHECK(!memcmp(img, snap, IMG));
            free(png); free(good); free(idx); free(bp);
        }
        free(img); free(snap);
    }

    // 6. lzblock_store
    {
        uint8_t *img = new_img(0), *orig = malloc(IMG);
        size_t size = IMG, dl;
        memcpy(orig, img, IMG);
        uint8_t data[640], *d;
        // in place: a smaller block over a raw one (and identical zeros over compressed zeros)
        memset(data, 0, sizeof data);
        {
            uint8_t *ri = new_img(1), *ro = malloc(IMG);
            size_t rs = IMG;
            memcpy(ro, ri, IMG);
            data[5] = 1;
            CHECK(lzblock_store(&ri, &rs, LZREF_MASTER(0), data, 640, "a4", err, sizeof err) == 0);
            CHECK(rs == IMG && !memcmp(ri + 0x7B50, ro + 0x7B50, 15));
            d = load(ri, rs, LZREF_MASTER(0), &dl);
            CHECK(d && dl == 640 && !memcmp(d, data, 640));
            free(d); free(ri); free(ro);
            data[5] = 0;
        }
        CHECK(lzblock_store(&img, &size, LZREF_MASTER(0), data, 640, "a4", err, sizeof err) == 0);
        CHECK(size == IMG && !memcmp(img, orig, IMG));
        // growth: master block relocates
        for (int i = 0; i < 640; i++) data[i] = rnd();
        CHECK(lzblock_store(&img, &size, LZREF_MASTER(0), data, 640, "a4", err, sizeof err) == 0);
        CHECK(size == 0x200000);
        CHECK(img[0x7B50] == 0x00 && img[0x7B51] == 0x80 && img[0x7B52] == 0x30);
        CHECK(!memcmp(img + 0x7B53, orig + 0x7B53, 0x100));
        CHECK(!memcmp(img, orig, 0x7B50) && !memcmp(img + 0x7C00, orig + 0x7C00, 0x180000 - 0x7C00));
        CHECK(!memcmp(img + 0x181000, orig + 0x101000, 0x7F000));    // mirror of 0x100000..
        d = load(img, size, LZREF_MASTER(0), &dl);
        CHECK(d && dl == 640 && !memcmp(d, data, 640));
        free(d);
        // a second one goes after it, within one bank
        for (int i = 0; i < 128; i++) data[i] = rnd();
        CHECK(lzblock_store(&img, &size, LZREF_MASTER(1), data, 128, "c4", err, sizeof err) == 0);
        {
            size_t o;
            CHECK(lzblock_offset(img, size, LZREF_MASTER(1), &o, err, sizeof err) == 0);
            CHECK(o >= 0x180000 + 644 && o < 0x180000 + 0x1000 && (o >> 15) == ((o + 132) >> 15));
        }
        d = load(img, size, LZREF_MASTER(1), &dl);
        CHECK(d && dl == 128 && !memcmp(d, data, 128));
        free(d);
        // offset block grows: error, image unchanged
        {
            uint8_t *snap = malloc(size), r53[53];
            memcpy(snap, img, size);
            for (int i = 0; i < 53; i++) r53[i] = rnd();
            CHECK(lzblock_store(&img, &size, LZREF_OFFSET(0x90000), r53, 53, "b2", err, sizeof err) == -1 && strstr(err, "b2") && strstr(err, "code"));
            CHECK(size == 0x200000 && !memcmp(snap, img, size));
            // fits: ok in place
            memset(r53, 0, 53);
            CHECK(lzblock_store(&img, &size, LZREF_OFFSET(0x90000), r53, 53, "b2", err, sizeof err) == 0);
            // empty / oversize rejected
            CHECK(lzblock_store(&img, &size, LZREF_OFFSET(0x90000), r53, 0, "b2", err, sizeof err) == -1);
            free(snap);
        }
        // bad refs
        {
            size_t o;
            CHECK(lzblock_offset(img, size, LZREF_MASTER(325), &o, err, sizeof err) == -1 && strstr(err, "does not exist"));
            CHECK(lzblock_offset(img, size, LZREF_OFFSET(size), &o, err, sizeof err) == -1 && strstr(err, "outside"));
        }
        free(img);
        // shared data
        img = new_img(0);
        size = IMG;
        set_ptr(img, 2, blk_off(0));
        memcpy(orig, img, IMG);
        CHECK(lzblock_store(&img, &size, LZREF_MASTER(0), data, 640, "a4", err, sizeof err) == -1 && strstr(err, "shares") && strstr(err, "block 2"));
        CHECK(size == IMG && !memcmp(img, orig, IMG));
        // growth on a zero image through gfx_apply_png: offset block (error), master block (relocated)
        free(img);
        free(orig);
    }
    {
        uint8_t *img = new_img(0), *snap = malloc(IMG);
        size_t size = IMG;
        memcpy(snap, img, IMG);
        uint8_t idx[32 * 8], *png;
        size_t pl;
        for (int i = 0; i < 32 * 8; i++) idx[i] = rnd() & 3;
        png = encode_png(&tbl[B2], idx, &pl);
        CHECK(gfx_apply_png(&img, &size, &tbl[B2], png, pl, "b2.png", err, sizeof err) == -1 && strstr(err, "b2.png") && strstr(err, "code"));
        CHECK(size == IMG && !memcmp(img, snap, IMG));
        free(png); free(snap); free(img);
    }

    // 7. [graphics] mod section
    {
        char d[1100], p[1200];
        snprintf(d, sizeof d, "%s/mods/m", root);
        fs_mkdir_p(d);
        uint8_t idx[32 * 8], want[128];
        for (int i = 0; i < 32 * 8; i++) idx[i] = rnd() & 15;
        size_t pl;
        uint8_t *png = encode_png(&tbl[C4], idx, &pl);
        snprintf(p, sizeof p, "%s/x.png", d);
        FILE *f = fopen(p, "wb");
        fwrite(png, 1, pl, f);
        fclose(f);
        free(png);
        snprintf(p, sizeof p, "%s/mod.ini", d);
        f = fopen(p, "wb");
        fputs("[mod]\n[graphics]\nfile = x.png\nname = c4\n", f);
        fclose(f);
        uint8_t *img = new_img(0);
        size_t size = IMG, dl;
        char mods[1100];
        snprintf(mods, sizeof mods, "%s/mods", root);
        CHECK(mod_apply_all(mods, NULL, 0, &img, &size, NULL, err, sizeof err) == 0);
        CHECK(gfx_image_to_tiles(&tbl[C4], idx, want, err, sizeof err) == 0);
        uint8_t *dd = load(img, size, LZREF_MASTER(1), &dl);
        CHECK(dd && dl == 128 && !memcmp(dd, want, 128));
        free(dd);
        f = fopen(p, "wb");
        fputs("[mod]\n[graphics]\nfile = x.png\nname = nothing\n", f);
        fclose(f);
        CHECK(mod_apply_all(mods, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "mod.ini:2:") && strstr(err, "unknown graphics block 'nothing'"));
        f = fopen(p, "wb");
        fputs("[mod]\n[graphics]\nfile = x.png\n", f);
        fclose(f);
        CHECK(mod_apply_all(mods, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "needs 'file' and 'name'"));
        f = fopen(p, "wb");
        fputs("[mod]\n[graphics]\nfile = missing.png\nname = c4\n", f);
        fclose(f);
        CHECK(mod_apply_all(mods, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "cannot read"));
        free(img);
    }
    fs_rmtree(root);
    gfx_set_table(NULL, 0);
    return g_failures != 0;
}
