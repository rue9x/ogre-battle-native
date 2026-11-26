// Table schemas. Offsets are headerless image (ROM file) offsets. Source for both tables: the
// SFC Development Wiki Ogre Battle page, checked against the ROM.
#include "res/table.h"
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
    NUM("attack_counts", COL_U8, 0x1F50D, 101),   // packed front/back attack counts, kept raw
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
};
static const TableSchema classes_schema = {
    "classes", 125, classes_cols, (int)(sizeof classes_cols / sizeof classes_cols[0])
};

// Item table, 200 rows. "value" is the stored value; the wiki says it is value/5 (not verified).
static const TableColumn items_cols[] = {
    { .name = "name", .kind = COL_TEXT, .offset = 0x3BD46, .count = 200,
      .bank_base = 0x38000, .block_start = 0x3BED6, .block_end = 0x3C478 },
    NUM("value", COL_U16, 0x3C612, 200),
    NUM("str", COL_S8, 0x3C7A3, 101),
    NUM("int", COL_S8, 0x3C808, 101),
    NUM("res_physical", COL_S8, 0x3C86D, 101),
    NUM("res_fire", COL_S8, 0x3C8D2, 101),
    NUM("res_cold", COL_S8, 0x3C937, 101),
    NUM("res_lightning", COL_S8, 0x3C99C, 101),
    NUM("res_black", COL_S8, 0x3CA01, 101),
    NUM("res_white", COL_S8, 0x3CA66, 101),
};
static const TableSchema items_schema = {
    "items", 200, items_cols, (int)(sizeof items_cols / sizeof items_cols[0])
};

static const TableSchema *const all[] = { &classes_schema, &items_schema };

const TableSchema *const *schemas_all(int *count) {
    *count = (int)(sizeof all / sizeof all[0]);
    return all;
}

const TableSchema *schema_find(const char *name) {
    for (size_t i = 0; i < sizeof all / sizeof all[0]; i++)
        if (!strcmp(all[i]->name, name)) return all[i];
    return NULL;
}
