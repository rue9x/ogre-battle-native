// New attack codes (OGRE-95): parsing, each validation error with file and line, and the names stored behind the 54
// originals (synthetic image, no game data).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/attackname.h"
#include "res/lzblock.h"

#define BLOCK 0x8BF4Au
#define CODES 0xE3BDu
#define EFFECTS 0x1954Bu

static uint8_t *make_image(size_t size) {
    uint8_t *img = calloc(1, size);
    for (int i = 0; i < 54; i++) img[CODES + i] = (uint8_t)(0x20 + i);
    img[CODES + 54] = 0xFF;
    for (int i = 0; i < 67; i++) img[EFFECTS + i] = (uint8_t)(0x40 + i);
    img[EFFECTS + 67] = 0xFF;
    uint32_t p = BLOCK;
    for (int i = 0; i < 54; i++) p += (uint32_t)sprintf((char *)img + p, "N%02d", i + 1) + 1;
    return img;
}

static int bad(const uint8_t *img, size_t size, const char *tsv, const char *want) {
    char err[400];
    attackname_reset();
    return attackext_parse(img, size, tsv, "a.tsv", err, sizeof err) == -1 && strstr(err, want) != NULL;
}

int main(void) {
    char err[400];
    size_t size = 0x100000;
    uint8_t *img = make_image(size);
    lzblock_extra_reset();
    attackname_reset();

    CHECK(attackext_parse(img, size, "# c\ncode\tname\teffect_from\n200\tNEWFIRE\t0x41\n", "a.tsv", err, sizeof err) == -1);   // not a number
    attackname_reset();
    CHECK(attackext_parse(img, size, "effect_from\tcode\tname\n65\t200\tNEW FIRE\n201\tOTHER\t66\n", "a.tsv", err, sizeof err) == -1 &&
          strstr(err, "a.tsv:3:"));   // columns in another order: the row 3 is in the old order
    attackname_reset();
    CHECK(attackext_parse(img, size, "effect_from\tcode\tname\n65\t200\tNEW FIRE\n66\t201\tOTHER\n", "a.tsv", err, sizeof err) == 0);
    CHECK(g_attackext.n == 2 && attackext_find(200) == 0 && attackext_find(201) == 1 && attackext_find(99) == -1);
    CHECK(g_attackext.from[0] == 65 && g_attackext.from[1] == 66 && !strcmp(g_attackext.name[1], "OTHER") && !strcmp(g_attackext.src[1], "a.tsv:3"));

    // the names go behind the 54 originals in the added area
    CHECK(attackext_finalize(&img, &size, err, sizeof err) == 0);
    CHECK(g_attackname_extra != 0 && g_attackname_len == 54 * 4 + 9 + 6);
    uint32_t a = attackname_address();
    size_t off = (size_t)(a >> 16) << 15 | (a & 0x7FFF);
    const char *p = (const char *)img + off;
    for (int k = 0; k < 54; k++) p += strlen(p) + 1;
    CHECK(!strcmp(p, "NEW FIRE") && !strcmp(p + 9, "OTHER") && !strcmp((const char *)img + off + 4, "N02"));

    // with the names already in the added area (a long-name mod), the new ones follow those
    attackname_reset();
    free(img);
    img = make_image(size = 0x100000);
    lzblock_extra_reset();
    {
        const TableSchema *s = schema_find("attack_names");
        char tsv[3000];
        size_t g = (size_t)sprintf(tsv, "id\tname\n");
        for (int i = 1; i <= 54; i++) g += (size_t)sprintf(tsv + g, "%d\tTEN-LETTER\n", i);
        CHECK(attackname_apply(s, tsv, "b.tsv", &img, &size, err, sizeof err) == 0 && g_attackname_extra != 0);
        CHECK(attackext_parse(img, size, "code\tname\teffect_from\n200\tNEW\t65\n", "a.tsv", err, sizeof err) == 0);
        CHECK(attackext_finalize(&img, &size, err, sizeof err) == 0 && g_attackname_len == 54 * 11 + 4);
        a = attackname_address();
        off = (size_t)(a >> 16) << 15 | (a & 0x7FFF);
        p = (const char *)img + off;
        CHECK(!strcmp(p, "TEN-LETTER"));
        for (int k = 0; k < 54; k++) p += strlen(p) + 1;
        CHECK(!strcmp(p, "NEW"));
    }

    // validation errors name file and line
    CHECK(bad(img, size, "code\tname\teffect_from\n\n200\tX\t65\n32\tX\t65\n", "a.tsv:4: code 32 is used by an original attack"));   // name list
    CHECK(bad(img, size, "code\tname\teffect_from\n64\tX\t65\n", "a.tsv:2: code 64 is used by an original attack"));              // effect list
    CHECK(bad(img, size, "code\tname\teffect_from\n200\tX\t65\n200\tY\t65\n", "a.tsv:3: code 200 is defined twice (first at a.tsv:2)"));
    CHECK(bad(img, size, "code\tname\teffect_from\n200\tX\t250\n", "a.tsv:2: effect_from 250 is not in the attack effect list"));
    CHECK(bad(img, size, "code\tname\teffect_from\n200\tELEVEN-LETT\t65\n", "a.tsv:2: name 'ELEVEN-LETT' is 11 bytes, the longest allowed is 10"));
    CHECK(bad(img, size, "code\tname\teffect_from\n200\t\t65\n", "a.tsv:2: the name is empty"));
    CHECK(bad(img, size, "code\tname\teffect_from\n255\tX\t65\n", "a.tsv:2: code '255' is not a number in 1..254"));
    CHECK(bad(img, size, "code\tname\n200\tX\n", "a.tsv:1: the header needs the columns"));
    CHECK(bad(img, size, "code\tname\teffect_from\n200\tX\n", "a.tsv:2: 2 cells, the header has 3"));

    // own effect palette (OGRE-108): 16 colours "#RRGGBB" in the palette column, stored in a second added block
    {
        const char *c16 = "#000000 #080808 #101010 #181818 #202020 #282828 #303030 #383838 #404040 #484848 #505050 #585858 #606060 #686868 #707070 #FFFFFF";
        char tsv[400];
        free(img);
        img = make_image(size = 0x100000);
        lzblock_extra_reset();
        attackname_reset();
        snprintf(tsv, sizeof tsv, "code\tname\teffect_from\tpalette\n200\tA\t65\t\n201\tB\t66\t%s\n", c16);
        CHECK(attackext_parse(img, size, tsv, "a.tsv", err, sizeof err) == 0);
        CHECK(!g_attackext.has_pal[0] && g_attackext.has_pal[1] && g_attackext.pal[1][0] == 0 && g_attackext.pal[1][1] == 0x0421 &&
              g_attackext.pal[1][15] == 0x7FFF);
        CHECK(attackext_finalize(&img, &size, err, sizeof err) == 0 && g_attackpal_extra != 0);
        uint32_t pa = attackext_palette_address(1);
        size_t po = (size_t)(pa >> 16) << 15 | (pa & 0x7FFF);
        CHECK(attackext_palette_address(0) == 0 && pa != 0 && img[po + 2] == 0x21 && img[po + 3] == 0x04 && img[po + 30] == 0xFF && img[po + 31] == 0x7F);
        snprintf(tsv, sizeof tsv, "code\tname\teffect_from\tpalette\n200\tA\t65\t%s\n", "#000000 #080808");
        CHECK(bad(img, size, tsv, "a.tsv:2: palette has 2 colours, expected 16"));
        snprintf(tsv, sizeof tsv, "code\tname\teffect_from\tpalette\n200\tA\t65\t%s #000000\n", c16);
        CHECK(bad(img, size, tsv, "a.tsv:2: palette has 17 colours, expected 16"));
        snprintf(tsv, sizeof tsv, "code\tname\teffect_from\tpalette\n200\tA\t65\t#GG0000 %s\n", c16 + 8);
        CHECK(bad(img, size, tsv, "a.tsv:2: palette colour '#GG0000' is not a colour"));
    }
    free(img);
    return g_failures != 0;
}
