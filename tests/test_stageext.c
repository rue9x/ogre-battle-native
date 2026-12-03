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
    return stageext_load(dir, "mods/t/stage.ini", ini, 30, "mods/t/mod.ini:3", err, 300);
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
    const StageExt *x = &g_stageext[0];
    CHECK(x->defined && x->base == 1 && x->namelen == 13 && !memcmp(x->name, "The Pond Keep", 13) && x->titlelen == 7);
    CHECK(x->unlock == (1u << 0 | 1u << 3) && x->has_pos && x->x == 216 && x->y == 150 && !strcmp(x->label, "@25 C6:6 8E"));
    CHECK(x->has_map && x->map.w == 2 && x->map.h == 2 && x->map.nblocks == 1 && x->has_units);
    CHECK(stageext_finalize(&g_stageext[0], NULL, NULL, err, sizeof err) == 0);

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
    CHECK(load(dir, "[stage]\nbase = 29\n", err) == 0 && stageext_finalize(&g_stageext[0], NULL, NULL, err, sizeof err) == 0);
    CHECK(!stageext_shadow(&g_stageext[0], 0, 0xD2B7 + 4 * 29, &v) && !stageext_shadow(&g_stageext[0], 5, 0xD353 + 58, &v) &&
          !stageext_shadow(&g_stageext[0], 0x11, 0xEB7A + 58, &v) && stageext_unlocked(&g_stageext[0], flags));
    flags[3] = 0;
    CHECK(stageext_unlocked(&g_stageext[0], flags));

    // OGRE-71: the story of the stage. Scripts, town records with names, shop rows and a song, no game image.
    put(dir, "ev.txt", "script a\n    say 5\n    end\nscript b\n    say 6\n    end\ntables\nstage_start a\nstage_script2 b\ntown 1 b\nopening a\n");
    put(dir, "towns.tsv", "name\tpopulation\tmorale\tcompatibility\tshop\ttown_type\tbase\nHQ One\t9100\t70\t60\t255\t255\t255\n"
                          "HQ Two\t14200\t30\t80\t255\t255\t255\nPond Inn\t5200\t66\t52\t1\t1\t0\n");
    put(dir, "shops.tsv", "shop\titem1\titem2\titem3\titem4\titem5\n1\t165\t168\t169\t170\t171\n");
    put(dir, "dlg.tsv", "id\ttext\n100\tHello\n");
    CHECK(load(dir, "[stage]\nbase = 1\nunits = units.tsv\nevents = ev.txt\ntowns = towns.tsv\nshops = shops.tsv\ndialogue = dlg.tsv\n"
                    "music = 9 1\n", err) == 0);
    x = &g_stageext[0];
    CHECK(x->has_events && x->ev.has_start && x->ev.start == 0x6001 && x->ev.script2 == 0x6003 && x->ev.town_set[1] && x->ev.town[1] == 0x6003);
    CHECK(x->ev.has_opening && x->ev.opening == 0x6001 && x->ev.code[0] == 0 && x->ev.code[1] == 0x64 && x->ev.code[2] == 0);
    CHECK(x->has_towns && x->ntowns == 3 && x->shops_set == 2 && x->has_music && x->music_upload == 9 && x->dialogue);
    CHECK(stageext_finalize(&g_stageext[0], NULL, NULL, err, sizeof err) == 0);   // no image: the dialogue block is not built
    // the town records: bank 05 after the roster (110 bytes), ended by the word FFFE
    CHECK(x->town_list == 0x6000 + 110);
    CHECK(stageext_shadow(x, 5, 0xD227 + 2, &v) == 1 && v == (x->town_list & 0xff) && stageext_shadow(x, 5, 0xD227 + 3, &v) == 1 && v == (x->town_list >> 8));
    CHECK(stageext_shadow(x, 5, 0xD227 + 4, &v) == 0);
    CHECK(stageext_window(x, 5, x->town_list + 2 * 9 + 6, &v) == 1 && v == 1);       // record 2: shop 1
    CHECK(stageext_window(x, 5, x->town_list + 2, &v) == 1 && v == (9100 & 0xff));
    CHECK(stageext_window(x, 5, x->town_list + 27, &v) == 1 && v == 0xFE && stageext_window(x, 5, x->town_list + 28, &v) == 1 && v == 0xFF);
    // the name: the record's name_ref points at a word in bank 09 that points at the string
    uint8_t lo, hi;
    CHECK(stageext_window(x, 5, x->town_list, &lo) && stageext_window(x, 5, x->town_list + 1, &hi));
    uint32_t ref = lo | (uint32_t)hi << 8, str;
    CHECK(stageext_window(x, 9, ref, &lo) && stageext_window(x, 9, ref + 1, &hi));
    str = lo | (uint32_t)hi << 8;
    CHECK(stageext_window(x, 9, str, &v) == 1 && v == 'H' && stageext_window(x, 9, str + 6, &v) == 1 && v == 0);
    // scripts: bank 07 from 6000 (byte 0 only ends), the lists after them; shadows of the pointer tables
    CHECK(stageext_window(x, 7, 0x6000, &v) == 1 && v == 0 && stageext_window(x, 7, 0x6001, &v) == 1 && v == 0x64);
    CHECK(stageext_shadow(x, 7, 0x8782 + 2, &v) == 1 && v == 0x01 && stageext_shadow(x, 7, 0x8782 + 3, &v) == 1 && v == 0x60);
    CHECK(stageext_shadow(x, 7, 0x87BE + 2, &v) == 1 && v == 0x03);
    CHECK(x->town_scripts == 0x6005 && x->list2_scripts == 0x6005 + 6);
    CHECK(stageext_shadow(x, 7, 0x84AE + 2, &v) == 1 && v == 0x05 && stageext_shadow(x, 7, 0x87FA + 2, &v) == 1 && v == 0x0B);
    CHECK(stageext_window(x, 7, 0x6005 + 2, &v) == 1 && v == 0x03 && stageext_window(x, 7, 0x6005, &v) == 1 && v == 0x00);   // town 1 own, 0 null
    // shop row 1, music type and scene_music row 25
    for (int k = 0; k < 5; k++) CHECK(stageext_shadow(x, 7, 0xCACA + 5 + k, &v) == 1 && v == (k ? 167 + k : 165));
    CHECK(stageext_shadow(x, 7, 0xCACA + 4, &v) == 0 && stageext_shadow(x, 7, 0xCACA + 10, &v) == 0);
    CHECK(stageext_shadow(x, 5, 0xD443 + 1, &v) == 1 && v == STAGEEXT_MUSIC_TYPE && stageext_shadow(x, 5, 0xD443 + 2, &v) == 0);
    CHECK(stageext_shadow(x, 5, 0xAB26 + 50, &v) == 1 && v == 9 && stageext_shadow(x, 5, 0xAB26 + 51, &v) == 1 && v == 1);
    CHECK(stageext_shadow(x, 0, 0xFEB3 + 3, &v) == 0);                                        // no dialogue block without an image

    // errors of the story keys name the file and line
    CHECK(load(dir, "[stage]\nbase = 1\nevents = nothing.txt\n", err) != 0 && strstr(err, "nothing.txt"));
    put(dir, "e1.txt", "script a\n    say 5\n    bogus 1\n    end\n");
    CHECK(load(dir, "[stage]\nbase = 1\nevents = e1.txt\n", err) != 0 && strstr(err, "e1.txt:3"));
    put(dir, "e2.txt", "script a\n    say 5\n    end\ntables\nstage_start nowhere\n");
    CHECK(load(dir, "[stage]\nbase = 1\nevents = e2.txt\n", err) != 0 && strstr(err, "e2.txt:5") && strstr(err, "nowhere"));
    put(dir, "e3.txt", "script a\n    say 5\n    end\ntables\ntown 1 a\ntown 1 a\n");
    CHECK(load(dir, "[stage]\nbase = 1\nevents = e3.txt\n", err) != 0 && strstr(err, "e3.txt:6") && strstr(err, "twice"));
    put(dir, "e4.txt", "script a\n    say 5\n    end\ntables\ntown 3 a\n");
    CHECK(load(dir, "[stage]\nbase = 1\nevents = e4.txt\ntowns = towns.tsv\n", err) == 0);
    CHECK(stageext_finalize(&g_stageext[0], NULL, NULL, err, sizeof err) != 0 && strstr(err, "town 3") && strstr(err, "3 towns"));
    put(dir, "t1.tsv", "name\tpopulation\tmorale\tcompatibility\tshop\ttown_type\tbase\nOnly\t1\t1\t1\t255\t0\t0\n");
    CHECK(load(dir, "[stage]\nbase = 1\ntowns = t1.tsv\n", err) != 0 && strstr(err, "at least 2 towns"));
    put(dir, "t2.tsv", "name\tpopulation\tmorale\tcompatibility\tshop\ttown_type\tbase\nA\t1\t1\t1\t30\t0\t0\n");
    CHECK(load(dir, "[stage]\nbase = 1\ntowns = t2.tsv\n", err) != 0 && strstr(err, "t2.tsv:2") && strstr(err, "shop"));
    {
        char many[2000] = "name\tpopulation\tmorale\tcompatibility\tshop\ttown_type\tbase\n";
        for (int i = 0; i < 21; i++) strcat(many, "Town\t100\t50\t50\t255\t0\t0\n");
        put(dir, "t3.tsv", many);
        CHECK(load(dir, "[stage]\nbase = 1\ntowns = t3.tsv\n", err) != 0 && strstr(err, "t3.tsv:22") && strstr(err, "more than 20 towns"));
        char twenty[2000] = "name\tpopulation\tmorale\tcompatibility\tshop\ttown_type\tbase\n";
        for (int i = 0; i < 20; i++) strcat(twenty, "Town\t100\t50\t50\t255\t0\t0\n");
        put(dir, "t4.tsv", twenty);
        CHECK(load(dir, "[stage]\nbase = 1\ntowns = t4.tsv\n", err) == 0 && g_stageext[0].ntowns == 20);
        CHECK(stageext_finalize(&g_stageext[0], NULL, NULL, err, sizeof err) == 0);
    }
    put(dir, "t5.tsv", "name\tname_ref\tpopulation\tmorale\tcompatibility\tshop\ttown_type\tbase\nA\t32768\t1\t1\t1\t255\t0\t0\nB\t1\t1\t1\t1\t255\t0\t0\n");
    CHECK(load(dir, "[stage]\nbase = 1\ntowns = t5.tsv\n", err) != 0 && strstr(err, "t5.tsv:2") && strstr(err, "not both"));
    put(dir, "s1.tsv", "shop\titem1\titem2\titem3\titem4\titem5\n30\t1\t1\t1\t1\t1\n");
    CHECK(load(dir, "[stage]\nbase = 1\nshops = s1.tsv\n", err) != 0 && strstr(err, "s1.tsv:2") && strstr(err, "shop"));
    // OGRE-90: tiles_from redirects the read of 00:CFF9 + base to 00:CFF9 + tiles_from
    {
        uint32_t to = 0;
        CHECK(load(dir, "[stage]\nbase = 2\ntiles_from = 7\n", err) == 0 && g_stageext[0].has_tiles && g_stageext[0].tiles_from == 7);
        CHECK(stageext_redirect(&g_stageext[0], 0, 0xCFF9 + 2, &to) == 1 && to == 0xCFF9 + 7);
        CHECK(stageext_redirect(&g_stageext[0], 0x80, 0xCFF9 + 2, &to) == 1);
        CHECK(!stageext_redirect(&g_stageext[0], 0, 0xCFF9 + 3, &to) && !stageext_redirect(&g_stageext[0], 5, 0xCFF9 + 2, &to));
        CHECK(load(dir, "[stage]\nbase = 2\ntiles_from = 0\n", err) == 0 && stageext_redirect(&g_stageext[0], 0, 0xCFF9 + 2, &to) && to == 0xCFF9);
        CHECK(load(dir, "[stage]\nbase = 2\ntiles_from = 30\n", err) != 0 && strstr(err, "tiles_from") && strstr(err, ":1"));
        CHECK(load(dir, "[stage]\nbase = 2\ntiles_from = abc\n", err) != 0 && strstr(err, "tiles_from"));
        CHECK(load(dir, "[stage]\nbase = 2\n", err) == 0 && !g_stageext[0].has_tiles && !stageext_redirect(&g_stageext[0], 0, 0xCFF9 + 2, &to));
    }
    // OGRE-89: the encounter row (05:E69F + 9 * base) of the new stage
    put(dir, "e1.tsv", "id\tterrain1\tlevel1\tclass1\tterrain2\tlevel2\tclass2\tterrain3\tlevel3\tclass3\n0\t1\t2\t3\t4\t5\t6\t7\t8\t9\n");
    CHECK(load(dir, "[stage]\nbase = 2\nencounters = e1.tsv\n", err) == 0 && g_stageext[0].has_encounters);
    CHECK(stageext_finalize(&g_stageext[0], NULL, NULL, err, sizeof err) == 0);
    for (int k = 0; k < 9; k++)
        CHECK(stageext_shadow(&g_stageext[0], 5, 0xE69F + 18 + k, &v) == 1 && v == k + 1);
    CHECK(!stageext_shadow(&g_stageext[0], 5, 0xE69F + 17, &v) && !stageext_shadow(&g_stageext[0], 5, 0xE69F + 27, &v));
    put(dir, "e2.tsv", "terrain1\tlevel1\tclass1\tterrain2\tlevel2\tclass2\tterrain3\tlevel3\tclass3\n1\t2\t3\t4\t5\t256\t7\t8\t9\n");
    CHECK(load(dir, "[stage]\nbase = 2\nencounters = e2.tsv\n", err) != 0 && strstr(err, "e2.tsv:2") && strstr(err, "class2"));
    put(dir, "e3.tsv", "terrain1\tlevel1\tclass1\n1\t2\t3\n");
    CHECK(load(dir, "[stage]\nbase = 2\nencounters = e3.tsv\n", err) != 0 && strstr(err, "e3.tsv:1") && strstr(err, "missing column"));
    put(dir, "e4.tsv", "terrain1\tlevel1\tclass1\tterrain2\tlevel2\tclass2\tterrain3\tlevel3\tclass3\n1\t2\t3\t4\t5\t6\t7\t8\t9\n1\t2\t3\t4\t5\t6\t7\t8\t9\n");
    CHECK(load(dir, "[stage]\nbase = 2\nencounters = e4.tsv\n", err) != 0 && strstr(err, "e4.tsv:3"));
    CHECK(load(dir, "[stage]\nbase = 2\n", err) == 0 && !g_stageext[0].has_encounters &&
          stageext_finalize(&g_stageext[0], NULL, NULL, err, sizeof err) == 0 && !stageext_shadow(&g_stageext[0], 5, 0xE69F + 18, &v));
    // OGRE-91: the unit count (05:D425 + base) and the list of unit slots (pointer 05:D3CB + 2 * base)
    {
        char sl[512] = "id\tx\ty\n";
        for (int k = 0; k < 10; k++) { char r[40]; snprintf(r, sizeof r, "%d\t%d\t%d\n", k, 1000 + k, 2000 + 256 * k); strcat(sl, r); }
        put(dir, "sl1.tsv", sl);
        CHECK(load(dir, "[stage]\nbase = 2\nunit_count = 4\nslots = sl1.tsv\n", err) == 0 && g_stageext[0].has_unit_count && g_stageext[0].has_slots);
        CHECK(stageext_finalize(&g_stageext[0], NULL, NULL, err, sizeof err) == 0);
        CHECK(stageext_shadow(&g_stageext[0], 5, 0xD425 + 2, &v) == 1 && v == 4);
        CHECK(!stageext_shadow(&g_stageext[0], 5, 0xD425 + 1, &v) && !stageext_shadow(&g_stageext[0], 5, 0xD425 + 3, &v));
        uint8_t lo, hi;
        CHECK(stageext_shadow(&g_stageext[0], 5, 0xD3CB + 4, &lo) == 1 && stageext_shadow(&g_stageext[0], 5, 0xD3CB + 5, &hi) == 1);
        unsigned ptr = lo | hi << 8;
        CHECK(ptr >= STAGEEXT_WIN_BASE && !stageext_shadow(&g_stageext[0], 5, 0xD3CB + 2, &v));
        for (int k = 0; k < 10; k++) {
            uint8_t b[4];
            for (int j = 0; j < 4; j++) CHECK(stageext_window(&g_stageext[0], 5, ptr + 4 * k + j, &b[j]) == 1);
            CHECK((b[0] | b[1] << 8) == 1000 + k && (b[2] | b[3] << 8) == 2000 + 256 * k);
        }
        put(dir, "sl2.tsv", "x\ty\n1\t2\n");
        CHECK(load(dir, "[stage]\nbase = 2\nslots = sl2.tsv\n", err) != 0 && strstr(err, "sl2.tsv") && strstr(err, "exactly 10"));
        strcpy(sl, "x\ty\n");
        for (int k = 0; k < 10; k++) strcat(sl, k == 3 ? "70000\t2\n" : "1\t2\n");
        put(dir, "sl3.tsv", sl);
        CHECK(load(dir, "[stage]\nbase = 2\nslots = sl3.tsv\n", err) != 0 && strstr(err, "sl3.tsv:5") && strstr(err, "column 'x'"));
        put(dir, "sl4.tsv", "x\tz\n1\t2\n");
        CHECK(load(dir, "[stage]\nbase = 2\nslots = sl4.tsv\n", err) != 0 && strstr(err, "sl4.tsv:1") && strstr(err, "unknown column"));
        CHECK(load(dir, "[stage]\nbase = 2\nunit_count = 0\n", err) != 0 && strstr(err, "unit_count"));
        CHECK(load(dir, "[stage]\nbase = 2\nunit_count = 11\n", err) != 0 && strstr(err, "unit_count"));
        put(dir, "u3.tsv", "b0\tclass\tb2\tb3\tb4\tb5\tb6\tb7\tb8\tb9\tb10\n4\t5\t255\t255\t255\t255\t1\t1\t1\t1\t1\n4\t5\t255\t255\t255\t255\t1\t1\t1\t1\t1\n");
        CHECK(load(dir, "[stage]\nbase = 2\nunits = u3.tsv\nunit_count = 3\n", err) != 0 && strstr(err, "unit_count 3") && strstr(err, "2 units"));
        CHECK(load(dir, "[stage]\nbase = 2\nunits = u3.tsv\nunit_count = 2\n", err) == 0);
        CHECK(load(dir, "[stage]\nbase = 2\n", err) == 0 && !g_stageext[0].has_unit_count && !g_stageext[0].has_slots &&
              stageext_finalize(&g_stageext[0], NULL, NULL, err, sizeof err) == 0 && !stageext_shadow(&g_stageext[0], 5, 0xD425 + 2, &v) &&
              !stageext_shadow(&g_stageext[0], 5, 0xD3CB + 4, &v));
    }
    // OGRE-92: the stage rule bytes: day_limit (word 05:D173), time_offset (05:D1AF), rating_terms (05:D407), swap_headquarters (05:D1CD)
    {
        CHECK(load(dir, "[stage]\nbase = 2\nday_limit = 600\ntime_offset = -3\nrating_terms = 2\nswap_headquarters = 0\n", err) == 0 &&
              stageext_finalize(&g_stageext[0], NULL, NULL, err, sizeof err) == 0);
        uint8_t lo, hi;
        CHECK(stageext_shadow(&g_stageext[0], 5, 0xD173 + 4, &lo) == 1 && stageext_shadow(&g_stageext[0], 5, 0xD173 + 5, &hi) == 1 && (lo | hi << 8) == 600);
        CHECK(!stageext_shadow(&g_stageext[0], 5, 0xD173 + 2, &v) && !stageext_shadow(&g_stageext[0], 5, 0xD173 + 6, &v));
        CHECK(stageext_shadow(&g_stageext[0], 5, 0xD1AF + 2, &v) == 1 && v == 0xFD && !stageext_shadow(&g_stageext[0], 5, 0xD1AF + 1, &v));
        CHECK(stageext_shadow(&g_stageext[0], 5, 0xD407 + 2, &v) == 1 && v == 2 && !stageext_shadow(&g_stageext[0], 5, 0xD407 + 3, &v));
        CHECK(stageext_shadow(&g_stageext[0], 5, 0xD1CD + 2, &v) == 1 && v == 0 && !stageext_shadow(&g_stageext[0], 5, 0xD1CD + 1, &v));
        CHECK(load(dir, "[stage]\nbase = 2\nday_limit = 0\n", err) != 0 && strstr(err, "mods/t/stage.ini") && strstr(err, "day_limit"));
        CHECK(load(dir, "[stage]\nbase = 2\nday_limit = 65536\n", err) != 0 && strstr(err, "day_limit"));
        CHECK(load(dir, "[stage]\nbase = 2\ntime_offset = 128\n", err) != 0 && strstr(err, "time_offset"));
        CHECK(load(dir, "[stage]\nbase = 2\nrating_terms = 4\n", err) != 0 && strstr(err, "rating_terms"));
        CHECK(load(dir, "[stage]\nbase = 2\nswap_headquarters = 2\n", err) != 0 && strstr(err, "swap_headquarters"));
        CHECK(load(dir, "[stage]\nbase = 2\n", err) == 0 && stageext_finalize(&g_stageext[0], NULL, NULL, err, sizeof err) == 0 &&
              !stageext_shadow(&g_stageext[0], 5, 0xD173 + 4, &v) && !stageext_shadow(&g_stageext[0], 5, 0xD1AF + 2, &v) &&
              !stageext_shadow(&g_stageext[0], 5, 0xD407 + 2, &v) && !stageext_shadow(&g_stageext[0], 5, 0xD1CD + 2, &v));
    }
    CHECK(load(dir, "[stage]\nbase = 1\nmusic = 9\n", err) != 0 && strstr(err, "music"));
    CHECK(load(dir, "[stage]\nbase = 1\nmusic = 9 300\n", err) != 0 && strstr(err, "music"));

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
    CHECK(load(dir, "[stage]\nbase = 1\nmap = big.tsv\n", err) == 0 && g_stageext[0].map.nblocks == 4);
    CHECK(stageext_finalize(&g_stageext[0], NULL, NULL, err, sizeof err) == 0);
    stageext_reset();

    // OGRE-86: several new stages. Ids 30 and 31; errors name the mod.ini line.
    stageext_reset();
    const char *w1 = "mods/t/mod.ini:3", *w2 = "mods/t/mod.ini:9";
    const char *s30 = "[stage]\nbase = 1\nname = A\ntitle = One\n";
    const char *s31 = "[stage]\nbase = 2\nname = B\ntitle = Two\nx = 208\ny = 88\nlabel = @39 A6:6 80:6 A4:6 88\n";
    CHECK(stageext_load(dir, "mods/t/a.ini", s30, 30, w1, err, sizeof err) == 0);
    CHECK(stageext_load(dir, "mods/t/b.ini", s31, 31, w2, err, sizeof err) == 0 && g_stageext[1].defined && g_stageext[1].id == 31);
    CHECK(stageext_finalize_all(NULL, NULL, err, sizeof err) == 0);
    CHECK(g_stageext[1].labelbin_len > 3);
    CHECK(g_stageext[0].labelbin_len == 0);
    // each stage serves its own name and title text
    uint8_t nv;
    CHECK(stageext_window(&g_stageext[0], 0x11, g_stageext[0].name_ptr, &nv) && nv == 'A' &&
          stageext_window(&g_stageext[1], 0x11, g_stageext[1].name_ptr, &nv) && nv == 'B');
    CHECK(stageext_load(dir, "mods/t/c.ini", s31, 31, "mods/t/mod.ini:15", err, sizeof err) != 0 && strstr(err, "mod.ini:15") &&
          strstr(err, "id 31 is already defined") && strstr(err, "mod.ini:9"));
    CHECK(stageext_load(dir, "mods/t/c.ini", s31, 37, "mods/t/mod.ini:15", err, sizeof err) != 0 && strstr(err, "mod.ini:15") &&
          strstr(err, "id 37 is not allowed") && strstr(err, "30..36"));
    // OGRE-109: the third new stage, id 32, with its own place
    const char *w3 = "mods/t/mod.ini:15";
    const char *s32 = "[stage]\nbase = 3\nname = C\ntitle = Three\nx = 100\ny = 60\nlabel = @39 A6:6 80:6 A4:6 88\n";
    CHECK(stageext_load(dir, "mods/t/c.ini", s32, 32, w3, err, sizeof err) == 0 && g_stageext[2].defined && g_stageext[2].id == 32);
    CHECK(stageext_finalize_all(NULL, NULL, err, sizeof err) == 0 && g_stageext[2].labelbin_len > 3);
    CHECK(stageext_window(&g_stageext[2], 0x11, g_stageext[2].name_ptr, &nv) && nv == 'C');
    CHECK(stageext_load(dir, "mods/t/c.ini", s32, 32, "mods/t/mod.ini:21", err, sizeof err) != 0 && strstr(err, "mod.ini:21") &&
          strstr(err, "id 32 is already defined") && strstr(err, "mod.ini:15"));
    // OGRE-110: the fourth new stage, id 33
    const char *w4 = "mods/t/mod.ini:27";
    const char *s33 = "[stage]\nbase = 4\nname = D\ntitle = Four\nx = 90\ny = 50\nlabel = @39 A6:6 80:6 A4:6 88\n";
    CHECK(stageext_load(dir, "mods/t/d.ini", s33, 33, w4, err, sizeof err) == 0 && g_stageext[3].defined && g_stageext[3].id == 33);
    CHECK(stageext_finalize_all(NULL, NULL, err, sizeof err) == 0 && g_stageext[3].labelbin_len > 3);
    CHECK(stageext_window(&g_stageext[3], 0x11, g_stageext[3].name_ptr, &nv) && nv == 'D');
    CHECK(stageext_load(dir, "mods/t/d.ini", s33, 33, "mods/t/mod.ini:30", err, sizeof err) != 0 && strstr(err, "mod.ini:30") &&
          strstr(err, "id 33 is already defined") && strstr(err, "mod.ini:27"));
    // OGRE-124: the fifth new stage, id 34
    const char *w5 = "mods/t/mod.ini:33";
    const char *s34 = "[stage]\nbase = 5\nname = E\ntitle = Five\nx = 80\ny = 40\nlabel = @39 A6:6 80:6 A4:6 88\n";
    CHECK(stageext_load(dir, "mods/t/e.ini", s34, 34, w5, err, sizeof err) == 0 && g_stageext[4].defined && g_stageext[4].id == 34);
    CHECK(stageext_finalize_all(NULL, NULL, err, sizeof err) == 0 && g_stageext[4].labelbin_len > 3);
    CHECK(stageext_window(&g_stageext[4], 0x11, g_stageext[4].name_ptr, &nv) && nv == 'E');
    CHECK(stageext_load(dir, "mods/t/e.ini", s34, 34, "mods/t/mod.ini:36", err, sizeof err) != 0 && strstr(err, "mod.ini:36") &&
          strstr(err, "id 34 is already defined") && strstr(err, "mod.ini:33"));
    // OGRE-127: the sixth new stage, id 35
    const char *w6 = "mods/t/mod.ini:39";
    const char *s35 = "[stage]\nbase = 6\nname = F\ntitle = Six\nx = 70\ny = 30\nlabel = @39 A6:6 80:6 A4:6 88\n";
    CHECK(stageext_load(dir, "mods/t/f.ini", s35, 35, w6, err, sizeof err) == 0 && g_stageext[5].defined && g_stageext[5].id == 35);
    CHECK(stageext_finalize_all(NULL, NULL, err, sizeof err) == 0 && g_stageext[5].labelbin_len > 3);
    CHECK(stageext_window(&g_stageext[5], 0x11, g_stageext[5].name_ptr, &nv) && nv == 'F');
    CHECK(stageext_load(dir, "mods/t/f.ini", s35, 35, "mods/t/mod.ini:42", err, sizeof err) != 0 && strstr(err, "mod.ini:42") &&
          strstr(err, "id 35 is already defined") && strstr(err, "mod.ini:39"));
    // OGRE-128: the seventh new stage, id 36
    const char *w7 = "mods/t/mod.ini:45";
    const char *s36 = "[stage]\nbase = 7\nname = G\ntitle = Seven\nx = 60\ny = 20\nlabel = @39 A6:6 80:6 A4:6 88\n";
    CHECK(stageext_load(dir, "mods/t/g.ini", s36, 36, w7, err, sizeof err) == 0 && g_stageext[6].defined && g_stageext[6].id == 36);
    CHECK(stageext_finalize_all(NULL, NULL, err, sizeof err) == 0 && g_stageext[6].labelbin_len > 3);
    CHECK(stageext_window(&g_stageext[6], 0x11, g_stageext[6].name_ptr, &nv) && nv == 'G');
    CHECK(stageext_load(dir, "mods/t/g.ini", s36, 36, "mods/t/mod.ini:48", err, sizeof err) != 0 && strstr(err, "mod.ini:48") &&
          strstr(err, "id 36 is already defined") && strstr(err, "mod.ini:45"));
    stageext_reset();
    CHECK(stageext_load(dir, "mods/t/a.ini", s30, 30, w1, err, sizeof err) == 0 && stageext_load(dir, "mods/t/c.ini", s32, 32, w3, err, sizeof err) == 0);
    CHECK(stageext_finalize_all(NULL, NULL, err, sizeof err) != 0 && strstr(err, "mod.ini:15") && strstr(err, "needs id 31"));   // a gap: 32 without 31
    stageext_reset();
    CHECK(stageext_load(dir, "mods/t/a.ini", s30, 30, w1, err, sizeof err) == 0 && stageext_load(dir, "mods/t/b.ini", s31, 31, w2, err, sizeof err) == 0);
    CHECK(stageext_load(dir, "mods/t/c.ini", s31, 29, "mods/t/mod.ini:15", err, sizeof err) != 0 && strstr(err, "id 29"));
    stageext_reset();
    CHECK(stageext_load(dir, "mods/t/b.ini", s31, 31, w2, err, sizeof err) == 0);       // a gap: 31 without 30
    CHECK(stageext_finalize_all(NULL, NULL, err, sizeof err) != 0 && strstr(err, "mod.ini:9") && strstr(err, "needs id 30"));
    stageext_reset();
    CHECK(stageext_load(dir, "mods/t/b.ini", "[stage]\nbase = 30\nx = 1\ny = 2\nlabel = @1 A6:6\n", 31, w2, err, sizeof err) != 0 &&
          strstr(err, "b.ini:") && strstr(err, "base"));                                 // a bad base
    CHECK(stageext_load(dir, "mods/t/b.ini", "[stage]\nbase = 2\n", 31, w2, err, sizeof err) != 0 && strstr(err, "b.ini:") &&
          strstr(err, "needs x, y and label"));                                           // the second stage has no row of the original
    stageext_reset();
    CHECK(stageext_load(dir, "mods/t/a.ini", s30, 30, w1, err, sizeof err) == 0 &&
          stageext_load(dir, "mods/t/b.ini", "[stage]\nbase = 2\nx = 1\ny = 2\nlabel = nonsense\n", 31, w2, err, sizeof err) == 0 &&
          stageext_finalize_all(NULL, NULL, err, sizeof err) != 0 && strstr(err, "b.ini") && strstr(err, "label"));
    stageext_reset();

    char cmd[500];
    snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
    if (system(cmd)) return 1;
    return g_failures != 0;
}
