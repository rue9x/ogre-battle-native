// Attack names past the original block (OGRE-93). The name box on the battle screen (03:9256..92F0) scans the code list
// at 01:E3BD for the attack code in $7E:F93A; at the match, position n in X, the block at 03:9287 does
//     TXY / LDX #$BF4A / LDA #$11 / JSR $E0E5 (skip Y strings from 11:BF4A, returns X = the string) / LDA #$11 / PHA / PHX
// and then goes on at 03:9294 (03:E55B draws the string at bank:X, popped later). When a mod's names do not fit the
// original block (res/attackname.h) they are in the added area of the image, so this hook skips the strings there and
// does the same pushes with the added area's bank. Only registered then: without it the original code runs unchanged.
#include <stdio.h>
#include "cpu.h"
#include "res/attackname.h"
#include "hooks.h"
#include "snes.h"

static uint32_t g_base;                 // 24-bit address of the first name

// A read that costs no cycles (the hook must not change the timing).
static uint8_t peek(uint32_t a) {
    uint8_t *p = g_rptr[(a & 0xffffff) >> 12];
    return p ? p[a & 0xfff] : 0;
}

static int hook_name(void) {
    uint32_t a = g_base;
    for (uint32_t n = cpu.x; n; n--) {
        while (peek(a)) a++;
        a++;
    }
    cpu.y = 0;
    cpu.a = (cpu.a & 0xff00) | ((a >> 16) & 0xff);
    cpu.x = a & 0xffff;
    push8((uint8_t)(a >> 16));
    push16((uint16_t)(a & 0xffff));
    cpu.pc = 0x9294;
    return 1;
}

// New attack codes (OGRE-95, res/attackname.h). The attack code is in $7E:F93A. Three scans read it:
//  * the name scan 03:9273 (list 01:E3BD, FF end): a new code is not in the list, so the hook scans it and then the new codes;
//    a new code k is name number 54 + k, served by the hook above (its block holds the new names behind the 54 originals);
//  * the effect scan 03:93B3 (list 03:954B): the hook scans for the code effect_from instead, index in X, on to 03:93C5;
//  * the effect handler scan 03:AAAB (list 03:AACD): the same, on to 03:AAC2.
// Original codes take the original path unchanged (the hooks decline).
static uint8_t code_now(void) { return g_wram[0xF93A]; }

static int hook_name_scan(void) {
    uint32_t n = cpu.x & 0xffff;
    for (;; n++) {
        uint8_t c = peek(0x01E3BD + n);
        if (c == 0xFF) break;
        if (c == code_now()) { cpu.x = n; cpu.pc = 0x9287; return 1; }
    }
    int k = attackext_find(code_now());
    if (k < 0) return 0;
    cpu.x = 54 + (uint32_t)k;
    cpu.pc = 0x9287;
    return 1;
}

static int scan_from(uint32_t list, int *x) {
    int k = attackext_find(code_now());
    if (k < 0) return -1;                       // an original code: decline
    uint8_t want = g_attackext.from[k];
    for (int i = 0; i < 256; i++) {
        uint8_t c = peek(list + (uint32_t)i);
        if (c == 0xFF) { *x = i; return 0; }
        if (c == want) { *x = i; return 1; }
    }
    *x = 0xFF;
    return 0;
}

static int hook_effect_scan(void) {
    int x, f = scan_from(0x03954B, &x);
    if (f < 0) return 0;
    cpu.a = (cpu.a & 0xff00) | (uint8_t)x;
    cpu.x = (uint32_t)x;
    cpu.pc = f ? 0x93C5 : 0x93B0;
    return 1;
}

static int hook_handler_scan(void) {
    int x, f = scan_from(0x03AACD, &x);
    if (f < 0) return 0;
    cpu.x = (uint32_t)x;
    cpu.pc = f ? 0xAAC2 : 0xAAB4;
    return 1;
}

// Own effect palette (OGRE-108, res/attackname.h). 04:D5C4 turns the palette number n into X = 04:DFAD + 32 * n. Then either
// 04:D5AF (the anim_arg path: it sets the source bank $49 = 4 and copies 32 bytes) or 03:B2E2 (the effect handlers: copies the
// 16 colours from 04:X to 7F:76A0) takes the row. For a new code with a palette, when n is the palette number of the effect
// row of effect_from (anim_arg, 01:E0E5), both read the added row instead; the original code keeps the original row.
static uint32_t own_palette(void) {
    int k = attackext_find(code_now());
    if (k < 0 || !g_attackext.has_pal[k]) return 0;
    int x;
    if (scan_from(0x03954B, &x) != 1) return 0;
    uint32_t d = (cpu.x & 0xffff) - 0xDFAD;
    if ((cpu.x & 0xffff) < 0xDFAD || d % 32 || d / 32 != peek(0x01E0E5 + (uint32_t)x)) return 0;
    return attackext_palette_address(k);
}

static int hook_pal_copy(void) {
    uint32_t a = own_palette();
    if (!a) return 0;
    cpu.a = (cpu.a & 0xff00) | (a >> 16);
    g_wram[0x49] = (uint8_t)(a >> 16);
    cpu.x = a & 0xffff;
    cpu.pc = 0xD5B3;
    return 1;
}

static int hook_pal_handler(void) {
    uint32_t a = own_palette();
    if (!a) return 0;
    uint16_t w = 0;
    for (uint32_t i = 0; i < 32; i += 2) {
        w = (uint16_t)(peek(a + i) | (peek(a + i + 1) << 8));
        g_wram[0x10000 + 0x76A0 + i] = (uint8_t)w;
        g_wram[0x10000 + 0x76A0 + i + 1] = (uint8_t)(w >> 8);
    }
    cpu.a = w;
    cpu.x = (cpu.x + 32) & 0xffff;
    cpu.y = 0x20;
    cpu.fm = 0;
    cpu.fz = 1;
    cpu.fc = 1;
    cpu.fn = 0;
    cpu.pc = 0xB2FA;
    return 1;
}

void atkov_install(void) {
    g_base = attackname_address();
    if (!g_base) return;
    hook_register(HOOK_KEY(3, 0x9287, 1, 0), hook_name, "attack_name");
    if (!g_attackext.n) return;
    hook_register(HOOK_KEY(3, 0x9273, 1, 0), hook_name_scan, "attack_name_scan");
    hook_register(HOOK_KEY(3, 0x93B3, 1, 0), hook_effect_scan, "attack_effect_scan");
    hook_register(HOOK_KEY(3, 0xAAAB, 1, 0), hook_handler_scan, "attack_handler_scan");
    for (int i = 0; i < g_attackext.n; i++)
        if (g_attackext.has_pal[i]) {
            hook_register(HOOK_KEY(4, 0xD5AF, 1, 0), hook_pal_copy, "attack_palette");
            hook_register(HOOK_KEY(3, 0xB2E2, 1, 0), hook_pal_handler, "attack_palette_handler");
            break;
        }
}
