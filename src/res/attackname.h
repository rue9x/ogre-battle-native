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
extern uint32_t g_attackname_len;     // bytes of the names in that block (the 54 strings, each with its NUL)

void attackname_reset(void);

// Apply a (partial) TSV of the attack_names schema `s` (the rows and columns of an overlay, see table_encode with
// overlay = 1). The `code` column is written in place; the names are written in place when the 54 of them fit the
// block, else into the added area. Errors name label:line.
int attackname_apply(const TableSchema *s, const char *text, const char *label, uint8_t **img, size_t *size, char *err,
                     size_t errlen);

// Engine side: the 24-bit LoROM address of the first name in the added area, or 0 when the original block is used.
uint32_t attackname_address(void);
