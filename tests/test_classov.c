// Class overlay hooks (OGRE-52) on a synthetic machine: no game data. Each hook is called with the CPU state the
// original block has on entry.
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "cpu.h"
#include "hooks.h"
#include "res/classext.h"

static int run(int bank, int addr, int m, int x) {
    HookFn h = hook_find(HOOK_KEY(bank, addr, m, x));
    return h ? h() : -1;
}

int main(void) {
    g_rom = calloc(0x40000, 1);
    g_rom_size = g_rom_base_size = 0x40000;
    mem_init();
    char err[200], *rest;
    classext_reset();
    CHECK(classext_split("id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tpalette\tchange_from\treq_level\treq_ali_min\treq_ali_max\treq_cha_min\thp_per_level\tres_fire\tmovement\tweight\tcost\tcost_per_level\n"
                         "126\tZOLA\t300\t50\t51\t52\t53\t54\t55\t12\t0x0421\t5 6\t3\t10\t90\t20\t7\t99\t7\t250\t1234\t50\n"
                         "127\tBO\t99\t1\t2\t3\t4\t5\t6\t2\t\t\t\t\t\t\t\t\t\t\t\t\n", "t.tsv", &rest, err, sizeof err) == 0);
    free(rest);
    CHECK(classext_finalize(&g_classext, err, sizeof err) == 0);

    // no new classes: nothing installed
    ClassExt saved = g_classext;
    classext_reset();
    classov_install();
    CHECK(!g_classov_on && run(3, 0xECA9, 1, 1) == -1);
    g_classext = saved;
    classov_install();
    CHECK(g_classov_on);

    memset(&cpu, 0, sizeof cpu);
    cpu.fm = cpu.fx = 1;
    // remap: the id is in the accumulator; class 100 and undefined ids are left to the original
    cpu.a = 126; cpu.x = 5;
    CHECK(run(3, 0xECA9, 1, 1) == 1 && (cpu.a & 0xff) == 12 && cpu.pc == 0xECB4);
    cpu.a = 100;
    CHECK(run(3, 0xECA9, 1, 1) == 0);
    cpu.a = 128;
    CHECK(run(3, 0xECA9, 1, 1) == 0);
    cpu.a = 200;
    CHECK(run(3, 0xECA9, 1, 1) == 0);

    // base stats
    g_wram[0x7BA + 5] = 126;
    cpu.x = 5; cpu.fm = cpu.fx = 1;
    CHECK(run(3, 0xED60, 1, 1) == 1 && cpu.pc == 0xEE2F && cpu.a == 300 && cpu.x == 10 && !cpu.fm && !cpu.fx);
    CHECK(g_wram[0xF24C + 5] == 50 && g_wram[0xF2EC + 5] == 51 && g_wram[0xF38C + 5] == 52);
    CHECK(g_wram[0xF42C + 5] == 53 && g_wram[0x0C1A + 5] == 54 && g_wram[0xF490 + 5] == 55);
    CHECK(g_wram[0x099A + 10] == (300 & 0xff) && g_wram[0x099A + 11] == (300 >> 8) && g_wram[0x0ADA + 10] == (300 & 0xff));
    g_wram[0x7BA + 150] = 127;           // slot 150: no cha, ali, luk
    cpu.x = 150; cpu.fm = cpu.fx = 1;
    g_wram[0xF42C + 150] = 0x77;
    CHECK(run(3, 0xED60, 1, 1) == 1 && g_wram[0xF42C + 150] == 0x77 && g_wram[0xF24C + 150] == 1);
    g_wram[0x7BA + 6] = 100;
    cpu.x = 6; cpu.fm = cpu.fx = 1;
    CHECK(run(3, 0xED60, 1, 1) == 0);

    // name pointer: row 1568 + id
    cpu.fm = cpu.fx = 0; cpu.a = 1568 + 126;
    CHECK(run(3, 0xEE8C, 0, 0) == 1 && cpu.a == CLASSEXT_TEXT_BASE && cpu.x == 2 * (1568 + 126) && cpu.pc == 0xEE94);
    cpu.a = 1568 + 127;
    CHECK(run(3, 0xEE8C, 0, 0) == 1 && cpu.a == CLASSEXT_TEXT_BASE + 5);
    cpu.a = 1693;                        // the last original row
    CHECK(run(3, 0xEE8C, 0, 0) == 0);
    cpu.a = 1568 + 128;
    CHECK(run(3, 0xEE8C, 0, 0) == 0);

    // the name text: bank 11 and its mirror, 6000..7FFF
    CHECK(rd8(0x116000) == 'Z' && rd8(0x116003) == 'A' && rd8(0x116004) == 0 && rd8(0x916005) == 'B');
    g_mdr = 0x5A;
    CHECK(rd8(0x116100) == 0x5A);        // past the text: open bus as before
    CHECK(rd8(0x126000) == 0x5A);        // another bank

    // recruit row: base class of the unit in slot X
    cpu.fm = 1; cpu.fx = 0; cpu.x = 5; cpu.a = 0x33;
    CHECK(run(2, 0x897C, 1, 0) == 1 && cpu.pc == 0x89AB && (cpu.a & 0xff) == 12 && g_wram[0x3A6] == 0x33);
    cpu.x = 6;
    CHECK(run(2, 0x897C, 1, 0) == 0);

    // palette: only for the unit caller (return address 03:857E on the stack) and a class with a palette
    cpu.x = 5; cpu.s = 0x1F0; cpu.fm = 1; cpu.fx = 0;
    g_wram[0x1F1] = 0x7E; g_wram[0x1F2] = 0x85;
    cpu.a = 12;
    CHECK(run(3, 0x85A7, 1, 0) == 1 && cpu.a == 0x0421 && cpu.pc == 0x85B3 && !cpu.fm);
    cpu.fm = 1; g_wram[0x1F2] = 0x84;
    CHECK(run(3, 0x85A7, 1, 0) == 0);
    g_wram[0x1F2] = 0x85; g_wram[0x7BA + 7] = 127; cpu.x = 7;   // class 127 has no palette
    CHECK(run(3, 0x85A7, 1, 0) == 0);

    // Change Class requirement rows (A = candidate id, level $14, alignment $16, charisma $18 in the direct page)
    cpu.d = 0; cpu.fm = 1; cpu.fx = 0;
    g_wram[0x14] = 3; g_wram[0x16] = 50; g_wram[0x18] = 20;
    cpu.a = 126; cpu.y = 2;
    CHECK(run(2, 0x9988, 1, 0) == 1 && cpu.pc == 0x99B4 && cpu.y == 3 && g_wram[0x392] == 126);
    g_wram[0x14] = 2;                    // level below req_level 3
    cpu.a = 126; cpu.y = 2;
    CHECK(run(2, 0xDDB6, 1, 0) == 1 && cpu.pc == 0xDDE2 && cpu.y == 2);
    g_wram[0x14] = 3; g_wram[0x18] = 19; // charisma below 20
    cpu.a = 126; cpu.y = 2;
    CHECK(run(9, 0x9619, 1, 0) == 1 && cpu.pc == 0x9645 && cpu.y == 2);
    cpu.a = 55;
    CHECK(run(2, 0x9988, 1, 0) == 0);    // a regular class is left to the original
    // list end: change_from adds a class for a unit of class 5 (slot in $038A)
    g_wram[0x38A] = 9; g_wram[0x85A + 9] = 5; g_wram[0x18] = 20; g_wram[0x390] = 3;
    cpu.y = 1;
    CHECK(run(2, 0x9982, 1, 0) == 0 && cpu.y == 2 && g_wram[0x391] == 126);
    cpu.y = 2;                           // already in the list: no second entry
    CHECK(run(2, 0x9982, 1, 0) == 0 && cpu.y == 2);
    g_wram[0x85A + 9] = 7;               // class 7 is in nobody's change_from
    cpu.y = 1;
    CHECK(run(9, 0x9610, 1, 0) == 0 && cpu.y == 1);
    // commit: the chosen class goes to $085A as base_class and to $07BA as the id
    g_wram[0x38A] = 9; g_wram[0x38B] = 126;
    CHECK(run(2, 0x9A5C, 1, 0) == 1 && cpu.pc == 0x9A67 && g_wram[0x85A + 9] == 12 && g_wram[0x7BA + 9] == 126);
    g_wram[0x38B] = 4;                   // leaving a new class for a regular one
    CHECK(run(2, 0xDE6F, 1, 0) == 1 && cpu.pc == 0xDE7A && g_wram[0x85A + 9] == 4 && g_wram[0x7BA + 9] == 4);
    g_wram[0x7BA + 9] = 3; g_wram[0x38B] = 4;   // regular to regular: the original
    CHECK(run(2, 0x9A5C, 1, 0) == 0);
    // own growth: hp_per_level of class 126 is 7, str has none
    g_wram[0x7BA + 4] = 126;
    cpu.x = 8; cpu.a = 2; cpu.fc = 1; cpu.fm = 1;       // hp: X = 2 * slot, A = random part
    CHECK(run(4, 0xBAC9, 1, 1) == 1 && (cpu.a & 0xff) == 9 && cpu.pc == 0xBACD && !cpu.fc);
    cpu.x = 4; cpu.a = 2;
    CHECK(run(4, 0xBB08, 1, 1) == 0);
    // own resistance: fire 99, the rest of the base class from the ROM (zeros here)
    g_wram[0x7BA + 4] = 126; g_wram[0x85A + 4] = 12; cpu.x = 4;
    CHECK(run(4, 0xBB88, 1, 1) == 1 && cpu.pc == 0xBBB6 && g_wram[0xF685 + 4] == 99 && g_wram[0xF621 + 4] == 0);
    g_wram[0x7BA + 5] = 127; cpu.x = 5;  // class 127 has no own resistance: the original loop runs
    CHECK(run(4, 0xBB88, 1, 1) == 0);
    // own weight (05:CF95: A = unit slot): the weight of class 126 is 250 and the class 12 index goes to X
    g_wram[0x7BA + 4] = 126; g_wram[0x85A + 4] = 12; g_wram[0x8FA + 4] = 0;
    cpu.a = 4; cpu.fm = 1; cpu.fx = 0;
    CHECK(run(5, 0xCF95, 1, 0) == 1 && (cpu.a & 0xff) == 250 && cpu.x == 11 && !cpu.fc && cpu.pc == 0xCFA3);
    g_wram[0x8FA + 4] = 1;               // bit 0 set: X = 0x20 path of the original
    cpu.a = 4;
    CHECK(run(5, 0xCF95, 1, 0) == 0);
    g_wram[0x8FA + 4] = 0;
    cpu.a = 5;                           // class 127 has no own weight
    g_wram[0x7BA + 5] = 127;
    CHECK(run(5, 0xCF95, 1, 0) == 0);
    // own movement (05:CFAE, 05:CFB8): the member is $0E81[Y - 1]
    g_wram[0xE81] = 4; cpu.y = 1; cpu.x = 11; cpu.a = 250; cpu.d = 0;
    CHECK(run(5, 0xCFAE, 1, 0) == 1 && (cpu.a & 0xff) == 7 && cpu.pc == 0xCFB2);
    cpu.a = 250;
    CHECK(run(5, 0xCFB8, 1, 0) == 1 && (cpu.a & 0xff) == 7 && cpu.pc == 0xCFBE && g_wram[2] == 250);
    cpu.x = 0x20;                        // the X = 0x20 path keeps the table
    CHECK(run(5, 0xCFAE, 1, 0) == 0);
    free(g_rom);
    return g_failures != 0;
}
