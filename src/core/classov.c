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
// Phase 2 (OGRE-56):
//   name pointer readers (11:BA2F + 2 * (id - 1), 8-bit index): class lists, the Change Class screens, the status label
//   02:9988 / 02:DDB6 / 09:9619   Change Class list builders: requirement rows of a new class (09:AED4..)
//   02:9982 / 02:DDAF / 09:9610   end of those lists: the new classes that list the unit's class in change_from
//   02:9A0C / 02:DE46             the FF93 table check of the chosen class (by id - 1)
//   02:9A5C / 02:DE6F             Change Class commit: $085A = base_class, $07BA = the new id
//   04:BAC9 .. BB2E              level-up: own growth per level
//   04:BB80 / 04:BB88            resistances copied per slot (and at creation, in 03:ECDB): own values
//
// Phase 4 (OGRE-64): own attacks, attack counts and sprites
//   03:8AD1 / 03:8AD4   battle: the attack code of a unit (attack_front / attack_back, `LDA ($0A),Y` at 03:8AE9)
//   03:EF5C             unit placed: the attack count byte (`LDA $F50C,X` at 03:EF66)
//   03:8948             battle: sprite sheet of the unit (`LDA 01:E357,X` at 03:8957)
//   03:DF3D / 03:DFCC / 03:DFDC   battle: sprite sheet of the unit (`LDA 01:E357,X` at 03:DFE1)
//   02:9594 02:C275 02:F9C7 05:CF5D 03:E391   map sprite (`LDA 01:E068,X` / `01:E067,X`) in lists, on the map and in battle
// Phase 5 (OGRE-69): new battle sheets
//   03:8968 / 03:DFF2   sheet number 50..65: the block pointer of the added block instead of 00:FB50 + 3 * sheet
//   map sprites 52..61 need no hook: the sheet in bank 0A has free rows (res/sprites.h)
//
// Phase 6 (OGRE-81): own leader flag and compatibility (table reads by the effective class, slot in X before the read)
//   leader 02:9575 02:A268 02:A47D 02:A56F 02:BFBB 02:E2C6 09:9495 09:94E3 09:96E6 (and the chosen-class check, 02:9A0C / 02:DE46)
//   compat 00:80FE 00:8101 03:8DCA 03:8DD9 03:8DF9 03:DA16 03:DA49 03:DA4B 05:875D 06:8612
//
// The name text is served at 11:6000..11:7FFF (see snes.c mmio_read), which is unmapped on the cartridge.
#include <stdio.h>
#include <string.h>
#include "cpu.h"
#include "res/classext.h"
#include "res/sprites.h"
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

// Resistances of a unit slot (7E:F621 + 100 * kind + slot) from the mod row where it has its own, else the base
// class's (03:F6A0.. + effective class). Kinds: physical, fire, cold, lightning, black, white.
static const uint16_t res_base[6] = { 0xF6A0, 0xF705, 0xF76A, 0xF7CF, 0xF834, 0xF899 };
static void own_cost(uint32_t slot);
static int apply_resist(uint32_t slot) {
    int i = classext_index(cx(), g_wram[0x7BA + slot]);
    if (i < 0) return 0;
    int any = 0;
    for (int g = 0; g < 6; g++) any |= cx()->has_res[g][i];
    if (!any) return 0;
    for (int g = 0; g < 6; g++) {
        uint8_t v = cx()->has_res[g][i] ? cx()->res[g][i] : rd8(0x030000u + res_base[g] + g_wram[0x85A + slot]);
        g_wram[0xF621 + 100 * g + slot] = v;
    }
    return 1;
}

// 03:ECDB (m1 x1): units in slots < 100 run the straight-line code of the effective class's tables (cha, ali, luk,
// resistances, 03:ECDB..ED5E) and fall through into 03:ED60 without a block entry. For a new class run that code and
// then the stats hook.
static int hook_stats_early(void) {
    if (classext_index(cx(), g_wram[0x7BA + (cpu.x & 0xff)]) < 0) return 0;
    for (int k = 0; k < 200 && cpu.pc != 0xED60; k++) interp_one();
    apply_resist(cpu.x & 0xff);
    own_cost(cpu.x & 0xff);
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

// ---------------------------------------------------------------- phase 2 (OGRE-56)
// Hooks that need part of a block run first use interp_one(), which is the same code in the recompiled build and in
// --interp, so both give the same state.

// Run the block's instructions until pc is reached. 1 when the block ended before that.
static int run_to(uint16_t pc) {
    for (int k = 0; k < 400; k++) {
        if (cpu.pc == pc) return 0;
        if (interp_one()) return 1;
    }
    return 1;
}
static void finish_block(void) {
    for (int k = 0; k < 4000; k++) if (interp_one()) return;
}

// A name pointer reader "DEC / ASL / TAX / REP #$20 / LDA long 11:BA2F,X": A = class id at the DEC. For a new class
// load the pointer into its name text instead, leave X and the carry as the 8-bit (or 16-bit) ASL would, continue after
// the LDA.
static int name_site(uint16_t dec_pc, uint16_t after_pc, int asl16) {
    if (run_to(dec_pc)) return 1;
    int i = classext_index(cx(), cpu.a & 0xff);
    if (i < 0) { finish_block(); return 1; }
    uint32_t v = (cpu.a & 0xff) - 1;
    cpu.fc = asl16 ? 0 : (v >> 7) & 1;
    cpu.x = (uint16_t)((asl16 ? 0 : (cpu.a & 0xff00)) | ((v * 2) & 0xff));
    cpu.fm = 0;
    cpu.a = cx()->ptr[i];
    NZ16(cpu.a);
    cpu.pc = after_pc;
    return 1;
}
static int hk_name_872B(void) { return name_site(0x872C, 0x8735, 0); }
static int hk_name_87E7(void) { return name_site(0x87E8, 0x87F1, 0); }
static int hk_name_89DB(void) { return name_site(0x89DC, 0x89E5, 0); }
static int hk_name_99DB(void) { return name_site(0x99E5, 0x99EE, 0); }
static int hk_name_DE01(void) { return name_site(0xDE0B, 0xDE14, 0); }
static int hk_name_9D68(void) { return name_site(0x9D6C, 0x9D75, 1); }
static int hk_name_A803(void) { return name_site(0xA80A, 0xA814, 0); }

// The class label of a unit (status screen and unit list): the name of its raw class when that is a new class. The
// original reads the effective class $085A,X; the slot is X at the LDA.
static uint8_t icon_slot[2];     // the slot the label routine ran for, read by the leader icon read that follows it
static int label_site(uint16_t lda_pc, uint16_t ptr_pc, int which) {
    if (run_to(lda_pc)) return 1;
    uint32_t slot = cpu.x & 0xff;
    icon_slot[which] = (uint8_t)slot;
    if (run_to(ptr_pc)) return 1;
    int i = classext_index(cx(), g_wram[0x7BA + slot]);
    if (i < 0) { finish_block(); return 1; }
    cpu.fm = 0;
    cpu.a = cx()->ptr[i];
    NZ16(cpu.a);
    cpu.pc = ptr_pc + 4;
    return 1;
}
static int hk_label_B93E(void) { return label_site(0xB954, 0xB95E, 0); }
static int hk_label_D198(void) { return label_site(0xD1AF, 0xD1B7, 1); }

// OGRE-83: the leader icon of the status screen (02:B98E) and the unit list (02:D200) reads `LDA $FF93,X` with X = the
// effective class - 1 after a JSR that follows the label code above (its slot is icon_slot). A new class with its own
// leader flag replaces the value.
static int icon_site(uint16_t read_pc, int which) {
    if (run_to(read_pc)) return 1;
    int i = classext_index(cx(), g_wram[0x7BA + icon_slot[which]]);
    if (i >= 0 && cx()->has_own[CLASSEXT_OWN_LEADER][i]) {
        if (interp_one()) return 1;
        SETA8(cx()->own[CLASSEXT_OWN_LEADER][i]);
        NZ8(cpu.a);
    }
    finish_block();
    return 1;
}
static int hk_icon_B972(void) { return icon_site(0xB98E, 0); }
static int hk_icon_D1E3(void) { return icon_site(0xD200, 1); }

static inline uint8_t dp8(uint32_t n) { return g_wram[(cpu.d + n) & 0x1ffff]; }

// Change Class list builders: the candidate routine is entered with A = a class id from the list (PHX, STA $1A, then
// compares the unit's level $14, charisma $18, alignment $16 with the rows of 09:AED4..). A new class has its rows in
// the mod: add it to $0390,Y when the unit meets them and return (the routine's RTS is at rts_pc).
static int req_site(uint16_t rts_pc) {
    int i = classext_index(cx(), cpu.a & 0xff);
    if (i < 0) return 0;
    if (classext_req_ok(cx(), i, dp8(0x14), dp8(0x16), dp8(0x18))) {
        g_wram[(0x390 + cpu.y) & 0x1fff] = (uint8_t)cpu.a;
        cpu.y++;
    }
    cpu.pc = rts_pc;
    return 1;
}
static int hk_req_9988(void) { return req_site(0x99B4); }
static int hk_req_DDB6(void) { return req_site(0xDDE2); }
static int hk_req_9619(void) { return req_site(0x9645); }

// Adds the new classes that list the unit's class in change_from to the candidate list at $0390,Y (not yet listed, the
// game's list has 22 places, requirements met). The unit's raw class counts; its effective class (the base class of a
// new class) counts too unless the unit has its own targets.
static void add_sources(uint32_t slot, int own_targets) {
    uint32_t raw = g_wram[0x7BA + slot], eff = g_wram[0x85A + slot];
    for (int i = 0; i < cx()->n; i++) {
        const uint8_t *f = cx()->change_from[i];
        int hit = (f[raw >> 3] >> (raw & 7)) & 1;
        if (!own_targets && eff >= 1 && eff <= 101) hit |= (f[eff >> 3] >> (eff & 7)) & 1;
        if (!hit) continue;
        uint8_t id = (uint8_t)(CLASSEXT_FIRST + i);
        int have = 0;
        for (uint32_t k = 0; k < (cpu.y & 0xffff); k++) have |= g_wram[(0x390 + k) & 0x1fff] == id;
        if (have || (cpu.y & 0xffff) >= CLASSEXT_MAX_TARGETS) continue;
        if (!classext_req_ok(cx(), i, dp8(0x14), dp8(0x16), dp8(0x18))) continue;
        g_wram[(0x390 + cpu.y) & 0x1fff] = id;
        cpu.y++;
    }
}

// Ends of the candidate lists ($0390,Y = 0 comes next). The original block then runs with the longer list.
static int list_end(void) {
    uint32_t slot = g_wram[0x38A];
    uint32_t eff = g_wram[0x85A + slot];
    if (eff < 1 || eff > 101) return 0;
    add_sources(slot, 0);
    return 0;
}

// OGRE-83: the list of a unit of a new class that has its own change_to. Entered at the code that starts the list
// (02:9946, 02:DD73 after the JSR that came before, 09:95DF); the original builds it from the base class's list at
// 09:AD4C. Run to the stores of level / alignment / charisma at $14, $16, $18, then fill $0390,Y with the own targets
// that meet their requirements (a regular target reads the game's rows 09:AED4..), the new classes that list this one in
// change_from, the 0 terminator, and go to the end of the routine (end_pc).
static int regular_req_ok(uint32_t id) {
    uint32_t r = id - 1;
    return dp8(0x14) >= rd8(0x09AED4 + r) && dp8(0x18) >= rd8(0x09AFBB + r) && dp8(0x16) >= rd8(0x09AF21 + r) && dp8(0x16) <= rd8(0x09AF6E + r);
}
static int change_site(uint16_t dp_end_pc, uint16_t end_pc) {
    uint32_t slot = g_wram[0x38A];
    int i = classext_index(cx(), g_wram[0x7BA + slot]);
    if (i < 0 || !cx()->has_change_to[i]) return 0;
    if (run_to(dp_end_pc)) return 1;
    for (int k = 0; k < cx()->n_change_to[i]; k++) {
        uint32_t t = cx()->change_to[i][k];
        int ti = classext_index(cx(), t);
        int ok = ti >= 0 ? classext_req_ok(cx(), ti, dp8(0x14), dp8(0x16), dp8(0x18)) : regular_req_ok(t);
        if (!ok || (cpu.y & 0xffff) >= CLASSEXT_MAX_TARGETS) continue;
        g_wram[(0x390 + cpu.y) & 0x1fff] = (uint8_t)t;
        cpu.y++;
    }
    add_sources(slot, 1);
    g_wram[(0x390 + cpu.y) & 0x1fff] = 0;
    cpu.a &= 0xff00;
    NZ8(0);
    cpu.pc = end_pc;
    return 1;
}
static int hk_change_9946(void) { return change_site(0x9961, 0x9987); }
static int hk_change_DD73(void) { return change_site(0xDD8E, 0xDDE3); }
static int hk_change_95DF(void) { return change_site(0x95F4, 0x9615); }

// 02:9A0C / 02:DE46: `LDA $038B / DEC / TAX / LDA $FF93,X / BNE`: a byte per class id - 1 that blocks the change for
// some units. A new class has the one of its base class.
static int ff93_site(void) {
    int i = classext_index(cx(), g_wram[0x38B]);
    if (i < 0) return 0;
    uint32_t base = cx()->base_class[i];
    cpu.x = (uint16_t)(base - 1);
    cpu.a = cx()->has_own[CLASSEXT_OWN_LEADER][i] ? cx()->own[CLASSEXT_OWN_LEADER][i]
                                                  : rd8(((uint32_t)cpu.db << 16) + 0xFF93 + (base - 1));
    NZ8(cpu.a);
    cpu.pc = 0;     // set by the caller
    return 1;
}
static int hk_ff93_9A0C(void) { if (!ff93_site()) return 0; cpu.pc = 0x9A15; return 1; }
static int hk_ff93_DE46(void) { if (!ff93_site()) return 0; cpu.pc = 0xDE4F; return 1; }

// 02:9A5C / 02:DE6F: the commit `LDA $038A / TAX / LDA $038B / STA $085A,X`. The unit's effective class is
// base_class for a new class and the id itself for a regular one; $07BA (raw class) is set to the new id, and a unit
// leaving a new class gets the new regular class there too (the hooks above read $07BA).
static int commit_site(uint16_t next_pc) {
    uint32_t slot = g_wram[0x38A];
    uint32_t id = g_wram[0x38B];
    int i = classext_index(cx(), id);
    if (i < 0 && classext_index(cx(), g_wram[0x7BA + slot]) < 0) return 0;
    g_wram[0x85A + slot] = i < 0 ? (uint8_t)id : cx()->base_class[i];
    g_wram[0x7BA + slot] = (uint8_t)id;
    cpu.a = id;
    cpu.x = (uint16_t)slot;
    NZ8(id);
    cpu.pc = next_pc;
    return 1;
}
static int hk_commit_9A5C(void) { return commit_site(0x9A67); }
static int hk_commit_DE6F(void) { return commit_site(0xDE7A); }

// Level-up growth: JSR $BB47 (random 0..) then `CLC / ADC $F08A,Y` (hp) and the three stats; Y = the effective class.
// With the mod row's own value the hook adds that instead and continues after the ADC.
static int grow_site(int g, int hp, uint16_t after_pc) {
    uint32_t slot = cpu.x & 0xffff;
    if (hp) slot >>= 1;
    if (slot >= 100) return 0;
    int i = classext_index(cx(), g_wram[0x7BA + slot]);
    if (i < 0 || !cx()->has_grow[g][i]) return 0;
    cpu.fc = 0;
    adc8(cx()->grow[g][i]);
    cpu.pc = after_pc;
    return 1;
}
static int hk_grow_hp(void) { return grow_site(0, 1, 0xBACD); }
static int hk_grow_str(void) { return grow_site(1, 0, 0xBB0C); }
static int hk_grow_agi(void) { return grow_site(2, 0, 0xBB1F); }
static int hk_grow_int(void) { return grow_site(3, 0, 0xBB32); }

// 04:BB80 / 04:BB88: one pass of the loop that copies the six resistance columns of the effective class to every unit
// slot (X = slot). For a new class with own resistances write them and go on at the loop's INX (04:BBB6).
static int res_loop(int started) {
    uint32_t slot = cpu.x & 0xff;
    int i = classext_index(cx(), g_wram[0x7BA + slot]);
    if (i >= 0 && apply_resist(slot)) {
        cpu.y = g_wram[0x85A + slot];
        cpu.a = g_wram[0xF815 + slot];
        NZ8(cpu.a);
        cpu.pc = 0xBBB6;
        return 1;
    }
    if (started) finish_block();
    return started;
}
static int hk_res_BB88(void) { return res_loop(0); }
static int hk_res_BB80(void) {
    if (run_to(0xBB88)) return 1;
    return res_loop(1);
}

// ---------------------------------------------------------------- phase 3 (OGRE-61): movement, weight, cost
// Own movement type and weight: the map speed of a unit (05:CF72) loops over its members; per member 05:CF95 (A = unit
// slot) reads the weight `02:FD9A + effective class - 1` (X = 0x20 instead when bit 0 of $08FA,slot is set) and the
// slowest weight then movement `02:FD35` decide (05:CFAE equal weights, 05:CFB8 heavier). Y is the loop index + 1:
// the member is $0E81[Y - 1] at CFAE / CFB8.
static int hk_weight_CF95(void) {
    uint32_t slot = cpu.a & 0xff;
    int i = classext_index(cx(), g_wram[0x7BA + slot]);
    if (i < 0 || !cx()->has_own[1][i] || (g_wram[0x8FA + slot] & 1)) return 0;
    cpu.x = (uint16_t)(g_wram[0x85A + slot] - 1);
    SETA8(cx()->own[1][i]);
    NZ8(cx()->own[1][i]);
    cpu.fc = 0;             // LSR of an even status byte
    cpu.pc = 0xCFA3;        // BCC to CFA8
    return 1;
}
static int member_class(void) {
    uint32_t slot = g_wram[(0xE81 + (cpu.y & 0xffff) - 1) & 0x1ffff];
    if (cpu.x != (uint16_t)(g_wram[0x85A + slot] - 1)) return -1;    // X = 0x20 path: the original
    return classext_index(cx(), g_wram[0x7BA + slot]);
}
static int hk_move_CFAE(void) {
    int i = member_class();
    if (i < 0 || !cx()->has_own[0][i]) return 0;
    SETA8(cx()->own[0][i]);
    NZ8(cx()->own[0][i]);
    cpu.pc = 0xCFB2;        // CMP $03
    return 1;
}
static int hk_move_CFB8(void) {
    int i = member_class();
    if (i < 0 || !cx()->has_own[0][i]) return 0;
    g_wram[(cpu.d + 2) & 0x1ffff] = (uint8_t)cpu.a;      // STA $02
    SETA8(cx()->own[0][i]);
    NZ8(cx()->own[0][i]);
    cpu.pc = 0xCFBE;        // STA $03
    return 1;
}

// Cost: at creation `03:ED38` reads cost_per_level (low byte, `02:FEC7 + 2 * class`) and `03:ED4E` the cost
// (`02:FDFD + 2 * class`); the unit's value is cost + (level - 1) * cost_per_level in $F4F4 + 2 * slot (words). After the
// creation code of 03:ECDB the hook writes it again from the own values. A level-up (`04:BAE8`) adds cost_per_level.
static void own_cost(uint32_t slot) {
    int i = classext_index(cx(), g_wram[0x7BA + slot]);
    if (i < 0 || !(cx()->has_own[2][i] || cx()->has_own[3][i])) return;
    uint32_t base = g_wram[0x85A + slot];
    uint32_t cost = cx()->has_own[2][i] ? cx()->own[2][i] : rd8(0x02FDFD + 2 * base) | rd8(0x02FDFE + 2 * base) << 8;
    uint32_t cpl = cx()->has_own[3][i] ? cx()->own[3][i] : rd8(0x02FEC7 + 2 * base);
    uint32_t v = cost + (uint32_t)((g_wram[0xF148 + slot] - 1) & 0xff) * cpl;
    if (v > 0xFFFF) v = 0xFFFF;
    g_wram[0xF4F4 + 2 * slot] = (uint8_t)v;
    g_wram[0xF4F5 + 2 * slot] = (uint8_t)(v >> 8);
}
// 04:BADF (m0 x1): X = 2 * slot; the own cost_per_level replaces the read at 04:BAE8.
static int hk_cpl_BADF(void) {
    uint32_t slot = (cpu.x & 0xffff) >> 1;
    if (slot >= 100) return 0;
    int i = classext_index(cx(), g_wram[0x7BA + slot]);
    if (i < 0 || !cx()->has_own[3][i]) return 0;
    if (run_to(0xBAE8)) return 1;
    cpu.a = cx()->own[3][i];
    NZ16(cpu.a);
    cpu.pc = 0xBAEC;
    return 1;
}

// ---------------------------------------------------------------- phase 6 (OGRE-81): leader flag and compatibility
// The game reads both through the effective class: `LDA $085A,X / DEC / TAX / LDA table,X` with the unit slot in X before the
// first LDA. A site names the pc of that `LDA $085A,X` (slot_pc, X = slot there; 0 = unit 0 with `LDA $085A`) and the pc of
// the table read (read_pc). The hook runs the block to both, lets the read happen, and replaces A with the mod's own value
// when the unit's raw class ($07BA) is a new class that has one. An SBC (opcode F9) is done by hand with the own value.
typedef struct { uint16_t slot_pc, read_pc; } Site;

static int own_value_sites(const Site *s, int n, int field) {
    for (int k = 0; k < n; k++) {
        if (s[k].slot_pc && run_to(s[k].slot_pc)) return 1;
        uint32_t slot = s[k].slot_pc ? cpu.x & 0xffff : 0;
        if (run_to(s[k].read_pc)) return 1;
        int i = slot < 0x100 ? classext_index(cx(), g_wram[0x7BA + slot]) : -1;
        if (i < 0 || !cx()->has_own[field][i]) continue;        // the read runs with the rest of the block
        uint32_t v = cx()->own[field][i];
        if (rd8(((uint32_t)cpu.pb << 16) | cpu.pc) == 0xF9) {  // SBC abs,Y: $F63C is the only one
            cpu.pc += 3;
            sbc8((uint8_t)v);
        } else {
            if (interp_one()) return 1;
            SETA8(v);
            NZ8(v);
        }
    }
    finish_block();
    return 1;
}
#define SITES(name, field, ...) \
    static int name(void) { static const Site s[] = { __VA_ARGS__ }; return own_value_sites(s, (int)(sizeof s / sizeof *s), field); }
#define LEADER CLASSEXT_OWN_LEADER
#define COMPAT CLASSEXT_OWN_COMPAT
SITES(hk_ldr_9575, LEADER, { 0x9577, 0x957C })
SITES(hk_ldr_A268, LEADER, { 0xA27D, 0xA282 })
SITES(hk_ldr_A47D, LEADER, { 0xA47F, 0xA484 })
SITES(hk_ldr_A56F, LEADER, { 0xA588, 0xA58D })
SITES(hk_ldr_BFBB, LEADER, { 0xBFC1, 0xBFC6 })
SITES(hk_ldr_E2C6, LEADER, { 0xE2C8, 0xE2CD })
SITES(hk_ldr_9495, LEADER, { 0x9496, 0x949B })
SITES(hk_ldr_94E3, LEADER, { 0x94E3, 0x94E8 })
SITES(hk_ldr_96E6, LEADER, { 0x96E6, 0x96EB })
SITES(hk_cmp_80FE, COMPAT, { 0, 0x8107 })
SITES(hk_cmp_8101, COMPAT, { 0, 0x8107 })
SITES(hk_cmp_8DCA, COMPAT, { 0x8DCA, 0x8DCB })
SITES(hk_cmp_8DD9, COMPAT, { 0x8DD9, 0x8DDA })
SITES(hk_cmp_8DF9, COMPAT, { 0x8DF9, 0x8DFA })
SITES(hk_cmp_DA16, COMPAT, { 0xDA28, 0xDA31 })
SITES(hk_cmp_DA49, COMPAT, { 0xDA5E, 0xDA65 })
SITES(hk_cmp_875D, COMPAT, { 0x875D, 0x8762 })
SITES(hk_cmp_8612, COMPAT, { 0x8627, 0x862C }, { 0x863A, 0x8640 })

// ---------------------------------------------------------------- phase 4 (OGRE-64): attacks, counts, sprites
// Every hook below runs the block with interp_one() up to the read of the base class's table, lets it read, and then
// replaces the value in A with the mod's own one when the unit's raw class ($07BA) is a new class that has one. The rest
// of the block runs as it is, so the flags and registers are those of the original.

// New class index of the unit (id of $07BA) when it has the own column g, else -1.
static int own_of(uint32_t unit, int g) {
    int i = classext_index(cx(), g_wram[(0x7BA + unit) & 0x1ffff]);
    return i >= 0 && cx()->has_own[g][i] ? i : -1;
}
static void put_a8(uint32_t v) { SETA8(v); NZ8(v); }

// 03:8AD1 / 03:8AD4 (m1 x0): the attack code of the unit in battle slot $F936: `LDA ($0A),Y` with $0A the attack_front
// (03:F571 + class) or attack_back (03:F5D6 + class) column.
static int hk_attack(void) {
    if (run_to(0x8AE9)) return 1;
    uint32_t unit = g_wram[(0xE81 + g_wram[0xF936]) & 0x1ffff];
    int back = (dp8(0xA) | dp8(0xB) << 8) == 0xF5D6;
    int g = back ? CLASSEXT_OWN_ATK_BACK : CLASSEXT_OWN_ATK_FRONT;
    int i = own_of(unit, g);
    if (i < 0 || interp_one()) { finish_block(); return 1; }
    put_a8(cx()->own[g][i]);
    finish_block();
    return 1;
}

// 03:EF5C (m1 x0 / m1 x1): the count byte of a unit placed in position $F9AA (X = battle position): `LDA $F50C,X`
// (front count in the high nibble, back count in the low nibble); the own nibbles replace the base class's.
static int hk_count(void) {
    uint32_t unit = g_wram[(0xE81 + (cpu.x & 0xffff)) & 0x1ffff];
    int f = own_of(unit, CLASSEXT_OWN_FRONT_COUNT), b = own_of(unit, CLASSEXT_OWN_BACK_COUNT);
    if (f < 0 && b < 0) return 0;
    if (run_to(0xEF66) || interp_one()) { finish_block(); return 1; }
    uint32_t v = cpu.a & 0xff;
    if (f >= 0) v = (v & 0x0f) | (uint32_t)(cx()->own[CLASSEXT_OWN_FRONT_COUNT][f] << 4);
    if (b >= 0) v = (v & 0xf0) | cx()->own[CLASSEXT_OWN_BACK_COUNT][b];
    put_a8(v);
    finish_block();
    return 1;
}

// 03:82F4 / 03:82FE (m1 x0): battle start copies the placement byte `$0DCD,Y` (count in the high nibble, position in the low
// nibble) of the unit of battle slot Y into $F996 (03:8300). Units that were not placed by 03:EF5C (enemies, units of
// a mod that changes a class) get their own count here: the front count for a position below 5, else the back count.
static int hk_count_battle(void) {
    uint32_t y = cpu.y & 0xffff;
    uint32_t unit = g_wram[(0xE81 + y) & 0x1ffff];
    int f = own_of(unit, CLASSEXT_OWN_FRONT_COUNT), b = own_of(unit, CLASSEXT_OWN_BACK_COUNT);
    if (f < 0 && b < 0) return 0;
    if (run_to(0x8300) || interp_one()) { finish_block(); return 1; }
    uint32_t v = cpu.a & 0xff;
    if ((v & 0x0f) < 5) { if (f >= 0) v = (v & 0x0f) | (uint32_t)(cx()->own[CLASSEXT_OWN_FRONT_COUNT][f] << 4); }
    else if (b >= 0) v = (v & 0x0f) | (uint32_t)(cx()->own[CLASSEXT_OWN_BACK_COUNT][b] << 4);
    put_a8(v);
    finish_block();
    return 1;
}

// Block that runs to the read at read_pc and overrides it with the unit's own column g. unit is the unit id.
static int override_at(uint16_t read_pc, uint32_t unit, int g) {
    int i = own_of(unit, g);
    if (i < 0) { finish_block(); return 1; }
    if (run_to(read_pc) || interp_one()) { finish_block(); return 1; }
    put_a8(cx()->own[g][i]);
    finish_block();
    return 1;
}

// 03:8948 (m1 x0): battle sprite sheet of the unit in slot $F936 (03:8957).
static int hk_sheet_8948(void) {
    return override_at(0x8957, g_wram[(0xE81 + g_wram[0xF936]) & 0x1ffff], CLASSEXT_OWN_SPRITE);
}

// 03:DF3D (m1 x0): reads the unit's effective class into $02 (03:DF53, X = the unit). The sheet readers further on
// (03:DFCC and 03:DFDC, `LDA 01:E357,X` with X = $02) do not have the unit any more, so it is kept here.
static uint32_t s_sheet_unit = 0xffff;
static int hk_sheet_DF3D(void) {
    if (run_to(0xDF58)) return 1;
    s_sheet_unit = cpu.x & 0xff;
    finish_block();
    return 1;
}
static int sheet_site(uint16_t read_pc) {
    uint32_t unit = s_sheet_unit;
    if (unit >= 0x100 || g_wram[0x85A + unit] != dp8(2)) { finish_block(); return 1; }
    return override_at(read_pc, unit, CLASSEXT_OWN_SPRITE);
}
static int hk_sheet_DFCC(void) { return sheet_site(0xDFE1); }
static int hk_sheet_DFDC(void) { return sheet_site(0xDFE1); }

// Map sprite (`01:E068 + class - 1`, byte per class). X = the unit at 02:9594, 02:F9C7, 05:CF5D (the effective class was
// read through it), $0E81[$0E] at 03:E391 (the unit of battle position dp $0E; the read is 01:E067 + class).
static int hk_msprite_9594(void) { return override_at(0x9599, cpu.x & 0xff, CLASSEXT_OWN_MAPSPRITE); }
static int hk_msprite_F9C7(void) { return override_at(0xF9CC, cpu.x & 0xff, CLASSEXT_OWN_MAPSPRITE); }
static int hk_msprite_CF5D(void) { return override_at(0xCF5F, cpu.x & 0xff, CLASSEXT_OWN_MAPSPRITE); }
static int hk_msprite_C275(void) {
    if (run_to(0xC27B)) return 1;
    return override_at(0xC280, cpu.x & 0xff, CLASSEXT_OWN_MAPSPRITE);
}
static int hk_msprite_E391(void) {
    return override_at(0xE392, g_wram[(0xE81 + (dp8(0xE) | dp8(0xF) << 8)) & 0x1ffff], CLASSEXT_OWN_MAPSPRITE);
}

// New battle sheets (OGRE-69, res/sprites.h). The sheet number A (50..65, from the own `sprite` of a new class, see the
// hooks above) reaches the loaders' multiply by 3 and the read of the block pointer `[$02],Y` (00:FB50 + 3 * sheet),
// which has no entry for it. The pointer of the added block replaces the bank in $49 and the address in X after that read
// and the loader decodes it like any other sheet.
static int newsheet_site(uint16_t after_pc) {
    uint32_t bank, addr;
    if (sprites_sheet_pointer(cpu.a & 0xff, &bank, &addr) != 0) return 0;
    if (run_to(after_pc)) return 1;
    cpu.x = (uint16_t)addr;
    g_wram[(cpu.d + 0x49) & 0x1ffff] = (uint8_t)bank;
    finish_block();
    return 1;
}
// 03:8968 (m1 x0): after the sheet read of 03:8957, 03:8987 follows the STA $49.
static int hk_newsheet_8968(void) { return newsheet_site(0x8987); }
// 03:DFF2 (m1 x0): the second loader, STA $49 at 03:E00F.
static int hk_newsheet_DFF2(void) { return newsheet_site(0xE011); }

static void register_phase2(void) {
#define H(b, a, m, x, fn) hook_register(HOOK_KEY(b, a, m, x), fn, #fn)
    H(2, 0x872B, 1, 0, hk_name_872B);
    H(2, 0x87E7, 1, 0, hk_name_87E7);
    H(2, 0x89DB, 1, 0, hk_name_89DB);
    H(2, 0x99DB, 1, 0, hk_name_99DB);
    H(2, 0xDE01, 1, 0, hk_name_DE01);
    H(6, 0x9D68, 1, 1, hk_name_9D68);
    H(6, 0x9D68, 1, 0, hk_name_9D68);
    H(6, 0xA803, 1, 1, hk_name_A803);
    H(6, 0xA803, 1, 0, hk_name_A803);
    H(2, 0xB93E, 1, 0, hk_label_B93E);
    H(2, 0xD198, 1, 0, hk_label_D198);
    H(2, 0x9988, 1, 0, hk_req_9988);
    H(2, 0xDDB6, 1, 0, hk_req_DDB6);
    H(9, 0x9619, 1, 0, hk_req_9619);
    H(2, 0x9946, 1, 0, hk_change_9946);
    H(2, 0xDD73, 1, 0, hk_change_DD73);
    H(9, 0x95DF, 1, 0, hk_change_95DF);
    H(2, 0xB972, 1, 0, hk_icon_B972);
    H(2, 0xD1E3, 1, 0, hk_icon_D1E3);
    H(2, 0x9982, 1, 0, list_end);
    H(2, 0xDDAF, 1, 0, list_end);
    H(9, 0x9610, 1, 0, list_end);
    H(2, 0x9A0C, 1, 0, hk_ff93_9A0C);
    H(2, 0xDE46, 1, 0, hk_ff93_DE46);
    H(2, 0x9A5C, 1, 0, hk_commit_9A5C);
    H(2, 0xDE6F, 1, 0, hk_commit_DE6F);
    for (int x = 0; x < 2; x++) {
        H(4, 0xBAC9, 1, x, hk_grow_hp);
        H(4, 0xBB08, 1, x, hk_grow_str);
        H(4, 0xBB1B, 1, x, hk_grow_agi);
        H(4, 0xBB2E, 1, x, hk_grow_int);
    }
    H(5, 0xCF95, 1, 0, hk_weight_CF95);
    H(5, 0xCFAE, 1, 0, hk_move_CFAE);
    H(5, 0xCFB8, 1, 0, hk_move_CFB8);
    for (int x = 0; x < 2; x++) H(4, 0xBADF, 0, x, hk_cpl_BADF);
    H(4, 0xBB88, 1, 1, hk_res_BB88);
    H(4, 0xBB80, 1, 0, hk_res_BB80);
    H(2, 0x9575, 1, 0, hk_ldr_9575);
    H(2, 0xA268, 1, 0, hk_ldr_A268);
    H(2, 0xA47D, 1, 0, hk_ldr_A47D);
    H(2, 0xA56F, 1, 0, hk_ldr_A56F);
    H(2, 0xBFBB, 1, 0, hk_ldr_BFBB);
    H(2, 0xE2C6, 1, 0, hk_ldr_E2C6);
    H(9, 0x9495, 1, 0, hk_ldr_9495);
    H(9, 0x94E3, 1, 0, hk_ldr_94E3);
    H(9, 0x96E6, 1, 0, hk_ldr_96E6);
    H(0, 0x80FE, 1, 0, hk_cmp_80FE);
    H(0, 0x8101, 1, 0, hk_cmp_8101);
    H(3, 0x8DCA, 1, 0, hk_cmp_8DCA);
    H(3, 0x8DD9, 1, 0, hk_cmp_8DD9);
    H(3, 0x8DF9, 1, 0, hk_cmp_8DF9);
    H(3, 0xDA16, 1, 0, hk_cmp_DA16);
    H(3, 0xDA49, 1, 0, hk_cmp_DA49);
    H(3, 0xDA4B, 1, 0, hk_cmp_DA49);
    H(5, 0x875D, 1, 0, hk_cmp_875D);
    H(6, 0x8612, 1, 0, hk_cmp_8612);
    H(3, 0x8AD1, 1, 0, hk_attack);
    H(3, 0x8AD4, 1, 0, hk_attack);
    H(3, 0x82F4, 1, 0, hk_count_battle);
    H(3, 0x82FE, 1, 0, hk_count_battle);
    H(3, 0xEF5C, 1, 0, hk_count);
    H(3, 0xEF5C, 1, 1, hk_count);
    H(3, 0x8948, 1, 0, hk_sheet_8948);
    H(3, 0xDF3D, 1, 0, hk_sheet_DF3D);
    H(3, 0xDFCC, 1, 0, hk_sheet_DFCC);
    H(3, 0xDFDC, 1, 0, hk_sheet_DFDC);
    H(2, 0x9594, 1, 0, hk_msprite_9594);
    H(2, 0xC275, 1, 0, hk_msprite_C275);
    H(2, 0xF9C7, 1, 0, hk_msprite_F9C7);
    H(5, 0xCF5D, 1, 0, hk_msprite_CF5D);
    H(3, 0xE391, 1, 0, hk_msprite_E391);
    if (sprites_any_sheet()) {
        H(3, 0x8968, 1, 0, hk_newsheet_8968);
        H(3, 0xDFF2, 1, 0, hk_newsheet_DFF2);
    }
#undef H
}

// Portrait busts (OGRE-70, res/sprites.h). The picture opcodes of the event scripts reach 05:BB24, which loads the sheet of
// bust N with 05:BC3E (pointer `00:FE7D + 3 * (N >> 2)`, then the decode at 05:BC60) and copies the palette row N of the
// 7F:4000 block to CGRAM (05:BB8E); those are the only readers of a bust id. Mod busts have ids 80..127: the sheet is an added
// LZ block and the palette row is written into 7F:4000 + 32 * N, where the original palette copy reads it.

// 05:BC3E (m1 x0): A = bust id. The pointer read of the original (`LDY $00,X` / `LDA $02,X` / `STA $49`) is run, then the
// bank in $49 and the address in Y (the `TYX` at 05:BC58 moves it to X) are those of the added sheet.
static int hk_bust_sheet(void) {
    uint32_t bank, addr;
    if (sprites_bust_pointer(cpu.a & 0xff, &bank, &addr) != 0) return 0;
    if (run_to(0xBC58)) return 1;
    cpu.y = (uint16_t)addr;
    g_wram[(cpu.d + 0x49) & 0x1ffff] = (uint8_t)bank;
    finish_block();
    return 1;
}

// 05:BB88 (m1 x0): just after the palette block of the busts is decoded to 7F:4000 (JSL 00:DEE6 at 05:BB7E), before the row of
// the picture's palette is copied. Writes the rows of the mod's busts; the original code then runs unchanged.
static int hk_bust_palette(void) {
    uint8_t row[32];
    for (int id = SPRITES_BUST_FIRST; id <= SPRITES_BUST_LAST; id++)
        if (sprites_bust_palette(id, row) == 0) memcpy(&g_wram[SPRITES_BUST_PAL_BASE + 32u * id], row, 32);
    return 0;
}

void classov_install(void) {
    g_classov_on = 0;
    if (sprites_any_bust()) {
        hook_register(HOOK_KEY(5, 0xBC3E, 1, 0), hk_bust_sheet, "bust_sheet");
        hook_register(HOOK_KEY(5, 0xBB88, 1, 0), hk_bust_palette, "bust_palette");
    }
    if (!g_classext.n) return;
    g_classov_on = 1;
    hook_register(HOOK_KEY(3, 0xECA9, 1, 1), hook_remap, "class_remap");
    hook_register(HOOK_KEY(3, 0xED60, 1, 1), hook_stats, "class_stats");
    hook_register(HOOK_KEY(3, 0xECDB, 1, 1), hook_stats_early, "class_stats_early");
    hook_register(HOOK_KEY(3, 0xEE41, 0, 0), hook_name_kind, "class_name_kind");
    hook_register(HOOK_KEY(3, 0xEE8C, 0, 0), hook_name_ptr, "class_name_ptr");
    hook_register(HOOK_KEY(2, 0x897C, 1, 0), hook_recruit, "class_recruit");
    hook_register(HOOK_KEY(3, 0x85A7, 1, 0), hook_palette, "class_palette");
    register_phase2();
}

// Name text at bank 11 (and its 91 mirror), 6000..7FFF; used by mmio_read.
int classov_text_try(uint32_t a, uint8_t *out) {
    uint32_t lo = a & 0xffff;
    if ((a >> 16 & 0x7f) != 0x11 || lo < CLASSEXT_TEXT_BASE || lo >= CLASSEXT_TEXT_BASE + CLASSEXT_TEXT_SIZE) return 0;
    if (!classext_text(cx(), lo, out)) return 0;
    g_mdr = *out;
    return 1;
}
