// Mod discovery, load order, disabling, overlays and error messages (synthetic schema, no game data).
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "mod/mod.h"
#include "res/fsutil.h"
#include "res/itemext.h"
#include "res/classext.h"

#define N 0x100u

static const TableColumn cols[] = {
    { .name = "hp", .kind = COL_U8, .offset = 0x10, .count = 4 },
    { .name = "mp", .kind = COL_U8, .offset = 0x20, .count = 4 },
};
static const TableSchema sch = { .name = "units", .rows = 4, .cols = cols, .ncols = 2 };
static const TableSchema *const schemas[] = { &sch };

static char root[1024];

static void put(const char *rel, const char *text) {
    char p[1200], d[1200];
    snprintf(p, sizeof p, "%s/%s", root, rel);
    snprintf(d, sizeof d, "%s", p);
    char *slash = strrchr(d, '/');
    *slash = 0;
    fs_mkdir_p(d);
    FILE *f = fopen(p, "wb");
    if (f) { fputs(text, f); fclose(f); }
}

static int apply(uint8_t *img, char *err) {
    uint8_t *p = calloc(1, N);
    size_t sz = N;
    int rc = mod_apply_all(root, schemas, 1, &p, &sz, NULL, err, 512);
    memcpy(img, p, N);
    free(p);
    return rc;
}

int main(int argc, char **argv) {
    (void)argc;
    char err[512];
    uint8_t img[N];
    snprintf(root, sizeof root, "%s.tmp", argv[0]);
    fs_rmtree(root);

    // no mods directory: nothing to do
    CHECK(apply(img, err) == 0);

    // two mods touch hp of id 1; "b" has lower priority so it loads first and "a" wins
    put("a/mod.ini", "[mod]\nname = Mod A\npriority = 5\n[table]\nfile = t.tsv\nschema = units\n");
    put("a/t.tsv", "id\thp\n1\t50\n");
    put("b/mod.ini", "[mod]\npriority = -1\n[table]\nfile = sub/t.tsv\nschema = units\n");
    put("b/sub/t.tsv", "id\thp\tmp\n1\t10\t7\n2\t20\t\n");
    put("notamod/readme.txt", "no mod.ini here");
    ModInfo *mods;
    int n;
    CHECK(mod_list(root, &mods, &n, err, sizeof err) == 0 && n == 2);
    CHECK(n == 2 && !strcmp(mods[0].dir, "b") && !strcmp(mods[0].name, "b") && !strcmp(mods[1].name, "Mod A"));
    mod_list_free(mods, n);
    CHECK(apply(img, err) == 0);
    CHECK(img[0x10] == 50 && img[0x20] == 7 && img[0x11] == 20 && img[0x21] == 0 && img[0x12] == 0);

    // equal priority: directory name order
    put("a/mod.ini", "[mod]\nname = Mod A\n[table]\nfile = t.tsv\nschema = units\n");
    put("b/mod.ini", "[mod]\n[table]\nfile = sub/t.tsv\nschema = units\n");
    CHECK(apply(img, err) == 0 && img[0x10] == 10);

    // disabled mod is skipped
    put("b/mod.ini", "[mod]\nenabled = false\n[table]\nfile = sub/t.tsv\nschema = units\n");
    CHECK(apply(img, err) == 0 && img[0x10] == 50 && img[0x20] == 0);

    // errors name the mod, file and line
    put("a/t.tsv", "id\thp\n1\t50\n2\t999\n");
    CHECK(apply(img, err) == -1 && strstr(err, "Mod A") && strstr(err, "mods/a/t.tsv:3:"));
    put("a/t.tsv", "id\thp\n1\t50\n");
    put("a/mod.ini", "[mod]\nname = Mod A\n[table]\nfile = t.tsv\nschema = nope\n");
    CHECK(apply(img, err) == -1 && strstr(err, "a/mod.ini:3:") && strstr(err, "unknown schema"));
    put("a/mod.ini", "[mod]\nname = Mod A\n[table]\nfile = missing.tsv\nschema = units\n");
    CHECK(apply(img, err) == -1 && strstr(err, "cannot read"));
    put("a/mod.ini", "[mod]\nname = Mod A\n[table]\nfile = ../b/sub/t.tsv\nschema = units\n");
    CHECK(apply(img, err) == -1 && strstr(err, "inside the mod"));
    put("a/mod.ini", "[mod]\npriority = high\n");
    CHECK(apply(img, err) == -1 && strstr(err, "a/mod.ini:1:") && strstr(err, "priority"));
    put("a/mod.ini", "[mod]\n[weird]\n");
    CHECK(apply(img, err) == -1 && strstr(err, "unknown section"));

    // new items (ids above 200) go to the item overlay, the rest of the file goes to the table
    {
        const TableSchema *its = schema_find("items");
        const TableSchema *const sl[] = { its };
        size_t isz = 0x40000;
        uint8_t *ip = calloc(1, isz);
        fs_rmtree(root);
        put("n/mod.ini", "[mod]\n[table]\nfile = items.tsv\nschema = items\n");
        put("n/items.tsv", "id\tvalue\ttype\tname\tstr\tint\tres_physical\tres_fire\tres_cold\tres_lightning\tres_black\tres_white\n"
                           "1\t5\t\t\t\t\t\t\t\t\t\t\n201\t99\t0\tNEW\t4\t-1\t0\t0\t0\t0\t0\t0\n");
        CHECK(its && mod_apply_all(root, sl, 1, &ip, &isz, NULL, err, sizeof err) == 0);
        CHECK(ip[0x3C612] == 5 && g_itemext.n == 1 && g_itemext.value[0] == 99 && g_itemext.stat[1][0] == -1);
        put("n/items.tsv", "id\tname\tvalue\n201\tNEW\t9\n");
        CHECK(mod_apply_all(root, sl, 1, &ip, &isz, NULL, err, sizeof err) == -1 && strstr(err, "mods/n/items.tsv:2:") && strstr(err, "'str'"));
        put("n/items.tsv", "id\tvalue\n1\t5\n255\t1\n");
        CHECK(mod_apply_all(root, sl, 1, &ip, &isz, NULL, err, sizeof err) == -1 && strstr(err, "mods/n/items.tsv:3:") && strstr(err, "255"));
        put("n/mod.ini", "[mod]\nenabled = false\n[table]\nfile = items.tsv\nschema = items\n");
        CHECK(mod_apply_all(root, sl, 1, &ip, &isz, NULL, err, sizeof err) == 0 && g_itemext.n == 0);   // no mods: no overlay
        free(ip);
    }

    // new classes (ids above 125) go to the class overlay
    {
        const TableSchema *cs = schema_find("classes");
        const TableSchema *const sl[] = { cs };
        size_t csz = 0x90000;
        uint8_t *cp = calloc(1, csz);
        fs_rmtree(root);
        put("c/mod.ini", "[mod]\n[table]\nfile = classes.tsv\nschema = classes\n");
        put("c/classes.tsv", "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\n126\tZOLA\t300\t5\t6\t7\t8\t9\t10\t12\n");
        CHECK(cs && mod_apply_all(root, sl, 1, &cp, &csz, NULL, err, sizeof err) == 0);
        CHECK(g_classext.n == 1 && g_classext.hp[0] == 300 && g_classext.base_class[0] == 12);
        put("c/classes.tsv", "id\tname\thp\n126\tZOLA\t300\n");
        CHECK(mod_apply_all(root, sl, 1, &cp, &csz, NULL, err, sizeof err) == -1 && strstr(err, "mods/c/classes.tsv:2:") && strstr(err, "'str'"));
        put("c/classes.tsv", "id\thp\n255\t1\n");
        CHECK(mod_apply_all(root, sl, 1, &cp, &csz, NULL, err, sizeof err) == -1 && strstr(err, "mods/c/classes.tsv:2:") && strstr(err, "255"));
        put("c/mod.ini", "[mod]\nenabled = false\n[table]\nfile = classes.tsv\nschema = classes\n");
        CHECK(mod_apply_all(root, sl, 1, &cp, &csz, NULL, err, sizeof err) == 0 && g_classext.n == 0);
        free(cp);
    }

    // mod check report (OGRE-65): changes per mod, overlaps, errors with file:line
    {
        fs_rmtree(root);
        put("a/mod.ini", "[mod]\nname = Mod A\n[table]\nfile = t.tsv\nschema = units\n");
        put("a/t.tsv", "id\thp\tmp\n1\t50\t3\n2\t51\t\n");
        put("b/mod.ini", "[mod]\npriority = 1\n[table]\nfile = t.tsv\nschema = units\n");
        put("b/t.tsv", "id\thp\n2\t9\n3\t9\n");
        put("c/mod.ini", "[mod]\npriority = 2\n[table]\nfile = t.tsv\nschema = units\n");
        put("c/t.tsv", "id\tmp\n2\t9\n");   // other column of the same row: no overlap
        uint8_t *p = calloc(1, N);
        size_t sz = N;
        ModReport rep;
        CHECK(mod_apply_all_report(root, schemas, 1, &p, &sz, &rep, err, sizeof err) == 0);
        CHECK(rep.nmods == 3 && rep.nerr == 0);
        int na = 0;
        for (int i = 0; i < rep.nt; i++) na += rep.t[i].mod == 0;
        CHECK(na == 3);   // id 1 hp, id 1 mp, id 2 hp (the empty mp cell is not a change)
        ModConflict *cf;
        int nc = mod_report_conflicts(&rep, &cf);
        CHECK(nc == 1 && cf[0].mod_a == 0 && cf[0].mod_b == 1 && strstr(cf[0].what, "units: id 2 hp"));
        CHECK(strstr(cf[0].where_a, "mods/a/t.tsv:3") && strstr(cf[0].where_b, "mods/b/t.tsv:2"));
        free(cf);
        mod_report_free(&rep);

        // whole-list touches overlap every item of the group and each other
        ModReport w = { 0 };
        ModInfo mi[3] = { { "x", "X", 0, 1 }, { "y", "Y", 0, 1 }, { "z", "Z", 0, 1 } };
        w.mods = mi;
        w.nmods = 3;
        ModTouch tt[] = { { 0, "events", "script S1", "x/e.txt", 4 }, { 1, "events", "", "y/e.txt", 0 },
                          { 2, "events", "", "z/e.txt", 0 }, { 2, "sfx", "", "z/s.txt", 0 }, { 0, "song", "song 1", "x/s", 0 },
                          { 1, "song", "song 2", "y/s", 0 } };
        w.t = tt;
        w.nt = 6;
        nc = mod_report_conflicts(&w, &cf);
        CHECK(nc == 3);   // x vs y, x vs z, y vs z; no overlap for sfx or the two songs
        free(cf);

        // a broken mod: error names file and line, the other mods still run and are listed
        put("b/t.tsv", "id\tnope\n2\t9\n");
        CHECK(mod_apply_all_report(root, schemas, 1, &p, &sz, &rep, err, sizeof err) == -1);
        CHECK(rep.nerr == 1 && strstr(rep.errors[0], "mods/b/t.tsv:1:") && strstr(rep.errors[0], "nope"));
        CHECK(mod_report_print(&rep, tmpfile()) == 1);
        int nb = 0, nc2 = 0;
        for (int i = 0; i < rep.nt; i++) { nb += rep.t[i].mod == 1; nc2 += rep.t[i].mod == 2; }
        CHECK(nb == 0 && nc2 == 1);
        mod_report_free(&rep);
        free(p);
    }

    fs_rmtree(root);
    return g_failures != 0;
}
