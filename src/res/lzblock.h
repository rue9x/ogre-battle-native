// Generic handling of the game's LZ blocks (format in lz.h) inside a program image: find a block by
// master table index or by a fixed file offset, decompress it, and store new contents back.
//
// Master table: 00:FB50 (file 0x7B50), 325 entries of 3-byte LoROM pointers (lo hi bank), see
// docs/GRAPHICS.md. Entry 172 + n is entry n of the stage dialogue table at 00:FD54. Blocks that are
// not in the master table are referenced from code by immediates, so they can only be rewritten in
// place.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define LZB_MASTER_TABLE 0x7B50u
#define LZB_MASTER_COUNT 325
// Where relocated blocks go: image offsets 0x180000..0x1FFFFF (LoROM banks $30-$3F).
#define LZB_EXPANSION_START 0x180000u
#define LZB_EXPANSION_END 0x200000u

// A block: master table entry (master >= 0) or fixed file offset (master < 0).
typedef struct {
    int master;
    size_t offset;
} LzRef;

#define LZREF_MASTER(i) ((LzRef){ (i), 0 })
#define LZREF_OFFSET(o) ((LzRef){ -1, (o) })

// Image offset of the block header. Returns 0, or -1 with a message.
int lzblock_offset(const uint8_t *img, size_t size, LzRef ref, size_t *off, char *err, size_t errlen);

// Decompress the block (malloc'd, *dlen bytes). *off = header offset, *used = stored block bytes
// (header included); either may be NULL. NULL with a message on error.
uint8_t *lzblock_load(const uint8_t *img, size_t size, LzRef ref, size_t *off, size_t *dlen, size_t *used,
                      char *err, size_t errlen);

// Store new decompressed contents (1..LZ_MAX_SIZE bytes). The data is recompressed. If it fits in the
// space of the current block it is written in place. Otherwise a master table block is moved to the
// expansion area: the next free spot after every master pointer >= 0x180000, never across a 0x8000
// boundary, the image grown to LZB_EXPANSION_END (*img may be reallocated) and the pointer updated.
// A block referenced from code (offset ref) that does not fit is an error. `what` names the block in
// error messages. On error the image is unchanged.
int lzblock_store(uint8_t **img, size_t *size, LzRef ref, const uint8_t *data, size_t len, const char *what,
                  char *err, size_t errlen);
