// Stage maps (docs/GRAPHICS.md): each of the 30 stages has a Mode 7 tile map of W x H tiles (W = 32 * w,
// H = 32 * h, 64..128), stored as a grid of 64x64 tile master blocks (1 byte per tile, row-major in the
// block). The installer exports maps/stage_NN.tsv (H lines of W two digit hex tile numbers, tab
// separated) and maps/stage_NN.png (8W x 8H preview in the fixed 8 bit viewing palette) plus maps.ini.
// The [stage_map] mod section reads a TSV back and stores the blocks through res/lzblock.h.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define STAGEMAP_COUNT 30
#define STAGEMAP_TABLE 0x52B7u       // 30 records: width, height (32-tile units), u16 address of the first master entry
#define STAGEMAP_MASTER_BASE 0xFB50u // address of master table entry 0 in bank 00
#define STAGEMAP_INDEX 0x4FF9u       // 30 bytes: stage -> character record
#define STAGEMAP_RECORDS 0x5017u     // 32 bytes per record: pool tile group (x8) for VRAM tiles 8k..8k+7
#define STAGEMAP_POOL 0x1022D5u      // Mode 7 tile pool (LZ block), 768 tiles x 64 bytes

typedef struct {
    int w, h;            // size in 32-tile units
    int cols, rows;      // grid of 64x64 blocks: (w+1)/2 x (h+1)/2
    int master;          // master index of block (0,0); the others follow, x first
} StageMapInfo;

// Stage geometry from the image. 0, or -1 with a message.
int stagemap_info(const uint8_t *img, size_t size, int stage, StageMapInfo *out, char *err, size_t errlen);

// Installer: write <pack_dir>/maps/stage_NN.tsv, stage_NN.png and maps.ini.
int stagemap_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen);

// Mods: replace the tile map of a stage by the TSV text. Every cell must be present (W x H hex cells); errors
// name label:line:column. Parts of blocks outside W x H are kept. On error the image is unchanged.
int stagemap_apply(uint8_t **img, size_t *size, int stage, const char *text, const char *label, char *err,
                   size_t errlen);

// Terrain (movement type) per pool tile: 7F:C000 + tile * 4 + quarter, built per stage from the pool table, an LZ block of
// 768 tiles x 4 quarter bytes at file 0x10811F loaded through the split pointer LZB_TERRAIN_WORD / LZB_TERRAIN_BANK.
#define TERRAIN_BLOCK 0x10811Fu
#define TERRAIN_BYTES (768 * 4)
// New stage maps (OGRE-68): the blocks of a map that is not in the image (served by the stage overlay, src/core/stageov.c).
typedef struct {
    int w, h;              // size in 32-tile units (2..4)
    int nblocks;           // (w + 1) / 2 * ((h + 1) / 2), x first
    uint8_t *blocks[4];    // LZ compressed 64x64 blocks (malloc'd)
    size_t len[4];
} StageMapNew;
// Parse a map TSV of any size (64, 96 or 128 cells each way). 0, or -1 with a message naming label:line:column.
int stagemap_new(const char *text, const char *label, StageMapNew *out, char *err, size_t errlen);
void stagemap_new_free(StageMapNew *m);

// Installer: write <pack_dir>/maps/terrain.tsv (rows = pool tile + 1, columns q0..q3, decimal).
int terrain_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen);
// Mods: apply an overlay TSV (any rows/columns); the block is recompressed, in place or relocated.
int terrain_apply(uint8_t **img, size_t *size, const char *text, const char *label, char *err, size_t errlen);
