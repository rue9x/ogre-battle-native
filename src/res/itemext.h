// Items 201..254 added by mods (OGRE-48). The base game has 200 items in fixed ROM tables that cannot
// grow, so the new rows live here and the engine answers reads of the item tables for these ids
// (src/core/itemov.c). Parsing and lookup are ROM-free and unit tested.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define ITEMEXT_FIRST 201
#define ITEMEXT_LAST 254
#define ITEMEXT_MAX (ITEMEXT_LAST - ITEMEXT_FIRST + 1)
#define ITEMEXT_NAME_MAX 32
#define ITEMEXT_STATS 8                   // str, int, res_physical, res_fire, res_cold, res_lightning, res_black, res_white
#define ITEMEXT_TYPE_MAX 12               // item type (07:C518 table): index into the type name list of bank 06
#define ITEMEXT_TYPE_DEFAULT 12           // plain item
// Name text of the new items is served at 07:C7A3 .. C7A3+size (inside the equipment stat columns, which
// the game only reads through the item readers, never as text).
#define ITEMEXT_TEXT_BASE 0xC7A3u
#define ITEMEXT_TEXT_SIZE 807

typedef struct {
    int n;                                // after itemext_finalize: ids 201 .. 200+n are defined
    uint8_t defined[ITEMEXT_MAX];
    uint8_t name[ITEMEXT_MAX][ITEMEXT_NAME_MAX + 1];
    uint8_t namelen[ITEMEXT_MAX];
    uint16_t value[ITEMEXT_MAX];
    int8_t stat[ITEMEXT_STATS][ITEMEXT_MAX];
    uint8_t type[ITEMEXT_MAX];
    char src[ITEMEXT_MAX][96];            // file:line of the row, for messages
    // built by itemext_finalize
    uint16_t ptr[ITEMEXT_MAX];            // name pointer (bank 07 address)
    uint8_t text[ITEMEXT_TEXT_SIZE];
    int text_used;
} ItemExt;

extern ItemExt g_itemext;                 // the rows of the applied mods (empty without them)

void itemext_reset(void);

// Split the items TSV of a mod: rows with id above 200 are stored in g_itemext (merged over earlier
// mods), everything else is returned in *out (malloc'd) for table_encode with the same line numbers.
// The optional column "type" is consumed here. A new row (id not defined yet) needs every column except
// type; a row of an item that exists already may be partial. Errors name label:line.
int itemext_split(const char *text, const char *label, char **out, char *err, size_t errlen);

// After all mods: ids must be consecutive from 201, pack names and pointers. Errors name the row.
int itemext_finalize(ItemExt *x, char *err, size_t errlen);

// Engine side. Kinds of item table readers, found from the operand of a long-addressed load.
enum { ITEMEXT_K_NAME = 0, ITEMEXT_K_VALUE = 1, ITEMEXT_K_TYPE = 2, ITEMEXT_K_STAT0 = 3 /* .. +7 */, ITEMEXT_K_NONE = -1 };
// Table base operand of "LDA long,X" in bank 07 -> kind, or ITEMEXT_K_NONE.
int itemext_kind(uint32_t operand);
// Answer a read for a kind: x = effective address - operand (the index register). Returns 1 and the byte
// in *out when the overlay owns the value, 0 to read the ROM.
int itemext_read(const ItemExt *x, int kind, uint32_t idx, uint8_t *out);
// Name text window: byte at bank-07 address a, or 0.
int itemext_text(const ItemExt *x, uint32_t a, uint8_t *out);
