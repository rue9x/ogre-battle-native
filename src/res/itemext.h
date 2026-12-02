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
#define ITEMEXT_LIKE_MAX 200              // `like`: an original item id 1..200 whose use effect and equip rule a new item copies
#define ITEMEXT_AMOUNT_MAX 255            // `amount` of an `effect`: 1..255 (the original routines keep it in one byte)
#define ITEMEXT_EFFECTS 17                // effect kinds 1..16 (see itemext.c), 0 = none
#define ITEMEXT_FIRST_PLAIN 8             // kinds 8..10 have no amount (hp_up, cure, revive)
#define ITEMEXT_FIRST_LOWER 11            // kinds 11..16 (lower_str .. lower_luk) have an amount again; the stat drops by it (OGRE-94)
#define ITEMEXT_DESC_MAX 160              // bytes of one description (markup bytes, without the END)
// 07:C7A2 .. CB5B (the equipment stat columns from the second row on and the shop table) is only read by the
// item readers (by their instruction, see itemov.c), never as plain data, so the overlay serves its own bytes there
// for every other read: first the values of the new items (the shop list prints a price through a pointer into
// the value table, 07:C610 + 2 * id, which for ids 201.. falls at 07:C7A2), then the text of names and
// descriptions (the game copies those through pointers).
#define ITEMEXT_VALUE_BASE 0xC7A2u
#define ITEMEXT_VALUE_SIZE (2 * ITEMEXT_MAX)
#define ITEMEXT_TEXT_BASE (ITEMEXT_VALUE_BASE + ITEMEXT_VALUE_SIZE)   // 07:C80E
#define ITEMEXT_TEXT_END 0xCB5Bu
#define ITEMEXT_TEXT_SIZE (ITEMEXT_TEXT_END - ITEMEXT_TEXT_BASE)     // 845

typedef struct {
    int n;                                // after itemext_finalize: ids 201 .. 200+n are defined
    uint8_t defined[ITEMEXT_MAX];
    uint8_t name[ITEMEXT_MAX][ITEMEXT_NAME_MAX + 1];
    uint8_t namelen[ITEMEXT_MAX];
    uint16_t value[ITEMEXT_MAX];
    int8_t stat[ITEMEXT_STATS][ITEMEXT_MAX];
    uint8_t type[ITEMEXT_MAX];
    uint8_t like[ITEMEXT_MAX];            // template item id 1..200, 0 = none (OGRE-75)
    uint8_t effect[ITEMEXT_MAX];          // effect kind 1..16, 0 = none (OGRE-85)
    uint8_t amount[ITEMEXT_MAX];          // the item's own amount for its effect (the lowest, for a range)
    uint8_t amount_max[ITEMEXT_MAX];      // = amount for a fixed amount; the highest for a range `A..B` (OGRE-111, stat kinds)
    uint8_t desc[ITEMEXT_MAX][ITEMEXT_DESC_MAX + 1];   // description markup bytes, END (0) included
    uint8_t desclen[ITEMEXT_MAX];                      // 0 = none
    char src[ITEMEXT_MAX][96];            // file:line of the row, for messages
    // built by itemext_finalize
    uint16_t ptr[ITEMEXT_MAX];            // name pointer (bank 07 address)
    uint16_t descptr[ITEMEXT_MAX];        // description pointer (bank 07 address; an empty string when none)
    uint8_t text[ITEMEXT_TEXT_SIZE];
    int text_used;
} ItemExt;

extern ItemExt g_itemext;                 // the rows of the applied mods (empty without them)

void itemext_reset(void);

// Split the items TSV of a mod: rows with id above 200 are stored in g_itemext (merged over earlier
// mods), everything else is returned in *out (malloc'd) for table_encode with the same line numbers.
// The optional columns "type", "like" and "description" are consumed here. A new row (id not defined yet) needs every column except
// type and description; a row of an item that exists already may be partial. Errors name label:line.
int itemext_split(const char *text, const char *label, char **out, char *err, size_t errlen);

// After all mods: ids must be consecutive from 201, pack names and pointers. Errors name the row.
int itemext_finalize(ItemExt *x, char *err, size_t errlen);

// Engine side. Kinds of item table readers, found from the operand of a long-addressed load.
enum { ITEMEXT_K_NAME = 0, ITEMEXT_K_VALUE = 1, ITEMEXT_K_TYPE = 2, ITEMEXT_K_STAT0 = 3 /* .. +7 */, ITEMEXT_K_ROM = 20 /* a reader of another table: plain ROM */, ITEMEXT_K_NONE = -1 };
// Table base operand of "LDA long,X" in bank 07 -> kind, or ITEMEXT_K_NONE.
int itemext_kind(uint32_t operand);
// Answer a read for a kind: x = effective address - operand (the index register). Returns 1 and the byte
// in *out when the overlay owns the value, 0 to read the ROM.
int itemext_read(const ItemExt *x, int kind, uint32_t idx, uint8_t *out);
// Window byte (values, then name and description text) at bank-07 address a, or 0.
int itemext_text(const ItemExt *x, uint32_t a, uint8_t *out);
// Template (original item id 1..200) of item id 201.., or 0: no `like`, or id is not a new item.
int itemext_like(const ItemExt *x, int id);
// Description pointer for item id (201..): the bank-07 address of its text (empty string when none), or 0 if id is
// not a new item.
uint16_t itemext_desc_ptr(const ItemExt *x, int id);
// Own effect (OGRE-85) of item id 201..: returns the effect kind (1..16) or 0; *template_id is the original item whose
// use routine runs (HEAL 166, STR. 159 ..), *amount the item's own amount (lowest of a range), *amount_max the highest (= *amount when fixed).
int itemext_effect(const ItemExt *x, int id, int *template_id, int *amount, int *amount_max);
