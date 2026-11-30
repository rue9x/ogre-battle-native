// A stage added by a mod (OGRE-68, docs/CAMPAIGN.md "Adding a stage"): native hooks and memory windows that let the
// world map offer the stage and the stage play as a copy of a base stage with its own name, map and roster.
//
// The stage number the game sees ($15FC) is the base stage while the new stage is played, so every table the mod does not
// replace is read from the base stage. What the mod replaces is served by the memory overlay (stageov_try): while the
// "active" flag is set, reads of the base stage's rows in four ROM tables return the new stage's values (the map record at
// 00:D2B7, the roster pointer at 05:D353, the name and the title pointers at 11:EB7A and 11:E9DB), and the windows at
// 6000..7FFF of banks 00, 05..0A and 11 (unmapped on the cartridge) hold what those rows point at. Nothing is written
// into the program image, and without a new stage no hook is registered and no page is touched: the game is byte for byte
// the original.
//
// The clear flag of the base stage ($1723 + base) is swapped while the new stage is played: the new stage's own flag is
// put there at the start and taken out again when the world map opens, so the title card ("SCENE n" the first time),
// the stage-clear code and the event opcodes see the new stage's own state. The three bytes the overlay keeps are event
// flags 0x217..0x219 (7E:8F1F..8F21), which are saved with the game.
//
//   04:AC14  world map, the cursor rests on a location and A is pressed: A = label frame; frame 40 is the location of
//            object 32 (stage 29's hidden location, the new stage's): start the new stage (the original code goes on to
//            start the base stage)
//   04:B5AA  the world map opens: take the new stage out of the base stage's flag
//   04:B620  the stage markers are drawn: set the state of object 32 (0 hidden, 1 selectable, 2 cleared) from the
//            unlock rule and let the original loop treat it like the markers of stages 0..28
#include <stdio.h>
#include "cpu.h"
#include "hooks.h"
#include "res/stageext.h"
#include "snes.h"

int g_stageov_on;

#define STAGE_FRAME_BASE 0x0B           // label frame of location k is k + 11 (04:AC14: A - $0B)
#define NEW_STAGE_VIRTUAL 29            // the stage number the world map gives to object 32
#define STATE_ARRAY 0x10000u + 0x7000u  // 7F:7000 + stage: 0 hidden, 1 selectable, 2 cleared
#define STAGE_FLAGS 0x1723u

static inline const StageExt *sx(void) { return &g_stageext; }

// 04:AC14 (m1 x0): A = $0412, the label frame of the location under the cursor. 11 + stage is the frame.
static int hk_start(void) {
    if ((uint8_t)(cpu.a - STAGE_FRAME_BASE) != NEW_STAGE_VIRTUAL) return 0;
    uint8_t base = sx()->base;
    g_wram[STAGEEXT_FLAG_SAVED] = g_wram[STAGE_FLAGS + base];
    g_wram[STAGE_FLAGS + base] = g_wram[STAGEEXT_FLAG_CLEARED];
    g_wram[STAGEEXT_FLAG_ACTIVE] = 1;
    g_wram[0x15FC] = base;
    SETA8(base);
    NZ8(base);
    cpu.fc = 1;
    cpu.pc = 0xAC1A;                    // after STA $15FC
    return 1;
}

// 04:B5AA (m1 x0): the world map opens. Take the new stage's clear flag out of the base stage's and give the base stage its own
// flag back.
static int hk_scroll(void) {
    if (!g_wram[STAGEEXT_FLAG_ACTIVE]) return 0;
    uint8_t base = sx()->base;
    g_wram[STAGEEXT_FLAG_CLEARED] = g_wram[STAGE_FLAGS + base] != 0;
    g_wram[STAGE_FLAGS + base] = g_wram[STAGEEXT_FLAG_SAVED];
    g_wram[STAGEEXT_FLAG_ACTIVE] = 0;
    return 0;
}

// 04:B620 (m1 x1): `LDX #$1C` of the loop that sets the marker of each stage from the state array. Set the state of the
// new stage's object first and start the loop one stage higher.
static int hk_states(void) {
    uint8_t st = 0;
    if (g_wram[STAGEEXT_FLAG_CLEARED]) st = 2;
    else if (stageext_unlocked(sx(), g_wram + STAGE_FLAGS)) st = 1;
    g_wram[STATE_ARRAY + NEW_STAGE_VIRTUAL] = st;
    cpu.x = NEW_STAGE_VIRTUAL;
    cpu.pc = 0xB622;                    // LDA long,X $7F7000
    return 1;
}

void stageov_install(void) {
    g_stageov_on = 0;
    if (!g_stageext.defined) return;
    g_stageov_on = 1;
    hook_register(HOOK_KEY(4, 0xAC14, 1, 0), hk_start, "new_stage_start");
    hook_register(HOOK_KEY(4, 0xAC14, 1, 1), hk_start, "new_stage_start");
    hook_register(HOOK_KEY(4, 0xB5AA, 1, 0), hk_scroll, "new_stage_scroll");
    hook_register(HOOK_KEY(4, 0xB5AA, 1, 1), hk_scroll, "new_stage_scroll");
    hook_register(HOOK_KEY(4, 0xB620, 1, 1), hk_states, "new_stage_states");
}

// ROM pages that hold a shadowed table get a NULL read pointer so that their data reads reach mmio_read -> stageov_try.
// Fetches keep using g_fptr.
static void null_page(uint32_t bank, uint32_t page) {
    g_rptr[(bank << 4) | page] = NULL;
    g_rptr[((bank | 0x80) << 4) | page] = NULL;
}

void stageov_mem_init(void) {
    if (!g_stageov_on) return;
    null_page(0x00, 0xD);               // 00:D2B7 map record
    null_page(0x05, 0xD);               // 05:D353 roster pointer
    null_page(0x11, 0xE);               // 11:EB7A, 11:E9DB name and title pointers
}

int stageov_try(uint32_t a, uint8_t *out) {
    uint32_t bank = (a >> 16) & 0xff, lo = a & 0xffff;
    uint8_t v;
    if (lo >= STAGEEXT_WIN_BASE && lo < 0x8000) {
        if (!stageext_window(sx(), bank, lo, &v)) return 0;
    } else {
        uint8_t *p = g_fptr[a >> 12 & 0xfff];
        if (!p) return 0;
        v = p[a & 0xfff];
        if (g_wram[STAGEEXT_FLAG_ACTIVE]) stageext_shadow(sx(), bank, lo, &v);
    }
    g_mdr = v;
    *out = v;
    return 1;
}
