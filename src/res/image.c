#include "res/image.h"
#include <stdio.h>
#include <stdlib.h>
#include "res/pack.h"

int image_build(const char *pack_dir, uint8_t **out, size_t *size, char *err, size_t errlen) {
    PackManifest m;
    if (pack_read_manifest(pack_dir, &m, err, errlen) != 0) return -1;
    uint8_t *img = calloc(m.image_size, 1);
    uint8_t *used = calloc(m.image_size, 1);   // marks bytes already supplied by a region
    if (!img || !used) { snprintf(err, errlen, "out of memory"); goto fail; }

    for (int i = 0; i < m.nregions; i++) {
        const PackRegion *r = &m.regions[i];
        char path[1200];
        snprintf(path, sizeof path, "%s/%s", pack_dir, r->file);
        FILE *f = fopen(path, "rb");
        if (!f) { snprintf(err, errlen, "missing pack file %s", r->file); goto fail; }
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (n < 0 || (uint64_t)r->offset + n > m.image_size) {
            fclose(f);
            snprintf(err, errlen, "%s does not fit in the image (offset 0x%X, size %ld, image %u)",
                     r->file, r->offset, n, m.image_size);
            goto fail;
        }
        if (fread(img + r->offset, 1, n, f) != (size_t)n) {
            fclose(f);
            snprintf(err, errlen, "cannot read %s", r->file);
            goto fail;
        }
        fclose(f);
        for (long k = 0; k < n; k++) {
            if (used[r->offset + k]) {
                snprintf(err, errlen, "%s overlaps another region at 0x%lX", r->file, (unsigned long)(r->offset + k));
                goto fail;
            }
            used[r->offset + k] = 1;
        }
    }
    for (uint32_t k = 0; k < m.image_size; k++)
        if (!used[k]) {
            snprintf(err, errlen, "image byte 0x%X is not covered by any region", k);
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
