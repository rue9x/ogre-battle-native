// Mod discovery, load order, disabling, overlays and error messages (synthetic schema, no game data).
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "mod/mod.h"
#include "res/fsutil.h"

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

    fs_rmtree(root);
    return g_failures != 0;
}
