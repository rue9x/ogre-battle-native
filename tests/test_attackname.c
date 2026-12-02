// Attack names past their block (OGRE-93): names that fit are written in place, longer ones go to the added area, the limits
// name the file and line (synthetic image, no game data).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/attackname.h"
#include "res/lzblock.h"
#include "res/table.h"

#define BLOCK 0x8BF4Au
#define CODES 0xE3BDu

static uint8_t *make_image(size_t size) {
    uint8_t *img = calloc(1, size);
    for (int i = 0; i < 54; i++) img[CODES + i] = (uint8_t)(0x20 + i);
    img[CODES + 54] = 0xFF;
    uint32_t p = BLOCK;
    for (int i = 0; i < 54; i++) p += (uint32_t)sprintf((char *)img + p, "N%02d", i + 1) + 1;   // 4 bytes each: 216 of 387
    return img;
}

// The text of name n (1-based) as the game's scan finds it: skip n - 1 strings.
static const char *name_at(const uint8_t *base, int n) {
    for (int k = 1; k < n; k++) base += strlen((const char *)base) + 1;
    return (const char *)base;
}

int main(void) {
    const TableSchema *s = schema_find("attack_names");
    char err[400];
    size_t size = 0x100000;
    uint8_t *img = make_image(size);
    lzblock_extra_reset();
    attackname_reset();

    // fits: written in place, nothing added
    CHECK(attackname_apply(s, "id\tcode\tname\n2\t77\tLONGER\n", "a.tsv", &img, &size, err, sizeof err) == 0);
    CHECK(g_attackname_extra == 0 && size == 0x100000 && attackname_address() == 0);
    CHECK(!strcmp(name_at(img + BLOCK, 2), "LONGER") && !strcmp(name_at(img + BLOCK, 3), "N03") && img[CODES + 1] == 77);

    // 54 names of 10 letters (594 bytes) outgrow the 387 byte block: they go to the added area
    {
        char tsv[3000];
        size_t g = (size_t)sprintf(tsv, "id\tname\n");
        for (int i = 1; i <= 54; i++) g += (size_t)sprintf(tsv + g, "%d\tTEN-LETTER\n", i);
        CHECK(attackname_apply(s, tsv, "b.tsv", &img, &size, err, sizeof err) == 0);
        CHECK(g_attackname_extra != 0 && g_attackname_len == 54 * 11 && size == 0x200000);
        uint32_t a = attackname_address();
        CHECK(a != 0 && (a >> 16) >= 0x30 && (a & 0x8000));
        size_t off = (size_t)(a >> 16) << 15 | (a & 0x7FFF);
        CHECK(!strcmp(name_at(img + off, 1), "TEN-LETTER") && !strcmp(name_at(img + off, 54), "TEN-LETTER"));
        CHECK(!strcmp(name_at(img + BLOCK, 2), "LONGER"));       // the original block is left alone
        CHECK(img[CODES + 1] == 77);                              // the codes are written in place

        // a later mod sees the names of the earlier one; shrinking all of them back to the block puts them in place again
        CHECK(attackname_apply(s, "id\tname\n5\tFIVE\n", "c.tsv", &img, &size, err, sizeof err) == 0);
        off = (size_t)(attackname_address() >> 16) << 15 | (attackname_address() & 0x7FFF);
        CHECK(!strcmp(name_at(img + off, 5), "FIVE") && !strcmp(name_at(img + off, 6), "TEN-LETTER") && g_attackname_len == 54 * 11 - 6);
        g = (size_t)sprintf(tsv, "id\tname\n");
        for (int i = 1; i <= 54; i++) g += (size_t)sprintf(tsv + g, "%d\tS%d\n", i, i);
        CHECK(attackname_apply(s, tsv, "d.tsv", &img, &size, err, sizeof err) == 0);
        CHECK(g_attackname_extra == 0 && attackname_address() == 0 && !strcmp(name_at(img + BLOCK, 54), "S54") && !strcmp(name_at(img + BLOCK, 1), "S1"));
    }

    // limits: a name over the box width names the file and line; the image is left as it was
    {
        uint8_t *snap = malloc(size);
        memcpy(snap, img, size);
        CHECK(attackname_apply(s, "id\tname\n1\tOK\n3\tELEVEN-LETT\n", "e.tsv", &img, &size, err, sizeof err) == -1 && strstr(err, "e.tsv:3:") &&
              strstr(err, "11 bytes") && strstr(err, "longest allowed is 10"));
        CHECK(!memcmp(snap, img, size));
        CHECK(attackname_apply(s, "id\tname\n55\tX\n", "f.tsv", &img, &size, err, sizeof err) == -1 && strstr(err, "f.tsv:2:"));
        free(snap);
    }
    free(img);
    return g_failures != 0;
}
