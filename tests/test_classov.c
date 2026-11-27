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
    CHECK(classext_split("id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tpalette\n"
                         "126\tZOLA\t300\t50\t51\t52\t53\t54\t55\t12\t0x0421\n"
                         "127\tBO\t99\t1\t2\t3\t4\t5\t6\t2\t\n", "t.tsv", &rest, err, sizeof err) == 0);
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
    free(g_rom);
    return g_failures != 0;
}
