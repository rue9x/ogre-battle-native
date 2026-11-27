// Stage maps: pack export, preview pixels, [stage_map] mod section (synthetic image, no game data).
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "mod/mod.h"
#include "res/fsutil.h"
#include "res/lz.h"
#include "res/lzblock.h"
#include "res/png.h"
#include "res/stagemap.h"

#define IMG 0x180000u
#define SW(s) (((s) % 3) + 2)         // widths 2..4
#define SH(s) ((((s) / 3) % 3) + 2)   // heights 2..4
#define REC 5                          // character record used by every stage

static int master_of[STAGEMAP_COUNT];

static void set_ptr(uint8_t *img, int m, size_t o) {
    img[0x7B50 + 3 * m] = (uint8_t)o;
    img[0x7B50 + 3 * m + 1] = (uint8_t)(0x80 | (o & 0x7FFF) >> 8);
    img[0x7B50 + 3 * m + 2] = (uint8_t)(o >> 15);
}
static size_t put_block(uint8_t *img, size_t off, const uint8_t *d, size_t n) {
    size_t cl;
    uint8_t *c = lz_compress(d, n, &cl);
    memcpy(img + off, c, cl);
    free(c);
    return off + cl;
}
static int tile_val(int s, int x, int y) { return (x / 4 + y / 4 * 3 + s) % 11 + (x & 1) * 16; }

static uint8_t *new_img(void) {
    uint8_t *img = calloc(1, IMG);
    // pool: tile p, pixel i = (p * 7 + i / 8) & 0xFF
    static uint8_t pool[49152], blk[4096];
    for (int p = 0; p < 768; p++)
        for (int i = 0; i < 64; i++) pool[p * 64 + i] = (uint8_t)(p * 7 + i / 8);
    put_block(img, 0x1022D5, pool, sizeof pool);
    for (int r = 0; r < 8; r++) img[0x5017 + 32 * REC + r * 4] = 0;   // keep zero default
    for (int k = 0; k < 32; k++) img[0x5017 + 32 * REC + k] = (uint8_t)(k * 3 % 96);
    size_t off = 0x110000;
    int m = 0;
    for (int s = 0; s < STAGEMAP_COUNT; s++) {
        int w = SW(s), h = SH(s), cols = (w + 1) / 2, rows = (h + 1) / 2;
        master_of[s] = m;
        img[0x52B7 + 4 * s] = (uint8_t)w;
        img[0x52B7 + 4 * s + 1] = (uint8_t)h;
        unsigned word = 0xFB50 + 3 * m;
        img[0x52B7 + 4 * s + 2] = (uint8_t)word;
        img[0x52B7 + 4 * s + 3] = (uint8_t)(word >> 8);
        img[0x4FF9 + s] = REC;
        for (int by = 0; by < rows; by++)
            for (int bx = 0; bx < cols; bx++) {
                for (int y = 0; y < 64; y++)
                    for (int x = 0; x < 64; x++) blk[y * 64 + x] = (uint8_t)tile_val(s, bx * 64 + x, by * 64 + y);
                size_t next = put_block(img, off, blk, sizeof blk);
                set_ptr(img, m++, off);
                off = (next + 3) & ~(size_t)3;
            }
    }
    return img;
}
static void write_file(const char *p, const char *s) {
    FILE *f = fopen(p, "wb");
    fputs(s, f);
    fclose(f);
}
static uint8_t *block(const uint8_t *img, size_t size, int m) {
    char e[200];
    size_t n;
    uint8_t *d = lzblock_load(img, size, LZREF_MASTER(m), NULL, &n, NULL, e, sizeof e);
    CHECK(d && n == 4096);
    return d;
}
static char *read_text(const char *p) {
    uint8_t *t; size_t tl;
    CHECK(fs_read_file(p, &t, &tl) == 0);
    return (char *)t;
}
// TSV of stage s with tile (tx,ty) replaced by v (tx<0: unchanged).
static char *make_tsv(int s, int tx, int ty, int v) {
    int W = 32 * SW(s), H = 32 * SH(s);
    char *t = malloc((size_t)W * H * 3 + 100), *w = t;
    w += sprintf(w, "# edit\n");
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) w += sprintf(w, x ? "\t%02x" : "%02x", x == tx && y == ty ? v : tile_val(s, x, y));
        *w++ = '\n';
    }
    *w = 0;
    return t;
}

int main(void) {
    char err[600], root[1024], p[1300];
    snprintf(root, sizeof root, "%s/ogre_test_stagemap_%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", (int)(size_t)&root % 1000);
    fs_rmtree(root);
    fs_mkdir_p(root);
    uint8_t *img = new_img();
    size_t size = IMG;

    // info
    StageMapInfo mi;
    CHECK(stagemap_info(img, size, 4, &mi, err, sizeof err) == 0 && mi.w == 3 && mi.h == 3 && mi.cols == 2 && mi.rows == 2 &&
          mi.master == master_of[4]);
    CHECK(stagemap_info(img, size, 30, &mi, err, sizeof err) != 0 && strstr(err, "stage 30"));

    // export (preview palette = set 0 of the Mode 7 palette table at 0x56000: colour 1 red, colour 255 white)
    img[0x56000 + 2] = 0x1F;
    img[0x56000 + 2 * 255] = 0xFF; img[0x56000 + 2 * 255 + 1] = 0x7F;
    CHECK(stagemap_write_pack(root, img, size, err, sizeof err) == 0);
    snprintf(p, sizeof p, "%s/maps/stage_04.tsv", root);
    char *tsv = read_text(p);
    CHECK(!strncmp(tsv, "# stage 4: 96 x 96 tiles, master blocks 11..14", 40) || strstr(tsv, "96 x 96"));
    {
        char want[16];
        char *line1 = strchr(tsv, '\n') + 1;
        snprintf(want, sizeof want, "%02X\t%02X", tile_val(4, 0, 0), tile_val(4, 1, 0));
        CHECK(!strncmp(line1, want, 5));
        int lines = 0, tabs = 0;
        for (char *c = line1; *c; c++) { lines += *c == '\n'; tabs += *c == '\t'; }
        CHECK(lines == 96 && tabs == 96 * 95);
    }
    free(tsv);
    snprintf(p, sizeof p, "%s/maps/maps.ini", root);
    char *ini = read_text(p);
    CHECK(strstr(ini, "[stage_04]\nwidth = 96\nheight = 96\nblocks = ") && strstr(ini, "[stage_29]"));
    free(ini);

    // preview: size and pixels of a known tile. tile (x=5,y=2) of stage 4 -> pool tile rec[t/8]*8 + t%8.
    {
        snprintf(p, sizeof p, "%s/maps/stage_04.png", root);
        uint8_t *f, *idx; size_t fl;
        int w, h, nc;
        uint32_t pal[256];
        CHECK(fs_read_file(p, &f, &fl) == 0 && png_read_indexed(f, fl, &idx, &w, &h, pal, &nc, err, sizeof err) == 0);
        CHECK(w == 8 * 96 && h == 8 * 96 && nc == 256);
        int t = tile_val(4, 5, 2), pt = ((t / 8) * 3 % 96) * 8 + t % 8;
        for (int py = 0; py < 8; py++)
            for (int px = 0; px < 8; px++) CHECK(idx[(2 * 8 + py) * w + 5 * 8 + px] == (uint8_t)(pt * 7 + py));
        CHECK(pal[0] == 0 && pal[1] == 0xFF0000 && pal[255] == 0xFFFFFF);
        free(f); free(idx);
    }

    // round trip: unchanged text gives an identical image
    {
        uint8_t *c = malloc(size); size_t cs = size;
        memcpy(c, img, size);
        for (int s = 0; s < STAGEMAP_COUNT; s += 7) {
            snprintf(p, sizeof p, "%s/maps/stage_%02d.tsv", root, s);
            char *t = read_text(p);
            CHECK(stagemap_apply(&c, &cs, s, t, "rt.tsv", err, sizeof err) == 0);
            free(t);
        }
        CHECK(cs == size && !memcmp(c, img, size));
        free(c);
    }

    // edit: one tile in block (1,0) of stage 4 (x=70,y=3); other cells and outside area kept
    {
        uint8_t *c = malloc(size); size_t cs = size;
        memcpy(c, img, size);
        char *t = make_tsv(4, 70, 3, 0xAB);
        CHECK(stagemap_apply(&c, &cs, 4, t, "e.tsv", err, sizeof err) == 0);
        free(t);
        uint8_t *b = block(c, cs, master_of[4] + 1), *b0 = block(c, cs, master_of[4]);
        CHECK(b[3 * 64 + 6] == 0xAB && b[3 * 64 + 7] == tile_val(4, 71, 3) && b0[0] == tile_val(4, 0, 0));
        // block (1,1) covers x 64..127, y 64..127; map is 96 wide: x >= 96 is outside, kept from the data
        uint8_t *b3 = block(c, cs, master_of[4] + 3);
        uint8_t *o3 = block(img, size, master_of[4] + 3);
        CHECK(!memcmp(b3, o3, 4096));
        free(b); free(b0); free(b3); free(o3);
        free(c);
    }

    // edit that grows a block relocates it
    {
        uint8_t *c = malloc(size); size_t cs = size;
        memcpy(c, img, size);
        int W = 32 * SW(5), H = 32 * SH(5);
        char *t = malloc((size_t)W * H * 3 + 10), *w = t;
        unsigned rs = 99;
        *w = 0;
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) { rs = rs * 1103515245u + 12345u; w += sprintf(w, x ? "\t%02X" : "%02X", (rs >> 16) & 0xFF); }
            *w++ = '\n';
        }
        *w = 0;
        CHECK(stagemap_apply(&c, &cs, 5, t, "big.tsv", err, sizeof err) == 0);
        CHECK(cs == 0x200000);
        char e[200]; size_t off;
        CHECK(lzblock_offset(c, cs, LZREF_MASTER(master_of[5]), &off, e, sizeof e) == 0 && off >= 0x180000);
        free(t); free(c);
    }

    // errors; image unchanged each time
    {
        uint8_t *c = malloc(size); size_t cs = size;
        memcpy(c, img, size);
        char *good = make_tsv(4, -1, 0, 0);
        char *bad = strdup(good);
        CHECK(stagemap_apply(&c, &cs, 30, good, "x.tsv", err, sizeof err) != 0 && strstr(err, "stage 30"));
        // too few rows
        bad[strlen(bad) - 1 - 96 * 3] = 0;
        CHECK(stagemap_apply(&c, &cs, 4, bad, "x.tsv", err, sizeof err) != 0 && strstr(err, "x.tsv:") && strstr(err, "rows"));
        // short row (line 2 is the first data row)
        free(bad);
        bad = strdup(good);
        char *l2 = strchr(bad, '\n') + 1;
        memmove(l2 + 5, l2 + 8, strlen(l2 + 8) + 1);
        CHECK(stagemap_apply(&c, &cs, 4, bad, "x.tsv", err, sizeof err) != 0 && strstr(err, "x.tsv:2:") && strstr(err, "columns"));
        // bad hex in line 3, column 4
        free(bad);
        bad = strdup(good);
        l2 = strchr(strchr(bad, '\n') + 1, '\n') + 1;
        l2[3 * 3] = 'G';
        CHECK(stagemap_apply(&c, &cs, 4, bad, "x.tsv", err, sizeof err) != 0 && strstr(err, "x.tsv:3:4:") && strstr(err, "bad tile"));
        // wrong size: stage 4 text for stage 3 (64x96)
        CHECK(stagemap_apply(&c, &cs, 3, good, "x.tsv", err, sizeof err) != 0 && strstr(err, "x.tsv:2:65"));
        CHECK(cs == size && !memcmp(c, img, size));
        free(good); free(bad); free(c);
    }

    // mod section
    {
        char md[1300], mods[1300];
        snprintf(mods, sizeof mods, "%s/mods", root);
        snprintf(md, sizeof md, "%s/mods/m", root);
        fs_mkdir_p(md);
        char *t = make_tsv(2, 10, 10, 0x77);
        snprintf(p, sizeof p, "%s/m.tsv", md);
        write_file(p, t);
        free(t);
        snprintf(p, sizeof p, "%s/mod.ini", md);
        write_file(p, "[mod]\nname = m\n[stage_map]\nfile = m.tsv\nstage = 2\n");
        uint8_t *c = malloc(size); size_t cs = size;
        memcpy(c, img, size);
        CHECK(mod_apply_all(mods, NULL, 0, &c, &cs, NULL, err, sizeof err) == 0);
        uint8_t *b = block(c, cs, master_of[2]);
        CHECK(b[10 * 64 + 10] == 0x77);
        free(b);
        write_file(p, "[mod]\nname = m\n[stage_map]\nfile = m.tsv\nstage = 99\n");
        CHECK(mod_apply_all(mods, NULL, 0, &c, &cs, NULL, err, sizeof err) != 0 && strstr(err, "stage must be"));
        write_file(p, "[mod]\nname = m\n[stage_map]\nfile = m.tsv\n");
        CHECK(mod_apply_all(mods, NULL, 0, &c, &cs, NULL, err, sizeof err) != 0 && strstr(err, "needs 'file' and 'stage'"));
        free(c);
    }

    free(img);
    fs_rmtree(root);
    return g_failures != 0;
}
