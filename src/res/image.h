// Assemble the cartridge image the game runs from a resource pack.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "res/table.h"

// Build the image from <pack_dir>/manifest.ini and the files it lists: regions are copied, then
// every [table] TSV is encoded (full mode) into the image. On success *out is malloc'd (free it)
// and *size is its length. Fails if a file is missing or does not fit in the image, a table's
// schema is unknown or its TSV is invalid, a region overlaps another region or a table, or any
// image byte is not covered. Returns 0 or -1 (see err; messages name the file).
int image_build(const char *pack_dir, uint8_t **out, size_t *size, char *err, size_t errlen);
// Same, resolving [table] schema names in an explicit list (used by tests).
int image_build_ex(const char *pack_dir, const TableSchema *const *schemas, int nschemas, uint8_t **out,
                   size_t *size, char *err, size_t errlen);
