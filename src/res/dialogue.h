// Stage dialogue blocks: LZ-compressed text blocks 117..152 of the pointer table at 00:FD54
// (file 0x7D54, 3-byte LoROM pointers), see docs/TEXT.md. A decompressed block is a u16 offset array
// (first entry = its own size) followed by $00-ended strings. The installer writes each block as a
// TSV (id, text); mods overlay TSVs, the block is rebuilt, recompressed and put back in the image.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "res/lzblock.h"

#define DLG_FIRST_BLOCK 117
#define DLG_LAST_BLOCK 152
// Largest decompressed block the game can take: it unpacks into 7E:D028 (05:9E85), which has room for
// 0x2FD8 bytes up to the end of the bank; 8449 is the largest original block (148), known to work.
#define DLG_MAX_SIZE 8449
// Where relocated blocks go: image offsets 0x180000..0x1FFFFF (LoROM banks $30-$3F).
#define DLG_EXPANSION_START LZB_EXPANSION_START
#define DLG_EXPANSION_END LZB_EXPANSION_END

// Decode block (117..152) into TSV text ("id\ttext", ids 1-based, text = markup without END).
// *out is malloc'd and NUL-terminated.
int dialogue_decode(const uint8_t *img, size_t size, int block, char **out, size_t *len, char *err,
                    size_t errlen);

// Apply an overlay TSV (rows id + text; empty text cells and unlisted ids stay unchanged) to the
// block. The block is rebuilt and recompressed; if it fits the space of the block's current data it is
// written in place, else into the expansion area (the image is grown to DLG_EXPANSION_END with $FF
// fill when needed; *img may be reallocated) and the pointer is updated. fname is used in errors
// (file:line: ...). On error the image is unchanged.
int dialogue_apply(uint8_t **img, size_t *size, int block, const char *tsv, const char *fname, char *err,
                   size_t errlen);

// The same without storing: the decompressed new contents of the block (*out malloc'd, *outlen bytes). Used for the
// dialogue of a stage added by a mod (res/stageext.h). On error nothing is allocated.
int dialogue_build(const uint8_t *img, size_t size, int block, const char *tsv, const char *fname, uint8_t **out,
                   size_t *outlen, char *err, size_t errlen);

// Pure building blocks (exposed for tests).
// Parse a decompressed block into its strings. *offs/*lens are malloc'd arrays of *n entries
// (lens exclude the END).
int dialogue_parse(const uint8_t *data, size_t len, int *n, uint16_t **offs, size_t **lens, char *err,
                   size_t errlen);

// Installer: write every block as <pack_dir>/dialogue/NNN.tsv.
int dialogue_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen);
