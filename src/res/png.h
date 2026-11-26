// Dependency-free PNG reader/writer. Writer uses stored deflate blocks; the reader has a full
// inflate (stored/fixed/dynamic), checks adler32 and chunk CRCs, handles all five filters.
// All readers treat input as untrusted: sizes are bounded, nothing reads or writes out of range.
// Error functions return 0 on success, -1 on failure (message copied into err, if non-NULL).
#pragma once
#include <stddef.h>
#include <stdint.h>

#define PNG_MAX_DIM 4096   // width and height limit, both directions

// Screenshot writer: 0x00RRGGBB pixels as an RGB PNG. Silent on failure.
void write_png(const char *path, const uint32_t *px, int w, int h);

// Indexed (colour type 3, 8-bit) writer. palette_rgb entries are 0x00RRGGBB, ncolors 1..256,
// every index must be < ncolors.
int png_write_indexed(const char *path, const uint8_t *idx, int w, int h,
                      const uint32_t *palette_rgb, int ncolors, char *err, size_t errlen);
// Same, into a malloc'd buffer (caller free()s *out).
int png_encode_indexed(uint8_t **out, size_t *outlen, const uint8_t *idx, int w, int h,
                       const uint32_t *palette_rgb, int ncolors, char *err, size_t errlen);

// Read a colour type 3 PNG (bit depth 1/2/4/8). *idx is malloc'd, w*h bytes, one index per pixel.
// palette_rgb receives 256 entries (0x00RRGGBB, unused ones 0); *ncolors = PLTE size.
// Indices >= ncolors are rejected. Other colour types are rejected (use png_read_rgb).
int png_read_indexed(const uint8_t *data, size_t len, uint8_t **idx, int *w, int *h,
                     uint32_t *palette_rgb, int *ncolors, char *err, size_t errlen);

// Read colour type 2 (RGB8), 6 (RGBA8) or 3 into malloc'd RGBA8 (4 bytes/pixel: R,G,B,A).
// tRNS is ignored. 16-bit, grayscale and Adam7-interlaced files are rejected.
int png_read_rgb(const uint8_t *data, size_t len, uint8_t **rgba, int *w, int *h,
                 char *err, size_t errlen);

// Map RGBA8 pixels to palette indices (idx_out has w*h bytes). Alpha 255: exact colour match
// (first matching entry). Alpha 0: index 0. Other alpha: error. Error names first bad pixel (x,y).
int png_map_to_palette(const uint8_t *rgba, int w, int h, const uint32_t *palette_rgb, int ncolors,
                       uint8_t *idx_out, char *err, size_t errlen);
