// Pack writer/reader round trip with a synthetic image (not the ROM), plus error cases.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/fsutil.h"
#include "res/image.h"
#include "res/pack.h"
#include "res/table.h"

#define N 0x180000u

static void write_text(const char *dir, const char *name, const char *text) {
    char p[1024];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "wb");
    if (f) { fputs(text, f); fclose(f); }
}

int main(int argc, char **argv) {
    (void)argc;
    // temp dir next to the test binary (inside the build tree)
    char dir[1024], err[256];
    snprintf(dir, sizeof dir, "%s.tmp", argv[0]);
    fs_rmtree(dir);

    uint8_t *img = malloc(N);
    uint32_t x = 12345;
    for (size_t i = 0; i < N; i++) { x = x * 1664525u + 1013904223u; img[i] = x >> 24; }

    // Synthetic schema (no game data): a u16 column and a packed text column.
    static const TableColumn cols[] = {
        { .name = "name", .kind = COL_TEXT, .offset = 0x2000, .count = 3,
          .bank_base = 0, .block_start = 0x3000, .block_end = 0x3009 },
        { .name = "hp", .kind = COL_U16, .offset = 0x1000, .count = 4 },
    };
    static const TableSchema sch = { .name = "units", .rows = 4, .cols = cols, .ncols = 2 };
    const TableSchema *const schemas[] = { &sch };
    const uint8_t ptrs[] = { 0x00, 0xB0, 0x03, 0xB0, 0x05, 0xB0 };   // 0x8000 + 0x3000 + k
    memcpy(img + 0x2000, ptrs, sizeof ptrs);
    memcpy(img + 0x3000, "AB\0C\0DEF\0", 9);

    CHECK(pack_write_ex(dir, img, N, schemas, 1, err, sizeof err) == 0);
    uint8_t *out = NULL;
    size_t size = 0;
    CHECK(image_build_ex(dir, schemas, 1, &out, &size, err, sizeof err) == 0);
    CHECK(size == N && out && !memcmp(out, img, N));
    free(out);

    // 48 chunks; chunk 0 holds every table byte and is split into 4 regions around them
    PackManifest m;
    CHECK(pack_read_manifest(dir, &m, err, sizeof err) == 0);
    CHECK(m.format == 2 && m.image_size == N && m.ntables == 1);
    CHECK(m.ntables == 1 && !strcmp(m.tables[0].schema, "units") && !strcmp(m.tables[0].file, "tables/units.tsv"));
    CHECK(m.nregions == 51);
    int found = 0;
    for (int i = 0; i < m.nregions; i++)
        if (!strcmp(m.regions[i].file, "code/008000.bin") && m.regions[i].offset == 0x8000) found = 1;
    CHECK(found);
    pack_manifest_free(&m);

    // editing a TSV cell changes the built image at the schema offset
    char p[1100];
    snprintf(p, sizeof p, "%s/tables/units.tsv", dir);
    uint8_t *tsv;
    size_t tlen;
    CHECK(fs_read_file(p, &tsv, &tlen) == 0);
    char *tsv2;
    CHECK(table_decode(&sch, img, N, &tsv2, &tlen, err, sizeof err) == 0);
    CHECK(!strcmp((char *)tsv, tsv2));
    free(tsv2);
    FILE *f = fopen(p, "wb");
    fputs("id\tname\thp\n1\tAB\t513\n2\tC\t0\n3\tDEF\t0\n4\t\t0\n", f);
    fclose(f);
    CHECK(image_build_ex(dir, schemas, 1, &out, &size, err, sizeof err) == 0);
    CHECK(out && out[0x1000] == 0x01 && out[0x1001] == 0x02 && out[0x1002] == 0 && out[0x1003] == 0);
    free(out);
    // unknown schema is an error naming the file
    CHECK(image_build_ex(dir, NULL, 0, &out, &size, err, sizeof err) == -1 && strstr(err, "tables/units.tsv"));
    f = fopen(p, "wb");
    fputs((char *)tsv, f);
    fclose(f);
    free(tsv);

    // missing region file
    snprintf(p, sizeof p, "%s/code/008000.bin", dir);
    char saved[1100];
    snprintf(saved, sizeof saved, "%s.keep", p);
    CHECK(rename(p, saved) == 0);
    CHECK(image_build_ex(dir, schemas, 1, &out, &size, err, sizeof err) == -1 && strstr(err, "missing"));
    CHECK(rename(saved, p) == 0);

    // overlapping regions: add a second manifest region at an already covered offset
    char dir2[1100];
    snprintf(dir2, sizeof dir2, "%s2", dir);
    fs_rmtree(dir2);
    fs_mkdir_p(dir2);
    char sub[1100];
    snprintf(sub, sizeof sub, "%s/code", dir2);
    fs_mkdir_p(sub);
    write_text(dir2, "code/a.bin", "AAAA");
    write_text(dir2, "code/b.bin", "BBBB");
    write_text(dir2, "manifest.ini",
               "[pack]\nformat=2\nsource_crc32=0\nimage_size=8\n"
               "[region]\nfile=code/a.bin\noffset=0\n[region]\nfile=code/b.bin\noffset=2\n");
    CHECK(image_build(dir2, &out, &size, err, sizeof err) == -1 && strstr(err, "overlap"));
    // gap: byte 4..7 uncovered
    write_text(dir2, "manifest.ini",
               "[pack]\nformat=2\nsource_crc32=0\nimage_size=8\n[region]\nfile=code/a.bin\noffset=0\n");
    CHECK(image_build(dir2, &out, &size, err, sizeof err) == -1 && strstr(err, "not covered"));
    // out of range
    write_text(dir2, "manifest.ini",
               "[pack]\nformat=2\nsource_crc32=0\nimage_size=8\n[region]\nfile=code/a.bin\noffset=0\n"
               "[region]\nfile=code/b.bin\noffset=6\n");
    CHECK(image_build(dir2, &out, &size, err, sizeof err) == -1 && strstr(err, "does not fit"));
    // exact cover works
    write_text(dir2, "manifest.ini",
               "[pack]\nformat=2\nsource_crc32=0\nimage_size=8\n[region]\nfile=code/a.bin\noffset=0\n"
               "[region]\nfile=code/b.bin\noffset=4\n");
    CHECK(image_build(dir2, &out, &size, err, sizeof err) == 0 && !memcmp(out, "AAAABBBB", 8));
    free(out);
    // no manifest
    CHECK(image_build("/nonexistent/pack", &out, &size, err, sizeof err) == -1);

    fs_rmtree(dir);
    fs_rmtree(dir2);
    free(img);
    return g_failures != 0;
}
