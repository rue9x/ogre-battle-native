// World-map place object 34 (OGRE-105, docs/CAMPAIGN.md "Object 34"): a 35th object on the scroll, shown, scrolled,
// selected and marked by native hooks, so that a later change can give it to a second new stage.
//
// The scroll has objects 3..33 in the original: the fixed-bound loops 04:838F (set up), 04:B50D (the cursor selects) and
// 04:B55A (scroll) stop at 33, and the marker loop 04:B620 handles the stage states 0..28. Slot 34 of the object arrays
// ($0320.. one byte per object, $0440/$04A0 one word per object) is unused on the map. Each hook below does for object 34
// what the original loop does for the others, right after the loop ends; the draw loop 01:8129 already walks all 48 slots in
// the order list $0770, so object 34 is drawn without a hook. Nothing is written into the program image and, with no place
// enabled, no hook is registered and the world map is the original.
//
//   04:83B8  after the set-up loop: type $42, position, frame 0 for object 34
//   04:B557  after the selection loop: the cursor within 6 pixels of object 34 sets the label frame $0412 to PLACE34_FRAME
//   04:B58C  after the scroll loop: screen position and visibility of object 34 (and the marker, when its state changed)
//   04:B67D  after the marker loop: the marker of object 34 from its state (0 hidden, 1 selectable, 2 cleared)
//   04:AC14  A pressed on a label frame: PLACE34_FRAME selects object 34 (the original goes on with the stage number)
//   01:81BD  an object is drawn: the label frame PLACE34_FRAME reads the place's own list in the window at 01:6000
#include <string.h>
#include "cpu.h"
#include "hooks.h"
#include "snes.h"

Place34 g_place34;

#define OBJ 34
#define OBJ_TYPE 0x0320u                // byte per object; 0 = not drawn, $42 = map object
#define OBJ_ANIM 0x0350u                // byte per object; $80 = cleared marker
#define OBJ_XHI 0x03B0u                 // bit 0: bit 8 of the object's x
#define OBJ_FRAME 0x0410u               // byte per object; 0 = not drawn
#define OBJ_X 0x0440u                   // word per object: x, then the x on the screen
#define OBJ_Y 0x04A0u                   // word per object: y, then the y on the screen
#define OBJ_BOX 0x0650u
#define OBJ_PHASE 0x0680u
#define OBJ_SPEED 0x06B0u
#define LABEL_FRAME_REG 0x0412u         // the label of the location under the cursor (object 2's frame)
#define MARKER_FRAME 6                  // frame of a selectable marker
#define STATE_ARRAY (0x10000u + 0x7000u)  // 7F:7000 + stage; stage 31 is object 34
#define BYTE_ARRAYS 12
static const uint16_t byte_arrays[BYTE_ARRAYS] = {0x320, 0x350, 0x380, 0x3B0, 0x3E0, 0x410, 0x5C0, 0x5F0, 0x620, 0x650, 0x680, 0x6B0};

static HookFn prev_start_m1x0, prev_start_m1x1;
static int marker_state = -1;           // the state the marker was last built for

static uint8_t *w(uint32_t a) { return g_wram + a; }

static int hk_setup(void) {
    if (!g_place34.enabled) return 0;
    for (int i = 0; i < BYTE_ARRAYS; i++) *w(byte_arrays[i] + OBJ) = 0;
    *w(OBJ_TYPE + OBJ) = 0x42;
    *w(OBJ_X + 2 * OBJ) = g_place34.x;
    *w(OBJ_X + 2 * OBJ + 1) = 0x20;
    *w(OBJ_Y + 2 * OBJ) = 0;
    *w(OBJ_Y + 2 * OBJ + 1) = g_place34.y;
    marker_state = -1;
    return 0;
}

static uint8_t distance(uint8_t a, uint8_t b) {
    uint8_t d = (uint8_t)(a - b);
    return d & 0x80 ? (uint8_t)(~d + 1) : d;
}

static int hk_select(void) {
    if (!g_place34.enabled || !*w(OBJ_TYPE + OBJ) || !*w(OBJ_FRAME + OBJ)) return 0;
    *w((cpu.d + 0x00) & 0xffff) = *w(OBJ_BOX + OBJ) ? 9 : 6;
    if (distance(*w(0x0441) - 2, *w(OBJ_X + 2 * OBJ + 1)) < 6 && distance(*w(0x04A1) - 4, *w(OBJ_Y + 2 * OBJ + 1)) < 6)
        *w(LABEL_FRAME_REG) = PLACE34_FRAME;
    return 0;
}

// What 04:B67D's loop does for one object in state st (04:B622..B67A).
static void build_marker(int st) {
    *w(OBJ_FRAME + OBJ) = 0;
    if (st == 0) {
        *w(OBJ_ANIM + OBJ) = 0;
    } else if (st == 1 && !*w(OBJ_BOX + OBJ)) {
        *w(OBJ_FRAME + OBJ) = MARKER_FRAME;
        *w(OBJ_ANIM + OBJ) = 0;
    } else {
        if (*w(OBJ_BOX + OBJ)) *w(OBJ_BOX + OBJ) = st == 1 ? 2 : 1;
        *w(OBJ_SPEED + OBJ) = 2;
        *w(OBJ_PHASE + OBJ) = (OBJ - 3) & 7;
        *w(OBJ_ANIM + OBJ) = 0x80;
    }
}

static int current_state(void) {
    uint8_t s = *w(g_place34.state_addr);
    return s > 2 ? 2 : s;
}

static void refresh_marker(int force) {
    int st = current_state();
    *w(STATE_ARRAY + 31) = (uint8_t)st;
    if (!force && st == marker_state) return;
    marker_state = st;
    build_marker(st);
}

static int hk_scroll(void) {
    if (!g_place34.enabled) return 0;
    *w((cpu.d + 0x00) & 0xffff) = *w(OBJ_XHI + OBJ);
    uint16_t x = (uint16_t)((*w(OBJ_XHI + OBJ) & 1) << 8 | *w(OBJ_X + 2 * OBJ));
    x = (uint16_t)(x - (*w((cpu.d + 0x80) & 0xffff) | *w((cpu.d + 0x81) & 0xffff) << 8));
    *w(OBJ_X + 2 * OBJ + 1) = (uint8_t)x;
    *w(OBJ_TYPE + OBJ) = (uint8_t)x >= 0x28 && (uint8_t)x < 0xD8 ? 0x42 : 0;
    refresh_marker(0);
    return 0;
}

static int hk_marker(void) {
    if (!g_place34.enabled) return 0;
    refresh_marker(1);
    return 0;
}

// 04:AC14 (A = label frame): the place is selected. The hook of the new stages (stageov.c) is registered for the same key first and wins; this one only counts the selection
// for the test option.
static int hk_start(void) {
    if (g_place34.enabled && (uint8_t)cpu.a == PLACE34_FRAME) {
        if (g_place34.select_addr) ++*w(g_place34.select_addr);
        cpu.pc = pull16() + 1;          // RTS, as 04:AC13 does for "no label"
        return 1;
    }
    HookFn prev = cpu.fm && !cpu.fx ? prev_start_m1x0 : prev_start_m1x1;
    return prev ? prev() : 0;
}

// 01:81BD (m1 x1, A = the object's frame): the object is drawn. For the place's label frame do what 01:81BD..81CA do (X = 2 * type,
// $06 = 2 * frame, the list pointer is read through the frame table of the type), but with the place's own list in the window,
// and go on at the list's first byte (01:81CC, m1 x0).
static int hk_label(void) {
    if (!g_place34.enabled || (uint8_t)cpu.a != PLACE34_FRAME) return 0;
    uint8_t type2 = *w((cpu.d + 3) & 0xffff);
    wr16_0(cpu.d + 6, 2u * PLACE34_FRAME);
    cpu.y = rd16(0x0185A6u + type2);
    cpu.a = cpu.x = PLACE34_LABEL_BASE;
    cpu.fm = 1;
    cpu.fx = 0;
    cpu.pc = 0x81CC;
    return 1;
}

void place34_install(void) {
    if (!g_place34.enabled) return;
    hook_register(HOOK_KEY(4, 0x83B8, 1, 0), hk_setup, "place34_setup");
    hook_register(HOOK_KEY(4, 0xB557, 1, 1), hk_select, "place34_select");
    hook_register(HOOK_KEY(4, 0xB58C, 1, 1), hk_scroll, "place34_scroll");
    hook_register(HOOK_KEY(4, 0xB67D, 1, 1), hk_marker, "place34_marker");
    prev_start_m1x0 = hook_find(HOOK_KEY(4, 0xAC14, 1, 0));
    prev_start_m1x1 = hook_find(HOOK_KEY(4, 0xAC14, 1, 1));
    hook_register(HOOK_KEY(4, 0xAC14, 1, 0), hk_start, "place34_start");
    hook_register(HOOK_KEY(4, 0xAC14, 1, 1), hk_start, "place34_start");
    hook_register(HOOK_KEY(1, 0x81BD, 1, 1), hk_label, "place34_label");
}

int place34_try(uint32_t a, uint8_t *out) {
    uint32_t lo = a & 0xffff;
    if ((a >> 16 & 0x7f) != 1 || lo < PLACE34_LABEL_BASE || lo >= PLACE34_LABEL_BASE + g_place34.label_len) return 0;
    *out = g_place34.label[lo - PLACE34_LABEL_BASE];
    return 1;
}
