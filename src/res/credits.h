// Credits text (OGRE-60, docs/CAMPAIGN.md 4.3). The staff roll is one LZ block (2F:8D84, 11648 bytes, file offset
// 0x178D84) that the game unpacks to 7F:4000: 182 rows of 32 tile words. A line of text is a pair of rows (tile t above,
// t + $10 below; the apostrophe has only an upper tile, the period only a lower one). The credits are edited in the image with no hook (the block moves to the
// expansion area when the new text compresses larger; the code pointer at 05:C873 is rewritten). The text form is one line per pair of rows: "row<TAB>col<TAB>text".
#pragma once
#include <stddef.h>
#include <stdint.h>

#define CREDITS_BLOCK 0x178D84u
#define CREDITS_BYTES 11648
#define CREDITS_COLS 32
#define CREDITS_ROWS (CREDITS_BYTES / 2 / CREDITS_COLS)

// Installer: write <pack_dir>/campaign/credits.txt.
int credits_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen);
// Mod: replace the listed lines (rows not listed keep their text). Errors name label:line.
int credits_apply(uint8_t **img, size_t *size, const char *text, const char *label, char *err, size_t errlen);
// The text form of a decompressed block (malloc'd); NULL on out of memory.
char *credits_format(const uint8_t *block);
