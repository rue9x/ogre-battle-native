// New classes 126..254 (OGRE-52, docs/TABLES.md "Adding classes"): native hooks that make a mod's class rows behave
// like the named templates 102..125. A new class has its own name, base stats and palette, and reads everything
// else through its base class (the effective class in $085A,X, always < 102).
//
// The class tables cannot grow and the recompiled code has their addresses baked in, so nothing is patched in the
// ROM image. Each hook sits on a block entry (the same key exists in the recompiled build and in --interp), checks
// whether the unit's raw class ($07BA,X) is a new class and otherwise returns 0 so that the original block runs:
// with no new classes no hook is registered and the game is byte for byte the original.
//
//   03:ECA9   unit creation, remap: effective class = base_class                (original: table 03:EAD4)
//   03:ECDB   unit creation, slots < 100: runs the effective class's tables, then the same as 03:ED60
//   03:ED60   unit creation, base stats (id >= 82 path): from the mod row        (original: tables by raw id)
//   03:EE41   unit creation, name kind (11:BECC + id): from the mod row           (original: byte table, 125 rows)
//   03:EE8C   unit creation, name pointer (11:8000 + 2 * row): into the name text (original: pointer table, 1694 rows)
//   02:897C   recruit list row (09:ABC2 + 2 * row): the base class's row
//   03:85A7   battle unit palette (01:E523 + 2 * (class - 1)): the mod's palette word, when it has one
//
// The name text is served at 11:6000..11:7FFF (see snes.c mmio_read), which is unmapped on the cartridge.
#include <stdio.h>
#include "cpu.h"
#include "res/classext.h"
#include "hooks.h"

int g_classov_on;

static inline const ClassExt *cx(void) { return &g_classext; }

// 03:ECA9 (m1 x1): A = raw class id. For a new class the effective class is its base class; continue at the
// STA $085A,X (03:ECB4).
static int hook_remap(void) {
    int i = classext_index(cx(), cpu.a & 0xff);
    if (i < 0) return 0;
    SETA8(cx()->base_class[i]);
    NZ8(cx()->base_class[i]);
    cpu.fc = 1;
    cpu.pc = 0xECB4;
    return 1;
}

// 03:ED60 (m1 x1): X = unit slot. The base stats of ids >= 82: write them from the mod row and go on to the name
// (03:EE2F, M=0 X=0, X = 2 * slot) as the original does at its end.
static int hook_stats(void) {
    uint32_t slot = cpu.x & 0xff;
    int i = classext_index(cx(), g_wram[0x7BA + slot]);
    if (i < 0) return 0;
    const ClassExt *x = cx();
    g_wram[0xF24C + slot] = x->stat[0][i];   // str
    g_wram[0xF2EC + slot] = x->stat[1][i];   // agi
    g_wram[0xF38C + slot] = x->stat[2][i];   // int
    if (slot < 100) {                        // slots >= 100 skip cha, ali and luk (03:ED7E)
        g_wram[0xF42C + slot] = x->stat[3][i];   // cha
        g_wram[0x0C1A + slot] = x->stat[4][i];   // ali
        g_wram[0xF490 + slot] = x->stat[5][i];   // luk
    }
    uint16_t hp = x->hp[i];
    for (int k = 0; k < 2; k++) {
        g_wram[0x099A + 2 * slot + k] = (uint8_t)(hp >> (8 * k));
        g_wram[0x0ADA + 2 * slot + k] = (uint8_t)(hp >> (8 * k));
    }
    cpu.fm = 0; cpu.fx = 0;
    cpu.a = hp;
    cpu.x = (uint16_t)(2 * slot);
    cpu.y = (uint16_t)(2 * (g_wram[0x7BA + slot]));
    NZ16(hp);
    cpu.fc = 0;
    cpu.pc = 0xEE2F;
    return 1;
}

// 03:ECDB (m1 x1): units in slots < 100 run the straight-line code of the effective class's tables (cha, ali, luk,
// resistances, 03:ECDB..ED5E) and fall through into 03:ED60 without a block entry. For a new class run that code and
// then the stats hook.
static int hook_stats_early(void) {
    if (classext_index(cx(), g_wram[0x7BA + (cpu.x & 0xff)]) < 0) return 0;
    for (int k = 0; k < 200 && cpu.pc != 0xED60; k++) interp_one();
    return hook_stats();
}

// 03:EE41 (m0 x0): after the random-number call of the name routine. The stack holds the four saved direct page
// words and, under them, 2 * slot. For a new class run the restores up to 03:EE55 and choose the path from its
// name_kind: 0..2 random pool (03:EE82), 4 the class's own name (03:EE6C: row = id - $52 + $672, which 03:EE8C turns
// into the pointer).
static int hook_name_kind(void) {
    uint32_t s = cpu.s;
    uint32_t slot = (g_wram[(s + 9) & 0x1fff] | (g_wram[(s + 10) & 0x1fff] << 8)) >> 1;
    if (slot >= 200) return 0;
    int i = classext_index(cx(), g_wram[0x7BA + slot]);
    if (i < 0) return 0;
    for (int k = 0; k < 14; k++) interp_one();  // STA $17, 4 x (PLX, STX), LDA 1,S, LSR, TAX, SEP #$20, TDC
    cpu.a = cx()->name_kind[i];
    NZ8(cpu.a);
    cpu.pc = cx()->name_kind[i] < 3 ? 0xEE82 : 0xEE6C;
    return 1;
}

// 03:EE8C (m0 x0): A = name row. Rows 1694.. are the new classes (row = 1568 + id): the pointer comes from the mod's
// name text instead of the pointer table at 11:8000, then the original goes on at 03:EE94 (PLX).
static int hook_name_ptr(void) {
    uint32_t row = cpu.a;
    if (row < 1568 + CLASSEXT_FIRST || row > 1568 + CLASSEXT_LAST) return 0;
    int i = classext_index(cx(), row - 1568);
    if (i < 0) return 0;
    cpu.x = (uint16_t)(2 * row);                 // PLX, PHX, ASL, TAX
    cpu.fc = 0;
    cpu.a = cx()->ptr[i];                        // LDA long 11:8000,X
    NZ16(cpu.a);
    cpu.pc = 0xEE94;
    return 1;
}

// 02:897C (m1 x0): the recruit list row of the unit in slot X. The original picks it from the raw id; for a new class
// it is the row of the base class. The STA $03A6 of this block is done here.
static int hook_recruit(void) {
    int i = classext_index(cx(), g_wram[(0x7BA + cpu.x) & 0x1ffff]);
    if (i < 0) return 0;
    g_wram[0x03A6] = (uint8_t)cpu.a;
    SETA8(cx()->base_class[i]);
    NZ8(cx()->base_class[i]);
    cpu.pc = 0x89AB;                             // DEC A, ASL, TAX, long read of 09:ABC2
    return 1;
}

// 03:85A7 (m1 x0): palette of a battle unit. Entered by JSR from 03:857C with A = the class and X = unit slot
// (other callers pass fixed classes). The original reads the descriptor word at 01:E523 + 2 * (A - 1); a new class
// with a palette gives its own and continues at 03:85B3 (TAX).
static int hook_palette(void) {
    if ((g_wram[(cpu.s + 1) & 0x1fff] | (g_wram[(cpu.s + 2) & 0x1fff] << 8)) != 0x857E) return 0;
    int i = classext_index(cx(), g_wram[(0x7BA + cpu.x) & 0x1ffff]);
    if (i < 0 || !cx()->has_palette[i]) return 0;
    cpu.fm = 0;
    cpu.a = cx()->palette[i];
    cpu.x = (uint16_t)(2 * ((cpu.a & 0xff) - 1));   // the original index; TAX overwrites it
    NZ16(cpu.a);
    cpu.pc = 0x85B3;
    return 1;
}

void classov_install(void) {
    g_classov_on = 0;
    if (!g_classext.n) return;
    g_classov_on = 1;
    hook_register(HOOK_KEY(3, 0xECA9, 1, 1), hook_remap, "class_remap");
    hook_register(HOOK_KEY(3, 0xED60, 1, 1), hook_stats, "class_stats");
    hook_register(HOOK_KEY(3, 0xECDB, 1, 1), hook_stats_early, "class_stats_early");
    hook_register(HOOK_KEY(3, 0xEE41, 0, 0), hook_name_kind, "class_name_kind");
    hook_register(HOOK_KEY(3, 0xEE8C, 0, 0), hook_name_ptr, "class_name_ptr");
    hook_register(HOOK_KEY(2, 0x897C, 1, 0), hook_recruit, "class_recruit");
    hook_register(HOOK_KEY(3, 0x85A7, 1, 0), hook_palette, "class_palette");
}

// Name text at bank 11 (and its 91 mirror), 6000..7FFF; used by mmio_read.
int classov_text_try(uint32_t a, uint8_t *out) {
    uint32_t lo = a & 0xffff;
    if ((a >> 16 & 0x7f) != 0x11 || lo < CLASSEXT_TEXT_BASE || lo >= CLASSEXT_TEXT_BASE + CLASSEXT_TEXT_SIZE) return 0;
    if (!classext_text(cx(), lo, out)) return 0;
    g_mdr = *out;
    return 1;
}
