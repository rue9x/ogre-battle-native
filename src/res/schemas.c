// Table schemas. Offsets are headerless image (ROM file) offsets. Source for both tables: the
// SFC Development Wiki Ogre Battle page, checked against the ROM.
#include "res/table.h"
#include "res/attackname.h"
#include <stdio.h>
#include <string.h>

#define NUM(nm, k, off, n) { .name = nm, .kind = k, .offset = off, .count = n }

// Class table, 125 rows (ids 1..125); per-level columns only exist for the 101 non-unit classes.
static const TableColumn classes_cols[] = {
    { .name = "name", .kind = COL_TEXT, .offset = 0x8BA2F, .count = 125,
      .bank_base = 0x88000, .block_start = 0x8BB29, .block_end = 0x8BECD },
    NUM("hp", COL_U16, 0x1EF91, 125),
    NUM("hp_per_level", COL_U8, 0x1F08B, 101),
    NUM("str", COL_U8, 0x1F0F0, 125), NUM("str_per_level", COL_U8, 0x1F16D, 101),
    NUM("agi", COL_U8, 0x1F1D2, 125), NUM("agi_per_level", COL_U8, 0x1F24F, 101),
    NUM("int", COL_U8, 0x1F2B4, 125), NUM("int_per_level", COL_U8, 0x1F331, 101),
    NUM("cha", COL_U8, 0x1F396, 125),
    NUM("ali", COL_U8, 0x1F413, 125),
    NUM("luk", COL_U8, 0x1F490, 125),
    // Attack count byte (03:F50D + class - 1): high nibble = attacks per battle for a unit in the front row, low
    // nibble = back row (03:EF5C); also the spell level of the level lists (spell_level, docs/BATTLE.md section 6).
    // Two bit fields of one byte (read as a word, the next entry's byte is kept).
    { .name = "front_count", .kind = COL_BITS, .offset = 0x1F50D, .count = 101, .stride = 1, .shift = 4, .width = 4 },
    { .name = "back_count", .kind = COL_BITS, .offset = 0x1F50D, .count = 101, .stride = 1, .shift = 0, .width = 4 },
    NUM("attack_front", COL_U8, 0x1F572, 101),    // attack codes
    NUM("attack_back", COL_U8, 0x1F5D7, 101),
    NUM("compatibility", COL_U8, 0x1F63C, 101),
    NUM("res_physical", COL_U8, 0x1F6A1, 101),
    NUM("res_fire", COL_U8, 0x1F706, 101),
    NUM("res_cold", COL_U8, 0x1F76B, 101),
    NUM("res_lightning", COL_U8, 0x1F7D0, 101),
    NUM("res_black", COL_U8, 0x1F835, 101),
    NUM("res_white", COL_U8, 0x1F89A, 101),
    // 0 high sky, 1 low sky, 2 plains, 3 forest, 4 mountain, 5 snow, 6 marsh, 7 shallows, 8 water, 9 slow
    NUM("movement", COL_U8, 0x17D35, 101),
    NUM("weight", COL_U8, 0x17D9A, 101),
    NUM("cost", COL_U16, 0x17DFF, 101),
    NUM("cost_per_level", COL_U16, 0x17EC9, 101),
    NUM("leader", COL_U8, 0x17F93, 101),          // 0 or 1
    // Requirements to change into this class (77 entries).
    NUM("req_level", COL_U8, 0x4AED4, 77),
    NUM("req_ali_min", COL_U8, 0x4AF21, 77),
    NUM("req_ali_max", COL_U8, 0x4AF6E, 77),
    NUM("req_cha_min", COL_U8, 0x4AFBB, 77),
};
static const TableSchema classes_schema = {
    "classes", 125, classes_cols, (int)(sizeof classes_cols / sizeof classes_cols[0])
};

// Item table, 200 rows. "value" is the stored value; the wiki says it is value/5 (not verified).
static const TableColumn items_cols[] = {
    { .name = "name", .kind = COL_TEXT, .offset = 0x3BD46, .count = 200,
      .bank_base = 0x38000, .block_start = 0x3BED6, .block_end = 0x3C478 },
    NUM("value", COL_U16, 0x3C612, 200),
    NUM("str", COL_S8, 0x3C7A3, 100),
    NUM("int", COL_S8, 0x3C808, 100),
    NUM("res_physical", COL_S8, 0x3C86D, 100),
    NUM("res_fire", COL_S8, 0x3C8D2, 100),
    NUM("res_cold", COL_S8, 0x3C937, 100),
    NUM("res_lightning", COL_S8, 0x3C99C, 100),
    NUM("res_black", COL_S8, 0x3CA01, 100),
    NUM("res_white", COL_S8, 0x3CA66, 100),
};
static const TableSchema items_schema = {
    "items", 200, items_cols, (int)(sizeof items_cols / sizeof items_cols[0])
};

#define REC(nm, off, n, st) { .name = nm, .kind = COL_U8, .offset = off, .count = n, .stride = st }

// Item shops, one row per stage: 5 records of 1 byte (item id).
static const TableColumn shops_cols[] = {
    REC("item1", 0x3CACA, 29, 5), REC("item2", 0x3CACB, 29, 5), REC("item3", 0x3CACC, 29, 5),
    REC("item4", 0x3CACD, 29, 5), REC("item5", 0x3CACE, 29, 5),
};
static const TableSchema shops_schema = {
    "shops", 29, shops_cols, (int)(sizeof shops_cols / sizeof shops_cols[0])
};

// Neutral encounters, one row per stage: 3 records of (terrain, level, class), 9 bytes per row.
static const TableColumn encounters_cols[] = {
    REC("terrain1", 0x2E69F, 30, 9), REC("level1", 0x2E6A0, 30, 9), REC("class1", 0x2E6A1, 30, 9),
    REC("terrain2", 0x2E6A2, 30, 9), REC("level2", 0x2E6A3, 30, 9), REC("class2", 0x2E6A4, 30, 9),
    REC("terrain3", 0x2E6A5, 30, 9), REC("level3", 0x2E6A6, 30, 9), REC("class3", 0x2E6A7, 30, 9),
};
static const TableSchema encounters_schema = {
    "encounters", 30, encounters_cols, (int)(sizeof encounters_cols / sizeof encounters_cols[0])
};

// Character names (random unit names, named characters), 1694 rows.
static const TableColumn names_cols[] = {
    { .name = "name", .kind = COL_TEXT, .offset = 0x88000, .count = 1694,
      .bank_base = 0x88000, .block_start = 0x88D3C, .block_end = 0x8BA2F },
};
static const TableSchema names_schema = { "names", 1694, names_cols, 1 };

// Cities: one 9-byte record per city, listed stage by stage; each stage's list ends with the
// bytes FE FF (those stay in the raw image). CITY_COUNTS is the number of cities per stage.
static const uint8_t CITY_COUNTS[30] = {
    4, 7, 8, 9, 7, 7, 10, 10, 13, 11, 12, 9, 13, 16, 15, 10, 10, 17, 10, 14, 11, 11, 17, 18, 17, 8, 11, 11, 11, 5,
};
#define CITY_TABLE 0x2E8C2
#define CITY_ROWS 332
static uint32_t city_offs[CITY_ROWS];

static void cities_init(void) {
    if (city_offs[0]) return;
    uint32_t o = CITY_TABLE;
    int id = 0;
    for (int st = 0; st < 30; st++) {
        for (int k = 0; k < CITY_COUNTS[st]; k++) { city_offs[id++] = o; o += 9; }
        o += 2;   // FE FF
    }
}

static void class_remap_id(const uint8_t *img, size_t size, int id, char *out, size_t outlen) {
    (void)img; (void)size;
    snprintf(out, outlen, "%d", id + 101);
}

static void city_stage(const uint8_t *img, size_t size, int id, char *out, size_t outlen) {
    (void)img; (void)size;
    int n = 0;
    for (int st = 0; st < 30; st++) {
        n += CITY_COUNTS[st];
        if (id <= n) { snprintf(out, outlen, "%d", st + 1); return; }
    }
}

#define CITY(nm, k, field) { .name = nm, .kind = k, .offset = field, .count = CITY_ROWS, .offsets = city_offs }
static const TableColumn cities_cols[] = {
    { .name = "stage", .kind = COL_INFO, .info = city_stage },
    CITY("name_ref", COL_U16, 0),     // pointer into the city name list (kept raw)
    CITY("population", COL_U16, 2),
    CITY("morale", COL_U8, 4),
    CITY("compatibility", COL_U8, 5),
    CITY("shop", COL_U8, 6),          // shop number, 255 = none
    CITY("town_type", COL_U8, 7),
    CITY("base", COL_U8, 8),
};
static const TableSchema cities_schema = {
    "cities", CITY_ROWS, cities_cols, (int)(sizeof cities_cols / sizeof cities_cols[0])
};

// Class change: per current class, the classes offered by Change Class. The game (02:9988)
// offers a target only when the character meets that target's req_level / req_cha_min /
// req_ali_min..req_ali_max in classes.tsv.
static const TableColumn class_change_cols[] = {
    { .name = "targets", .kind = COL_LIST, .offset = 0x4AD4C, .count = 101,
      .bank_base = 0x48000, .block_start = 0x4AE16, .block_end = 0x4AED4 },
};
static const TableSchema class_change_schema = { "class_change", 101, class_change_cols, 1 };

// Recruit: per class, a list of classes the game shows as a class-name choice list (02:8960;
// wiki: "Recruit Info"). Rows 102..104 are used for the Lord classes ($7B..$7D -> class - $15);
// row 104 is also used for a Witch ($17) with a flag. The meaning of the list is not verified yet.
static const TableColumn recruit_cols[] = {
    { .name = "classes", .kind = COL_LIST, .offset = 0x4ABC2, .count = 104,
      .bank_base = 0x48000, .block_start = 0x4AC92, .block_end = 0x4AD4C },
};
static const TableSchema recruit_schema = { "recruit", 104, recruit_cols, 1 };

// System messages (shops, items, map events, ...), looked up by id through 02:BDB3 and 05:9A67; see
// docs/TEXT.md. Text-engine markup; one message is the tail of the one before it.
static const TableColumn messages_cols[] = {
    { .name = "text", .kind = COL_MSG, .offset = 0x8D32C, .count = 137,
      .bank_base = 0x88000, .block_start = 0x8D43E, .block_end = 0x8E9DB },
};
static const TableSchema messages_schema = { "messages", 137, messages_cols, 1 };

// Battle screen BG palettes: 8 palettes of 16 colours, copied to CGRAM 0 by 04:85B7.
static const TableColumn pal_battle_ui_cols[] = {
    { .name = "c0", .kind = COL_COLOR, .offset = 0x20C56, .count = 8, .stride = 32 },
    { .name = "c1", .kind = COL_COLOR, .offset = 0x20C58, .count = 8, .stride = 32 },
    { .name = "c2", .kind = COL_COLOR, .offset = 0x20C5A, .count = 8, .stride = 32 },
    { .name = "c3", .kind = COL_COLOR, .offset = 0x20C5C, .count = 8, .stride = 32 },
    { .name = "c4", .kind = COL_COLOR, .offset = 0x20C5E, .count = 8, .stride = 32 },
    { .name = "c5", .kind = COL_COLOR, .offset = 0x20C60, .count = 8, .stride = 32 },
    { .name = "c6", .kind = COL_COLOR, .offset = 0x20C62, .count = 8, .stride = 32 },
    { .name = "c7", .kind = COL_COLOR, .offset = 0x20C64, .count = 8, .stride = 32 },
    { .name = "c8", .kind = COL_COLOR, .offset = 0x20C66, .count = 8, .stride = 32 },
    { .name = "c9", .kind = COL_COLOR, .offset = 0x20C68, .count = 8, .stride = 32 },
    { .name = "c10", .kind = COL_COLOR, .offset = 0x20C6A, .count = 8, .stride = 32 },
    { .name = "c11", .kind = COL_COLOR, .offset = 0x20C6C, .count = 8, .stride = 32 },
    { .name = "c12", .kind = COL_COLOR, .offset = 0x20C6E, .count = 8, .stride = 32 },
    { .name = "c13", .kind = COL_COLOR, .offset = 0x20C70, .count = 8, .stride = 32 },
    { .name = "c14", .kind = COL_COLOR, .offset = 0x20C72, .count = 8, .stride = 32 },
    { .name = "c15", .kind = COL_COLOR, .offset = 0x20C74, .count = 8, .stride = 32 },
};
static const TableSchema pal_battle_ui_schema = { "pal_battle_ui", 8, pal_battle_ui_cols, 16 };

// Terrain palettes: row = stage * 3 + variant + 1 (stage = $7E:F925, variant = $7E:F927; code 04:8655).
// Loaded into CGRAM palette 4.
static const TableColumn pal_terrain_cols[] = {
    { .name = "c0", .kind = COL_COLOR, .offset = 0xE659, .count = 60, .stride = 32 },
    { .name = "c1", .kind = COL_COLOR, .offset = 0xE65B, .count = 60, .stride = 32 },
    { .name = "c2", .kind = COL_COLOR, .offset = 0xE65D, .count = 60, .stride = 32 },
    { .name = "c3", .kind = COL_COLOR, .offset = 0xE65F, .count = 60, .stride = 32 },
    { .name = "c4", .kind = COL_COLOR, .offset = 0xE661, .count = 60, .stride = 32 },
    { .name = "c5", .kind = COL_COLOR, .offset = 0xE663, .count = 60, .stride = 32 },
    { .name = "c6", .kind = COL_COLOR, .offset = 0xE665, .count = 60, .stride = 32 },
    { .name = "c7", .kind = COL_COLOR, .offset = 0xE667, .count = 60, .stride = 32 },
    { .name = "c8", .kind = COL_COLOR, .offset = 0xE669, .count = 60, .stride = 32 },
    { .name = "c9", .kind = COL_COLOR, .offset = 0xE66B, .count = 60, .stride = 32 },
    { .name = "c10", .kind = COL_COLOR, .offset = 0xE66D, .count = 60, .stride = 32 },
    { .name = "c11", .kind = COL_COLOR, .offset = 0xE66F, .count = 60, .stride = 32 },
    { .name = "c12", .kind = COL_COLOR, .offset = 0xE671, .count = 60, .stride = 32 },
    { .name = "c13", .kind = COL_COLOR, .offset = 0xE673, .count = 60, .stride = 32 },
    { .name = "c14", .kind = COL_COLOR, .offset = 0xE675, .count = 60, .stride = 32 },
    { .name = "c15", .kind = COL_COLOR, .offset = 0xE677, .count = 60, .stride = 32 },
};
static const TableSchema pal_terrain_schema = { "pal_terrain", 60, pal_terrain_cols, 16 };

// Tarot card palettes (0B:AA63 + 30 * card), colours 1..15 only (colour 0 is not stored). To CGRAM $51.
static const TableColumn pal_tarot_cols[] = {
    { .name = "c1", .kind = COL_COLOR, .offset = 0x5AA63, .count = 22, .stride = 30 },
    { .name = "c2", .kind = COL_COLOR, .offset = 0x5AA65, .count = 22, .stride = 30 },
    { .name = "c3", .kind = COL_COLOR, .offset = 0x5AA67, .count = 22, .stride = 30 },
    { .name = "c4", .kind = COL_COLOR, .offset = 0x5AA69, .count = 22, .stride = 30 },
    { .name = "c5", .kind = COL_COLOR, .offset = 0x5AA6B, .count = 22, .stride = 30 },
    { .name = "c6", .kind = COL_COLOR, .offset = 0x5AA6D, .count = 22, .stride = 30 },
    { .name = "c7", .kind = COL_COLOR, .offset = 0x5AA6F, .count = 22, .stride = 30 },
    { .name = "c8", .kind = COL_COLOR, .offset = 0x5AA71, .count = 22, .stride = 30 },
    { .name = "c9", .kind = COL_COLOR, .offset = 0x5AA73, .count = 22, .stride = 30 },
    { .name = "c10", .kind = COL_COLOR, .offset = 0x5AA75, .count = 22, .stride = 30 },
    { .name = "c11", .kind = COL_COLOR, .offset = 0x5AA77, .count = 22, .stride = 30 },
    { .name = "c12", .kind = COL_COLOR, .offset = 0x5AA79, .count = 22, .stride = 30 },
    { .name = "c13", .kind = COL_COLOR, .offset = 0x5AA7B, .count = 22, .stride = 30 },
    { .name = "c14", .kind = COL_COLOR, .offset = 0x5AA7D, .count = 22, .stride = 30 },
    { .name = "c15", .kind = COL_COLOR, .offset = 0x5AA7F, .count = 22, .stride = 30 },
};
static const TableSchema pal_tarot_schema = { "pal_tarot", 22, pal_tarot_cols, 15 };

// Battle unit sprite palettes. Each class has a 16-bit descriptor at 01:E523 + 2 * (class - 1) (code 01:F680):
// bits 0-4 = index s of a 3-colour set, bits 5-9 = ramp index b, bits 10-14 = ramp index a. Bit 15 is unused (it
// is kept as it is when a column is edited). The unit's OBJ palette is: colour 0 transparent, colour 1 = 0x0842,
// colours 2-6 = ramp a, 7-11 = ramp b, 12-14 = set s, colour 15 = 0x7FFF. Reproducing the six OBJ palettes of a
// real battle with this formula matched exactly. Which sprite sheet a class uses: byte table 01:E357 + class
// (value = master index of the battle_sprite sheet; values above 49 are not sheets). ramp_a, ramp_b and set are
// 0-based indices: ramp n is row n + 1 of pal_unit_ramps, set n is row n + 1 of pal_unit_sets.
static const TableColumn class_palette_cols[] = {
    { .name = "ramp_a", .kind = COL_BITS, .offset = 0xE523, .count = 125, .stride = 2, .shift = 10, .width = 5 },
    { .name = "ramp_b", .kind = COL_BITS, .offset = 0xE523, .count = 125, .stride = 2, .shift = 5, .width = 5 },
    { .name = "set", .kind = COL_BITS, .offset = 0xE523, .count = 125, .stride = 2, .shift = 0, .width = 5 },
    // Bit 15: set for classes 80 and 81; not read by the palette builder (meaning unknown). Kept so the word round-trips.
    { .name = "bit15", .kind = COL_BITS, .offset = 0xE523, .count = 125, .stride = 2, .shift = 15, .width = 1 },
};
static const TableSchema class_palette_schema = { "class_palette", 125, class_palette_cols, 4 };

// Unit sprite colour ramps (04:DDAD, 32 of them): 5 colours each, dark to light; ramp_a / ramp_b of class_palette.
static const TableColumn pal_unit_ramps_cols[] = {
    { .name = "c1", .kind = COL_COLOR, .offset = 0x25DAD, .count = 32, .stride = 10 },
    { .name = "c2", .kind = COL_COLOR, .offset = 0x25DAF, .count = 32, .stride = 10 },
    { .name = "c3", .kind = COL_COLOR, .offset = 0x25DB1, .count = 32, .stride = 10 },
    { .name = "c4", .kind = COL_COLOR, .offset = 0x25DB3, .count = 32, .stride = 10 },
    { .name = "c5", .kind = COL_COLOR, .offset = 0x25DB5, .count = 32, .stride = 10 },
};
static const TableSchema pal_unit_ramps_schema = { "pal_unit_ramps", 32, pal_unit_ramps_cols, 5 };

// Unit sprite colour sets (file 0x25EED, 32 of them): 3 colours each (colours 12-14 of the OBJ palette), the
// "set" of class_palette. Row = set index + 1.
static const TableColumn pal_unit_sets_cols[] = {
    { .name = "c1", .kind = COL_COLOR, .offset = 0x25EED, .count = 32, .stride = 6 },
    { .name = "c2", .kind = COL_COLOR, .offset = 0x25EEF, .count = 32, .stride = 6 },
    { .name = "c3", .kind = COL_COLOR, .offset = 0x25EF1, .count = 32, .stride = 6 },
};
static const TableSchema pal_unit_sets_schema = { "pal_unit_sets", 32, pal_unit_sets_cols, 3 };

// Mode 7 stage-map palettes (0A:E000, file 0x56000): 4 sets of 256 colours, row = colour number + 1 (the 8bpp pixel
// value). 00:B0A1 loads two sets (descriptor -> 0A:E000 + 0x200 * n) into WRAM 7E:4640 and cross-fades from the first
// to the second (00:CC4C computes per-channel steps, 00:CD00 applies them); stage 0 starts from set 0 toward set 1.
static const TableColumn pal_mode7_cols[] = {
    { .name = "set0", .kind = COL_COLOR, .offset = 0x56000, .count = 256, .stride = 2 },
    { .name = "set1", .kind = COL_COLOR, .offset = 0x56200, .count = 256, .stride = 2 },
    { .name = "set2", .kind = COL_COLOR, .offset = 0x56400, .count = 256, .stride = 2 },
    { .name = "set3", .kind = COL_COLOR, .offset = 0x56600, .count = 256, .stride = 2 },
};
static const TableSchema pal_mode7_schema = { "pal_mode7", 256, pal_mode7_cols, 4 };

// Spell / effect 16-colour palettes at 04:DFAD + 32 * n (file 0x25FAD). 03:B2E2 copies one to 7F:76A0, 03:B341
// rotates a colour range one step every 4th frame, 00:9DE0 uploads it to CGRAM palette 3 of BG2 (index 0x30..0x3F).
// Row n + 1. The row count (40) is a guess; rows 0-39 look like palettes, the end of the table is not verified.
static const TableColumn pal_effect_cols[] = {
    { .name = "c0", .kind = COL_COLOR, .offset = 0x25FAD, .count = 40, .stride = 32 },
    { .name = "c1", .kind = COL_COLOR, .offset = 0x25FAF, .count = 40, .stride = 32 },
    { .name = "c2", .kind = COL_COLOR, .offset = 0x25FB1, .count = 40, .stride = 32 },
    { .name = "c3", .kind = COL_COLOR, .offset = 0x25FB3, .count = 40, .stride = 32 },
    { .name = "c4", .kind = COL_COLOR, .offset = 0x25FB5, .count = 40, .stride = 32 },
    { .name = "c5", .kind = COL_COLOR, .offset = 0x25FB7, .count = 40, .stride = 32 },
    { .name = "c6", .kind = COL_COLOR, .offset = 0x25FB9, .count = 40, .stride = 32 },
    { .name = "c7", .kind = COL_COLOR, .offset = 0x25FBB, .count = 40, .stride = 32 },
    { .name = "c8", .kind = COL_COLOR, .offset = 0x25FBD, .count = 40, .stride = 32 },
    { .name = "c9", .kind = COL_COLOR, .offset = 0x25FBF, .count = 40, .stride = 32 },
    { .name = "c10", .kind = COL_COLOR, .offset = 0x25FC1, .count = 40, .stride = 32 },
    { .name = "c11", .kind = COL_COLOR, .offset = 0x25FC3, .count = 40, .stride = 32 },
    { .name = "c12", .kind = COL_COLOR, .offset = 0x25FC5, .count = 40, .stride = 32 },
    { .name = "c13", .kind = COL_COLOR, .offset = 0x25FC7, .count = 40, .stride = 32 },
    { .name = "c14", .kind = COL_COLOR, .offset = 0x25FC9, .count = 40, .stride = 32 },
    { .name = "c15", .kind = COL_COLOR, .offset = 0x25FCB, .count = 40, .stride = 32 },
};
static const TableSchema pal_effect_schema = { "pal_effect", 40, pal_effect_cols, 16 };

// Sound driver instrument table: uploaded to ARAM $1A00 by the boot chain (block 0x010E@1A00, data at file
// 0x615AB), 45 records of 6 bytes. Verified against live DSP voice registers: a voice playing instrument i has
// SRCN = sample, ADSR1/ADSR2/GAIN from the record. pitch = the sample's pitch multiplier in 1/256 units: the
// driver (ARAM 0F1A) sets the DSP pitch to (semitone word * pitch >> 8) >> (5 - octave), docs/AUDIO.md 2a. Rows are instrument numbers + 1 (song command `instrument NN` uses NN).
static const TableColumn instruments_cols[] = {
    { .name = "sample", .kind = COL_U8, .offset = 0x615AB, .count = 45, .stride = 6 },
    { .name = "adsr1", .kind = COL_U8, .offset = 0x615AC, .count = 45, .stride = 6 },
    { .name = "adsr2", .kind = COL_U8, .offset = 0x615AD, .count = 45, .stride = 6 },
    { .name = "gain", .kind = COL_U8, .offset = 0x615AE, .count = 45, .stride = 6 },
    { .name = "pitch", .kind = COL_U16, .offset = 0x615AF, .count = 45, .stride = 6 },
};
static const TableSchema instruments_schema = { "instruments", 45, instruments_cols, 5 };

// Sound effect instruments (docs/AUDIO.md section 5): the table uploaded to ARAM $1C00 (block 0x018C@1C00, file
// 0x6170D), 66 records of 6 bytes, same layout as the song instruments. The sound effect tracks' `instrument NN`
// selects record NN. `sample` is not a directory slot: the driver plays slot (sample + 0x40) mod 0x70 (samples 0-18
// are the slots 64-82), with bit 7 set it makes noise instead (verified (code) 0D84; srcn $40 seen for sample 0).
static const TableColumn sfx_instruments_cols[] = {
    { .name = "sample", .kind = COL_U8, .offset = 0x6170D, .count = 66, .stride = 6 },
    { .name = "adsr1", .kind = COL_U8, .offset = 0x6170E, .count = 66, .stride = 6 },
    { .name = "adsr2", .kind = COL_U8, .offset = 0x6170F, .count = 66, .stride = 6 },
    { .name = "gain", .kind = COL_U8, .offset = 0x61710, .count = 66, .stride = 6 },
    { .name = "pitch", .kind = COL_U16, .offset = 0x61711, .count = 66, .stride = 6 },
};
static const TableSchema sfx_instruments_schema = { "sfx_instruments", 66, sfx_instruments_cols, 5 };

// Sound effect requests of the menus (05:AAC3: index in A, value = table byte at 05:AB5A + index, sent to the
// sound driver on port 1). Value 1-7F = sound effect id, 80-DF = id (value - 80) of the second request variant,
// E0-FE = id 80-9E. 0 = nothing. 37 entries: the highest index any caller uses is 36.
static const TableColumn sfx_request_cols[] = {
    NUM("sound", COL_U8, 0x2AB5A, 37),
};
// Names for the request indices whose use was seen in game (docs/AUDIO.md 5.1, OGRE-101); the row id is the index + 1. The numbers
// stay valid and the other indices have no name.
static const char *const sfx_request_row_alias[37] = {
    [2] = "map_blocked", [3] = "confirm", [7] = "text_tick",
};
static const TableSchema sfx_request_schema = { "sfx_request", 37, sfx_request_cols, 1, NULL, sfx_request_row_alias };

// Battle sprite sheet per class: byte table 01:E357 indexed by class id (row id = class); value = master table
// index of the sheet, loaded by 03:8957 (0x25 = the Lord, whose sheet 37/38 is chosen by $7E:F620). Values 0-49
// are the battle_sprite_NN sheets. Only the 101 non-unit classes are covered: the bytes where the table would
// continue (01:E3BD, ids 102..125) are the attack_names code list, which the sheet loaders never read (units of
// those classes are remapped to a base class first, see class_remap).
static const TableColumn class_sprite_cols[] = {
    { .name = "sheet", .kind = COL_U8, .offset = 0xE358, .count = 101 },
};
static const TableSchema class_sprite_schema = { "class_sprite", 101, class_sprite_cols, 1 };

// Class remap: unit creation (03:ECA9) sends a class id >= 102 through the byte table at 03:EAD4 (file 0x1EAD4,
// 24 bytes, row = class id - 101). The result is stored in $085A,X and its table entries are used for the unit's
// charisma, alignment, luck and the six resistances (03:ECE8..ED23). The unit keeps its own raw class id otherwise.
static const TableColumn class_remap_cols[] = {
    { .name = "class_id", .kind = COL_INFO, .info = class_remap_id },
    { .name = "base_class", .kind = COL_U8, .offset = 0x1EAD4, .count = 24 },
};
static const TableSchema class_remap_schema = { "class_remap", 24, class_remap_cols, 2 };

// Attack names shown in battle: when the attack code in use ($7E:F93A) is in the 54-byte list at 01:E3BD (file 0xE3BD,
// terminated by FF), the entry's position n selects the n-th string of the NUL-terminated name block at 11:BF4A
// (03:9273, 03:E0E5) and the name is drawn in the box on the battle screen. Row = position + 1. Names that no longer fit the
// block are stored in the added area (res/attackname.c, hook on 03:9287); a name is at most ATTACKNAME_MAX_LEN bytes (the box).
static const TableColumn attack_names_cols[] = {
    { .name = "code", .kind = COL_U8, .offset = 0xE3BD, .count = 54 },
    { .name = "name", .kind = COL_STRS, .count = 54, .block_start = 0x8BF4A, .block_end = 0x8C0CD, .max_len = ATTACKNAME_MAX_LEN },
};
static const TableSchema attack_names_schema = { "attack_names", 54, attack_names_cols, 2 };

// Map movement speed (lookup 00:D4BD): 16-bit speed at 07:D661 (file 0x3D661) + 40 * movement type + 2 * terrain,
// where movement type is the `movement` column of the classes table (0-9) and terrain is the value at the unit's
// position (00:D32F; 20 and up are clamped to 19). Row = movement type + 1, columns t0..t19 = terrain 0..19.
static const TableColumn terrain_speed_cols[] = {
    { .name = "t0", .kind = COL_U16, .offset = 0x3D661, .count = 10, .stride = 40 },
    { .name = "t1", .kind = COL_U16, .offset = 0x3D663, .count = 10, .stride = 40 },
    { .name = "t2", .kind = COL_U16, .offset = 0x3D665, .count = 10, .stride = 40 },
    { .name = "t3", .kind = COL_U16, .offset = 0x3D667, .count = 10, .stride = 40 },
    { .name = "t4", .kind = COL_U16, .offset = 0x3D669, .count = 10, .stride = 40 },
    { .name = "t5", .kind = COL_U16, .offset = 0x3D66B, .count = 10, .stride = 40 },
    { .name = "t6", .kind = COL_U16, .offset = 0x3D66D, .count = 10, .stride = 40 },
    { .name = "t7", .kind = COL_U16, .offset = 0x3D66F, .count = 10, .stride = 40 },
    { .name = "t8", .kind = COL_U16, .offset = 0x3D671, .count = 10, .stride = 40 },
    { .name = "t9", .kind = COL_U16, .offset = 0x3D673, .count = 10, .stride = 40 },
    { .name = "t10", .kind = COL_U16, .offset = 0x3D675, .count = 10, .stride = 40 },
    { .name = "t11", .kind = COL_U16, .offset = 0x3D677, .count = 10, .stride = 40 },
    { .name = "t12", .kind = COL_U16, .offset = 0x3D679, .count = 10, .stride = 40 },
    { .name = "t13", .kind = COL_U16, .offset = 0x3D67B, .count = 10, .stride = 40 },
    { .name = "t14", .kind = COL_U16, .offset = 0x3D67D, .count = 10, .stride = 40 },
    { .name = "t15", .kind = COL_U16, .offset = 0x3D67F, .count = 10, .stride = 40 },
    { .name = "t16", .kind = COL_U16, .offset = 0x3D681, .count = 10, .stride = 40 },
    { .name = "t17", .kind = COL_U16, .offset = 0x3D683, .count = 10, .stride = 40 },
    { .name = "t18", .kind = COL_U16, .offset = 0x3D685, .count = 10, .stride = 40 },
    { .name = "t19", .kind = COL_U16, .offset = 0x3D687, .count = 10, .stride = 40 },
};
// Names for the terrain values (docs/GRAPHICS.md 3.9, OGRE-47) and movement types (class groups of the `movement` column,
// docs/TABLES.md, OGRE-98); a mod may use them instead of t0..t19 and the row number. The numbers stay valid.
static const char *const terrain_speed_col_alias[20] = {
    "light_water", "dark_water", "shoals", "plains", "snowfield", "forest", "snowy_forest", "ruins", "marsh", "mountain",
    "mountain_base", "snowy_mountain", "volcano", "cliff", "desert", "road", "snowy_road", "sky", "wall", "town",
};
static const char *const terrain_speed_row_alias[10] = {
    "large_flyer", "small_flyer", "human", "scout", "fire", "ice", "undead", "swimmer", "sea_monster", "vampyre",
};
static const TableSchema terrain_speed_schema = { "terrain_speed", 10, terrain_speed_cols, 20, terrain_speed_col_alias,
                                                  terrain_speed_row_alias };

// World-map scroll (04:838F..83BD fills the object arrays from this table, 04:B5AA decides what is selectable).
// Locations: 31 byte pairs at 04:83BE + 2 * object, objects 3..33 (file 0x203C4); the first 29 are the stages in order
// (row = stage + 1), rows 30 and 31 are two extra map objects. The pair is the position on the scroll picture.
static const TableColumn locations_cols[] = {
    { .name = "x", .kind = COL_U8, .offset = 0x203C4, .count = 31, .stride = 2 },
    { .name = "y", .kind = COL_U8, .offset = 0x203C5, .count = 31, .stride = 2 },
};
static const TableSchema locations_schema = { "locations", 31, locations_cols, 2 };

// Stage links (04:B691, file 0x23691, 40 bytes): per stage 0..28 a list of the stages that clearing it makes selectable
// (04:B5AA). Entry: bits 0-5 = target stage, bit 7 = last entry of this stage's list, bit 6 = conditional target (taken
// only when the next of the 7 flags at $1741+n is set; it also ends the list). Rows are the raw bytes in order.
static const TableColumn stage_links_cols[] = {
    { .name = "entry", .kind = COL_U8, .offset = 0x23691, .count = 40 },
};
static const TableSchema stage_links_schema = { "stage_links", 40, stage_links_cols, 1 };
// Stage names: 30 strings packed in stage order in bank 11, shown on the stage-start scene card once the stage's
// flag $1723+stage is set (05:B4FD).
static const TableColumn stage_names_cols[] = {
    { .name = "name", .kind = COL_TEXT, .offset = 0x8EB7A, .count = 30,
      .bank_base = 0x88000, .block_start = 0x8EBB6, .block_end = 0x8EDC1 },
};
static const TableSchema stage_names_schema = {
    "stage_names", 30, stage_names_cols, (int)(sizeof stage_names_cols / sizeof stage_names_cols[0])
};

// Scene titles: 30 strings in front of the stage names, shown on the scene card ("SCENE n <title>") while the
// stage's flag $1723+stage is clear (05:B4FD).
static const TableColumn scene_titles_cols[] = {
    { .name = "title", .kind = COL_TEXT, .offset = 0x8E9DB, .count = 30,
      .bank_base = 0x88000, .block_start = 0x8EA17, .block_end = 0x8EB7A },
};
static const TableSchema scene_titles_schema = {
    "scene_titles", 30, scene_titles_cols, (int)(sizeof scene_titles_cols / sizeof scene_titles_cols[0])
};


// Location labels on the scroll (the plaque text, e.g. CASTLE OF WARREN) are sprites, not text. 01:8129 draws object
// slots (type $42 = object sheet 66, `01:85A6`); the location markers are objects 3..33 and 04:B507..B54D sets the
// frame of the label object (slot 2) to object + 8 when the cursor rests on one. Frame table `01:D149` (u16 pointers
// to lists), so the label of row k (k = 1..31) is the list at pointer 0xD15F + 2 * (k - 1). Each list: 00 X Y, pieces
// 89 tile16 dx dy, last piece 09 tile16. The lists of rows 1..31 are stored back to back in 01:D27F..D82A (not in id
// order: rows 16/17 and 21/22 are swapped). Tiles are 16x16 OBJ tiles of the sheet `alphabet_misc_tiles` (OBJ tile n
// is sheet tile n + 0x10): single letters and letter pairs.
static const struct { int tile; const char *s; } LABEL_GLYPHS[] = {
    {0x80, "A"}, {0x82, "B"}, {0x84, "C"}, {0x86, "D"}, {0x88, "E"}, {0x8A, "F"}, {0x8C, "G"}, {0x8E, "H"},
    {0xA0, "I"}, {0xA2, "J"}, {0xA4, "K"}, {0xA6, "L"}, {0xA8, "M"}, {0xAA, "N"}, {0xAC, "O"}, {0xAE, "P"},
    {0xC0, "Q"}, {0xC2, "R"}, {0xC4, "S"}, {0xC6, "T"}, {0xC8, "U"}, {0xCA, "V"}, {0xCC, "W"}, {0xCE, "X"},
    {0xE0, "Y"}, {0xE2, "Z"}, {0xE4, "'"}, {0xE6, "OF"}, {0xE8, "CI"}, {0xEA, "TY"}, {0xEC, "FO"}, {0xEE, "RT"},
    {0x100, "SH"}, {0x102, "AR"}, {0x104, "OM"}, {0x106, "'S"}, {0x108, "KA"}, {0x10A, "ST"}, {0x10C, "EN"},
    {0x10E, "NE"}, {0x120, "AN"}, {0x122, "SL"}, {0x124, "IA"}, {0x126, "AL"}, {0x128, "SE"}, {0x12A, "BI"},
    {0x12C, "LA"}, {0x6C, " "},
};

// Read-only text of a label: its pieces as letters ("CASTLE OF WARREN"), '?' for an unknown tile.
static void label_text(const uint8_t *img, size_t size, int id, char *out, size_t outlen) {
    out[0] = 0;
    uint32_t pp = 0xD15F + 2u * (uint32_t)(id - 1);
    if (id < 1 || pp + 2 > size) return;
    uint32_t o = img[pp] | (img[pp + 1] << 8);
    o += 3;
    size_t n = 0;
    while (o + 3 <= size && n + 4 < outlen) {
        int tile = img[o + 1] | (img[o + 2] << 8);
        const char *g = "?";
        for (size_t k = 0; k < sizeof LABEL_GLYPHS / sizeof LABEL_GLYPHS[0]; k++)
            if (LABEL_GLYPHS[k].tile == tile) g = LABEL_GLYPHS[k].s;
        size_t gl = strlen(g);
        if (n + gl + 1 >= outlen) break;
        memcpy(out + n, g, gl);
        n += gl;
        out[n] = 0;
        if (img[o] != 0x89) break;
        o += 5;
    }
}

static const TableColumn location_labels_cols[] = {
    { .name = "label", .kind = COL_SPRITES, .offset = 0xD15F, .count = 31,
      .bank_base = 0x8000, .block_start = 0xD27F, .block_end = 0xD82A },
    { .name = "text", .kind = COL_INFO, .info = label_text },
};
static const TableSchema location_labels_schema = { "location_labels", 31, location_labels_cols, 2 };

// Battle tables (docs/BATTLE.md). An attack code ($7E:F93A) carries its type in its bits: bit 5 = magic, bits 2-4 =
// element, so there is no per-code power table; the tables below decide the resistance column, the targets, the
// base damage and the effect animation.
// attack_element: 19 words at 03:8FF8 (file 0x18FF8): word = (resistance column base - 1), read as [word + class id]
// (03:C0D3, 03:8F0E). Index = element 0..5 for the side with $F934 != 0, 13 + element for the other side.
static const TableColumn attack_element_cols[] = {
    NUM("column", COL_U16, 0x18FF8, 19),
};
static const TableSchema attack_element_schema = { "attack_element", 19, attack_element_cols, 1 };
// target_order: 16 position numbers at 03:908D (file 0x1908D); a target pattern is a window into this list.
static const TableColumn target_order_cols[] = {
    NUM("position", COL_U8, 0x1908D, 16),
};
static const TableSchema target_order_schema = { "target_order", 16, target_order_cols, 1 };
// target_pattern: (start, count) pairs at 03:909D (file 0x1909D). Rows 1..15 pick the targets of weapon attacks by the
// attacker's position (03:8B03, 03:8D7A); rows 16..20 are the all-enemies pattern (3, 10) used by spell codes 0x20..0x5F.
static const TableColumn target_pattern_cols[] = {
    REC("start", 0x1909D, 20, 2), REC("count", 0x1909E, 20, 2),
};
static const TableSchema target_pattern_schema = { "target_pattern", 20, target_pattern_cols, 2 };
// damage_base: base damage terms by battle mode $F92E (03:C1DE, 4 words, signed) and by status $F901 (03:C153, 4 words).
static const TableColumn damage_base_cols[] = {
    NUM("by_mode", COL_S16, 0x1C25D, 4), NUM("by_status", COL_S16, 0x1C1A2, 4),
};
static const TableSchema damage_base_schema = { "damage_base", 4, damage_base_cols, 2 };
// attack_effect: 67 entries. code = list at 03:954B (FF terminated), kind = record number in effect_kind (03:958F, bit 7
// set on one entry), anim_arg = 01:E0E5, anim_flags = 01:E128 (bit 7: use the next record on the player side).
static const TableColumn attack_effect_cols[] = {
    NUM("code", COL_U8, 0x1954B, 67), NUM("kind", COL_U8, 0x1958F, 67),
    NUM("anim_arg", COL_U8, 0xE0E5, 67), NUM("anim_flags", COL_U8, 0xE128, 67),
};
static const TableSchema attack_effect_schema = { "attack_effect", 67, attack_effect_cols, 4 };
// effect_kind: 91 records of 7 bytes at 03:95D2 (file 0x195D2), selected by attack_effect.kind (03:9463..947E).
static const TableColumn effect_kind_cols[] = {
    { .name = "w0", .kind = COL_U16, .offset = 0x195D2, .count = 91, .stride = 7 },
    { .name = "w1", .kind = COL_U16, .offset = 0x195D4, .count = 91, .stride = 7 },
    { .name = "b2", .kind = COL_U8, .offset = 0x195D6, .count = 91, .stride = 7 },
    { .name = "b3", .kind = COL_U8, .offset = 0x195D7, .count = 91, .stride = 7 },
    { .name = "b4", .kind = COL_U8, .offset = 0x195D8, .count = 91, .stride = 7 },
};
static const TableSchema effect_kind_schema = { "effect_kind", 91, effect_kind_cols, 5 };
// effect_handler: 18 entries. code = list at 03:AACD (FF terminated); handler = bank 03 address of the effect phase code
// (jump table 03:AB05, run through 03:AB02); flag = 01:E16B (03:AAED: 0 skips a phase).
static const TableColumn effect_handler_cols[] = {
    NUM("code", COL_U8, 0x1AACD, 18), NUM("handler", COL_U16, 0x1AB05, 18), NUM("flag", COL_U8, 0xE16B, 18),
};
static const TableSchema effect_handler_schema = { "effect_handler", 18, effect_handler_cols, 3 };
// random_spell_count / random_spell: the 9 random spell lists at 03:901E (pointer table, kept raw), each a count byte then
// that many attack codes, packed back to back at 03:9030..9054. The game picks list[rand(count)] (03:8F6D). Lists 1..7 are
// reached by the attack codes 0xC4..0xCA (list = code - 0xC3), lists 8 and 9 by 0xD1..0xD4. The count can only shrink: the
// lists do not move, so a count above the original length reads the next list's bytes.
static const uint32_t rspell_list_offs[9] = {
    0x19030, 0x19033, 0x1903C, 0x1903F, 0x19042, 0x19045, 0x1904B, 0x1904F, 0x19052,
};
static const uint32_t rspell_item_offs[28] = {
    0x19031, 0x19032, 0x19034, 0x19035, 0x19036, 0x19037, 0x19038, 0x19039, 0x1903A, 0x1903B, 0x1903D, 0x1903E, 0x19040, 0x19041,
    0x19043, 0x19044, 0x19046, 0x19047, 0x19048, 0x19049, 0x1904A, 0x1904C, 0x1904D, 0x1904E, 0x19050, 0x19051, 0x19053, 0x19054,
};
static const uint8_t rspell_len[9] = { 2, 8, 2, 2, 2, 5, 3, 2, 2 };
static const TableColumn random_spell_count_cols[] = {
    { .name = "count", .kind = COL_U8, .offset = 0, .count = 9, .offsets = rspell_list_offs },
};
static const TableSchema random_spell_count_schema = { "random_spell_count", 9, random_spell_count_cols, 1 };
static void rspell_list(const uint8_t *img, size_t size, int id, char *out, size_t outlen) {
    (void)img; (void)size;
    int n = 0;
    for (int l = 0; l < 9; l++) { n += rspell_len[l]; if (id <= n) { snprintf(out, outlen, "%d", l + 1); return; } }
}
static void rspell_pick(const uint8_t *img, size_t size, int id, char *out, size_t outlen) {
    (void)img; (void)size;
    int n = 0;
    for (int l = 0; l < 9; l++) { if (id <= n + rspell_len[l]) { snprintf(out, outlen, "%d", id - n); return; } n += rspell_len[l]; }
}
static const TableColumn random_spell_cols[] = {
    { .name = "list", .kind = COL_INFO, .info = rspell_list },
    { .name = "pick", .kind = COL_INFO, .info = rspell_pick },
    { .name = "code", .kind = COL_U8, .offset = 0, .count = 28, .offsets = rspell_item_offs },
};
static const TableSchema random_spell_schema = { "random_spell", 28, random_spell_cols, 3 };
// spell_level: the 6 level lists at 03:9055 (pointer table, kept raw), 5 + 5 * 3 codes back to back at 03:9061..9074. Attack
// codes 0xCB..0xD0 (group = code - 0xCA) use list[count - 1] where count = the attacker's remaining attacks (03:8F96, the
// $F996 slot of a unit, see classes front_count / back_count): the first attack of a unit uses its full count as level.
static void slevel_group(const uint8_t *img, size_t size, int id, char *out, size_t outlen) {
    (void)img; (void)size;
    snprintf(out, outlen, "%d", id <= 5 ? 1 : 2 + (id - 6) / 3);
}
static void slevel_level(const uint8_t *img, size_t size, int id, char *out, size_t outlen) {
    (void)img; (void)size;
    snprintf(out, outlen, "%d", id <= 5 ? id : 1 + (id - 6) % 3);
}
static const TableColumn spell_level_cols[] = {
    { .name = "group", .kind = COL_INFO, .info = slevel_group },
    { .name = "level", .kind = COL_INFO, .info = slevel_level },
    NUM("code", COL_U8, 0x19061, 20),
};
static const TableSchema spell_level_schema = { "spell_level", 20, spell_level_cols, 3 };

// Music tables (docs/AUDIO.md section 3). Pairs are (upload id, head): upload id - 4 = song number, head = 1-based phrase
// list of that song; upload id 0xFF in scene_music = keep the current song (head is then used on it).
// music_menu: the 24 entries of the MUSIC MODE screen (04:E8F9, 01:E629, file 0xE629), in menu order.
static const TableColumn music_menu_cols[] = {
    { .name = "upload", .kind = COL_U8, .offset = 0xE629, .count = 24, .stride = 2, .upload = 1 }, REC("head", 0xE62A, 24, 2),
};
static const TableSchema music_menu_schema = { "music_menu", 24, music_menu_cols, 2 };
// scene_music: the in-game song table (05:AAAB, 05:AB26, file 0x2AB26), 26 entries selected by index (see AUDIO.md).
static const TableColumn scene_music_cols[] = {
    { .name = "upload", .kind = COL_U8, .offset = 0x2AB26, .count = 26, .stride = 2, .upload = 2 }, REC("head", 0x2AB27, 26, 2),
};
static const TableSchema scene_music_schema = { "scene_music", 26, scene_music_cols, 2 };
// stage_music_type: per stage 0..29 the music type 0..6 (05:AA5C reads 05:D443 + stage).
static const TableColumn stage_music_type_cols[] = {
    NUM("type", COL_U8, 0x2D443, 30),
};
static const TableSchema stage_music_type_schema = { "stage_music_type", 30, stage_music_type_cols, 1 };
// music_type_entry: per music type 0..6 the scene_music index it plays (05:AA78, file 0x2AA78). Type 5 is special:
// its value is used while the stage flag $1723+stage is clear; once the flag is set the code plays entry 6 instead (05:AA6A).
static const TableColumn music_type_entry_cols[] = {
    NUM("entry", COL_U8, 0x2AA78, 7),
};
static const TableSchema music_type_entry_schema = { "music_type_entry", 7, music_type_entry_cols, 1 };

// Character records of the `recruit N` event opcode (05:E7AD, 8 bytes each, directly after the encounters), 18 records, the
// number of `recruit` ids the event scripts use. Reader 05:8299 (record -> working record $00..$0E) and the army entry
// 03:EB83 (OGRE-100): the record holds up to three units, each a (level, class) byte pair, FF in a class = none.
//   b0 level, b1 class of the leader; b2 level, b3 class of unit 2; b4 level, b5 class of unit 3;
//   b6 index of the 7-byte formation template at 05:E83D; b7 stance byte stored in 7E:F901,unit (0..3, see BATTLE.md).
// The old names b0, b2..b7 stay valid as aliases.
static const TableColumn characters_cols[] = {
    REC("level", 0x2E7AD, 18, 8), REC("class", 0x2E7AE, 18, 8), REC("level2", 0x2E7AF, 18, 8), REC("class2", 0x2E7B0, 18, 8),
    REC("level3", 0x2E7B1, 18, 8), REC("class3", 0x2E7B2, 18, 8), REC("formation", 0x2E7B3, 18, 8), REC("stance", 0x2E7B4, 18, 8),
};
static const char *const characters_col_alias[8] = { "b0", NULL, "b2", "b3", "b4", "b5", "b6", "b7" };
static const TableSchema characters_schema = {
    "characters", 18, characters_cols, (int)(sizeof characters_cols / sizeof characters_cols[0]), characters_col_alias, NULL
};

// Stage rosters (OGRE-61): per stage a list of 10 records of 11 bytes (12 for stage 24) at 05:D9A5, pointer table 05:D353
// (30 words). A record is the 8-byte character record of `recruit N` (byte 1 = class) followed by 3 bytes; the loader
// 05:81E1 / 05:8241 reads index X of the stage's list with `05:8299`. An unused record has 0xFF in its class bytes. Row n
// is stage s, record r with n = 10 * s + r (s <= 24) and n = 10 * s + 2 + r (s >= 25); 302 rows.
static const TableColumn stage_units_cols[] = {
    REC("b0", 0x2D9A5, 302, 11), REC("class", 0x2D9A6, 302, 11), REC("b2", 0x2D9A7, 302, 11), REC("b3", 0x2D9A8, 302, 11),
    REC("b4", 0x2D9A9, 302, 11), REC("b5", 0x2D9AA, 302, 11), REC("b6", 0x2D9AB, 302, 11), REC("b7", 0x2D9AC, 302, 11),
    REC("b8", 0x2D9AD, 302, 11), REC("b9", 0x2D9AE, 302, 11), REC("b10", 0x2D9AF, 302, 11),
};
static const TableSchema stage_units_schema = {
    "stage_units", 302, stage_units_cols, (int)(sizeof stage_units_cols / sizeof stage_units_cols[0])
};

// Map objects (OGRE-126): the hidden objects of each stage, one code byte per object in a list at 05:D1EB + pointer (word per
// stage 0..29, file 0x2D1EB); the loader 05:810C copies it to $1C9D + 2 * k. Lists are packed with FE FF between them (the
// terminator and a pad byte stay in the raw image), so a list cannot grow. Row = objects of stage 0, then stage 1 and so on.
// The position of object k is not here: the map scan fills $1AE5/$1B5D (docs/CAMPAIGN.md).
static const uint8_t OBJECT_COUNTS[30] = {
    3, 4, 5, 4, 2, 3, 9, 4, 10, 5, 6, 3, 6, 12, 8, 6, 7, 10, 6, 8, 3, 13, 14, 7, 7, 6, 9, 6, 14, 3,
};
#define OBJECT_TABLE 0x2F8A2
#define OBJECT_ROWS 203
static uint32_t object_offs[OBJECT_ROWS];

static void objects_init(void) {
    if (object_offs[0]) return;
    uint32_t o = OBJECT_TABLE;
    int id = 0;
    for (int st = 0; st < 30; st++) {
        for (int k = 0; k < OBJECT_COUNTS[st]; k++) object_offs[id++] = o++;
        o += 2;   // FE FF
    }
}

static void object_stage(const uint8_t *img, size_t size, int id, char *out, size_t outlen) {
    (void)img; (void)size;
    int n = 0;
    for (int st = 0; st < 30; st++) {
        n += OBJECT_COUNTS[st];
        if (id <= n) { snprintf(out, outlen, "%d", st); return; }
    }
}

static void object_index(const uint8_t *img, size_t size, int id, char *out, size_t outlen) {
    (void)img; (void)size;
    int n = 0;
    for (int st = 0; st < 30; st++) {
        if (id <= n + OBJECT_COUNTS[st]) { snprintf(out, outlen, "%d", id - n - 1); return; }
        n += OBJECT_COUNTS[st];
    }
}

// Codes the handler 05:8B35 knows: < $C0 (town / site / message objects), $C0 (buried treasure), $C1..$C7 (Chaos Gates
// setting $1741..$1747) and $E0 (treasure). $C8..$DF would write past the flags, $E1.. too, $FE ends the list.
static const char *object_code_check(long v) {
    if (v < 0xC8 || v == 0xE0) return NULL;
    return "is not an object code (allowed: 0..199 = $00..$C7 and 224 = $E0)";
}

static const TableColumn map_objects_cols[] = {
    { .name = "stage", .kind = COL_INFO, .info = object_stage },
    { .name = "object", .kind = COL_INFO, .info = object_index },
    { .name = "code", .kind = COL_U8, .offset = 0, .count = OBJECT_ROWS, .offsets = object_offs, .check = object_code_check },
};
static const TableSchema map_objects_schema = { "map_objects", OBJECT_ROWS, map_objects_cols, 3 };

static const TableSchema *const all[] = {
    &stage_units_schema, &map_objects_schema, &characters_schema,
    &classes_schema, &items_schema, &shops_schema, &encounters_schema, &names_schema, &cities_schema,
    &class_change_schema, &recruit_schema, &messages_schema,
    &pal_battle_ui_schema, &pal_terrain_schema, &pal_tarot_schema, &pal_unit_ramps_schema,
    &class_palette_schema, &pal_unit_sets_schema, &pal_mode7_schema, &pal_effect_schema,
    &instruments_schema, &sfx_instruments_schema, &sfx_request_schema, &class_sprite_schema, &class_remap_schema, &attack_names_schema, &terrain_speed_schema,
    &locations_schema, &stage_links_schema, &stage_names_schema, &scene_titles_schema, &location_labels_schema,
    &music_menu_schema, &scene_music_schema, &stage_music_type_schema, &music_type_entry_schema,
    &attack_element_schema, &target_order_schema, &target_pattern_schema, &damage_base_schema,
    &attack_effect_schema, &effect_kind_schema, &effect_handler_schema,
    &random_spell_count_schema, &random_spell_schema, &spell_level_schema,
};

const TableSchema *const *schemas_all(int *count) {
    cities_init();
    objects_init();
    *count = (int)(sizeof all / sizeof all[0]);
    return all;
}

const TableSchema *schema_find(const char *name) {
    cities_init();
    objects_init();
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++)
        if (!strcmp(all[i]->name, name)) return all[i];
    return NULL;
}
