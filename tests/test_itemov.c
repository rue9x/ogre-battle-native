// Item overlay in the memory map (OGRE-48), on a synthetic image: no game data.
// Code "LDA long,X" is run through the interpreter (cpu.pc is the address after the instruction at the read) and
// through rd8 with cpu.pc set by hand, as recompiled blocks do.
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "cpu.h"
#include "res/itemext.h"

#define IMG 0x40000u   // banks 00-07

static void put_code(uint32_t bank, uint16_t addr, const uint8_t *b, size_t n) { memcpy(g_rom + bank * 0x8000 + (addr - 0x8000), b, n); }

// run "LDA $07<operand>,X" at 00:8000 with X = x (8-bit A, 16-bit X) and return A
static uint16_t lda_long_x(uint16_t operand, uint16_t x, int wide) {
    uint8_t code[] = { 0xBF, (uint8_t)operand, (uint8_t)(operand >> 8), 0x07 };
    put_code(0, 0x8000, code, sizeof code);
    memset(&cpu, 0, sizeof cpu);
    cpu.pb = 0; cpu.pc = 0x8000; cpu.fm = wide ? 0 : 1; cpu.fx = 0; cpu.x = x;
    interp_one();
    return wide ? cpu.a : (cpu.a & 0xff);
}

int main(void) {
    g_rom = calloc(IMG, 1);
    g_rom_size = IMG;
    g_rom_base_size = IMG;
    // ROM table bytes the overlay must leave alone: str of id 100 (07:C7A2 + 100), name pointer of id 200
    g_rom[7 * 0x8000 + (0xC7A2 + 100 - 0x8000)] = 0x5A;
    g_rom[7 * 0x8000 + (0xBD44 + 400 - 0x8000)] = 0x77;
    g_rom[7 * 0x8000 + (0xC7A2 + 201 - 0x8000)] = 0xEE;      // what the ROM has under the new str entry
    g_rom[7 * 0x8000 + (0xC7B0 - 0x8000)] = 0x41;            // inside the name window: a text read, not a table read

    // without new items the page is plain ROM
    mem_init();
    CHECK(g_rptr[(7 << 4) | 0xC] != NULL);
    CHECK(lda_long_x(0xC7A2, 201, 0) == 0xEE);

    // two new items
    char err[200], *rest;
    itemext_reset();
    const char *tsv = "id\tname\tvalue\tstr\tint\tres_physical\tres_fire\tres_cold\tres_lightning\tres_black\tres_white\n"
                      "201\tAB\t1234\t11\t-3\t5\t6\t7\t8\t9\t10\n202\tCDE\t77\t1\t2\t3\t4\t5\t6\t7\t8\n";
    CHECK(itemext_split(tsv, "t.tsv", &rest, err, sizeof err) == 0);
    free(rest);
    CHECK(itemext_finalize(&g_itemext, err, sizeof err) == 0);
    itemov_install();
    CHECK(g_itemov_on);
    mem_init();
    CHECK(g_rptr[(7 << 4) | 0xC] == NULL && g_rptr[(7 << 4) | 0xB] == NULL && g_rptr[(0x87 << 4) | 0xC] == NULL);
    CHECK(g_fptr[(7 << 4) | 0xC] != NULL);
    CHECK(g_rptr[(7 << 4) | 0xD] != NULL && g_rptr[(6 << 4) | 0xC] != NULL);

    // readers: new ids answer from the overlay, old ids from the ROM
    CHECK(lda_long_x(0xC7A2, 100, 0) == 0x5A);
    CHECK((int8_t)lda_long_x(0xC7A2, 201, 0) == 11 && (int8_t)lda_long_x(0xC7A2, 202, 0) == 1);
    CHECK((int8_t)lda_long_x(0xC807, 201, 0) == -3);
    CHECK((int8_t)lda_long_x(0xC86C, 201, 0) == 5 && (int8_t)lda_long_x(0xCA65, 202, 0) == 8);
    CHECK(lda_long_x(0xC610, 2 * 201, 1) == 1234 && lda_long_x(0xC610, 2 * 202, 1) == 77);
    CHECK(lda_long_x(0xBD44, 2 * 201, 1) == ITEMEXT_TEXT_BASE && lda_long_x(0xBD44, 2 * 202, 1) == ITEMEXT_TEXT_BASE + 4);
    CHECK(lda_long_x(0xBD44, 2 * 200, 0) == 0x77);
    CHECK(lda_long_x(0xC518, 201, 0) == ITEMEXT_TYPE_DEFAULT);

    // a read of the same address by something that is not such a reader sees the ROM (or the name text)
    uint8_t other[] = { 0xAD, 0x0E, 0xC8 };                   // LDA $C80E: not a long load
    put_code(0, 0x8000, other, sizeof other);
    memset(&cpu, 0, sizeof cpu);
    cpu.pb = 7; cpu.pc = 0x8003;
    CHECK(rd8(0x07C80E) == 'A' && rd8(0x07C80F) == 'B' && rd8(0x07C810) == 0 && rd8(0x07C811) == 0 && rd8(0x07C812) == 'C');
    CHECK(rd8(0x07C7B0) == 0x41);                             // between the values and the text: ROM
    CHECK(rd8(0x07C610 + 2 * 201) == (1234 & 0xff) && rd8(0x07C610 + 2 * 201 + 1) == (1234 >> 8));   // price pointer read
    CHECK(rd8(0x07C610 + 2 * 202) == 77);
    CHECK(rd8(0x07C610 + 2 * 203) == 0x00);                   // undefined id: ROM (zero in this image)
    CHECK(rd8(0x87C80E) == 'A');                              // the 87 mirror
    // a shop row read by its reader (LDA long,X 07:CACA) is ROM, not text
    g_rom[7 * 0x8000 + (0xCACA + 3 - 0x8000)] = 0x66;
    CHECK(lda_long_x(0xCACA, 3, 0) == 0x66);

    // recompiled blocks set cpu.pc before the instruction, then read through rd8
    memset(&cpu, 0, sizeof cpu);
    cpu.pb = 0; cpu.pc = 0x8004;
    put_code(0, 0x8000, (const uint8_t[]){ 0xBF, 0xA2, 0xC7, 0x07 }, 4);
    CHECK((int8_t)rd8(0x07C7A2 + 201) == 11);

    // instruction fetch from an item page is not redirected
    g_rom[7 * 0x8000 + (0xC000 - 0x8000)] = 0xEA;
    CHECK(fetch8_at(0x07C000) == 0xEA);
    free(g_rom);
    return g_failures != 0;
}
