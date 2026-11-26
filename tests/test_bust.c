// Bust (portrait) palettes: pack export (TSV + per-bust PNGs), sheet palette, [bust_palettes] mod section
// (synthetic image, no game data).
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
#define PAL_OFF 0x131ED7u
#define NPAL 77
#define PBYTES (NPAL * 32)
#define SITE0 0x2BB82u
#define SITE1 0x2BE1Cu

static const GfxBlock tbl[] = {
    { "bust_sheet_00", 0, 0, GFX_4BPP, 8192, GFX_PAL_BUST, 0, 0 },
    { "bust_sheet_19", 1, 0, GFX_4BPP, 8192, GFX_PAL_BUST, 76, 0 },   // only bust 76 exists
};

static unsigned g_rs = 777;
static uint8_t rnd(void) { g_rs = g_rs * 1103515245u + 12345u; return (uint8_t)(g_rs >> 16); }

static unsigned colour(int p, int i) { return (unsigned)(p * 37 + i * 101) & 0x7FFF; }
static uint32_t rgb(unsigned v) {
    unsigned r = v & 31, g = v >> 5 & 31, b = v >> 10 & 31;
    return (r << 3 | r >> 2) << 16 | (g << 3 | g >> 2) << 8 | (b << 3 | b >> 2);
}
static void set_ptr(uint8_t *img, int m, size_t o) {
    img[0x7B50 + 3 * m] = (uint8_t)o;
    img[0x7B50 + 3 * m + 1] = (uint8_t)(0x80 | (o & 0x7FFF) >> 8);
    img[0x7B50 + 3 * m + 2] = (uint8_t)(o >> 15);
}
static void set_site(uint8_t *img, size_t q, size_t o) {
    img[q] = (uint8_t)o;
    img[q + 1] = (uint8_t)(0x80 | (o & 0x7FFF) >> 8);
    img[q + 2] = (uint8_t)(o >> 15);
}
static size_t site_at(const uint8_t *img, size_t q) {
    return (size_t)(img[q + 2] & 0x7F) * 0x8000 + (img[q] | (img[q + 1] << 8 & 0x7F00));
}
static char *big_tsv(void) {
    char *tsv = malloc(100000), *w = tsv;
    w += sprintf(w, "id\tc1\tc2\tc3\tc4\n");
    for (int r = 1; r <= NPAL; r++) w += sprintf(w, "%d\t#%02X%02X%02X\t#%02X%02X%02X\t#%02X%02X%02X\t#%02X%02X%02X\n", r,
            rnd() & 0xF8, rnd() & 0xF8, rnd() & 0xF8, rnd() & 0xF8, rnd() & 0xF8, rnd() & 0xF8,
            rnd() & 0xF8, rnd() & 0xF8, rnd() & 0xF8, rnd() & 0xF8, rnd() & 0xF8, rnd() & 0xF8);
    return tsv;
}
// Store 16000 pseudo-random bytes (does not fit) into master block m: relocates it.
static void grow_master(uint8_t **img, size_t *size, int m) {
    static uint8_t d[16000];
    char e[300];
    for (size_t i = 0; i < sizeof d; i++) d[i] = rnd();
    CHECK(lzblock_store(img, size, LZREF_MASTER(m), d, sizeof d, "master", e, sizeof e) == 0);
}
static void put_raw(uint8_t *img, size_t off, const uint8_t *d, size_t n) {
    img[off] = (uint8_t)n; img[off + 1] = (uint8_t)(n >> 8); img[off + 2] = img[off + 3] = 0;
    memcpy(img + off + 4, d, n);
}
// zeros=1: palette block is all zeros, compressed (a tiny block); else raw with the test colours.
static uint8_t *new_img(int zeros) {
    uint8_t *img = calloc(1, IMG);
    for (size_t i = 0x100000; i < 0x131000; i++) img[i] = rnd();
    uint8_t pal[PBYTES] = {0};
    if (!zeros)
        for (int p = 0; p < NPAL; p++)
            for (int i = 0; i < 16; i++) { unsigned v = colour(p, i); pal[32 * p + 2 * i] = (uint8_t)v; pal[32 * p + 2 * i + 1] = (uint8_t)(v >> 8); }
    if (zeros) {
        size_t cl;
        uint8_t *c = lz_compress(pal, PBYTES, &cl);
        memcpy(img + PAL_OFF, c, cl);
        free(c);
    } else put_raw(img, PAL_OFF, pal, PBYTES);
    uint8_t sheet[8192];
    for (int k = 0; k < 2; k++) {
        for (int i = 0; i < 8192; i++) sheet[i] = rnd();
        put_raw(img, 0x110000 + (size_t)k * 0x10000, sheet, 8192);
        set_ptr(img, k, 0x110000 + (size_t)k * 0x10000);
    }
    set_site(img, SITE0, PAL_OFF);
    set_site(img, SITE1, PAL_OFF);
    return img;
}
static uint8_t *load_pal(const uint8_t *img, size_t size) {
    char e[200];
    size_t n;
    uint8_t *d = lzblock_load(img, size, LZREF_SITES(LZB_BUST_PAL_SITES, LZB_BUST_PAL_SITE_COUNT), NULL, &n, NULL, e, sizeof e);
    CHECK(d && n == PBYTES);
    return d;
}
static void write_file(const char *p, const char *s) {
    FILE *f = fopen(p, "wb");
    fputs(s, f);
    fclose(f);
}

int main(void) {
    char err[600], root[1024], p[1300];
    gfx_set_table(tbl, 2);
    snprintf(root, sizeof root, "%s/ogre_test_bust_%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", (int)(size_t)&root % 1000);
    fs_rmtree(root);
    fs_mkdir_p(root);
    uint8_t *img = new_img(0);
    size_t size = IMG;

    // sheet palette = palette of its first bust
    {
        uint32_t pal[256];
        int n;
        CHECK(gfx_palette(&tbl[0], img, size, pal, &n, err, sizeof err) == 0 && n == 16);
        CHECK(pal[0] == 0xFF00FF && pal[1] == rgb(colour(0, 1)) && pal[15] == rgb(colour(0, 15)));
        CHECK(gfx_palette(&tbl[1], img, size, pal, &n, err, sizeof err) == 0 && pal[5] == rgb(colour(76, 5)));
        char note[200];
        CHECK(strstr(gfx_palette_note(&tbl[1], img, size, note, sizeof note), "bust 76"));
    }

    // pack export
    {
        CHECK(gfx_write_pack(root, img, size, err, sizeof err) == 0);
        snprintf(p, sizeof p, "%s/graphics/graphics.ini", root);
        uint8_t *t; size_t tl;
        CHECK(fs_read_file(p, &t, &tl) == 0 && strstr((char *)t, "palette = bust 0 ") && strstr((char *)t, "palette = bust 76 "));
        free(t);
        snprintf(p, sizeof p, "%s/graphics/bust_palettes.tsv", root);
        CHECK(fs_read_file(p, &t, &tl) == 0);
        CHECK(!strncmp((char *)t, "id\tc0\tc1\t", 9));
        char want[40];
        snprintf(want, sizeof want, "\n48\t#%06X\t#%06X\t", rgb(colour(47, 0)), rgb(colour(47, 1)));
        CHECK(strstr((char *)t, want));
        int rows = 0;
        for (char *c = (char *)t; (c = strchr(c, '\n')); c++) rows++;
        CHECK(rows == NPAL + 1);
        free(t);
        // sheet 0 holds busts 0..3 (the sheet and per-bust files), sheet 19 only bust 76
        uint8_t *sheet, *b0;
        int sw, sh, bw, bh, nc;
        uint32_t spal[256], bpal[256];
        char e[200];
        snprintf(p, sizeof p, "%s/graphics/bust_sheet_00.png", root);
        CHECK(fs_read_file(p, &t, &tl) == 0 && png_read_indexed(t, tl, &sheet, &sw, &sh, spal, &nc, e, sizeof e) == 0);
        CHECK(sw == 128 && sh == 128 && spal[3] == rgb(colour(0, 3)));
        free(t);
        for (int q = 0; q < 4; q++) {
            snprintf(p, sizeof p, "%s/graphics/busts/bust_%02d.png", root, q);
            CHECK(fs_read_file(p, &t, &tl) == 0 && png_read_indexed(t, tl, &b0, &bw, &bh, bpal, &nc, e, sizeof e) == 0);
            CHECK(bw == 64 && bh == 64 && nc == 16 && bpal[0] == 0xFF00FF && bpal[7] == rgb(colour(q, 7)));
            int same = 1;
            for (int y = 0; y < 64; y++)
                for (int x = 0; x < 64; x++)
                    if (b0[y * 64 + x] != sheet[((q >> 1) * 64 + y) * 128 + (q & 1) * 64 + x]) same = 0;
            CHECK(same);
            free(t); free(b0);
        }
        free(sheet);
        snprintf(p, sizeof p, "%s/graphics/busts/bust_76.png", root);
        CHECK(fs_exists(p));
        snprintf(p, sizeof p, "%s/graphics/busts/bust_77.png", root);
        CHECK(!fs_exists(p));
        snprintf(p, sizeof p, "%s/graphics/busts/bust_04.png", root);
        CHECK(!fs_exists(p));
    }

    // round trip: exported TSV applied as an overlay changes nothing
    {
        snprintf(p, sizeof p, "%s/graphics/bust_palettes.tsv", root);
        uint8_t *t; size_t tl;
        CHECK(fs_read_file(p, &t, &tl) == 0);
        uint8_t *before = load_pal(img, size);
        CHECK(gfx_apply_bust_palettes(&img, &size, (char *)t, "all.tsv", err, sizeof err) == 0);
        uint8_t *after = load_pal(img, size);
        CHECK(!memcmp(before, after, PBYTES) && size == IMG);
        free(t); free(before); free(after);
    }

    // overlay edit through the mod section
    {
        char d[1100], mods[1100];
        snprintf(mods, sizeof mods, "%s/mods", root);
        snprintf(d, sizeof d, "%s/m", mods);
        fs_mkdir_p(d);
        snprintf(p, sizeof p, "%s/mod.ini", d);
        write_file(p, "[mod]\n[bust_palettes]\nfile = pal.tsv\n");
        snprintf(p, sizeof p, "%s/pal.tsv", d);
        write_file(p, "id\tc1\tc8\n48\t#FF0000\t#800000\n");
        uint8_t *before = load_pal(img, size);
        CHECK(mod_apply_all(mods, NULL, 0, &img, &size, NULL, err, sizeof err) == 0);
        uint8_t *after = load_pal(img, size);
        for (int pi = 0; pi < NPAL; pi++)
            for (int i = 0; i < 16; i++) {
                unsigned a = after[32 * pi + 2 * i] | after[32 * pi + 2 * i + 1] << 8;
                unsigned b = before[32 * pi + 2 * i] | before[32 * pi + 2 * i + 1] << 8;
                if (pi == 47 && i == 1) CHECK(a == 0x001F);
                else if (pi == 47 && i == 8) CHECK(a == 0x0010);
                else CHECK(a == b);
            }
        free(before); free(after);
        uint32_t pal[256];
        int n;
        CHECK(gfx_palette(&tbl[0], img, size, pal, &n, err, sizeof err) == 0 && pal[1] == rgb(colour(0, 1)));

        // bad colour: error with file:line, image unchanged
        uint8_t *snap = malloc(size);
        memcpy(snap, img, size);
        write_file(p, "id\tc1\n48\t#FF0000\n49\tred\n");
        CHECK(mod_apply_all(mods, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "pal.tsv:3") && strstr(err, "not a colour"));
        CHECK(size == IMG && !memcmp(snap, img, size));
        write_file(p, "id\tc16\n48\t#FF0000\n");
        CHECK(mod_apply_all(mods, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && size == IMG && !memcmp(snap, img, size));
        snprintf(p, sizeof p, "%s/mod.ini", d);
        write_file(p, "[mod]\n[bust_palettes]\n");
        CHECK(mod_apply_all(mods, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "needs 'file'"));
        free(snap);
    }

    // growing edit relocates: both sites rewritten, palettes decode, master relocated before / after does not overlap
    for (int order = 0; order < 2; order++) {
        uint8_t *z = new_img(1);
        size_t zs = IMG;
        char *tsv = big_tsv();
        if (order == 0) grow_master(&z, &zs, 0);
        CHECK(gfx_apply_bust_palettes(&z, &zs, tsv, "big.tsv", err, sizeof err) == 0);
        if (order == 1) grow_master(&z, &zs, 0);
        CHECK(zs == 0x200000);
        size_t a0 = site_at(z, SITE0), a1 = site_at(z, SITE1);
        CHECK(a0 == a1 && a0 >= 0x180000 && (a0 & 0x7FFF) + 4 < 0x8000 && z[SITE0 + 2] == (uint8_t)(a0 >> 15));
        size_t pu, mu, mo;
        mo = (size_t)(z[0x7B52] & 0x7F) * 0x8000 + (z[0x7B50] | (z[0x7B51] << 8 & 0x7F00));
        uint8_t *pd = lzblock_load(z, zs, LZREF_SITES(LZB_BUST_PAL_SITES, LZB_BUST_PAL_SITE_COUNT), NULL, NULL, &pu, err, sizeof err);
        uint8_t *md = lzblock_load(z, zs, LZREF_MASTER(0), NULL, NULL, &mu, err, sizeof err);
        CHECK(pd && md && mo >= 0x180000);
        CHECK(a0 + pu <= mo || mo + mu <= a0);
        CHECK(a0 != mo);
        // decoded palettes: c1 of row 1 matches the TSV, c0 and c5 untouched (zero)
        unsigned v = pd[2] | pd[3] << 8;
        CHECK(v != 0 && pd[0] == 0 && pd[1] == 0 && pd[10] == 0 && pd[11] == 0);
        uint8_t *pd2 = load_pal(z, zs);
        CHECK(!memcmp(pd, pd2, PBYTES));
        free(pd2); free(pd); free(md); free(tsv); free(z);
    }

    // disagreeing sites: error
    {
        uint8_t *z = new_img(0);
        z[SITE1] ^= 0x10;
        CHECK(lzblock_load(z, IMG, LZREF_SITES(LZB_BUST_PAL_SITES, LZB_BUST_PAL_SITE_COUNT), NULL, NULL, NULL, err, sizeof err) == NULL);
        CHECK(strstr(err, "disagree"));
        size_t zs = IMG;
        uint8_t d[PBYTES] = {0};
        CHECK(lzblock_store(&z, &zs, LZREF_SITES(LZB_BUST_PAL_SITES, LZB_BUST_PAL_SITE_COUNT), d, sizeof d, "x", err, sizeof err) == -1 && zs == IMG);
        free(z);
    }

    free(img);
    fs_rmtree(root);
    gfx_set_table(NULL, 0);
    return g_failures != 0;
}
