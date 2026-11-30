// Graphics blocks: tile sheets stored as LZ blocks (docs/GRAPHICS.md). The installer exports each as an
// indexed PNG (pixel = colour index) under graphics/; the [graphics] mod section reads a PNG back,
// converts it to tile data and stores it through res/lzblock.h.
//
// Sheet layout: 8x8 tiles in block order, 16 per row (fewer for a block of less than 16 tiles), so the
// PNG is 8 * min(16, tiles) wide and 8 * rows high. A last partial tile (some blocks end half way
// through one) is zero padded in the PNG; the padding is ignored when importing.
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef enum {
    GFX_2BPP,    // SNES planar, 16 bytes per tile
    GFX_4BPP,    // SNES planar, 32 bytes per tile
    GFX_8BPP,    // SNES planar, 64 bytes per tile
    GFX_MODE7,   // 8 bit linear (Mode 7), 64 bytes per tile, one byte per pixel
} GfxFormat;

// Where the exported palette of a block comes from.
typedef enum {
    GFX_PAL_NONE,    // no game palette: the fixed viewing palette of that depth
    GFX_PAL_ROM,     // pal_colors colours stored at pal_offset
    GFX_PAL_CLASS,   // battle sprite sheet: OBJ palette of the lowest class that uses the sheet (see gfx_sheet_class)
    GFX_PAL_BUST,    // bust sheet: palette of its first bust (id in pal_offset), from the bust palette block
} GfxPalKind;

typedef struct {
    const char *name;        // stable file name stem, also the [graphics] 'name'
    int master;              // master table entry (res/lzblock.h), or -1 when referenced from code
    uint32_t offset;         // file offset of the block when master < 0
    GfxFormat fmt;
    uint32_t size;           // decompressed size in bytes
    GfxPalKind pal_kind;
    uint32_t pal_offset;     // GFX_PAL_ROM: file offset of a verified palette (BGR555, colours 1..pal_colors)
    int pal_colors;          // GFX_PAL_ROM: number of colours stored at pal_offset (colour 0 is implied)
} GfxBlock;

int gfx_bpp(GfxFormat f);               // bits per pixel (2, 4 or 8)
const char *gfx_format_name(GfxFormat f);
size_t gfx_tile_bytes(GfxFormat f);

// The descriptor table (all graphics blocks), or the table set with gfx_set_table.
const GfxBlock *gfx_blocks(int *count);
const GfxBlock *gfx_find(const char *name);
// Replace the table (tests). NULL restores the built-in table. The array must stay valid.
void gfx_set_table(const GfxBlock *table, int count);

// Sheet size in pixels for a block.
void gfx_sheet_size(const GfxBlock *g, int *w, int *h);

// Tile data -> index image (w*h bytes, from gfx_sheet_size) and back. to_tiles writes g->size bytes
// and fails when an index does not fit the format (idx >= 2^bpp); err names the pixel.
void gfx_tiles_to_image(const GfxBlock *g, const uint8_t *tiles, uint8_t *idx);
int gfx_image_to_tiles(const GfxBlock *g, const uint8_t *idx, uint8_t *tiles, char *err, size_t errlen);

// Palette used in the exported PNG and to map RGB mod images back to indices: 2^bpp entries
// (0x00RRGGBB) in pal[0..255]; *n = number of entries. Colours are from the (possibly modded) image:
// a ROM run, or the class palette of a battle sprite sheet (colour 0 = magenta, the transparent colour);
// otherwise, and for a sheet no class uses, the fixed viewing palette of that depth. Returns 0, or -1 when the palette lies outside the image.
int gfx_palette(const GfxBlock *g, const uint8_t *img, size_t size, uint32_t *pal, int *n, char *err,
                size_t errlen);
// Class whose palette a GFX_PAL_CLASS sheet uses: the lowest class id (1..125) whose sheet entry (01:E357 +
// class) is the block's master index. 0 = none (other kinds, or no class uses the sheet).
int gfx_sheet_class(const GfxBlock *g, const uint8_t *img, size_t size);
// Short palette description for graphics.ini: "rom 0xOFFSET", "class N (NAME)" or "viewing<N>".
const char *gfx_palette_note(const GfxBlock *g, const uint8_t *img, size_t size, char *buf, size_t n);

// Installer: write <pack_dir>/graphics/<name>.png for every block plus graphics.ini.
int gfx_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen);

// Mods: replace block g by the PNG (indexed: indices used as they are; RGB/RGBA: mapped through
// gfx_palette). label names the file in errors. On error the image is unchanged.
int gfx_apply_png(uint8_t **img, size_t *size, const GfxBlock *g, const uint8_t *png, size_t pnglen,
                  const char *label, char *err, size_t errlen);

// Pixels (colour indices) of a mod PNG: indexed PNG as it is, RGB/RGBA mapped through gfx_palette of g. *px is malloc'd
// (w * h bytes). The image size is not checked here. Errors name label.
int gfx_png_pixels(const GfxBlock *g, const uint8_t *img, size_t size, const uint8_t *png, size_t pnglen, const char *label,
                   uint8_t **px, int *w, int *h, char *err, size_t errlen);

// Bust palettes (77 x 16 colours, LZ block at file 0x131ED7, kept in place): the installer writes
// graphics/bust_palettes.tsv (id = palette + 1, columns c0..c15 as #RRGGBB) and graphics/busts/bust_NN.png (64x64,
// export only; imports go through the sheet). The [bust_palettes] mod section applies an overlay TSV through this.
// On error the image is unchanged.
int gfx_apply_bust_palettes(uint8_t **img, size_t *size, const char *text, const char *label, char *err, size_t errlen);
