// New stages (OGRE-68): stage ini parsing, windows, table shadows, unlock rule. No game data.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "check.h"
#include "res/lz.h"
#include "res/stageext.h"

static void put(const char *dir, const char *name, const char *text) {
    char p[400];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "wb");
    if (f) { fputs(text, f); fclose(f); }
}

// A 64x64 map: tile (x + y) & 0xFF, except one marked cell.
static char *make_map(int w, int h, int mark_x, int mark_y) {
    char *s = malloc((size_t)w * h * 3 + 10), *p = s;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) p += sprintf(p, x ? "\t%02X" : "%02X", x == mark_x && y == mark_y ? 0xEE : (x + y) & 0xFF);
        *p++ = '\n';
    }
    *p = 0;
    return s;
}

static int load(const char *dir, const char *ini, char *err) {
    stageext_reset();
    return stageext_load(dir, "mods/t/stage.ini", ini, err, 300);
}

int main(void) {
    char dir[] = "/tmp/ogre_stageext_XXXXXX", err[300];
    if (!mkdtemp(dir)) return 1;
    char *map = make_map(64, 64, 5, 7);
    put(dir, "map.tsv", map);
    free(map);
    put(dir, "units.tsv", "id\tb0\tclass\tb2\tb3\tb4\tb5\tb6\tb7\tb8\tb9\tb10\n1\t4\t24\t255\t255\t3\t44\t11\t2\t2\t6\t2\n2\t5\t111\t1\t2\t3\t4\t5\t6\t7\t8\t9\n");

    CHECK(load(dir, "[stage]\nbase = 1\nname = The Pond Keep\ntitle = Ripples\nunlock_after = 0 3\nx = 216\ny = 150\n"
                    "label = @25 C6:6 8E\nmap = map.tsv\nunits = units.tsv\n", err) == 0);
    const StageExt *x = &g_stageext;
    CHECK(x->defined && x->base == 1 && x->namelen == 13 && !memcmp(x->name, "The Pond Keep", 13) && x->titlelen == 7);
    CHECK(x->unlock == (1u << 0 | 1u << 3) && x->has_pos && x->x == 216 && x->y == 150 && !strcmp(x->label, "@25 C6:6 8E"));
    CHECK(x->has_map && x->map.w == 2 && x->map.h == 2 && x->map.nblocks == 1 && x->has_units);
    CHECK(stageext_finalize(&g_stageext, err, sizeof err) == 0);

    // roster window: bank 05 at 6000, 11 bytes per record, then unused records
    uint8_t v;
    CHECK(stageext_window(x, 5, 0x6000, &v) == 1 && v == 4);
    CHECK(stageext_window(x, 0x85, 0x6001, &v) == 1 && v == 24);                   // bank 85 mirrors 05
    CHECK(stageext_window(x, 5, 0x6000 + 11, &v) == 1 && v == 5);
    CHECK(stageext_window(x, 5, 0x6000 + 22, &v) == 1 && v == 0xFF);              // record 2: unused
    CHECK(stageext_window(x, 5, 0x6000 + 9 + 22, &v) == 1 && v == 0);
    // the map: block pointer in bank 00 at 6000 (lo hi bank), the block in the window it points to
    uint32_t a = 0, bank = 0;
    for (int i = 0; i < 3; i++) {
        CHECK(stageext_window(x, 0, 0x6000 + i, &v) == 1);
        if (i == 0) a = v; else if (i == 1) a |= (uint32_t)v << 8; else bank = v;
    }
    CHECK(bank >= STAGEEXT_WIN_FIRST_BANK && bank < STAGEEXT_WIN_FIRST_BANK + STAGEEXT_WIN_BANKS && a >= 0x6000 + 110);
    uint8_t blk[4096 + 64];
    size_t n = 0;
    for (; n < sizeof blk; n++)
        if (!stageext_window(x, bank, a + (uint32_t)n, &blk[n])) break;
    size_t dl, used;
    char e[200];
    uint8_t *d = lz_decompress(blk, n, &dl, &used, e, sizeof e);
    CHECK(d && dl == 4096 && used == x->map.len[0]);
    if (d) {
        CHECK(d[0] == 0 && d[1] == 1 && d[64 * 7 + 5] == 0xEE && d[64 * 7 + 6] == ((6 + 7) & 0xFF));
        free(d);
    }
    // name and title: text window of bank 11 at 7C00
    CHECK(x->name_ptr == STAGEEXT_TEXT_BASE && x->title_ptr == STAGEEXT_TEXT_BASE + 14);
    CHECK(stageext_window(x, 0x11, x->name_ptr, &v) == 1 && v == 'T');
    CHECK(stageext_window(x, 0x11, x->title_ptr, &v) == 1 && v == 'R');
    CHECK(stageext_window(x, 0x11, x->title_ptr + 7, &v) == 1 && v == 0);
    CHECK(stageext_window(x, 0x12, STAGEEXT_TEXT_BASE, &v) == 0);

    // shadows: the base stage's (1) rows of the four tables
    CHECK(stageext_shadow(x, 0, 0xD2B7 + 4, &v) == 1 && v == 2);                  // width in 32-tile units
    CHECK(stageext_shadow(x, 0x80, 0xD2B7 + 5, &v) == 1 && v == 2);
    CHECK(stageext_shadow(x, 0, 0xD2B7 + 6, &v) == 1 && v == 0x00);
    CHECK(stageext_shadow(x, 0, 0xD2B7 + 7, &v) == 1 && v == 0x60);
    CHECK(stageext_shadow(x, 0, 0xD2B7 + 8, &v) == 0 && stageext_shadow(x, 0, 0xD2B7 + 3, &v) == 0);
    CHECK(stageext_shadow(x, 5, 0xD353 + 2, &v) == 1 && v == 0x00 && stageext_shadow(x, 5, 0xD353 + 3, &v) == 1 && v == 0x60);
    CHECK(stageext_shadow(x, 5, 0xD353 + 4, &v) == 0);
    CHECK(stageext_shadow(x, 0x11, 0xEB7A + 2, &v) == 1 && v == (x->name_ptr & 0xff));
    CHECK(stageext_shadow(x, 0x11, 0xEB7A + 3, &v) == 1 && v == (x->name_ptr >> 8));
    CHECK(stageext_shadow(x, 0x11, 0xE9DB + 2, &v) == 1 && v == (x->title_ptr & 0xff));
    CHECK(stageext_shadow(x, 0x12, 0xE9DB + 2, &v) == 0);

    // unlock rule: every listed stage must be cleared
    uint8_t flags[30] = { 0 };
    CHECK(!stageext_unlocked(x, flags));
    flags[0] = 1;
    CHECK(!stageext_unlocked(x, flags));
    flags[3] = 1;
    CHECK(stageext_unlocked(x, flags));

    // a stage with no map, units, names or rule replaces nothing and is always selectable
    CHECK(load(dir, "[stage]\nbase = 29\n", err) == 0 && stageext_finalize(&g_stageext, err, sizeof err) == 0);
    CHECK(!stageext_shadow(&g_stageext, 0, 0xD2B7 + 4 * 29, &v) && !stageext_shadow(&g_stageext, 5, 0xD353 + 58, &v) &&
          !stageext_shadow(&g_stageext, 0x11, 0xEB7A + 58, &v) && stageext_unlocked(&g_stageext, flags));
    flags[3] = 0;
    CHECK(stageext_unlocked(&g_stageext, flags));

    // errors name the file
    CHECK(load(dir, "[stage]\nname = x\n", err) != 0 && strstr(err, "mods/t/stage.ini") && strstr(err, "base"));
    CHECK(load(dir, "[stage]\nbase = 30\n", err) != 0 && strstr(err, "0..29"));
    CHECK(load(dir, "[stage]\nbase = 1\nunknown = 3\n", err) != 0 && strstr(err, "unknown key 'unknown'"));
    CHECK(load(dir, "[stage]\nbase = 1\nunlock_after = 40\n", err) != 0 && strstr(err, "unlock_after"));
    CHECK(load(dir, "[stage]\nbase = 1\nx = 3\n", err) != 0 && strstr(err, "x and y"));
    CHECK(load(dir, "[stage]\nbase = 1\nmap = nothing.tsv\n", err) != 0 && strstr(err, "nothing.tsv"));
    CHECK(load(dir, "[stage]\nbase = 1\nmap = ../map.tsv\n", err) != 0 && strstr(err, "inside the mod"));
    put(dir, "small.tsv", "01\t02\n03\t04\n");
    CHECK(load(dir, "[stage]\nbase = 1\nmap = small.tsv\n", err) != 0 && strstr(err, "64, 96 or 128"));
    put(dir, "bad.tsv", "id\tclass\n1\t999\n");
    CHECK(load(dir, "[stage]\nbase = 1\nunits = bad.tsv\n", err) != 0 && strstr(err, "missing column 'b0'"));
    put(dir, "bad2.tsv", "id\tb0\tclass\tb2\tb3\tb4\tb5\tb6\tb7\tb8\tb9\tb10\n1\t4\t999\t1\t1\t1\t1\t1\t1\t1\t1\t1\n");
    CHECK(load(dir, "[stage]\nbase = 1\nunits = bad2.tsv\n", err) != 0 && strstr(err, "bad2.tsv:2") && strstr(err, "999"));
    CHECK(load(dir, "[stage]\nbase = 1\nname = \n", err) != 0 && strstr(err, "name"));
    CHECK(load(dir, "[mod]\nbase = 1\n", err) != 0 && strstr(err, "[stage]"));

    // a 128 x 128 map is four blocks and does not fit the windows when it does not compress
    char *big = make_map(128, 128, 0, 0);
    put(dir, "big.tsv", big);
    free(big);
    CHECK(load(dir, "[stage]\nbase = 1\nmap = big.tsv\n", err) == 0 && g_stageext.map.nblocks == 4);
    CHECK(stageext_finalize(&g_stageext, err, sizeof err) == 0);
    stageext_reset();

    char cmd[500];
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    if (system(cmd)) return 1;
    return g_failures != 0;
}
