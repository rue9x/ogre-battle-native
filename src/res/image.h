// Assemble the cartridge image the game runs from a resource pack.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Build the image from <pack_dir>/manifest.ini and the files it lists. On success *out is
// malloc'd (free it) and *size is its length. Fails if a file is missing or does not fit in
// the image, two regions overlap, or any image byte is not covered. Returns 0 or -1 (see err).
int image_build(const char *pack_dir, uint8_t **out, size_t *size, char *err, size_t errlen);
