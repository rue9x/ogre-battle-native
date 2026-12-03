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
// the stage-clear code and the event opcodes see the new stage's own state. The overlay keeps its state in the event flags
// 0x217..0x21F (7E:8F1F..8F27) while the game runs (stageext.h). They do not go into ogre.srm: the game's save routine packs
// them into the slot, so the engine takes them out for the length of the save and keeps them in the sidecar file instead
// (src/res/modsave.h, OGRE-129), and puts them back when the slot is loaded.
//
//   04:AC14  world map, the cursor rests on a location and A is pressed: A = label frame; frame 40 is the location of
//            object 32 (stage 29's hidden location, the new stage's): start the new stage (the original code goes on to
//            start the base stage)
//   04:B5AA  the world map opens: take the new stage out of the base stage's flag
//   04:ABAC  the world map puts the cursor on a location: the new stage's own location after the new stage
//   00:8146  the game saves slot A: write the state to the sidecar entries of the slot, keep the flag bytes out of the slot
//   00:81D2  the slot data is copied: put the flag bytes back
//   00:8202 / 00:827A  the game loads slot A: after the load, the flag bytes come from the sidecar entries of the slot (a slot with
//            no entries keeps what the load gave: a save made before the sidecar has the flags in the slot)
//   04:B620  the stage markers are drawn: set the state of object 32 (0 hidden, 1 selectable, 2 cleared) from the
//            unlock rule and let the original loop treat it like the markers of stages 0..28
//
// The story of the stage (OGRE-71) is served the same way: the dialogue block pointer (00:FEB3), the script pointers and
// lists (07:8782, 07:87BE, 07:84AE, 07:87FA), the town records (05:D227), the shop rows (07:CACA), the encounter row (05:E69F), the unit count (05:D425) and the slot list pointer (05:D3CB), the music type
// (05:D443) and one row of scene_music (05:AB26) are shadowed while the stage is active, and the windows hold what they
// point at. Native parts: the opening script (00:AC21, the top of the stage's main loop: once the screen is on it runs the
// script of the stage file's `opening` the way a boss meeting runs its script), the state of the towns (05:83A8 loads it, 05:83EF
// saves it: the new stage starts from the state of a new game and never writes the base stage's), and the dialogue
// cache ($1666) that is emptied when the stage starts and when the world map opens.
#include <stdio.h>
#include <string.h>
#include "cpu.h"
#include "hooks.h"
#include "res/modsave.h"
#include "res/stageext.h"
#include "snes.h"

int g_stageov_on;

#define STAGE_FRAME_BASE 0x0B           // label frame of location k is k + 11 (04:AC14: A - $0B)
#define NEW_STAGE_VIRTUAL 29            // the stage number the world map gives to object 32
#define STATE_ARRAY (0x10000u + 0x7000u)  // 7F:7000 + stage: 0 hidden, 1 selectable, 2 cleared
#define STAGE_FLAGS 0x1723u
#define DIALOGUE_CACHE 0x1666u          // block number of the dialogue in 7E:D028 (05:9E85); FF = none
#define RET_OPEN_1 0x7FF0u              // pseudo return addresses in the unmapped part of bank 05 (the opening)
#define RET_OPEN_2 0x7FF2u
#define RET_OPEN_3 0x7FF4u

static int cursor_hint;                 // index + 1 of the stage the cursor goes to, from the map opening until the cursor is placed
// The new stage being played: 0..STAGEEXT_MAX-1 (see played). The first stage stands in while none is active.
// The played stage number (0 = none, else index + 1) is a byte of its own (stageext.h); the opening mark is bit 1 of another.
static int played(void) { return g_wram[STAGEEXT_FLAG_PLAYED]; }
static void set_played(int n) {         // also clears the opening mark
    g_wram[STAGEEXT_FLAG_PLAYED] = (uint8_t)n;
    g_wram[STAGEEXT_FLAG_OPENING] = 0;
}
static int cur_idx(void) {
    int n = played();
    return n >= 1 && n <= STAGEEXT_MAX ? n - 1 : 0;
}
static inline const StageExt *sx(void) { return &g_stageext[cur_idx()]; }
static const uint32_t cleared_flag[STAGEEXT_MAX] = { STAGEEXT_FLAG_CLEARED, STAGEEXT_FLAG_CLEARED2, STAGEEXT_FLAG_CLEARED3, STAGEEXT_FLAG_CLEARED4, STAGEEXT_FLAG_CLEARED5, STAGEEXT_FLAG_CLEARED6, STAGEEXT_FLAG_CLEARED7 };
// The stage number the world map gives to the object of each stage (object = stage + 3): 29 is the hidden location of
// the original (object 32), 31..36 are the engine's objects 34..39.
static const uint8_t virtual_stage[STAGEEXT_MAX] = { NEW_STAGE_VIRTUAL, 31, 32, 33, 34, 35, 36 };
// The marker state of each stage is 7F:7000 + its stage number (derived from the flags at each marker build, never saved).
#define STATE_ADDR(k) (STATE_ARRAY + virtual_stage[k])

// Start new stage idx in place of its base stage: the original code at 04:AC1A goes on to start the base stage.
static int start_stage(int idx) {
    uint8_t base = g_stageext[idx].base;
    uint8_t own = g_wram[cleared_flag[idx]];    // the stage's flag goes to the base slot, the base's own flag takes its byte until the map opens
    g_wram[cleared_flag[idx]] = g_wram[STAGE_FLAGS + base];
    g_wram[STAGE_FLAGS + base] = own;
    set_played(idx + 1);
    g_wram[DIALOGUE_CACHE] = 0xFF;
    g_wram[0x15FC] = base;
    SETA8(base);
    NZ8(base);
    cpu.fc = 1;
    cpu.pc = 0xAC1A;                    // after STA $15FC
    return 1;
}

// 04:AC14 (m1 x0): A = $0412, the label frame of the location under the cursor. 11 + stage is the frame. The place of new
// stage index k >= 1 (object 33 + k) has the frame PLACE_FRAME + k - 1.
static int hk_start(void) {
    int k = (uint8_t)cpu.a - PLACE_FRAME + 1;
    if (k >= 1 && k < STAGEEXT_MAX && g_stageext[k].defined) return start_stage(k);
    if ((uint8_t)(cpu.a - STAGE_FRAME_BASE) != NEW_STAGE_VIRTUAL) return 0;
    return start_stage(0);
}

// 04:B5AA (m1 x0): the world map opens. Take the new stage's clear flag out of the base stage's and give the base stage its own
// flag back.
static int hk_scroll(void) {
    if (!played()) return 0;
    int idx = cur_idx();
    uint8_t base = sx()->base;
    uint8_t own = g_wram[STAGE_FLAGS + base] != 0;
    g_wram[STAGE_FLAGS + base] = g_wram[cleared_flag[idx]];
    g_wram[cleared_flag[idx]] = own;
    set_played(0);
    cursor_hint = idx + 1;
    g_wram[DIALOGUE_CACHE] = 0xFF;
    return 0;
}

// 04:ABAC (m1 x0): the world map opens and puts the cursor on the location of stage $15FC (object $15FC + 3). After the new
// stage the cursor goes to the new stage's own location (object 32, stage number 29 for this routine): $15FC is 29 while the
// routine runs and the base stage again from 04:ABEE, its RTS. The new stage is meant when the map still has the stage active
// or has just taken it out (this block and 04:B5AA run in either order).
static int cursor_swapped;
static uint8_t cursor_stage;

static int hk_cursor(void) {
    if (!played() && !cursor_hint) return 0;
    int idx = played() ? cur_idx() : cursor_hint - 1;
    if (idx < 0 || idx >= STAGEEXT_MAX) idx = 0;
    cursor_hint = 0;
    cursor_stage = g_wram[0x15FC];
    cursor_swapped = 1;
    g_wram[0x15FC] = virtual_stage[idx];
    return 0;
}

static int hk_cursor_end(void) {
    if (!cursor_swapped) return 0;
    cursor_swapped = 0;
    g_wram[0x15FC] = cursor_stage;
    return 0;
}

static uint8_t place_state(int idx) {
    if (!g_stageext[idx].defined) return 0;
    if (g_wram[cleared_flag[idx]]) return 2;
    return stageext_unlocked(&g_stageext[idx], g_wram + STAGE_FLAGS) ? 1 : 0;
}

// 04:B620 (m1 x1): `LDX #$1C` of the loop that sets the marker of each stage from the state array. Set the state of the
// new stage's object first and start the loop one stage higher. The other stages' places are objects 34..37, whose markers
// are built by place34 from the state bytes 7F:701F.. (the array bytes of stages 31..33, which the original never reads).
static int hk_states(void) {
    for (int k = 1; k < STAGEEXT_MAX; k++) g_wram[STATE_ADDR(k)] = place_state(k);
    g_wram[STATE_ADDR(0)] = place_state(0);
    cpu.x = NEW_STAGE_VIRTUAL;
    cpu.pc = 0xB622;                    // LDA long,X $7F7000
    return 1;
}

// 00:AC21 (m1 x0): the top of the stage's main loop. Once per visit, when the screen is on, run the opening script the way a
// boss meeting runs a script (05:B881): 05:B9FE, the script through 05:C132, 05:BE93. These are bank 05 routines called with
// JSR, so the chain runs in bank 05 (PB and DB) and each step returns to a pseudo address that is hooked below; the last one
// restores the registers and goes on at 00:AC21, which then runs as it is.
static int hk_opening(void) {
    if (!played() || (g_wram[STAGEEXT_FLAG_OPENING] & 2) || !sx()->has_events || !sx()->ev.has_opening || !ppu_screen_on()) return 0;
    g_wram[STAGEEXT_FLAG_OPENING] |= 2;
    // the registers go on the game's stack (below the return addresses), so a save state taken in the middle keeps them
    push16(cpu.a); push16(cpu.x); push16(cpu.y);
    push8(get_p()); push8(cpu.db); push8(cpu.pb);
    cpu.db = cpu.pb = 5;
    push16(RET_OPEN_1 - 1);
    cpu.pc = 0xB9FE;
    return 1;
}

static int hk_open_1(void) {
    cpu.x = sx()->ev.opening;
    push16(RET_OPEN_2 - 1);
    cpu.pc = 0xC132;
    return 1;
}

static int hk_open_2(void) {
    push16(RET_OPEN_3 - 1);
    cpu.pc = 0xBE93;
    return 1;
}

static int hk_open_3(void) {
    cpu.pb = pull8();
    cpu.db = pull8();
    uint8_t p = pull8();
    cpu.y = pull16(); cpu.x = pull16(); cpu.a = pull16();
    set_p(p);
    cpu.pc = 0xAC21;
    return 1;
}

// 05:83A8 / 05:83EF: load / save the state of the towns of the stage (40 bytes of 7E:8600 + 40 * stage and 20 of
// 7E:8AB0 + 20 * stage). The new stage starts from the state of a new game and does not save it, so the base stage's own
// state is not touched.
static int hk_towns_load(void) {
    if (!played()) return 0;
    for (int y = 0; y < 40; y += 2) {
        g_wram[0x1C4D + y] = 1;
        g_wram[0x1C76 + y] = 0;
        g_wram[0x1C75 + y] = 1;
    }
    cpu.pc = pull16() + 1;              // RTS
    return 1;
}

static int hk_towns_save(void) {
    if (!played()) return 0;
    cpu.pc = pull16() + 1;
    return 1;
}

// Save and load of the game's slots (00:8146 saves slot A, 00:8202 loads it; the slot data is copied by the loop that ends at 00:81D2
// and 00:827A). The flag bytes are the nine bytes of FLAG_BYTES; the sidecar keys are named after the stage ids.
#define KEY_PLAYED "new_stage.played"
static const uint32_t flag_bytes[9] = { STAGEEXT_FLAG_PLAYED, STAGEEXT_FLAG_OPENING, STAGEEXT_FLAG_CLEARED, STAGEEXT_FLAG_CLEARED2,
                                        STAGEEXT_FLAG_CLEARED3, STAGEEXT_FLAG_CLEARED4, STAGEEXT_FLAG_CLEARED5, STAGEEXT_FLAG_CLEARED6, STAGEEXT_FLAG_CLEARED7 };
static uint8_t save_stash[9];
static int save_stashed;
static int load_slot = -1;

static void cleared_key(char *k, size_t n, int idx) { snprintf(k, n, "new_stage.%d.cleared", STAGEEXT_ID + idx); }

static int hk_save_begin(void) {
    int slot = (uint8_t)cpu.a;
    if (slot >= MODSAVE_SLOTS) return 0;
    char key[MODSAVE_KEY];
    modsave_put(slot, KEY_PLAYED, played());
    for (int i = 0; i < STAGEEXT_MAX; i++) {
        cleared_key(key, sizeof key, i);
        modsave_put(slot, key, g_wram[cleared_flag[i]] & 1);
    }
    for (int i = 0; i < 9; i++) { save_stash[i] = g_wram[flag_bytes[i]]; g_wram[flag_bytes[i]] = 0; }
    save_stashed = 1;
    return 0;
}

static int hk_save_end(void) {
    if (!save_stashed) return 0;
    save_stashed = 0;
    for (int i = 0; i < 9; i++) g_wram[flag_bytes[i]] = save_stash[i];
    return 0;
}

static int hk_load_begin(void) {
    load_slot = (uint8_t)cpu.a < MODSAVE_SLOTS ? (uint8_t)cpu.a : -1;
    return 0;
}

static int hk_load_end(void) {
    int n, slot = load_slot;
    load_slot = -1;
    if (slot < 0) return 0;
    if (!modsave_get(slot, KEY_PLAYED, &n)) {   // a save made before the sidecar: the slot gave bit 0 of each byte; the played number was spread over three
        set_played((g_wram[STAGEEXT_FLAG_PLAYED] & 1) | (g_wram[STAGEEXT_FLAG_CLEARED7] & 1) << 1 | (g_wram[STAGEEXT_FLAG_OPENING] & 1) << 2);
        g_wram[STAGEEXT_FLAG_CLEARED7] = 0;
        return 0;
    }
    char key[MODSAVE_KEY];
    set_played(n >= 0 && n <= STAGEEXT_MAX ? n : 0);
    for (int i = 0; i < STAGEEXT_MAX; i++) {
        cleared_key(key, sizeof key, i);
        g_wram[cleared_flag[i]] = modsave_get(slot, key, &n) && n == 1;
    }
    return 0;
}

static void reg_all(uint32_t bank, uint32_t addr, HookFn fn, const char *name) {
    for (int m = 0; m < 2; m++)
        for (int x = 0; x < 2; x++) hook_register(HOOK_KEY(bank, addr, m, x), fn, name);
}

void stageov_install(void) {
    g_stageov_on = 0;
    if (!g_stageext[0].defined) return;
    g_stageov_on = 1;
    int opening = 0;
    for (int i = 0; i < STAGEEXT_MAX; i++) opening |= g_stageext[i].defined && g_stageext[i].has_events && g_stageext[i].ev.has_opening;
    hook_register(HOOK_KEY(4, 0xAC14, 1, 0), hk_start, "new_stage_start");
    hook_register(HOOK_KEY(4, 0xAC14, 1, 1), hk_start, "new_stage_start");
    hook_register(HOOK_KEY(4, 0xB5AA, 1, 0), hk_scroll, "new_stage_scroll");
    hook_register(HOOK_KEY(4, 0xB5AA, 1, 1), hk_scroll, "new_stage_scroll");
    hook_register(HOOK_KEY(4, 0xB620, 1, 1), hk_states, "new_stage_states");
    hook_register(HOOK_KEY(4, 0xABAC, 1, 0), hk_cursor, "new_stage_cursor");
    hook_register(HOOK_KEY(4, 0xABEE, 1, 0), hk_cursor_end, "new_stage_cursor_end");
    if (opening) {
        hook_register(HOOK_KEY(0, 0xAC21, 1, 0), hk_opening, "new_stage_opening");
        reg_all(5, RET_OPEN_1, hk_open_1, "new_stage_opening_1");
        reg_all(5, RET_OPEN_2, hk_open_2, "new_stage_opening_2");
        reg_all(5, RET_OPEN_3, hk_open_3, "new_stage_opening_3");
    }
    reg_all(0, 0x8146, hk_save_begin, "new_stage_save_begin");
    reg_all(0, 0x81D2, hk_save_end, "new_stage_save_end");
    reg_all(0, 0x8202, hk_load_begin, "new_stage_load_begin");
    reg_all(0, 0x827A, hk_load_end, "new_stage_load_end");
    hook_register(HOOK_KEY(5, 0x83A8, 1, 0), hk_towns_load, "new_stage_towns_load");
    hook_register(HOOK_KEY(5, 0x83EF, 1, 0), hk_towns_save, "new_stage_towns_save");
    for (int k = 1; k < STAGEEXT_MAX; k++) {    // the places of the other stages: objects 34..37 (place34), selected through their own frames
        const StageExt *x = &g_stageext[k];
        if (!x->defined) continue;
        Place34 *p = &g_place[k - 1];
        p->enabled = 1;
        p->x = (uint8_t)x->x;
        p->y = (uint8_t)x->y;
        memcpy(p->label, x->labelbin, (size_t)x->labelbin_len);
        p->label_len = x->labelbin_len;
        p->state_addr = STATE_ADDR(k);
        p->select_addr = 0;
    }
}

// ROM pages that hold a shadowed table get a NULL read pointer so that their data reads reach mmio_read -> stageov_try.
// Fetches keep using g_fptr.
static void null_page(uint32_t bank, uint32_t page) {
    g_rptr[(bank << 4) | page] = NULL;
    g_rptr[((bank | 0x80) << 4) | page] = NULL;
}

static void mem_init_stage(const StageExt *x) {
    if (x->has_dlg_ptr) null_page(0x00, 0xF);                                   // 00:FEB3 dialogue block pointers
    if (x->has_music) null_page(0x05, 0xA);                                     // 05:AB26 scene_music
    if (x->town_scripts || x->list2_scripts || (x->has_events && (x->ev.has_start || x->ev.has_script2)))
        null_page(0x07, 0x8);                                                   // 07:84AE, 07:8782, 07:87BE, 07:87FA
    if (x->has_tiles) null_page(0x00, 0xC);                                     // 00:CFF9 graphics record index
    if (x->has_encounters) null_page(0x05, 0xE);                                // 05:E69F encounters
    if (x->shops_set) null_page(0x07, 0xC);                                     // 07:CACA shops
}

void stageov_mem_init(void) {
    if (!g_stageov_on) return;
    null_page(0x00, 0xD);               // 00:D2B7 map record
    null_page(0x05, 0xD);               // 05:D353 roster pointer
    null_page(0x11, 0xE);               // 11:EB7A, 11:E9DB name and title pointers
    for (int i = 0; i < STAGEEXT_MAX; i++)
        if (g_stageext[i].defined) mem_init_stage(&g_stageext[i]);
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
        if (played()) {
            uint32_t to;
            if (stageext_redirect(sx(), bank, lo, &to) && g_fptr[to >> 12]) v = g_fptr[to >> 12][to & 0xfff];
            else stageext_shadow(sx(), bank, lo, &v);
        }
    }
    g_mdr = v;
    *out = v;
    return 1;
}
