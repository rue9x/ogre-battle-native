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

void atkov_install(void) {
    g_base = attackname_address();
    if (!g_base) return;
    hook_register(HOOK_KEY(3, 0x9287, 1, 0), hook_name, "attack_name");
}
