// Tilemaps and layout data (docs/GRAPHICS.md 1, 3.4): LZ blocks of little endian 16-bit words, most of them BG tilemap
// entries (vhopppcc cccccccc). The installer exports each as tilemaps/<name>.tsv (4 digit hex cells, 32 per row) and
// tilemaps/tilemaps.ini; the [tilemap] mod section reads a TSV back and stores the block through res/lzblock.h.
// Blocks of the master table move to the expansion area when they grow; blocks found by file offset must fit.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define TILEMAP_COLS 32   // cells per exported row

typedef struct {
    const char *name;     // stable file name stem, also the [tilemap] 'name'
    int master;           // master table entry (res/lzblock.h), or -1 when found by file offset
    uint32_t offset;      // file offset of the block when master < 0
    uint32_t size;        // decompressed size in bytes (even)
} TilemapBlock;

const TilemapBlock *tilemap_blocks(int *count);
const TilemapBlock *tilemap_find(const char *name);

// The block whose header is at image offset off (where the game's LZ decoder reads it), or NULL. Used by --trace-lz.
const TilemapBlock *tilemap_at_offset(const uint8_t *img, size_t size, size_t off);

// Installer: write <pack_dir>/tilemaps/<name>.tsv for every block and tilemaps/tilemaps.ini.
int tilemap_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen);

// Mods: replace the block by the TSV text. All size/2 cells must be present (4 hex digits each, any layout; '#' lines
// and blank lines are skipped); errors name label:line:column. On error the image is unchanged.
int tilemap_apply(uint8_t **img, size_t *size, const TilemapBlock *t, const char *text, const char *label, char *err,
                  size_t errlen);
