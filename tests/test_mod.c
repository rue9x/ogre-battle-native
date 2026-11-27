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

    fs_rmtree(root);
    return g_failures != 0;
}
