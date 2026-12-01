// Classes 126..254 added by mods (OGRE-52). The base game has 125 class ids; its class tables cannot grow
// (docs/TABLES.md "Class id bounds survey"). A new class is a template class like 102..125: its own name, base
// stats and optional palette, everything else is inherited from a base class (1..101). The rows live here and the
// engine answers through block hooks (src/core/classov.c). Parsing and lookup are ROM-free and unit tested.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define CLASSEXT_FIRST 126
#define CLASSEXT_LAST 254
#define CLASSEXT_MAX (CLASSEXT_LAST - CLASSEXT_FIRST + 1)
#define CLASSEXT_NAME_MAX 12              // longest unit name in the game: 9
#define CLASSEXT_MAX_TARGETS 22           // places in the game's Change Class list
#define CLASSEXT_KIND_DEFAULT 4           // name_kind: the name is the class's own fixed name
// The names are served as text at 11:6000 .. 11:7FFF, an address range that is unmapped on the cartridge (the game
// reads names through a bank 11 pointer: ptr = CLASSEXT_TEXT_BASE + offset).
#define CLASSEXT_TEXT_BASE 0x6000u
#define CLASSEXT_TEXT_SIZE 0x2000

// Optional own columns of a new class (index into ClassExt.own / has_own)
enum { CLASSEXT_OWN_MOVE, CLASSEXT_OWN_WEIGHT, CLASSEXT_OWN_COST, CLASSEXT_OWN_CPL, CLASSEXT_OWN_ATK_FRONT, CLASSEXT_OWN_ATK_BACK,
       CLASSEXT_OWN_FRONT_COUNT, CLASSEXT_OWN_BACK_COUNT, CLASSEXT_OWN_SPRITE, CLASSEXT_OWN_MAPSPRITE,
       CLASSEXT_OWN_LEADER, CLASSEXT_OWN_COMPAT, CLASSEXT_NOWN };

typedef struct {
    int n;                                // after classext_finalize: ids 126 .. 125+n are defined
    uint8_t defined[CLASSEXT_MAX];
    uint8_t name[CLASSEXT_MAX][CLASSEXT_NAME_MAX + 1];
    uint8_t namelen[CLASSEXT_MAX];
    uint16_t hp[CLASSEXT_MAX];
    uint8_t stat[6][CLASSEXT_MAX];        // str, agi, int, cha, ali, luk
    uint8_t base_class[CLASSEXT_MAX];     // 1..101: everything not listed here is read from this class
    uint8_t name_kind[CLASSEXT_MAX];      // 0..2 random name pools of the game, 4 own name
    uint8_t has_palette[CLASSEXT_MAX];
    uint16_t palette[CLASSEXT_MAX];       // like a class_palette word: ramp_a << 10 | ramp_b << 5 | set
    // phase 2 (OGRE-56): optional own data; a column left empty keeps the base class's value
    uint8_t grow[4][CLASSEXT_MAX];        // hp_per_level, str_per_level, agi_per_level, int_per_level
    uint8_t has_grow[4][CLASSEXT_MAX];
    uint8_t res[6][CLASSEXT_MAX];         // res_physical, res_fire, res_cold, res_lightning, res_black, res_white
    uint8_t has_res[6][CLASSEXT_MAX];
    // OGRE-61: own movement type (0..9), weight (0..255), cost (u16) and cost_per_level (0..255)
    // OGRE-81: own leader flag (0/1) and compatibility (0..255)
    // OGRE-64: own attack codes, attack counts (0..15 per row) and sprite sheets (0..49), see CLASSEXT_OWN_*
    uint16_t own[CLASSEXT_NOWN][CLASSEXT_MAX];
    uint8_t has_own[CLASSEXT_NOWN][CLASSEXT_MAX];
    uint8_t req[4][CLASSEXT_MAX];         // req_level, req_ali_min, req_ali_max, req_cha_min (Change Class into this class)
    uint8_t change_from[CLASSEXT_MAX][32];// bit n: Change Class of a unit of class n (regular 1..101 or new 126..254) offers this class
    // OGRE-83: own Change Class targets of a unit of this new class (regular or new ids, in list order); none = those of base_class
    uint8_t change_to[CLASSEXT_MAX][CLASSEXT_MAX_TARGETS];
    uint8_t n_change_to[CLASSEXT_MAX];
    uint8_t has_change_to[CLASSEXT_MAX];
    char src[CLASSEXT_MAX][96];           // file:line of the row, for messages
    // built by classext_finalize
    uint16_t ptr[CLASSEXT_MAX];           // name pointer (bank 11 address)
    uint8_t text[CLASSEXT_TEXT_SIZE];
    int text_used;
} ClassExt;

extern ClassExt g_classext;               // the rows of the applied mods (empty without them)

void classext_reset(void);

// Split the classes TSV of a mod: rows with id above 125 are stored in g_classext (merged over earlier mods),
// everything else is returned in *out (malloc'd) for table_encode with the same line numbers. The columns
// base_class, name_kind, palette, flags, change_from and change_to are consumed here. A new row (id not defined yet) needs name, hp, str,
// agi, int, cha, ali, luk and base_class; the other class columns do not exist for new classes (they come from
// base_class) and a value in one is an error. Errors name label:line.
int classext_split(const char *text, const char *label, char **out, char *err, size_t errlen);

// After all mods: ids must be consecutive from 126, pack names and pointers. Errors name the row.
int classext_finalize(ClassExt *x, char *err, size_t errlen);

// Engine side. Does a unit with this level, alignment and charisma meet the Change Class requirements of new class i?
int classext_req_ok(const ClassExt *x, int i, uint32_t level, uint32_t ali, uint32_t cha);
// Engine side. Index of a defined new class id, or -1.
int classext_index(const ClassExt *x, uint32_t id);
// Name text window: byte at bank-11 address a (6000..7FFF), or 0 when no name is there.
int classext_text(const ClassExt *x, uint32_t a, uint8_t *out);
