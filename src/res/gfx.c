#include "res/gfx.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/fsutil.h"
#include "res/lzblock.h"
#include "res/png.h"
#include "res/table.h"

// Offsets, sizes and kinds come from docs/GRAPHICS.md (tools/gfxdump.py --list). Master 0-49 battle
// sprite sheets, 50-71 tarot cards (palette 0B:AA63 + 30 * card, file 0x5AA63), 127-154 battle effects,
// 155-174 terrain tilesets per stage (palette 01:E659 + 0x60 * stage, first of 3 variants), 271-273 backdrops,
// 274-288 bust sheets (4 busts each; pal_offset = id of the first bust, see bust palettes below); the rest are blocks referenced from code. menu_panel_tiles and
// font_2bpp use battle screen palettes 1 and 0 (04:8C56); both are drawn with other palettes elsewhere.
// Tilemaps, stage maps, audio, text and unclassified blocks are not here.
static const GfxBlock builtin[] = {
    { "battle_sprite_00", 0, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_01", 1, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_02", 2, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_03", 3, 0x0, GFX_4BPP, 6128, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_04", 4, 0x0, GFX_4BPP, 8192, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_05", 5, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_06", 6, 0x0, GFX_4BPP, 4800, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_07", 7, 0x0, GFX_4BPP, 4864, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_08", 8, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_09", 9, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_10", 10, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_11", 11, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_12", 12, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_13", 13, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_14", 14, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_15", 15, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_16", 16, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_17", 17, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_18", 18, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_19", 19, 0x0, GFX_4BPP, 4896, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_20", 20, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_21", 21, 0x0, GFX_4BPP, 8192, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_22", 22, 0x0, GFX_4BPP, 8192, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_23", 23, 0x0, GFX_4BPP, 9216, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_24", 24, 0x0, GFX_4BPP, 8192, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_25", 25, 0x0, GFX_4BPP, 11008, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_26", 26, 0x0, GFX_4BPP, 9216, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_27", 27, 0x0, GFX_4BPP, 9216, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_28", 28, 0x0, GFX_4BPP, 10240, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_29", 29, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_30", 30, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_31", 31, 0x0, GFX_4BPP, 4896, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_32", 32, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_33", 33, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_34", 34, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_35", 35, 0x0, GFX_4BPP, 8192, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_36", 36, 0x0, GFX_4BPP, 9216, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_37", 37, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_38", 38, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_39", 39, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_40", 40, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_41", 41, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_42", 42, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_43", 43, 0x0, GFX_4BPP, 4096, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_44", 44, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_45", 45, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_46", 46, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_47", 47, 0x0, GFX_4BPP, 5120, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_48", 48, 0x0, GFX_4BPP, 10240, GFX_PAL_CLASS, 0x0, 0 },
    { "battle_sprite_49", 49, 0x0, GFX_4BPP, 6144, GFX_PAL_CLASS, 0x0, 0 },
    { "tarot_card_00", 50, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AA63, 15 },
    { "tarot_card_01", 51, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AA81, 15 },
    { "tarot_card_02", 52, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AA9F, 15 },
    { "tarot_card_03", 53, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AABD, 15 },
    { "tarot_card_04", 54, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AADB, 15 },
    { "tarot_card_05", 55, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AAF9, 15 },
    { "tarot_card_06", 56, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AB17, 15 },
    { "tarot_card_07", 57, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AB35, 15 },
    { "tarot_card_08", 58, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AB53, 15 },
    { "tarot_card_09", 59, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AB71, 15 },
    { "tarot_card_10", 60, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AB8F, 15 },
    { "tarot_card_11", 61, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5ABAD, 15 },
    { "tarot_card_12", 62, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5ABCB, 15 },
    { "tarot_card_13", 63, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5ABE9, 15 },
    { "tarot_card_14", 64, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AC07, 15 },
    { "tarot_card_15", 65, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AC25, 15 },
    { "tarot_card_16", 66, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AC43, 15 },
    { "tarot_card_17", 67, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AC61, 15 },
    { "tarot_card_18", 68, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AC7F, 15 },
    { "tarot_card_19", 69, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5AC9D, 15 },
    { "tarot_card_20", 70, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5ACBB, 15 },
    { "tarot_card_21", 71, 0x0, GFX_4BPP, 2688, GFX_PAL_ROM, 0x5ACD9, 15 },
    { "battle_effect_00", 127, 0x0, GFX_4BPP, 5120, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_01", 128, 0x0, GFX_4BPP, 5120, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_02", 129, 0x0, GFX_4BPP, 4096, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_03", 130, 0x0, GFX_4BPP, 5120, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_04", 131, 0x0, GFX_4BPP, 5136, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_05", 132, 0x0, GFX_4BPP, 6656, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_06", 133, 0x0, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_07", 134, 0x0, GFX_4BPP, 3072, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_08", 135, 0x0, GFX_4BPP, 1536, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_09", 136, 0x0, GFX_4BPP, 1632, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_10", 137, 0x0, GFX_4BPP, 3072, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_11", 138, 0x0, GFX_4BPP, 6144, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_12", 139, 0x0, GFX_4BPP, 2048, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_13", 140, 0x0, GFX_4BPP, 1728, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_14", 141, 0x0, GFX_4BPP, 3936, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_15", 142, 0x0, GFX_4BPP, 4096, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_16", 143, 0x0, GFX_4BPP, 2048, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_17", 144, 0x0, GFX_4BPP, 2560, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_18", 145, 0x0, GFX_4BPP, 2368, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_19", 146, 0x0, GFX_4BPP, 2048, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_20", 147, 0x0, GFX_4BPP, 2304, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_21", 148, 0x0, GFX_4BPP, 2784, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_22", 149, 0x0, GFX_4BPP, 2048, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_23", 150, 0x0, GFX_4BPP, 1440, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_24", 151, 0x0, GFX_4BPP, 1024, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_25", 152, 0x0, GFX_4BPP, 2048, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_26", 153, 0x0, GFX_4BPP, 2048, GFX_PAL_NONE, 0x0, 0 },
    { "battle_effect_27", 154, 0x0, GFX_4BPP, 1024, GFX_PAL_NONE, 0x0, 0 },
    { "terrain_tiles_stage00", 155, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xE65B, 15 },
    { "terrain_tiles_stage01", 156, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xE6BB, 15 },
    { "terrain_tiles_stage02", 157, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xE71B, 15 },
    { "terrain_tiles_stage03", 158, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xE77B, 15 },
    { "terrain_tiles_stage04", 159, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xE7DB, 15 },
    { "terrain_tiles_stage05", 160, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xE83B, 15 },
    { "terrain_tiles_stage06", 161, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xE89B, 15 },
    { "terrain_tiles_stage07", 162, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xE8FB, 15 },
    { "terrain_tiles_stage08", 163, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xE95B, 15 },
    { "terrain_tiles_stage09", 164, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xE9BB, 15 },
    { "terrain_tiles_stage10", 165, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xEA1B, 15 },
    { "terrain_tiles_stage11", 166, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xEA7B, 15 },
    { "terrain_tiles_stage12", 167, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xEADB, 15 },
    { "terrain_tiles_stage13", 168, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xEB3B, 15 },
    { "terrain_tiles_stage14", 169, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xEB9B, 15 },
    { "terrain_tiles_stage15", 170, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xEBFB, 15 },
    { "terrain_tiles_stage16", 171, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xEC5B, 15 },
    { "terrain_tiles_stage17", 172, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xECBB, 15 },
    { "terrain_tiles_stage18", 173, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xED1B, 15 },
    { "terrain_tiles_stage19", 174, 0x0, GFX_4BPP, 4096, GFX_PAL_ROM, 0xED7B, 15 },
    { "backdrop_00", 271, 0x0, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "backdrop_01", 272, 0x0, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "backdrop_02", 273, 0x0, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "bust_sheet_00", 274, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 0, 0 },
    { "bust_sheet_01", 275, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 4, 0 },
    { "bust_sheet_02", 276, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 8, 0 },
    { "bust_sheet_03", 277, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 12, 0 },
    { "bust_sheet_04", 278, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 16, 0 },
    { "bust_sheet_05", 279, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 20, 0 },
    { "bust_sheet_06", 280, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 24, 0 },
    { "bust_sheet_07", 281, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 28, 0 },
    { "bust_sheet_08", 282, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 32, 0 },
    { "bust_sheet_09", 283, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 36, 0 },
    { "bust_sheet_10", 284, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 40, 0 },
    { "bust_sheet_11", 285, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 44, 0 },
    { "bust_sheet_12", 286, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 48, 0 },
    { "bust_sheet_13", 287, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 52, 0 },
    { "bust_sheet_14", 288, 0x0, GFX_4BPP, 8192, GFX_PAL_BUST, 56, 0 },
    { "small_sprites", -1, 0xEDD9, GFX_4BPP, 1024, GFX_PAL_NONE, 0x0, 0 },
    { "tarot_frame_tiles", -1, 0x5A220, GFX_4BPP, 160, GFX_PAL_NONE, 0x0, 0 },
    { "font_2bpp", -1, 0x90000, GFX_2BPP, 4096, GFX_PAL_ROM, 0x20C58, 3 },
    { "hud_digits", -1, 0xBDF18, GFX_4BPP, 2048, GFX_PAL_NONE, 0x0, 0 },
    { "battle_ui_tiles", -1, 0xBE1DA, GFX_4BPP, 21632, GFX_PAL_NONE, 0x0, 0 },
    { "menu_panel_tiles", -1, 0xC0BFF, GFX_4BPP, 15360, GFX_PAL_ROM, 0x20C78, 15 },
    { "overview_map_tiles", -1, 0xC3C54, GFX_4BPP, 32768, GFX_PAL_NONE, 0x0, 0 },
    { "alphabet_misc_tiles", -1, 0xCA5C4, GFX_4BPP, 16384, GFX_PAL_NONE, 0x0, 0 },
    { "character_sprites", -1, 0xCBD35, GFX_4BPP, 17936, GFX_PAL_NONE, 0x0, 0 },
    { "command_icons", -1, 0xCE3F4, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "stained_glass_tiles", -1, 0xCFF3B, GFX_4BPP, 18432, GFX_PAL_NONE, 0x0, 0 },
    { "terrain_common_tiles", -1, 0xD3C92, GFX_4BPP, 19968, GFX_PAL_NONE, 0x0, 0 },
    { "foliage_tiles", -1, 0xD6EF7, GFX_4BPP, 7680, GFX_PAL_NONE, 0x0, 0 },
    { "mode7_overworld_tiles", -1, 0x1022D5, GFX_MODE7, 49152, GFX_PAL_NONE, 0x0, 0 },
    { "speech_burst_tiles", -1, 0x10846B, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "location_frame_tiles", -1, 0x109045, GFX_4BPP, 2048, GFX_PAL_NONE, 0x0, 0 },
    { "map_completed_tiles", -1, 0x1096BB, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "digits_icons_tiles", -1, 0x10A72C, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "item_icons", -1, 0x14C227, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "sparkle_icons", -1, 0x14D4DF, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "alphabet_stat_labels", -1, 0x14E66A, GFX_4BPP, 4096, GFX_PAL_NONE, 0x0, 0 },
    { "font_sheet_a", -1, 0x14EEE7, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "cloud_backdrop", -1, 0x14FD42, GFX_4BPP, 16384, GFX_PAL_NONE, 0x0, 0 },
    { "font_sheet_b", -1, 0x1538AA, GFX_4BPP, 16384, GFX_PAL_NONE, 0x0, 0 },
    { "fireworks_tiles", -1, 0x170B33, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "game_over_text_tiles", -1, 0x172093, GFX_4BPP, 4096, GFX_PAL_NONE, 0x0, 0 },
    { "ornate_letters", -1, 0x1726C0, GFX_4BPP, 16384, GFX_PAL_NONE, 0x0, 0 },
    { "title_tiles", -1, 0x173745, GFX_4BPP, 24576, GFX_PAL_NONE, 0x0, 0 },
    { "light_ray_tiles", -1, 0x175FC4, GFX_4BPP, 4096, GFX_PAL_NONE, 0x0, 0 },
    { "lightning_tree_tiles", -1, 0x176FC5, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "logo_alphabet_tiles", -1, 0x17840E, GFX_4BPP, 8192, GFX_PAL_NONE, 0x0, 0 },
    { "castle_backdrop", -1, 0x1797EA, GFX_4BPP, 4096, GFX_PAL_NONE, 0x0, 0 },
    { "town_backdrop", -1, 0x17A2A6, GFX_4BPP, 4096, GFX_PAL_NONE, 0x0, 0 },
    { "intro_mode7_tiles", -1, 0x17BD10, GFX_MODE7, 8192, GFX_PAL_NONE, 0x0, 0 },
};

static const GfxBlock *g_table = builtin;
static int g_count = (int)(sizeof builtin / sizeof builtin[0]);

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

int gfx_bpp(GfxFormat f) {
    switch (f) {
    case GFX_2BPP: return 2;
    case GFX_4BPP: return 4;
    default: return 8;
    }
}

const char *gfx_format_name(GfxFormat f) {
    switch (f) {
    case GFX_2BPP: return "2bpp";
    case GFX_4BPP: return "4bpp";
    case GFX_8BPP: return "8bpp";
    default: return "mode7";
    }
}

size_t gfx_tile_bytes(GfxFormat f) { return (size_t)gfx_bpp(f) * 8; }

const GfxBlock *gfx_blocks(int *count) {
    *count = g_count;
    return g_table;
}

const GfxBlock *gfx_find(const char *name) {
    for (int i = 0; i < g_count; i++)
        if (!strcmp(g_table[i].name, name)) return &g_table[i];
    return NULL;
}

void gfx_set_table(const GfxBlock *table, int count) {
    if (table) { g_table = table; g_count = count; }
    else { g_table = builtin; g_count = (int)(sizeof builtin / sizeof builtin[0]); }
}

static int ntiles(const GfxBlock *g) { return (int)((g->size + gfx_tile_bytes(g->fmt) - 1) / gfx_tile_bytes(g->fmt)); }

void gfx_sheet_size(const GfxBlock *g, int *w, int *h) {
    int n = ntiles(g);
    *w = 8 * (n < 16 ? n : 16);
    *h = 8 * ((n + 15) / 16);
}

// One tile: tile bytes <-> 64 pixel indices (row major).
static void tile_decode(GfxFormat f, const uint8_t *t, uint8_t *px) {
    if (f == GFX_MODE7) { memcpy(px, t, 64); return; }
    int bpp = gfx_bpp(f);
    for (int r = 0; r < 8; r++)
        for (int x = 0; x < 8; x++) {
            int v = 0;
            for (int p = 0; p < bpp; p++) v |= ((t[(p >> 1) * 16 + 2 * r + (p & 1)] >> (7 - x)) & 1) << p;
            px[r * 8 + x] = (uint8_t)v;
        }
}

static void tile_encode(GfxFormat f, const uint8_t *px, uint8_t *t) {
    if (f == GFX_MODE7) { memcpy(t, px, 64); return; }
    int bpp = gfx_bpp(f);
    memset(t, 0, gfx_tile_bytes(f));
    for (int r = 0; r < 8; r++)
        for (int x = 0; x < 8; x++)
            for (int p = 0; p < bpp; p++)
                t[(p >> 1) * 16 + 2 * r + (p & 1)] |= (uint8_t)(((px[r * 8 + x] >> p) & 1) << (7 - x));
}

void gfx_tiles_to_image(const GfxBlock *g, const uint8_t *tiles, uint8_t *idx) {
    int w, h, n = ntiles(g);
    gfx_sheet_size(g, &w, &h);
    size_t tb = gfx_tile_bytes(g->fmt);
    memset(idx, 0, (size_t)w * h);
    for (int t = 0; t < n; t++) {
        uint8_t buf[64] = {0}, px[64];
        size_t have = g->size - (size_t)t * tb;
        memcpy(buf, tiles + (size_t)t * tb, have < tb ? have : tb);
        tile_decode(g->fmt, buf, px);
        int x0 = (t % 16) * 8, y0 = (t / 16) * 8;
        for (int r = 0; r < 8; r++) memcpy(idx + (size_t)(y0 + r) * w + x0, px + r * 8, 8);
    }
}

int gfx_image_to_tiles(const GfxBlock *g, const uint8_t *idx, uint8_t *tiles, char *err, size_t errlen) {
    int w, h, n = ntiles(g), maxv = (1 << gfx_bpp(g->fmt)) - 1;
    gfx_sheet_size(g, &w, &h);
    size_t tb = gfx_tile_bytes(g->fmt);
    for (int t = 0; t < n; t++) {
        uint8_t px[64], buf[64];
        int x0 = (t % 16) * 8, y0 = (t / 16) * 8;
        for (int r = 0; r < 8; r++) memcpy(px + r * 8, idx + (size_t)(y0 + r) * w + x0, 8);
        size_t have = g->size - (size_t)t * tb;
        for (int i = 0; i < 64; i++)
            if (px[i] > maxv) {
                seterr(err, errlen, "pixel (%d,%d) has index %d, the format %s allows 0..%d", x0 + i % 8, y0 + i / 8, px[i],
                       gfx_format_name(g->fmt), maxv);
                return -1;
            }
        tile_encode(g->fmt, px, buf);
        memcpy(tiles + (size_t)t * tb, buf, have < tb ? have : tb);
    }
    return 0;
}

// Battle sprite sheet -> class: byte table 01:E357 + class id (class 1..125) holds the master index of the sheet
// the class uses. The palette of a sheet is that of the lowest class that uses it.
#define CLASS_SHEET_TABLE 0xE357u
#define CLASS_PALETTE_TABLE 0xE523u   // class_palette schema: u16 per class, 01:F680 builds the OBJ palette
#define RAMPS 0x25DADu                // pal_unit_ramps: 5 colours each
#define SETS 0x25EEDu                 // pal_unit_sets: 3 colours each
#define NCLASSES 125

int gfx_sheet_class(const GfxBlock *g, const uint8_t *img, size_t size) {
    if (g->pal_kind != GFX_PAL_CLASS || g->master < 0 || g->master > 0xFF || size < CLASS_SHEET_TABLE + NCLASSES + 1) return 0;
    for (int c = 1; c <= NCLASSES; c++)
        if (img[CLASS_SHEET_TABLE + c] == g->master) return c;
    return 0;
}

#define BUST_PAL_BLOCK 0x131ED7u
#define BUST_PAL_COUNT 77
#define BUST_PAL_BYTES (BUST_PAL_COUNT * 32)

// BGR555 -> 0x00RRGGBB
static uint32_t rgb555(unsigned v) {
    unsigned r = v & 31, gg = v >> 5 & 31, b = v >> 10 & 31;
    return (r << 3 | r >> 2) << 16 | (gg << 3 | gg >> 2) << 8 | (b << 3 | b >> 2);
}

static unsigned rd16(const uint8_t *p) { return p[0] | p[1] << 8; }

// OBJ palette of a class, as built by 01:F680: colour 1 = 0x0842, 2-6 ramp a, 7-11 ramp b, 12-14 set, 15 = 0x7FFF.
static int class_palette(const uint8_t *img, size_t size, int cls, uint32_t *pal, char *err, size_t errlen) {
    if (size < CLASS_PALETTE_TABLE + 2 * NCLASSES || size < SETS + 6 * 32) { seterr(err, errlen, "class palette tables lie outside the image"); return -1; }
    unsigned d = rd16(img + CLASS_PALETTE_TABLE + 2 * (cls - 1));
    unsigned s = d & 31, b = d >> 5 & 31, a = d >> 10 & 31;
    pal[0] = 0xFF00FF;   // transparent colour
    pal[1] = rgb555(0x0842);
    for (int i = 0; i < 5; i++) {
        pal[2 + i] = rgb555(rd16(img + RAMPS + 10 * a + 2 * i));
        pal[7 + i] = rgb555(rd16(img + RAMPS + 10 * b + 2 * i));
    }
    for (int i = 0; i < 3; i++) pal[12 + i] = rgb555(rd16(img + SETS + 6 * s + 2 * i));
    pal[15] = rgb555(0x7FFF);
    return 0;
}

// Fixed viewing palettes (no game data): 16 distinct colours for 4bpp, 4 for 2bpp, an RGB 3-3-2 cube for 8 bit.
static const uint32_t view4[4] = { 0x202020, 0x707070, 0xB0B0B0, 0xF8F8F8 };
static const uint32_t view16[16] = {
    0x202020, 0xF8F8F8, 0xE04040, 0x40C040, 0x4060E0, 0xE0C020, 0x40C0C0, 0xC040C0,
    0x808080, 0xA06020, 0xF0A0A0, 0xA0F0A0, 0xA0A0F0, 0xF0E080, 0x206040, 0x602060 };

// Portrait (bust) palettes: one LZ block referenced from two code pointers (not in the master table; a larger edit relocates it),
// 77 palettes of 16 BGR555 colours; the game copies palette N to CGRAM for bust N. Exposed as the TSV table
// graphics/bust_palettes.tsv (row id = palette number + 1, columns c0..c15). Busts 0..59 have a sheet quadrant.
#define BP(n) { .name = "c" #n, .kind = COL_COLOR, .offset = 2 * (n), .count = BUST_PAL_COUNT, .stride = 32 }
static const TableColumn bust_cols[] = { BP(0), BP(1), BP(2), BP(3), BP(4), BP(5), BP(6), BP(7),
                                         BP(8), BP(9), BP(10), BP(11), BP(12), BP(13), BP(14), BP(15) };
static const TableSchema bust_schema = { "bust_palettes", BUST_PAL_COUNT, bust_cols, 16 };

// Decompressed palette block (malloc'd, BUST_PAL_BYTES) or NULL.
static uint8_t *bust_pal_load(const uint8_t *img, size_t size, char *err, size_t errlen) {
    char e[300];
    size_t dlen;
    uint8_t *d = lzblock_load(img, size, LZREF_SITES(LZB_BUST_PAL_SITES, LZB_BUST_PAL_SITE_COUNT), NULL, &dlen, NULL, e, sizeof e);
    if (!d) { seterr(err, errlen, "bust palettes: %s", e); return NULL; }
    if (dlen != BUST_PAL_BYTES) {
        seterr(err, errlen, "bust palettes: block is %zu bytes, expected %d", dlen, BUST_PAL_BYTES);
        free(d);
        return NULL;
    }
    return d;
}

static void bust_pal_get(const uint8_t *d, int id, uint32_t *pal) {
    pal[0] = 0xFF00FF;   // transparent colour
    for (int i = 1; i < 16; i++) pal[i] = rgb555(rd16(d + 32 * id + 2 * i));
}

int gfx_palette(const GfxBlock *g, const uint8_t *img, size_t size, uint32_t *pal, int *n, char *err,
                size_t errlen) {
    int bpp = gfx_bpp(g->fmt);
    *n = 1 << bpp;
    if (bpp == 2) memcpy(pal, view4, sizeof view4);
    else if (bpp == 4) memcpy(pal, view16, sizeof view16);
    else
        for (int i = 0; i < 256; i++) {
            unsigned r = (unsigned)(i >> 5) * 255 / 7, gg = (unsigned)((i >> 2) & 7) * 255 / 7, b = (unsigned)(i & 3) * 255 / 3;
            pal[i] = r << 16 | gg << 8 | b;
        }
    if (g->pal_kind == GFX_PAL_CLASS) {
        int cls = gfx_sheet_class(g, img, size);
        if (cls && bpp == 4) return class_palette(img, size, cls, pal, err, errlen);
    } else if (g->pal_kind == GFX_PAL_BUST) {
        uint8_t *bp = bust_pal_load(img, size, err, errlen);
        if (!bp) return -1;
        bust_pal_get(bp, (int)g->pal_offset, pal);
        free(bp);
    } else if (g->pal_kind == GFX_PAL_ROM) {
        if ((size_t)g->pal_offset + 2 * (size_t)g->pal_colors > size || g->pal_colors >= *n) {
            seterr(err, errlen, "%s: palette outside the image", g->name);
            return -1;
        }
        pal[0] = 0xFF00FF;   // transparent colour
        for (int i = 0; i < g->pal_colors; i++) {
            pal[i + 1] = rgb555(rd16(img + g->pal_offset + 2 * i));
        }
    }
    return 0;
}

// Name of a class from the classes schema (text column), or "" when it is not plain printable text.
static void class_name(const uint8_t *img, size_t size, int cls, char *out, size_t n) {
    out[0] = 0;
    const TableSchema *ts = schema_find("classes");
    if (!ts || ts->ncols < 1 || strcmp(ts->cols[0].name, "name") || cls > ts->cols[0].count) return;
    const TableColumn *c = &ts->cols[0];
    uint32_t pp = c->offset + (uint32_t)(cls - 1) * 2;
    if ((size_t)pp + 2 > size) return;
    unsigned p = rd16(img + pp);
    if (p < 0x8000) return;
    uint32_t st = c->bank_base + (p - 0x8000), e = st;
    while (e < c->block_end && e < size && img[e]) e++;
    if (e >= c->block_end || e >= size || e == st || e - st >= n) return;
    for (uint32_t k = st; k < e; k++)
        if (img[k] < 0x20 || img[k] > 0x7E) return;
    memcpy(out, img + st, e - st);
    out[e - st] = 0;
}

const char *gfx_palette_note(const GfxBlock *g, const uint8_t *img, size_t size, char *buf, size_t n) {
    int cls = gfx_sheet_class(g, img, size);
    if (g->pal_kind == GFX_PAL_BUST) snprintf(buf, n, "bust %u (graphics/bust_palettes.tsv), index 0 transparent (magenta)", g->pal_offset);
    else if (g->pal_kind == GFX_PAL_ROM) snprintf(buf, n, "rom 0x%X, %d colours, index 0 transparent (magenta)", g->pal_offset, g->pal_colors);
    else if (cls) {
        char nm[40];
        class_name(img, size, cls, nm, sizeof nm);
        if (nm[0]) snprintf(buf, n, "class %d (%s), index 0 transparent (magenta)", cls, nm);
        else snprintf(buf, n, "class %d, index 0 transparent (magenta)", cls);
    } else snprintf(buf, n, "viewing%d (not the game palette)", 1 << gfx_bpp(g->fmt));
    return buf;
}

// Per-bust PNGs (export only: 64x64, palette of that bust) cut from a 16-tile-wide sheet; bust id = first + quadrant
// (0 top left, 1 top right, 2 bottom left, 3 bottom right). Imports go through the sheet.
static int write_busts(const char *dir, const GfxBlock *g, const uint8_t *img, size_t size, const uint8_t *px, int w,
                       char *err, size_t errlen) {
    char bdir[1400], path[1500], e[300];
    snprintf(bdir, sizeof bdir, "%s/busts", dir);
    if (fs_mkdir_p(bdir) != 0) { seterr(err, errlen, "cannot create %s", bdir); return -1; }
    uint8_t *bp = bust_pal_load(img, size, err, errlen);
    if (!bp) return -1;
    int rc = -1;
    for (int q = 0; q < 4; q++) {
        int id = (int)g->pal_offset + q;
        if (id >= BUST_PAL_COUNT) break;
        uint8_t b[64 * 64];
        uint32_t pal[16];
        for (int y = 0; y < 64; y++) memcpy(b + 64 * y, px + (size_t)((q >> 1) * 64 + y) * w + (q & 1) * 64, 64);
        bust_pal_get(bp, id, pal);
        snprintf(path, sizeof path, "%s/bust_%02d.png", bdir, id);
        if (png_write_indexed(path, b, 64, 64, pal, 16, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", path, e); goto done; }
    }
    rc = 0;
done:
    free(bp);
    return rc;
}

static int write_bust_table(const char *dir, const uint8_t *img, size_t size, char *err, size_t errlen) {
    uint8_t *bp = bust_pal_load(img, size, err, errlen);
    if (!bp) return -1;
    char *tsv, path[1400];
    size_t tl;
    int rc = -1;
    if (table_decode(&bust_schema, bp, BUST_PAL_BYTES, &tsv, &tl, err, errlen) == 0) {
        snprintf(path, sizeof path, "%s/bust_palettes.tsv", dir);
        FILE *f = fopen(path, "wb");
        if (f && fwrite(tsv, 1, tl, f) == tl && fclose(f) == 0) rc = 0;
        else seterr(err, errlen, "cannot write %s", path);
        free(tsv);
    }
    free(bp);
    return rc;
}

int gfx_apply_bust_palettes(uint8_t **img, size_t *size, const char *text, const char *label, char *err, size_t errlen) {
    char e[400], what[700];
    uint8_t *bp = bust_pal_load(*img, *size, e, sizeof e);
    if (!bp) { seterr(err, errlen, "%s: %s", label, e); return -1; }
    int rc = -1;
    if (table_encode(&bust_schema, text, label, bp, BUST_PAL_BYTES, 1, err, errlen) == 0) {
        snprintf(what, sizeof what, "%s: bust palettes", label);
        rc = lzblock_store(img, size, LZREF_SITES(LZB_BUST_PAL_SITES, LZB_BUST_PAL_SITE_COUNT), bp, BUST_PAL_BYTES, what, err, errlen);
    }
    free(bp);
    return rc;
}

int gfx_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen) {
    char dir[1300], path[1400];
    snprintf(dir, sizeof dir, "%s/graphics", pack_dir);
    if (fs_mkdir_p(dir) != 0) { seterr(err, errlen, "cannot create %s", dir); return -1; }
    snprintf(path, sizeof path, "%s/graphics.ini", dir);
    FILE *ini = fopen(path, "wb");
    if (!ini) { seterr(err, errlen, "cannot write %s", path); return -1; }
    fprintf(ini, "; Graphics blocks exported as indexed PNGs (pixel = colour index). Mods replace one with\n"
                 "; [graphics] file = x.png / name = <section name> (docs/MODDING.md).\n");
    int rc = -1, any_bust = 0;
    for (int i = 0; i < g_count; i++) {
        const GfxBlock *g = &g_table[i];
        size_t dlen;
        char e[300];
        LzRef ref = g->master >= 0 ? LZREF_MASTER(g->master) : LZREF_OFFSET(g->offset);
        uint8_t *d = lzblock_load(img, size, ref, NULL, &dlen, NULL, e, sizeof e);
        if (!d) { seterr(err, errlen, "%s: %s", g->name, e); goto done; }
        if (dlen != g->size) {
            seterr(err, errlen, "%s: block is %zu bytes, expected %u", g->name, dlen, g->size);
            free(d);
            goto done;
        }
        int w, h, n;
        uint32_t pal[256];
        gfx_sheet_size(g, &w, &h);
        uint8_t *px = malloc((size_t)w * h);
        if (!px) { free(d); seterr(err, errlen, "out of memory"); goto done; }
        gfx_tiles_to_image(g, d, px);
        free(d);
        if (gfx_palette(g, img, size, pal, &n, err, errlen) != 0) { free(px); goto done; }
        snprintf(path, sizeof path, "%s/%s.png", dir, g->name);
        int prc = png_write_indexed(path, px, w, h, pal, n, e, sizeof e);
        if (prc != 0) { free(px); seterr(err, errlen, "%s: %s", path, e); goto done; }
        if (g->pal_kind == GFX_PAL_BUST) {
            int brc = write_busts(dir, g, img, size, px, w, err, errlen);
            any_bust = 1;
            if (brc != 0) { free(px); goto done; }
        }
        free(px);
        char note[160], src[40];
        if (g->master >= 0) snprintf(src, sizeof src, "master %d", g->master);
        else snprintf(src, sizeof src, "offset 0x%X", g->offset);
        fprintf(ini, "\n[%s]\nformat = %s\nsize = %u\nsource = %s\nsheet = %dx%d\npalette = %s\n", g->name,
                gfx_format_name(g->fmt), g->size, src, w, h, gfx_palette_note(g, img, size, note, sizeof note));
    }
    if (any_bust && write_bust_table(dir, img, size, err, errlen) != 0) goto done;
    rc = 0;
done:
    if (fclose(ini) != 0 && rc == 0) { seterr(err, errlen, "cannot write graphics.ini"); rc = -1; }
    return rc;
}

int gfx_png_pixels(const GfxBlock *g, const uint8_t *img, size_t size, const uint8_t *png, size_t pnglen, const char *label,
                   uint8_t **px_out, int *w_out, int *h_out, char *err, size_t errlen) {
    char e[300];
    int w, h;
    uint8_t *px = NULL, *rgba = NULL;
    if (pnglen > 25 && png[25] == 3) {
        uint32_t pal[256];
        int nc;
        if (png_read_indexed(png, pnglen, &px, &w, &h, pal, &nc, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); return -1; }
    } else {
        uint32_t pal[256];
        int n;
        if (png_read_rgb(png, pnglen, &rgba, &w, &h, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); return -1; }
        px = malloc((size_t)w * h);
        if (!px) { free(rgba); seterr(err, errlen, "out of memory"); return -1; }
        if (gfx_palette(g, img, size, pal, &n, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); goto fail; }
        if (png_map_to_palette(rgba, w, h, pal, n, px, e, sizeof e) != 0) {
            seterr(err, errlen, "%s: %s (colours must come from the exported palette, or save the PNG as indexed)", label, e);
            goto fail;
        }
    }
    free(rgba);
    *px_out = px; *w_out = w; *h_out = h;
    return 0;
fail:
    free(px); free(rgba);
    return -1;
}

int gfx_apply_png(uint8_t **img, size_t *size, const GfxBlock *g, const uint8_t *png, size_t pnglen,
                  const char *label, char *err, size_t errlen) {
    char e[300];
    int w, h, sw, sh, rc = -1;
    uint8_t *px = NULL, *tiles = NULL;
    LzRef ref = g->master >= 0 ? LZREF_MASTER(g->master) : LZREF_OFFSET(g->offset);
    size_t dlen;
    uint8_t *old = lzblock_load(*img, *size, ref, NULL, &dlen, NULL, e, sizeof e);
    if (!old) { seterr(err, errlen, "%s: %s", label, e); return -1; }
    free(old);
    if (dlen != g->size) {
        seterr(err, errlen, "%s: block '%s' holds %zu bytes, expected %u", label, g->name, dlen, g->size);
        return -1;
    }
    gfx_sheet_size(g, &sw, &sh);
    if (gfx_png_pixels(g, *img, *size, png, pnglen, label, &px, &w, &h, err, errlen) != 0) return -1;
    if (w != sw || h != sh) {
        seterr(err, errlen, "%s: image is %dx%d, block '%s' needs %dx%d", label, w, h, g->name, sw, sh);
        goto done;
    }
    tiles = malloc(g->size);
    if (!tiles) { seterr(err, errlen, "out of memory"); goto done; }
    if (gfx_image_to_tiles(g, px, tiles, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); goto done; }
    char what[700];
    snprintf(what, sizeof what, "%s: block '%s'", label, g->name);
    rc = lzblock_store(img, size, ref, tiles, g->size, what, err, errlen);
done:
    free(px); free(tiles);
    return rc;
}
