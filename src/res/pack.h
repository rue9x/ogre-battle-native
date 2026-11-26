// Resource pack: <install>/data/base/ holds manifest.ini plus the files it lists.
//
//   [pack]    format = 2, source_crc32 = ..., image_size = ...
//   [table]   file = tables/classes.tsv, schema = classes   (decoded table, see table.h)
//   [region]  file = code/000000.bin, offset = 0x000000     (raw bytes placed at an image offset)
//
// Bytes owned by a table schema are not stored in regions. The installer cuts the image into
// regions of at most PACK_REGION_SIZE bytes; a chunk that contains table bytes becomes several
// smaller regions (named by start offset) covering only the bytes no table owns.
// Other section types are ignored with a warning by this reader.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "res/table.h"

#define PACK_FORMAT 2
#define PACK_REGION_SIZE 0x8000u   // the installer cuts the image into regions this big

typedef struct { char *file; uint32_t offset; } PackRegion;
typedef struct { char *file; char *schema; } PackTable;
typedef struct {
    uint32_t format, source_crc32, image_size;
    PackRegion *regions;
    int nregions;
    PackTable *tables;
    int ntables;
} PackManifest;

// Decode every registered schema (schemas_all) and split the rest of the image into regions;
// write tables, regions and the manifest into dir (created if needed). source_crc32 in the
// manifest is the CRC of the image. Returns 0, or -1 with a message in err (also when a table
// cannot be decoded).
int pack_write(const char *dir, const uint8_t *image, size_t size, char *err, size_t errlen);
// Same with an explicit schema list (used by tests with synthetic schemas).
int pack_write_ex(const char *dir, const uint8_t *image, size_t size, const TableSchema *const *schemas,
                  int nschemas, char *err, size_t errlen);
// Read and check <dir>/manifest.ini. Returns 0, or -1 with a message in err.
int pack_read_manifest(const char *dir, PackManifest *m, char *err, size_t errlen);
void pack_manifest_free(PackManifest *m);
