// A stage added by a mod (OGRE-68, docs/CAMPAIGN.md "Adding a stage", DECISIONS.md D6). The game has 30 stages in
// fixed tables and one spare world-map location, the hidden location of stage 29 (object 32, row 30 of `locations` and
// `location_labels`). A new stage takes that location. It plays as a copy of a base stage: the stage number the game sees
// ($15FC) is the base stage, so every table the mod does not replace is read from the base stage. The parts the mod can
// replace are the name and title on the scene card, the map, the roster (the units the stage creates), the position and
// label on the world map and the rule that makes the stage selectable. The replaced data is served by the engine
// (src/core/stageov.c) while the stage is played; nothing is written into the program image.
// Parsing and the windows are ROM-free and unit tested.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "res/stagemap.h"

#define STAGEEXT_ID 30                    // the id of the new stage ("new id 30" in the mod check)
#define STAGEEXT_ROW 30                   // its row in `locations` / `location_labels` (world-map object 32)
#define STAGEEXT_TEXT_MAX 40              // bytes of the name or of the title
#define STAGEEXT_RECORDS 10               // roster records, 11 bytes each
#define STAGEEXT_RECORD_BYTES 11
// Windows: address ranges that are unmapped on the cartridge, served by the overlay. The roster and the compressed map
// blocks are read through bank 05..0A at 6000..7FFF, the map block pointers through bank 00 at 6000, the name and the
// title through bank 11 at 7C00..7FFF (the class names use 11:6000 up to 11:7BFF).
#define STAGEEXT_WIN_BASE 0x6000u
#define STAGEEXT_WIN_SIZE 0x2000u
#define STAGEEXT_WIN_FIRST_BANK 5
#define STAGEEXT_WIN_BANKS 6
#define STAGEEXT_TEXT_BASE 0x7C00u
#define STAGEEXT_TEXT_SIZE 0x400u
// Event flag bytes (7E:8D08 + n) the overlay keeps for itself: n = 0x217 .. 0x219. They are saved with the game.
#define STAGEEXT_FLAG_ACTIVE 0x8F1Fu      // 1 while the new stage is being played
#define STAGEEXT_FLAG_CLEARED 0x8F20u     // 1 once the new stage was cleared
#define STAGEEXT_FLAG_SAVED 0x8F21u       // the base stage's own clear flag, kept while the new stage is played

typedef struct {
    int defined;
    uint8_t base;                         // 0..29: the stage whose tables the new stage reads
    uint8_t name[STAGEEXT_TEXT_MAX + 1];  // text bytes without the NUL
    int namelen;
    uint8_t title[STAGEEXT_TEXT_MAX + 1];
    int titlelen;
    uint32_t unlock;                      // bit s: stage s must be cleared before the new stage can be chosen
    int has_pos, x, y;                    // position on the world map (rows of `locations`)
    char label[400];                      // raw `location_labels` cell, "" = keep the original
    int has_map;
    StageMapNew map;
    int has_units;
    uint8_t units[STAGEEXT_RECORDS][STAGEEXT_RECORD_BYTES];
    char src[96];                         // file of the stage ini, for messages
    // built by stageext_finalize
    uint8_t win[STAGEEXT_WIN_BANKS][STAGEEXT_WIN_SIZE];   // banks 05..0A: roster at 6000, then the map blocks
    uint16_t win_used[STAGEEXT_WIN_BANKS];
    uint8_t ptrs[12];                     // bank 00 at 6000: the 3-byte block pointers of the map
    uint8_t text[STAGEEXT_TEXT_SIZE];     // bank 11 at 7C00: name, NUL, title, NUL
    uint16_t name_ptr, title_ptr;
} StageExt;

extern StageExt g_stageext;               // the stage of the applied mods (none without them)

void stageext_reset(void);

// Read the stage definition: `text` is the stage ini (see docs/MODDING.md "New stages"), `dir` the mod directory the
// map and units files are relative to. A later definition replaces an earlier one. Errors name label:line.
int stageext_load(const char *dir, const char *label, const char *text, char *err, size_t errlen);

// After all mods: build the windows. Errors name the stage file.
int stageext_finalize(StageExt *x, char *err, size_t errlen);

// Engine side. Byte of a window: bank (05..0A, 00 or 11, with or without bit 7) and the address; 1 and *out, or 0.
int stageext_window(const StageExt *x, uint32_t bank, uint32_t addr, uint8_t *out);
// Bytes of a ROM table that the new stage replaces while it is played, for the bank:address read. 1 and *out, or 0.
int stageext_shadow(const StageExt *x, uint32_t bank, uint32_t addr, uint8_t *out);
// Is every stage of the unlock list cleared? flags = the 30 bytes at $1723.
int stageext_unlocked(const StageExt *x, const uint8_t *flags);
