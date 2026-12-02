// Item table overlay (OGRE-48): lets mods add items 201..254.
//
// The item tables sit packed in bank 07 and cannot grow, and the recompiled code has their addresses baked
// in. When a mod defines new items, the item table pages (07:B000-CFFF, and the 87 mirror) get a NULL read
// pointer: data reads go through mmio_read to itemov_try, instruction fetch keeps using g_fptr. Which table
// a read belongs to cannot come from the address (the tables are back to back: a read past the end of one is
// a read of the next), so the reader is recognised by its instruction: every reader is "LDA long,X" with a
// table base as operand, and at the time of the read cpu.pb:cpu.pc is the address after that instruction
// (the interpreter has just fetched its operand; recompiled blocks store it first, see tools/recomp.py).
// Reads that are not from such an instruction, and ids the overlay does not own, give the ROM byte, so
// without new items nothing changes at all.
//
// One piece of code compares the item id with the 100 equipment rows (06:8D6F, CMP #$65): a hook lifts it for
// the new ids. (03:8228 CPX #$64 is not an item guard: it bounds the unit slot, see docs/TABLES.md.)
#include <stdio.h>
#include "cpu.h"
#include "res/dialogue.h"
#include "res/itemext.h"
#include "hooks.h"
#include "snes.h"


int g_itemov_on;

// 06:8D67 and 09:981D: the item screens ask "is the item in the unit's slot an equipment item" with CMP #$65 / BCC (ids
// above 100 are not equipment, the stat columns have 100 rows; 09:981D has the same sequence). The new items are equipment: run the five
// instructions up to and including the compare, then clear the carry for ids 201.. so that BCC is taken.
static int hook_equip_check(void) {
    for (int i = 0; i < 5; i++) interp_one();   // TDC, LDA $03AC, TAX, LDA $157E,X, CMP #$65
    uint32_t id = cpu.a & 0xff;
    if (id >= ITEMEXT_FIRST && id < (uint32_t)(ITEMEXT_FIRST + g_itemext.n)) {
        int like = itemext_like(&g_itemext, (int)id);
        if (!like || like < 0x65) cpu.fc = 0;     // an item with a template is equipment when its template is (id < $65)
    }
    return 1;
}

// Own effect of a new item (OGRE-85): the amount that replaces the constant of the original use routine while the item's
// template runs. 0 = none. Set by item_use, dropped when the ITEMS menu loop starts again (06:8BA5: after a use and after a cancel).
static int g_pend_kind, g_pend_amount, g_pend_amount_max;   // a range when max > amount (OGRE-111)

// 06:8BED (the ITEMS menu): A = the item id of the chosen slot, stored at $03AE, which every use effect then reads
// (the checks of 06:8BF0.., 06:8C4C and the effect chain of bank 09 compare it with the ids of the original items). A new
// item with a `like` stores its template instead, so it has that item's effect; one with an `effect` stores the id of the
// original item of that kind (HEAL, STR. ..) and remembers its amount for the two hooks below (docs/TABLES.md).
static int hook_item_use(void) {
    int id = (int)(cpu.a & 0xff), like = itemext_like(&g_itemext, id), tpl, amount, amax;
    g_pend_kind = 0;
    int kind = itemext_effect(&g_itemext, id, &tpl, &amount, &amax);
    if (kind) { like = tpl; g_pend_kind = kind; g_pend_amount = amount; g_pend_amount_max = amax; }   // kinds from ITEMEXT_FIRST_PLAIN on: the template alone
    if (like) cpu.a = (cpu.a & 0xff00) | (uint32_t)like;
    return 0;                                 // the original STA $03AE runs with the template id
}

static int hook_item_menu_loop(void) {
    g_pend_kind = 0;
    return 0;
}

// 06:9B14 LDA #$64 / STA $03A4: the HP that HEAL (and the helper 06:9B08) restores. With a pending heal_hp the amount is the item's.
static int hook_heal_amount(void) {
    if (g_pend_kind != 1) return 0;
    cpu.a = (cpu.a & 0xff00) | (uint32_t)g_pend_amount;
    cpu.fz = 0;
    cpu.fn = (g_pend_amount & 0x80) != 0;
    cpu.pc += 2;                              // past the LDA #imm
    return 1;
}

// The amount of the pending stat effect. A fixed amount is returned as it is; a range `A..B` (OGRE-111) is A + rand(B - A + 1)
// with the game's own random routine 00:8510 (A = n returns 0..n-1; the originals ask it for 6 and add 5, 06:A89E), run as a
// subroutine on the game's stack. The registers the routine uses are restored.
static int stat_amount(void) {
    if (g_pend_amount_max <= g_pend_amount) return g_pend_amount;
    Cpu save = cpu;
    cpu.a = (uint16_t)(g_pend_amount_max - g_pend_amount + 1);
    cpu.pb = 0;
    cpu.fm = 1;
    cpu.fx = 0;
    cpu.e = 0;
    push16(0xFFFE);                           // RTS returns to 00:FFFF, where the loop stops
    cpu.pc = 0x8510;
    for (int k = 0; k < 4000 && !(cpu.pb == 0 && cpu.pc == 0xFFFF); k++) interp_one();
    int r = cpu.a & 0xff;
    cpu = save;
    return g_pend_amount + r;
}

// 06:A89E: the random 5..10 that STR., AGI., INT. (06:A891) and CHA., ALI., LUK. (06:A882) add to the stat. With a
// pending raise_* the amount is the item's: return it in A (the routine ends with CLC, so is the carry) and RTS.
static int hook_stat_amount(void) {
    if (g_pend_kind < 2 || g_pend_kind >= ITEMEXT_FIRST_PLAIN) return 0;
    int amount = stat_amount();
    cpu.a = (cpu.a & 0xff00) | (uint32_t)amount;
    cpu.fz = 0;
    cpu.fn = (amount & 0x80) != 0;
    cpu.fc = 0;
    cpu.pc = pull16() + 1;                    // RTS
    return 1;
}

// 06:A891 (STR., AGI., INT.) and 06:A882 (CHA., ALI., LUK.): A = the stat, the routine returns the raised stat. With a
// pending lower_* kind (OGRE-94) the stat drops by the item's amount instead, down to `floor` (1 for STR/AGI/INT, 0 for
// CHA/ALI/LUK); the caller stores A and ends the use as for a raise.
static int lower_stat(int floor) {
    if (g_pend_kind < ITEMEXT_FIRST_LOWER) return 0;
    int v = (int)(cpu.a & 0xff) - stat_amount();
    if (v < floor) v = floor;
    if ((int)(cpu.a & 0xff) < floor) v = (int)(cpu.a & 0xff);   // a stat already below the floor is left as it is
    cpu.a = (cpu.a & 0xff00) | (uint32_t)v;
    cpu.fz = v == 0;
    cpu.fn = (v & 0x80) != 0;
    cpu.pc = pull16() + 1;                    // RTS
    return 1;
}
static int hook_lower_main(void) { return lower_stat(1); }
static int hook_lower_aux(void) { return lower_stat(0); }

// Return from a hooked 05:9E85 with X = the address of a string in bank `bank` ($49 too), like its own RTS.
static int return_string(uint32_t addr, uint32_t bank) {
    cpu.x = addr & 0xffff;
    cpu.a = bank & 0xff;
    wr8((uint32_t)(cpu.d + 0x49) & 0xffff, bank & 0xff);
    cpu.fz = (bank & 0xff) == 0;
    cpu.fn = (bank & 0x80) != 0;
    cpu.pc = pull16() + 1;                  // RTS
    return 1;
}

// 05:9E85 (A = stage dialogue block - 117, X = string id) returns in X the address of a string of a dialogue block and
// sets the bank byte $49. The block is normally unpacked to 7E:D028, which holds 8449 bytes (DLG_ORIG_MAX). Two cases
// are served from the image instead, and the text engine reads the string like any other:
// - a block a mod grew past that size is stored uncompressed (header csize 0, res/dialogue.h): the string is at the
//   block's address + 4 + the word of the offset table; nothing is unpacked, the cache $1666 is set as the original does;
// - the shop list asks for block 148 (A = $1F), string = item id, to show the item description (05:9C26). Block 148 has
//   200 strings and no room for more, so for the new ids the answer is a pointer into the overlay text window (bank 07,
//   see itemext.h).
#define DIALOGUE_CACHE 0x1666u          // block number of the dialogue in 7E:D028; FF = none (stageov.c)

// A read that costs no cycles: the hook looks at the block header on every call, unpacked or not, and must not change
// the timing of a game without a grown block.
static uint8_t peek(uint32_t a) {
    uint8_t *p = g_rptr[(a & 0xffffff) >> 12];
    if (p) return p[a & 0xfff];
    uint8_t v, mdr = g_mdr;                 // a page the stage overlay shadows (the block pointer table, stageov.c)
    if (!stageov_try(a & 0xffffff, &v)) v = 0xff;
    g_mdr = mdr;
    return v;
}

static int hook_dialogue_string(void) {
    uint32_t blk = cpu.a & 0xff, id = cpu.x;
    if (blk == 0x1f && (id & 0xff) >= ITEMEXT_FIRST && g_itemext.n) {
        uint16_t p = itemext_desc_ptr(&g_itemext, (int)(id & 0xff));
        if (p) return return_string(p, 0x07);
    }
    uint32_t t = 0xFEB3 + 3 * blk;          // the block pointer table (stageov shadows it for a stage added by a mod)
    uint32_t addr = peek(t) | peek(t + 1) << 8, bank = peek(t + 2);
    uint32_t hdr = (bank << 16) | addr;
    if (peek(hdr + 2) | peek(hdr + 3)) return 0;                       // compressed: the game unpacks it
    if ((peek(hdr) | peek(hdr + 1) << 8) <= DLG_ORIG_MAX) return 0;    // raw but small: the game copies it
    g_wram[DIALOGUE_CACHE] = (uint8_t)blk;
    uint32_t o = hdr + 4 + 2 * (id - 1);
    return return_string(addr + 4 + (peek(o) | peek(o + 1) << 8), bank);
}

static int is_item_page(uint32_t pg) {
    uint32_t b = pg >> 4, p = pg & 15;
    return (b == 0x07 || b == 0x87) && (p == 0xB || p == 0xC);
}

void itemov_install(void) {
    g_itemov_on = 0;
    hook_register(HOOK_KEY(5, 0x9E85, 1, 0), hook_dialogue_string, "dialogue_string");
    if (!g_itemext.n) return;
    g_itemov_on = 1;
    hook_register(HOOK_KEY(6, 0x8D67, 1, 0), hook_equip_check, "item_equip_check");
    hook_register(HOOK_KEY(9, 0x981D, 1, 0), hook_equip_check, "item_equip_check2");
    hook_register(HOOK_KEY(6, 0x8BED, 1, 0), hook_item_use, "item_use");
    hook_register(HOOK_KEY(6, 0x8BED, 1, 1), hook_item_use, "item_use_x8");
    g_pend_kind = 0;
    for (int x = 0; x < 2; x++) {
        hook_register(HOOK_KEY(6, 0x8BA5, 1, x), hook_item_menu_loop, x ? "item_menu_loop_x8" : "item_menu_loop");
        hook_register(HOOK_KEY(6, 0x9B14, 1, x), hook_heal_amount, x ? "item_heal_amount_x8" : "item_heal_amount");
        hook_register(HOOK_KEY(6, 0xA891, 1, x), hook_lower_main, x ? "item_lower_main_x8" : "item_lower_main");
        hook_register(HOOK_KEY(6, 0xA882, 1, x), hook_lower_aux, x ? "item_lower_aux_x8" : "item_lower_aux");
        hook_register(HOOK_KEY(6, 0xA89E, 1, x), hook_stat_amount, x ? "item_stat_amount_x8" : "item_stat_amount");
    }
}

void itemov_mem_init(void) {
    if (!g_itemov_on) return;
    static const uint32_t banks[2] = {0x07, 0x87};
    for (int i = 0; i < 2; i++)
        for (uint32_t p = 0xB; p <= 0xC; p++) g_rptr[(banks[i] << 4) | p] = NULL;
}

static int code_byte(uint32_t bank, uint32_t addr, uint8_t *v) {
    uint8_t *p = g_fptr[((bank & 0xff) << 4) | ((addr & 0xffff) >> 12)];
    if (!p) return 0;
    *v = p[addr & 0xfff];
    return 1;
}

int itemov_try(uint32_t a, uint8_t *out) {
    a &= 0xffffff;
    uint32_t pg = a >> 12;
    if (!is_item_page(pg)) return 0;
    uint8_t v = g_fptr[pg][a & 0xfff];
    uint16_t pc = cpu.pc;
    uint8_t b[4];
    int kind = ITEMEXT_K_NONE;
    uint32_t opnd = 0;
    if (pc >= 4 && code_byte(cpu.pb, (uint32_t)pc - 4, &b[0]) && code_byte(cpu.pb, (uint32_t)pc - 3, &b[1]) &&
        code_byte(cpu.pb, (uint32_t)pc - 2, &b[2]) && code_byte(cpu.pb, (uint32_t)pc - 1, &b[3]) &&
        (b[0] & 0x0f) == 0x0f && (b[3] & 0x7f) == 0x07) {
        opnd = b[1] | (b[2] << 8);
        kind = itemext_kind(opnd);
    }
    if (kind != ITEMEXT_K_NONE) {
        uint32_t lo = a & 0xffff;
        if (lo >= opnd) itemext_read(&g_itemext, kind, lo - opnd, &v);
    } else {
        itemext_text(&g_itemext, a & 0xffff, &v);
    }
    g_mdr = v;
    *out = v;
    return 1;
}
