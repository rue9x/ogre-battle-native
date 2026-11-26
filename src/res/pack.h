// Resource pack: <install>/data/base/ holds manifest.ini plus the files it lists.
//
//   [pack]    format = 1, source_crc32 = ..., image_size = ...
//   [region]  file = code/000000.bin, offset = 0x000000     (raw bytes placed at an image offset)
//
// Other section types (e.g. [table], added later) are ignored with a warning by this reader.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define PACK_FORMAT 1
#define PACK_REGION_SIZE 0x8000u   // the installer cuts the image into regions this big

typedef struct { char *file; uint32_t offset; } PackRegion;
typedef struct {
    uint32_t format, source_crc32, image_size;
    PackRegion *regions;
    int nregions;
} PackManifest;

// Split image into regions, write them and the manifest into dir (created if needed).
// source_crc32 in the manifest is the CRC of the image. Returns 0, or -1 with a message in err.
int pack_write(const char *dir, const uint8_t *image, size_t size, char *err, size_t errlen);
// Read and check <dir>/manifest.ini. Returns 0, or -1 with a message in err.
int pack_read_manifest(const char *dir, PackManifest *m, char *err, size_t errlen);
void pack_manifest_free(PackManifest *m);
