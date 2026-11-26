#include "res/pack.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/crc32.h"
#include "res/fsutil.h"
#include "res/ini.h"

int pack_write(const char *dir, const uint8_t *image, size_t size, char *err, size_t errlen) {
    char path[1200];
    snprintf(path, sizeof path, "%s/code", dir);
    if (fs_mkdir_p(path) != 0) { snprintf(err, errlen, "cannot create %s", path); return -1; }

    snprintf(path, sizeof path, "%s/manifest.ini", dir);
    FILE *m = fopen(path, "wb");
    if (!m) { snprintf(err, errlen, "cannot write %s", path); return -1; }
    fprintf(m, "; Resource pack written by ogre-install. Do not edit.\n[pack]\nformat = %d\n"
               "source_crc32 = %08X\nimage_size = %zu\n",
            PACK_FORMAT, crc32_buf(image, size), size);

    for (size_t off = 0; off < size; off += PACK_REGION_SIZE) {
        size_t n = size - off < PACK_REGION_SIZE ? size - off : PACK_REGION_SIZE;
        char rel[64];
        snprintf(rel, sizeof rel, "code/%06zX.bin", off);
        snprintf(path, sizeof path, "%s/%s", dir, rel);
        FILE *f = fopen(path, "wb");
        int ok = f && fwrite(image + off, 1, n, f) == n;
        if (f && fclose(f) != 0) ok = 0;
        if (!ok) { snprintf(err, errlen, "cannot write %s", path); fclose(m); return -1; }
        fprintf(m, "\n[region]\nfile = %s\noffset = 0x%06zX\n", rel, off);
    }
    if (fclose(m) != 0) { snprintf(err, errlen, "cannot write manifest"); return -1; }
    return 0;
}

static int parse_u32(const char *s, uint32_t *out) {
    char *end;
    unsigned long v = strtoul(s, &end, 0);   // base 0: accepts 0x... and decimal
    if (end == s || *end) return -1;
    *out = (uint32_t)v;
    return 0;
}

void pack_manifest_free(PackManifest *m) {
    for (int i = 0; i < m->nregions; i++) free(m->regions[i].file);
    free(m->regions);
    memset(m, 0, sizeof *m);
}

int pack_read_manifest(const char *dir, PackManifest *m, char *err, size_t errlen) {
    memset(m, 0, sizeof *m);
    char path[1200], perr[256];
    snprintf(path, sizeof path, "%s/manifest.ini", dir);
    Ini ini;
    if (ini_load(&ini, path, perr, sizeof perr) != 0) { snprintf(err, errlen, "%s", perr); return -1; }

    int have_pack = 0;
    for (int i = 0; i < ini.nsections; i++) {
        IniSection *s = &ini.sections[i];
        if (!strcmp(s->name, "pack")) {
            const char *fmt = ini_get(s, "format"), *crc = ini_get(s, "source_crc32"), *sz = ini_get(s, "image_size");
            uint32_t c;
            if (!fmt || parse_u32(fmt, &m->format) != 0) { snprintf(err, errlen, "manifest: bad [pack] format"); goto fail; }
            if (m->format != PACK_FORMAT) {
                snprintf(err, errlen, "manifest: unsupported pack format %u (this build reads %d)", m->format, PACK_FORMAT);
                goto fail;
            }
            if (!crc || sscanf(crc, "%x", &c) != 1) { snprintf(err, errlen, "manifest: bad [pack] source_crc32"); goto fail; }
            m->source_crc32 = c;
            if (!sz || parse_u32(sz, &m->image_size) != 0 || !m->image_size) { snprintf(err, errlen, "manifest: bad [pack] image_size"); goto fail; }
            have_pack = 1;
        } else if (!strcmp(s->name, "region")) {
            const char *file = ini_get(s, "file"), *off = ini_get(s, "offset");
            uint32_t o;
            if (!file || !off || parse_u32(off, &o) != 0) {
                snprintf(err, errlen, "manifest: [region] at line %d needs 'file' and 'offset'", s->line);
                goto fail;
            }
            PackRegion *r = realloc(m->regions, (m->nregions + 1) * sizeof *r);
            if (!r) { snprintf(err, errlen, "out of memory"); goto fail; }
            m->regions = r;
            r[m->nregions].file = strdup(file);
            r[m->nregions].offset = o;
            m->nregions++;
        } else if (*s->name) {
            fprintf(stderr, "pack: warning: ignoring unknown section [%s] (line %d)\n", s->name, s->line);
        }
    }
    if (!have_pack) { snprintf(err, errlen, "manifest: missing [pack] section"); goto fail; }
    ini_free(&ini);
    return 0;
fail:
    ini_free(&ini);
    pack_manifest_free(m);
    return -1;
}
