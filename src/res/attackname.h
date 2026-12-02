// Attack names that outgrow their block (OGRE-93). The 54 names of the battle attack name box are packed in one block
// (11:BF4A..C0CC, 387 bytes) with no pointer table. A mod whose names no longer fit stores them uncompressed in the
// added area of the image instead (res/lzblock.h) and the hook on 03:9287 (core/atkov.c) answers the name lookup from
// there. Names that fit are written in place as before, and then nothing is added.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "res/table.h"

// One name is at most this many bytes (the width of the box, in tiles of 8 pixels): the table encoder reports a longer
// one with the file and line.
#define ATTACKNAME_MAX_LEN 10

// 0 .. 1 + index of the added block that holds the names (see lzblock_extra_add_raw); 0 = the original block is used.
extern int g_attackname_extra;
extern int g_attackpal_extra;         // 1 + index of the added block of the effect palettes (0 = none)
extern uint32_t g_attackname_len;     // bytes of the names in that block (the 54 strings, each with its NUL; the new codes' names follow)

void attackname_reset(void);

// Apply a (partial) TSV of the attack_names schema `s` (the rows and columns of an overlay, see table_encode with
// overlay = 1). The `code` column is written in place; the names are written in place when the 54 of them fit the
// block, else into the added area. Errors name label:line.
int attackname_apply(const TableSchema *s, const char *text, const char *label, uint8_t **img, size_t *size, char *err,
                     size_t errlen);

// Engine side: the 24-bit LoROM address of the first name in the added area, or 0 when the original block is used.
uint32_t attackname_address(void);

// New attack codes (OGRE-95). A code that no original attack uses gets its own battle name and the effect animation (and
// effect handler) of an existing code. mod.ini [attacks] file = attacks.tsv, columns: code, name, effect_from. The names are
// appended to the name block (strings 55..) which is then always in the added area; the hooks in core/atkov.c answer the
// name lookup (03:9273), the effect lookup (03:93B3) and the effect handler lookup (03:AAAB) for these codes.
#define ATTACKEXT_MAX 32
//
// Own effect palette (OGRE-108): an optional column `palette` holds 16 colours (#RRGGBB, space separated, the colours of a
// pal_effect row). The game loads the effect palette number n of an attack (anim_arg of its effect row, `01:E0E5`) from
// pal_effect row n + 1 (docs/GRAPHICS.md 3.6) through 04:D5C4, then 04:D5AF (the anim_arg path) or 03:B2E2 (the handlers)
// copy it. The hooks in core/atkov.c serve the added row instead, only while the attack code is a new one with a palette
// and the number loaded is the one of effect_from. The rows are stored in a second added block, 32 bytes per palette.

typedef struct {
    int n;
    uint8_t code[ATTACKEXT_MAX];
    uint8_t from[ATTACKEXT_MAX];                  // the existing code whose effect the new code plays
    char name[ATTACKEXT_MAX][ATTACKNAME_MAX_LEN + 1];
    uint8_t has_pal[ATTACKEXT_MAX];               // 1 when the row has a palette
    uint16_t pal[ATTACKEXT_MAX][16];              // BGR555
    char src[ATTACKEXT_MAX][96];                  // file:line of the row
} AttackExt;

extern AttackExt g_attackext;                     // the rows of the applied mods (empty without them)

// Parse an attacks TSV of one mod against the image so far (the lists of original codes). Errors name label:line.
int attackext_parse(const uint8_t *img, size_t size, const char *text, const char *label, char *err, size_t errlen);
// After all mods: store the new names behind the 54 original ones in the added area.
int attackext_finalize(uint8_t **img, size_t *size, char *err, size_t errlen);
// Engine side: 24-bit LoROM address of the 32-byte palette of row k, or 0 when the row has none.
uint32_t attackext_palette_address(int k);
// Engine side: row of a new code, or -1.
int attackext_find(uint8_t code);
