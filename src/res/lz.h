// LZ block format of the game's decompressor (00:9893, see docs/TEXT.md).
//
// A block is: u16 size (decompressed), u16 csize (compressed byte count, 0 = the data is stored raw),
// then the data. Compressed data is groups of 8 items led by a flag byte (LSB first): 1 = literal
// byte, 0 = reference of two bytes b1 b2: length = (b1 >> 3) + 3 (3..34), distance =
// 0x800 - ((b1 & 7) << 8 | b2) (1..0x800) bytes back in the output.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Largest decompressed size a block can describe.
#define LZ_MAX_SIZE 0xFFFF

// Decompress the block at src (avail bytes readable). Returns a malloc'd buffer of *out_len bytes
// (never NULL on success) and, if used is not NULL, the number of block bytes read (header
// included). Returns NULL with a message in err on a truncated block, a reference before the start
// of the output or a reference that overshoots the stored size (the game's decoder would run away).
uint8_t *lz_decompress(const uint8_t *src, size_t avail, size_t *out_len, size_t *used, char *err,
                       size_t errlen);

// Compress len bytes (len <= LZ_MAX_SIZE) into a block (malloc'd, *out_len bytes) with greedy
// longest-match search. Falls back to a raw block (csize 0) when that is not larger. Returns NULL
// when len is too large or on out of memory. Note that the game copies at least one byte of a raw
// block, so do not store empty blocks.
uint8_t *lz_compress(const uint8_t *data, size_t len, size_t *out_len);
