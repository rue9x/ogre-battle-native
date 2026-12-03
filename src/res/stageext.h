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
#include "res/events.h"
#include "res/stagemap.h"

#define STAGEEXT_MAX 7                    // new stages: ids 30..36 (31..36 are world-map objects 34..39, src/core/place34.c)
#define STAGEEXT_ID 30                    // the id of the new stage ("new id 30" in the mod check)
#define STAGEEXT_ROW 30                   // its row in `locations` / `location_labels` (world-map object 32)
#define STAGEEXT_TEXT_MAX 40              // bytes of the name or of the title
#define STAGEEXT_SLOTS 10                 // unit slots: (x, y) words, the list at 05:D3CB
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
// Event flag bytes (7E:8D08 + n) the overlay keeps for itself: n = 0x217 .. 0x21F (7E:8F1F..8F27, all of them; 8F28 on is the palette
// mirror). The game's scripts do not use them. The game would pack bit 0 of each into the slot, but the engine takes them out for the
// save and keeps them in the sidecar (OGRE-129), so a byte can hold a number.
#define STAGEEXT_FLAG_PLAYED 0x8F1Fu      // the played stage number (0x217), a whole byte: 0 none, else index + 1 (1..7). Since the sidecar (OGRE-129) nothing of
                                          // these bytes is saved in the slot, so a byte can hold more than one bit
#define STAGEEXT_FLAG_OPENING 0x8F23u     // bit 1 = the opening script ran in this visit (0x21B; bit 0 was the third bit of the played number before OGRE-128)
#define STAGEEXT_FLAG_CLEARED 0x8F20u     // 1 once the new stage was cleared
#define STAGEEXT_FLAG_CLEARED6 0x8F21u    // the same for the sixth new stage (event flag 0x219). While a new stage is played, the clear flag byte of
                                          // that stage is idle (its flag sits in $1723 + base), so it holds the base stage's own clear flag instead (OGRE-127)
#define STAGEEXT_FLAG_CLEARED7 0x8F27u    // the same for the seventh new stage, id 36 (event flag 0x21F): the byte that held the second bit of the played number
#define STAGEEXT_FLAG_CLEARED5 0x8F22u    // the same for the fifth new stage (event flag 0x21A)
#define STAGEEXT_FLAG_CLEARED2 0x8F24u    // the same for the second new stage (event flag 0x21C)
#define STAGEEXT_FLAG_CLEARED3 0x8F26u    // the same for the third new stage (event flag 0x21E)
#define STAGEEXT_FLAG_CLEARED4 0x8F25u    // the same for the fourth new stage (event flag 0x21D)
#define STAGEEXT_TOWNS_MAX 20             // town records: the arrays of the stage loader (05:8000) hold 20
#define STAGEEXT_TOWN_BYTES 9             // a record of `cities`
#define STAGEEXT_NAME_MAX 16              // bytes of a town name
#define STAGEEXT_SHOP_ROWS 30             // rows of the shop table (07:CACA, 5 item ids each)
#define STAGEEXT_MUSIC_TYPE 6             // the music type the stage plays (an unused row of scene_music is its song)
#define STAGEEXT_MUSIC_ROW 25             // the scene_music row of that type: upload and head

typedef struct {
    int defined;
    int id;                               // 30..36
    char where[320];                      // "mods/x/mod.ini:LINE" of the [new_stage] section, for messages
    uint8_t base;                         // 0..29: the stage whose tables the new stage reads
    uint8_t name[STAGEEXT_TEXT_MAX + 1];  // text bytes without the NUL
    int namelen;
    uint8_t title[STAGEEXT_TEXT_MAX + 1];
    int titlelen;
    uint32_t unlock;                      // bit s: stage s must be cleared before the new stage can be chosen
    int has_pos, x, y;                    // position on the world map (rows of `locations`)
    uint8_t labelbin[128];                // ids above 30: the label list as bytes (stageext_finalize)
    int labelbin_len;
    char label[400];                      // raw `location_labels` cell, "" = keep the original
    int has_map;
    StageMapNew map;
    int has_units;
    uint8_t units[STAGEEXT_RECORDS][STAGEEXT_RECORD_BYTES];
    char src[96];                         // file of the stage ini, for messages
    // OGRE-71: the story of the stage
    char *dialogue;                       // overlay TSV (malloc'd) for the dialogue block of the base stage, or NULL
    char dialogue_src[96];
    int has_events;
    EventsStage ev;                       // scripts, assembled at the start of the bank 07 window
    char events_src[96];
    int has_music;
    uint8_t music_upload, music_head;     // a row of scene_music
    int has_towns, ntowns;                // the town records (rows of `cities`), at most STAGEEXT_TOWNS_MAX
    uint8_t town[STAGEEXT_TOWNS_MAX][STAGEEXT_TOWN_BYTES];
    uint8_t town_name[STAGEEXT_TOWNS_MAX][STAGEEXT_NAME_MAX + 1];
    int town_namelen[STAGEEXT_TOWNS_MAX]; // 0 = the record's name_ref is raw
    uint32_t shops_set;                   // bit r: row r of the shop table is replaced
    uint8_t shops[STAGEEXT_SHOP_ROWS][5];
    int has_tiles;                        // OGRE-90: the map tile set and terrain are those of stage tiles_from
    uint8_t tiles_from;
    int has_encounters;                   // OGRE-89: the row of `encounters` (3 x terrain, level, class) of the new stage
    uint8_t encounters[9];
    int has_unit_count;                   // OGRE-91: the byte at 05:D425 (-> $1632), 1..10
    uint8_t unit_count;
    int has_slots;                        // OGRE-91: the list of unit slots at 05:D3CB: 10 x (x word, y word)
    uint8_t slots[4 * STAGEEXT_SLOTS];
    int has_day_limit;                    // OGRE-92: the word at 05:D173 (-> $1655), 1..65535
    uint16_t day_limit;
    int has_time_offset;                  // OGRE-92: the signed byte at 05:D1AF (-> $15FD)
    uint8_t time_offset;
    int has_rating_terms;                 // OGRE-92: the byte at 05:D407 (-> $1631), 1..3
    uint8_t rating_terms;
    int has_swap_hq;                      // OGRE-92: the byte at 05:D1CD (swaps the two headquarters), 0 or 1
    uint8_t swap_hq;
    // built by stageext_finalize
    uint8_t win[STAGEEXT_WIN_BANKS][STAGEEXT_WIN_SIZE];   // banks 05..0A: roster at 6000, then the map blocks
    uint16_t win_used[STAGEEXT_WIN_BANKS];
    uint8_t ptrs[12];                     // bank 00 at 6000: the 3-byte block pointers of the map
    uint8_t text[STAGEEXT_TEXT_SIZE];     // bank 11 at 7C00: name, NUL, title, NUL
    uint16_t name_ptr, title_ptr;
    uint16_t slot_list;                   // bank 05 window address of the unit slots (0 = not replaced)
    uint16_t town_list;                   // bank 05 window address of the town records (0 = not replaced)
    uint16_t town_scripts, list2_scripts; // bank 07 window addresses of the script lists (0 = not replaced)
    uint8_t dlg_ptr[3];                   // 00:FEB3 + 3 * base: the dialogue block (lo hi bank), valid when has_dlg_ptr
    int has_dlg_ptr;
} StageExt;

extern StageExt g_stageext[STAGEEXT_MAX]; // the stages of the applied mods, index = id - 30 (none without them)

void stageext_reset(void);

// `id` (30..30+STAGEEXT_MAX-1) and `where` (mod.ini file:line of the section) name the stage in errors; an id out of range or
// already defined is an error.
// Read the stage definition: `text` is the stage ini (see docs/MODDING.md "New stages"), `dir` the mod directory the
// map and units files are relative to. A later definition replaces an earlier one. Errors name label:line.
int stageext_load(const char *dir, const char *label, const char *text, int id, const char *where, char *err, size_t errlen);

// After all mods: build the windows. img / size is the program image after all mods (the dialogue block and the script
// lists of the base stage are read from it); NULL builds what needs no image. Errors name the stage file.
int stageext_finalize_all(uint8_t **img, size_t *size, char *err, size_t errlen);   // all defined stages, ids without a gap
int stageext_finalize(StageExt *x, uint8_t **img, size_t *size, char *err, size_t errlen);

// Engine side. Byte of a window: bank (05..0A, 00 or 11, with or without bit 7) and the address; 1 and *out, or 0.
int stageext_window(const StageExt *x, uint32_t bank, uint32_t addr, uint8_t *out);
// Bytes of a ROM table that the new stage replaces while it is played, for the bank:address read. 1 and *out, or 0.
// If a read of bank:addr must come from another address of the original image (tiles_from), set *to (bank 0) and return 1.
int stageext_redirect(const StageExt *x, uint32_t bank, uint32_t addr, uint32_t *to);
int stageext_shadow(const StageExt *x, uint32_t bank, uint32_t addr, uint8_t *out);
// Is every stage of the unlock list cleared? flags = the 30 bytes at $1723.
int stageext_unlocked(const StageExt *x, const uint8_t *flags);
