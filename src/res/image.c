#include "res/image.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/fsutil.h"
#include "res/pack.h"

int image_build(const char *pack_dir, uint8_t **out, size_t *size, char *err, size_t errlen) {
    int n;
    const TableSchema *const *all = schemas_all(&n);
    return image_build_ex(pack_dir, all, n, out, size, err, errlen);
}

int image_build_ex(const char *pack_dir, const TableSchema *const *schemas, int nschemas, uint8_t **out,
                   size_t *size, char *err, size_t errlen) {
    PackManifest m;
    if (pack_read_manifest(pack_dir, &m, err, errlen) != 0) return -1;
    uint8_t *img = calloc(m.image_size, 1);
    uint8_t *used = calloc(m.image_size, 1);   // marks bytes already supplied by a region or table
    if (!img || !used) { snprintf(err, errlen, "out of memory"); goto fail; }

    const TableSchema **tsch = calloc((size_t)m.ntables + 1, sizeof *tsch);
    if (!tsch) { snprintf(err, errlen, "out of memory"); goto fail; }
    for (int i = 0; i < m.ntables; i++) {
        for (int k = 0; k < nschemas; k++)
            if (!strcmp(schemas[k]->name, m.tables[i].schema)) tsch[i] = schemas[k];
        if (!tsch[i]) {
            snprintf(err, errlen, "manifest: %s: unknown schema '%s'", m.tables[i].file, m.tables[i].schema);
            free(tsch);
            goto fail;
        }
    }

    for (int i = 0; i < m.nregions; i++) {
        const PackRegion *r = &m.regions[i];
        char path[1200];
        snprintf(path, sizeof path, "%s/%s", pack_dir, r->file);
        FILE *f = fopen(path, "rb");
        if (!f) { snprintf(err, errlen, "missing pack file %s", r->file); free(tsch); goto fail; }
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (n < 0 || (uint64_t)r->offset + n > m.image_size) {
            fclose(f);
            snprintf(err, errlen, "%s does not fit in the image (offset 0x%X, size %ld, image %u)",
                     r->file, r->offset, n, m.image_size);
            free(tsch);
            goto fail;
        }
        if (fread(img + r->offset, 1, n, f) != (size_t)n) {
            fclose(f);
            snprintf(err, errlen, "cannot read %s", r->file);
            free(tsch);
            goto fail;
        }
        fclose(f);
        for (long k = 0; k < n; k++) {
            if (used[r->offset + k]) {
                snprintf(err, errlen, "%s overlaps another region at 0x%lX", r->file, (unsigned long)(r->offset + k));
                free(tsch);
                goto fail;
            }
            used[r->offset + k] = 1;
        }
    }

    for (int i = 0; i < m.ntables; i++) {
        const PackTable *t = &m.tables[i];
        TableRange r[64];
        int nr = table_ranges(tsch[i], r, 64);
        if (nr < 0 || nr > 64) { snprintf(err, errlen, "%s: schema has too many ranges", t->file); free(tsch); goto fail; }
        for (int k = 0; k < nr; k++) {
            if ((uint64_t)r[k].offset + r[k].len > m.image_size) {
                snprintf(err, errlen, "%s: table does not fit in the image", t->file);
                free(tsch);
                goto fail;
            }
            for (uint32_t b = 0; b < r[k].len; b++) {
                if (used[r[k].offset + b]) {
                    snprintf(err, errlen, "%s overlaps a region or another table at 0x%X", t->file, r[k].offset + b);
                    free(tsch);
                    goto fail;
                }
                used[r[k].offset + b] = 1;
            }
        }
        char path[1200];
        snprintf(path, sizeof path, "%s/%s", pack_dir, t->file);
        uint8_t *tsv;
        size_t tlen;
        if (fs_read_file(path, &tsv, &tlen) != 0) { snprintf(err, errlen, "missing pack file %s", t->file); free(tsch); goto fail; }
        int rc = table_encode(tsch[i], (const char *)tsv, t->file, img, m.image_size, 0, err, errlen);
        free(tsv);
        if (rc != 0) { free(tsch); goto fail; }
    }
    free(tsch);

    for (uint32_t k = 0; k < m.image_size; k++)
        if (!used[k]) {
            snprintf(err, errlen, "image byte 0x%X is not covered by any region or table", k);
            goto fail;
        }
    *size = m.image_size;
    free(used);
    pack_manifest_free(&m);
    *out = img;
    return 0;
fail:
    free(img);
    free(used);
    pack_manifest_free(&m);
    return -1;
}
