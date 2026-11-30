// New unit art for mods (OGRE-69): battle sprite sheets beyond the 50 of the game and map sprites in the unused rows of
// the map sprite sheet. A new class names them in its `sprite` and `map_sprite` columns (res/classext.h); the engine
// reads them at the loaders (src/core/classov.c). Docs: docs/GRAPHICS.md "New unit art".
//
// Battle sheets: ids 50..65 (SPRITES_FIRST_SHEET ..). The PNG is 128 pixels wide (16 tiles) and 64..168 high, 4bpp, laid out
// like a battle sheet (graphics/battle_sprite_NN.png). It is stored as an added LZ block in the expansion area
// (res/lzblock.h); the sheet number picks the block in the loader hooks, the original sheet table is not touched.
//
// Map sprites: the original game keeps its map sprites uncompressed in bank 0A (file 0x52000, 8 sprites of 16x16 per row
// pair, sprite s at tile ((s & 0xF8) << 2) | ((s & 7) << 1), see GRAPHICS.md). Rows 51..60 of the sheet are empty in
// the original, so the values 52..61 of `map_sprite` (the value is the sprite + 1, as in 01:E068) are free for new art.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define SPRITES_FIRST_SHEET 50
#define SPRITES_NSHEETS 16
#define SPRITES_SHEET_MIN_H 64
#define SPRITES_SHEET_MAX_H 168
#define SPRITES_MAP_FIRST 52
#define SPRITES_MAP_LAST 61
#define SPRITES_MAP_NSLOTS (SPRITES_MAP_LAST - SPRITES_MAP_FIRST + 1)
#define SPRITES_MAP_SHEET_OFFSET 0x52000u   // file offset of map sprite 0

// Forget every added sheet (start of a mod run, together with lzblock_extra_reset).
void sprites_reset(void);
// [sprite_sheet] id = N, file = x.png: store the PNG as battle sheet N (50..65). Applied again for the same id, it replaces
// the sheet. On error the image is unchanged.
int sprites_apply_sheet(uint8_t **img, size_t *size, int id, const uint8_t *png, size_t pnglen, const char *label,
                        char *err, size_t errlen);
// [map_sprite] slot = V, file = x.png: a 16x16 PNG as map sprite value V (52..61).
int sprites_apply_map(uint8_t **img, size_t *size, int slot, const uint8_t *png, size_t pnglen, const char *label,
                      char *err, size_t errlen);

// Engine side. Is battle sheet id (50..65) / map sprite value defined by a mod?
int sprites_sheet_defined(int id);
int sprites_map_defined(int slot);
int sprites_any_sheet(void);
// Where the loader finds sheet id: LoROM bank byte and address (the pointer the game keeps in 00:FB50). 0, or -1.
int sprites_sheet_pointer(int id, uint32_t *bank, uint32_t *addr);

// After all mods: every sprite sheet (50..65) and map sprite (52..61) a new class names must be defined by a mod. The
// error names the class row (file:line).
#include "res/classext.h"
int sprites_check_classes(const ClassExt *x, char *err, size_t errlen);
