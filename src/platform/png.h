#pragma once
#include <stdint.h>
// Write 0x00RRGGBB pixels as an RGB PNG (stored deflate blocks, no compression). Silent on failure.
void write_png(const char *path, const uint32_t *px, int w, int h);
