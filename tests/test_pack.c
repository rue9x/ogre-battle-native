// Pack writer/reader round trip with a synthetic image (not the ROM), plus error cases.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/fsutil.h"
#include "res/image.h"
#include "res/pack.h"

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

    CHECK(pack_write(dir, img, N, err, sizeof err) == 0);
    uint8_t *out = NULL;
    size_t size = 0;
    CHECK(image_build(dir, &out, &size, err, sizeof err) == 0);
    CHECK(size == N && out && !memcmp(out, img, N));
    free(out);

    // 48 regions of 32 KiB, named by offset
    PackManifest m;
    CHECK(pack_read_manifest(dir, &m, err, sizeof err) == 0);
    CHECK(m.nregions == 48 && m.format == 1 && m.image_size == N);
    CHECK(!strcmp(m.regions[1].file, "code/008000.bin") && m.regions[1].offset == 0x8000);
    pack_manifest_free(&m);

    // unknown section types are ignored (with a warning), not an error
    char p[1100];
    snprintf(p, sizeof p, "%s/manifest.ini", dir);
    FILE *f = fopen(p, "ab");
    fputs("\n[table]\nfile = tables/x.tsv\nschema = x\n", f);
    fclose(f);
    CHECK(image_build(dir, &out, &size, err, sizeof err) == 0);
    free(out);

    // missing region file
    snprintf(p, sizeof p, "%s/code/008000.bin", dir);
    char saved[1100];
    snprintf(saved, sizeof saved, "%s.keep", p);
    CHECK(rename(p, saved) == 0);
    CHECK(image_build(dir, &out, &size, err, sizeof err) == -1 && strstr(err, "missing"));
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
               "[pack]\nformat=1\nsource_crc32=0\nimage_size=8\n"
               "[region]\nfile=code/a.bin\noffset=0\n[region]\nfile=code/b.bin\noffset=2\n");
    CHECK(image_build(dir2, &out, &size, err, sizeof err) == -1 && strstr(err, "overlap"));
    // gap: byte 4..7 uncovered
    write_text(dir2, "manifest.ini",
               "[pack]\nformat=1\nsource_crc32=0\nimage_size=8\n[region]\nfile=code/a.bin\noffset=0\n");
    CHECK(image_build(dir2, &out, &size, err, sizeof err) == -1 && strstr(err, "not covered"));
    // out of range
    write_text(dir2, "manifest.ini",
               "[pack]\nformat=1\nsource_crc32=0\nimage_size=8\n[region]\nfile=code/a.bin\noffset=0\n"
               "[region]\nfile=code/b.bin\noffset=6\n");
    CHECK(image_build(dir2, &out, &size, err, sizeof err) == -1 && strstr(err, "does not fit"));
    // exact cover works
    write_text(dir2, "manifest.ini",
               "[pack]\nformat=1\nsource_crc32=0\nimage_size=8\n[region]\nfile=code/a.bin\noffset=0\n"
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
