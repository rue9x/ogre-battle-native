// Item overlay (OGRE-48): TSV split, finalize, lookups. No game data.
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/itemext.h"

static const char *HDR = "id\tname\tvalue\tstr\tint\tres_physical\tres_fire\tres_cold\tres_lightning\tres_black\tres_white\ttype\n";

static char *tsv(const char *rows) {
    char *s = malloc(strlen(HDR) + strlen(rows) + 1);
    strcpy(s, HDR);
    strcat(s, rows);
    return s;
}

int main(void) {
    char err[300], *rest = NULL;

    // a new item: ids above 200 are taken out, the rest keeps its lines
    itemext_reset();
    char *t = tsv("1\tSONIC\t10\t1\t2\t3\t4\t5\t6\t7\t8\t\n"
                  "201\tNEW BLADE\t1234\t5\t-6\t0\t1\t2\t3\t4\t5\t0\n"
                  "202\tHERB\t50\t0\t0\t0\t0\t0\t0\t0\t0\t\n");
    CHECK(itemext_split(t, "m/items.tsv", &rest, err, sizeof err) == 0);
    CHECK(rest && strstr(rest, "SONIC") && !strstr(rest, "NEW BLADE") && !strstr(rest, "type"));
    int lines = 0;
    for (char *p = rest; *p; p++) lines += *p == '\n';
    CHECK(lines == 4);                                 // header + 3 rows, row lines blanked
    free(rest);
    free(t);
    CHECK(itemext_finalize(&g_itemext, err, sizeof err) == 0);
    CHECK(g_itemext.n == 2);
    CHECK(g_itemext.value[0] == 1234 && g_itemext.stat[0][0] == 5 && g_itemext.stat[1][0] == -6);
    CHECK(g_itemext.type[0] == 0 && g_itemext.type[1] == ITEMEXT_TYPE_DEFAULT);
    CHECK(g_itemext.ptr[0] == ITEMEXT_TEXT_BASE && g_itemext.ptr[1] == ITEMEXT_TEXT_BASE + 11);

    // lookups: name pointer and value are words indexed 2 * id (+1 for the high byte)
    uint8_t v;
    CHECK(itemext_kind(0xBD44) == ITEMEXT_K_NAME && itemext_kind(0xC610) == ITEMEXT_K_VALUE);
    CHECK(itemext_kind(0xC7A2) == ITEMEXT_K_STAT0 && itemext_kind(0xCA65) == ITEMEXT_K_STAT0 + 7);
    CHECK(itemext_kind(0xC7A3) == ITEMEXT_K_NONE);
    CHECK(itemext_read(&g_itemext, ITEMEXT_K_NAME, 2 * 201, &v) == 1 && v == (ITEMEXT_TEXT_BASE & 0xff));
    CHECK(itemext_read(&g_itemext, ITEMEXT_K_NAME, 2 * 201 + 1, &v) == 1 && v == (ITEMEXT_TEXT_BASE >> 8));
    CHECK(itemext_read(&g_itemext, ITEMEXT_K_VALUE, 2 * 201, &v) == 1 && v == (1234 & 0xff));
    CHECK(itemext_read(&g_itemext, ITEMEXT_K_VALUE, 2 * 201 + 1, &v) == 1 && v == (1234 >> 8));
    CHECK(itemext_read(&g_itemext, ITEMEXT_K_VALUE, 2 * 200, &v) == 0);          // ROM id
    CHECK(itemext_read(&g_itemext, ITEMEXT_K_VALUE, 2 * 203, &v) == 0);          // not defined
    CHECK(itemext_read(&g_itemext, ITEMEXT_K_STAT0 + 1, 201, &v) == 1 && (int8_t)v == -6);
    CHECK(itemext_read(&g_itemext, ITEMEXT_K_STAT0, 100, &v) == 0);              // ROM row
    CHECK(itemext_read(&g_itemext, ITEMEXT_K_STAT0, 150, &v) == 0);              // ROM ids stay ROM
    CHECK(itemext_read(&g_itemext, ITEMEXT_K_STAT0 + 2, 150, &v) == 0);          // other columns: ROM
    CHECK(itemext_read(&g_itemext, ITEMEXT_K_STAT0, 230, &v) == 1 && v == 0);    // undefined new id
    CHECK(itemext_read(&g_itemext, ITEMEXT_K_TYPE, 201, &v) == 1 && v == 0);
    CHECK(itemext_read(&g_itemext, ITEMEXT_K_TYPE, 202, &v) == 1 && v == ITEMEXT_TYPE_DEFAULT);
    CHECK(itemext_text(&g_itemext, ITEMEXT_TEXT_BASE, &v) == 1 && v == 'N');
    CHECK(itemext_text(&g_itemext, ITEMEXT_TEXT_BASE + 9, &v) == 1 && v == 0);
    CHECK(itemext_text(&g_itemext, ITEMEXT_TEXT_BASE + 17, &v) == 0);
    // the value table is served for plain reads at 07:C610 + 2 * id (the shop list prints through such a pointer)
    CHECK(itemext_text(&g_itemext, 0xC610 + 2 * 201, &v) == 1 && v == (1234 & 0xff));
    CHECK(itemext_text(&g_itemext, 0xC610 + 2 * 201 + 1, &v) == 1 && v == (1234 >> 8));
    CHECK(itemext_text(&g_itemext, 0xC610 + 2 * 202, &v) == 1 && v == 50);
    CHECK(itemext_text(&g_itemext, 0xC610 + 2 * 203, &v) == 0);
    CHECK(itemext_kind(0xCACA) == ITEMEXT_K_ROM && itemext_kind(0xC479) == ITEMEXT_K_ROM);
    // no description: the pointer is an empty string
    CHECK(itemext_desc_ptr(&g_itemext, 201) == ITEMEXT_TEXT_BASE + 10);
    CHECK(itemext_text(&g_itemext, itemext_desc_ptr(&g_itemext, 201), &v) == 1 && v == 0);
    CHECK(itemext_desc_ptr(&g_itemext, 200) == 0 && itemext_desc_ptr(&g_itemext, 203) == 0);

    // a later mod can change one cell of an existing new item
    t = tsv("201\t\t\t\t\t\t\t\t\t\t\t3\n");
    CHECK(itemext_split(t, "m2/items.tsv", &rest, err, sizeof err) == 0);
    free(rest);
    free(t);
    CHECK(itemext_finalize(&g_itemext, err, sizeof err) == 0 && g_itemext.type[0] == 3 && g_itemext.value[0] == 1234);

    // descriptions: markup, kept after the name; a later mod can replace it; the text window must hold all
    itemext_reset();
    t = strdup("id\tname\tvalue\tstr\tint\tres_physical\tres_fire\tres_cold\tres_lightning\tres_black\tres_white\tdescription\n"
               "201\tAB\t1\t0\t0\t0\t0\t0\t0\t0\t0\tHello{NL}Go\n"
               "202\tCD\t1\t0\t0\t0\t0\t0\t0\t0\t0\t\n");
    CHECK(itemext_split(t, "m/items.tsv", &rest, err, sizeof err) == 0);
    free(rest);
    free(t);
    CHECK(itemext_finalize(&g_itemext, err, sizeof err) == 0);
    uint16_t dp = itemext_desc_ptr(&g_itemext, 201);
    CHECK(dp == ITEMEXT_TEXT_BASE + 3);
    CHECK(itemext_text(&g_itemext, dp, &v) == 1 && v == 'H');
    CHECK(itemext_text(&g_itemext, dp + 5, &v) == 1 && v != 0);               // the newline code is not END
    CHECK(itemext_text(&g_itemext, dp + g_itemext.desclen[0], &v) == 1 && v == 0);
    CHECK(g_itemext.ptr[1] == dp + g_itemext.desclen[0] + 1);
    t = strdup("id\tname\tvalue\tstr\tint\tres_physical\tres_fire\tres_cold\tres_lightning\tres_black\tres_white\tdescription\n"
               "201\t\t\t\t\t\t\t\t\t\t\tNew text\n");
    CHECK(itemext_split(t, "m2/items.tsv", &rest, err, sizeof err) == 0);
    free(rest);
    free(t);
    CHECK(itemext_finalize(&g_itemext, err, sizeof err) == 0);
    CHECK(itemext_text(&g_itemext, itemext_desc_ptr(&g_itemext, 201), &v) == 1 && v == 'N');
    // description on an original row, an unknown code and an overlong text are errors
    itemext_reset();
    t = strdup("id\tname\tvalue\tstr\tint\tres_physical\tres_fire\tres_cold\tres_lightning\tres_black\tres_white\tdescription\n"
               "5\t\t\t\t\t\t\t\t\t\t\tx\n");
    CHECK(itemext_split(t, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, "m/items.tsv:2:") && strstr(err, "description"));
    free(t);
    itemext_reset();
    char big[400];
    strcpy(big, "id\tname\tvalue\tstr\tint\tres_physical\tres_fire\tres_cold\tres_lightning\tres_black\tres_white\tdescription\n201\tA\t1\t0\t0\t0\t0\t0\t0\t0\t0\t");
    for (int i = 0; i < ITEMEXT_DESC_MAX + 1; i++) strcat(big, "x");
    strcat(big, "\n");
    CHECK(itemext_split(big, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, "m/items.tsv:2:") && strstr(err, "description"));
    itemext_reset();
    // the window holds 845 bytes of names and descriptions: 6 items of 150 do not fit
    {
        char *b = malloc(4000);
        strcpy(b, "id\tname\tvalue\tstr\tint\tres_physical\tres_fire\tres_cold\tres_lightning\tres_black\tres_white\tdescription\n");
        for (int i = 0; i < 6; i++) {
            char row[300];
            int n = sprintf(row, "%d\tA\t1\t0\t0\t0\t0\t0\t0\t0\t0\t", 201 + i);
            for (int k = 0; k < 150; k++) row[n++] = 'x';
            row[n++] = '\n'; row[n] = 0;
            strcat(b, row);
        }
        CHECK(itemext_split(b, "m/items.tsv", &rest, err, sizeof err) == 0);
        free(rest);
        CHECK(itemext_finalize(&g_itemext, err, sizeof err) == -1 && strstr(err, "do not fit"));
        free(b);
    }

    // errors name file:line
    itemext_reset();
    t = tsv("201\tA\t1\t0\t0\t0\t0\t0\t0\t0\t0\t\n255\tB\t1\t0\t0\t0\t0\t0\t0\t0\t0\t\n");
    CHECK(itemext_split(t, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, "m/items.tsv:3:") && strstr(err, "255"));
    free(t);
    itemext_reset();
    t = strdup("id\tname\tvalue\n201\tA\t1\n");        // columns missing
    CHECK(itemext_split(t, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, "m/items.tsv:2:") && strstr(err, "'str'"));
    free(t);
    itemext_reset();
    t = tsv("201\t\t1\t0\t0\t0\t0\t0\t0\t0\t0\t\n");   // empty name
    CHECK(itemext_split(t, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, "m/items.tsv:2:") && strstr(err, "'name'"));
    free(t);
    itemext_reset();
    t = tsv("201\tA\t70000\t0\t0\t0\t0\t0\t0\t0\t0\t\n");
    CHECK(itemext_split(t, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, "m/items.tsv:2:") && strstr(err, "value"));
    free(t);
    itemext_reset();
    t = tsv("201\tA\t1\t0\t0\t0\t0\t0\t0\t0\t0\t13\n");
    CHECK(itemext_split(t, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, "m/items.tsv:2:") && strstr(err, "type"));
    free(t);
    itemext_reset();
    t = tsv("5\tA\t1\t0\t0\t0\t0\t0\t0\t0\t0\t4\n");
    CHECK(itemext_split(t, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, "m/items.tsv:2:") && strstr(err, "type"));
    free(t);

    // like (OGRE-75): a template original item id 1..200 for new items
    itemext_reset();
    t = strdup("id\tname\tvalue\tstr\tint\tres_physical\tres_fire\tres_cold\tres_lightning\tres_black\tres_white\tlike\n"
               "201\tAB\t1\t0\t0\t0\t0\t0\t0\t0\t0\t166\n"
               "202\tCD\t1\t0\t0\t0\t0\t0\t0\t0\t0\t\n");
    CHECK(itemext_split(t, "m/items.tsv", &rest, err, sizeof err) == 0 && rest && !strstr(rest, "like") && !strstr(rest, "166"));
    free(rest);
    free(t);
    CHECK(itemext_finalize(&g_itemext, err, sizeof err) == 0);
    CHECK(itemext_like(&g_itemext, 201) == 166 && itemext_like(&g_itemext, 202) == 0 && itemext_like(&g_itemext, 203) == 0 &&
          itemext_like(&g_itemext, 5) == 0);
    {   // a later mod changes the template of an existing new item
        t = strdup("id\tlike\n201\t1\n");
        CHECK(itemext_split(t, "m2/items.tsv", &rest, err, sizeof err) == 0);
        free(rest);
        free(t);
        CHECK(itemext_like(&g_itemext, 201) == 1);
    }
    static const char *const bad[] = { "0", "201", "256", "abc", "-3", "1.5" };
    for (int i = 0; i < 6; i++) {
        itemext_reset();
        char row[200];
        snprintf(row, sizeof row, "id\tname\tvalue\tstr\tint\tres_physical\tres_fire\tres_cold\tres_lightning\tres_black\tres_white\tlike\n"
                 "201\tA\t1\t0\t0\t0\t0\t0\t0\t0\t0\t%s\n", bad[i]);
        CHECK(itemext_split(row, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, "m/items.tsv:2:") && strstr(err, "'like'"));
    }
    itemext_reset();
    t = strdup("id\tname\tvalue\tlike\n5\tA\t1\t4\n");
    CHECK(itemext_split(t, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, "m/items.tsv:2:") && strstr(err, "'like'"));
    free(t);

    // effect + amount (OGRE-85)
    {
        static const char *H = "id\tname\tvalue\tstr\tint\tres_physical\tres_fire\tres_cold\tres_lightning\tres_black\tres_white\teffect\tamount\tlike\n";
        static const char *R = "\tA\t1\t0\t0\t0\t0\t0\t0\t0\t0\t";
        struct { const char *cells; const char *want; } bad[] = {      // cells after the stats: effect, amount, like
            {"nonsense\t5\t", "m/items.tsv:2: column 'effect': 'nonsense' is not an effect kind"},
            {"heal_hp\t0\t", "m/items.tsv:2: column 'amount': '0' is not a number in 1..255"},
            {"heal_hp\t256\t", "m/items.tsv:2: column 'amount': '256'"},
            {"heal_hp\tx\t", "m/items.tsv:2: column 'amount': 'x'"},
            {"heal_hp\t\t", "m/items.tsv:2: new item 201 has an 'effect' and needs an 'amount'"},
            {"\t5\t", "m/items.tsv:2: new item 201 has an 'amount' without an 'effect'"},
            {"heal_hp\t5\t166", "m/items.tsv:2: new item 201 has both 'like' and 'effect'"},
            {"cure\t5\t", "m/items.tsv:2: new item 201: effect 'cure' has no amount"},       // OGRE-87
            {"revive\t1\t", "m/items.tsv:2: new item 201: effect 'revive' has no amount"},
            {"cure\t\t165", "m/items.tsv:2: new item 201 has both 'like' and 'effect'"},
        };
        for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
            char row[512];
            itemext_reset();
            snprintf(row, sizeof row, "%s201%s%s\n", H, R, bad[i].cells);
            CHECK(itemext_split(row, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, bad[i].want));
        }
        char row[512];
        itemext_reset();
        snprintf(row, sizeof row, "%s201%sheal_hp\t37\t\n202%sraise_str\t7\t\n203%s\t\t5\n", H, R, R, R);
        CHECK(itemext_split(row, "m/items.tsv", &rest, err, sizeof err) == 0 && rest && !strstr(rest, "heal_hp") && !strstr(rest, "effect"));
        free(rest);
        CHECK(itemext_finalize(&g_itemext, err, sizeof err) == 0);
        int tpl = 0, amt = 0, amx = 0;
        CHECK(itemext_effect(&g_itemext, 201, &tpl, &amt, &amx) == 1 && tpl == 166 && amt == 37);
        CHECK(itemext_effect(&g_itemext, 202, &tpl, &amt, &amx) == 2 && tpl == 159 && amt == 7);
        CHECK(itemext_effect(&g_itemext, 203, &tpl, &amt, &amx) == 0 && itemext_like(&g_itemext, 203) == 5);
        // kinds without an amount (OGRE-87)
        itemext_reset();
        snprintf(row, sizeof row, "%s201%shp_up\t\t\n202%scure\t\t\n203%srevive\t\t\n", H, R, R, R);
        CHECK(itemext_split(row, "m/items.tsv", &rest, err, sizeof err) == 0);
        free(rest);
        CHECK(itemext_finalize(&g_itemext, err, sizeof err) == 0);
        CHECK(itemext_effect(&g_itemext, 201, &tpl, &amt, &amx) == 8 && tpl == 158 && amt == 0);
        CHECK(itemext_effect(&g_itemext, 202, &tpl, &amt, &amx) == 9 && tpl == 165);
        CHECK(itemext_effect(&g_itemext, 203, &tpl, &amt, &amx) == 10 && tpl == 167);
        // lower_* kinds (OGRE-94): an amount, the template of the matching raise_* kind
        itemext_reset();
        snprintf(row, sizeof row, "%s201%slower_str\t4\t\n202%slower_luk\t255\t\n", H, R, R);
        CHECK(itemext_split(row, "m/items.tsv", &rest, err, sizeof err) == 0 && rest && !strstr(rest, "lower_"));
        free(rest);
        CHECK(itemext_finalize(&g_itemext, err, sizeof err) == 0);
        CHECK(itemext_effect(&g_itemext, 201, &tpl, &amt, &amx) == 11 && tpl == 159 && amt == 4);
        CHECK(itemext_effect(&g_itemext, 202, &tpl, &amt, &amx) == 16 && tpl == 164 && amt == 255);
        // ranges (OGRE-111): raise_* and lower_* take `A..B`; a single number is fixed (amount_max == amount)
        itemext_reset();
        snprintf(row, sizeof row, "%s201%sraise_str\t5..10\t\n202%slower_luk\t3..3\t\n203%sraise_int\t7\t\n204%slower_agi\t1..255\t\n", H, R, R, R, R);
        CHECK(itemext_split(row, "m/items.tsv", &rest, err, sizeof err) == 0 && rest);
        free(rest);
        CHECK(itemext_finalize(&g_itemext, err, sizeof err) == 0);
        CHECK(itemext_effect(&g_itemext, 201, &tpl, &amt, &amx) == 2 && tpl == 159 && amt == 5 && amx == 10);
        CHECK(itemext_effect(&g_itemext, 202, &tpl, &amt, &amx) == 16 && tpl == 164 && amt == 3 && amx == 3);
        CHECK(itemext_effect(&g_itemext, 203, &tpl, &amt, &amx) == 4 && amt == 7 && amx == 7);
        CHECK(itemext_effect(&g_itemext, 204, &tpl, &amt, &amx) == 12 && amt == 1 && amx == 255);
        {
            static const struct { const char *cells; const char *want; } rbad[] = {
                {"heal_hp\t5..10\t", "m/items.tsv:2: new item 201: effect 'heal_hp' takes one amount, not a range"},
                {"raise_str\t10..5\t", "m/items.tsv:2: column 'amount': '10..5' is a range with the first number above the second"},
                {"raise_str\t0..5\t", "m/items.tsv:2: column 'amount': '0..5' is not a range A..B of numbers in 1..255"},
                {"raise_str\t5..256\t", "m/items.tsv:2: column 'amount': '5..256' is not a range"},
                {"lower_str\t5..\t", "m/items.tsv:2: column 'amount': '5..' is not a range"},
                {"lower_str\ta..5\t", "m/items.tsv:2: column 'amount': 'a..5' is not a range"},
                {"cure\t5..6\t", "m/items.tsv:2: new item 201: effect 'cure' has no amount"},
            };
            for (size_t i = 0; i < sizeof rbad / sizeof *rbad; i++) {
                itemext_reset();
                snprintf(row, sizeof row, "%s201%s%s\n", H, R, rbad[i].cells);
                CHECK(itemext_split(row, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, rbad[i].want));
            }
        }
        {
            static const struct { const char *cells; const char *want; } lbad[] = {
                {"lower_str\t\t", "m/items.tsv:2: new item 201 has an 'effect' and needs an 'amount'"},
                {"lower_agi\t0\t", "m/items.tsv:2: column 'amount': '0' is not a number in 1..255"},
                {"lower_int\t256\t", "m/items.tsv:2: column 'amount': '256' is not a number in 1..255"},
                {"lower_cha\t5\t164", "m/items.tsv:2: new item 201 has both 'like' and 'effect'"},
            };
            for (size_t i = 0; i < sizeof lbad / sizeof *lbad; i++) {
                itemext_reset();
                snprintf(row, sizeof row, "%s201%s%s\n", H, R, lbad[i].cells);
                CHECK(itemext_split(row, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, lbad[i].want));
            }
        }
        {
            char r2[512];
            snprintf(r2, sizeof r2, "id\tname\tvalue\teffect\n");
            itemext_reset();
            snprintf(r2, sizeof r2, "%s201%sall_heal\t\t\n", H, R);
            CHECK(itemext_split(r2, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, "'all_heal' is not an effect kind"));
        }
        // an original row cannot have an effect
        itemext_reset();
        snprintf(row, sizeof row, "id\tname\tvalue\teffect\tamount\n5\tA\t1\theal_hp\t5\n");
        CHECK(itemext_split(row, "m/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, "m/items.tsv:2:") && strstr(err, "'effect'"));
        // a later partial row that adds a like to an item with an effect is an error
        itemext_reset();
        snprintf(row, sizeof row, "%s201%sheal_hp\t37\t\n", H, R);
        CHECK(itemext_split(row, "m/items.tsv", &rest, err, sizeof err) == 0);
        free(rest);
        snprintf(row, sizeof row, "id\tlike\n201\t166\n");
        CHECK(itemext_split(row, "n/items.tsv", &rest, err, sizeof err) == -1 && strstr(err, "n/items.tsv:2:") && strstr(err, "'like' and 'effect'"));
    }
    itemext_reset();

    // gaps and overflow
    itemext_reset();
    t = tsv("203\tA\t1\t0\t0\t0\t0\t0\t0\t0\t0\t\n");
    CHECK(itemext_split(t, "m/items.tsv", &rest, err, sizeof err) == 0);
    free(rest);
    free(t);
    CHECK(itemext_finalize(&g_itemext, err, sizeof err) == -1 && strstr(err, "item 201"));
    itemext_reset();
    {
        char rows[8192] = "";
        for (int i = 0; i < 54; i++) {
            char r[200];
            snprintf(r, sizeof r, "%d\t%032d\t1\t0\t0\t0\t0\t0\t0\t0\t0\t\n", 201 + i, i);
            strcat(rows, r);
        }
        t = tsv(rows);
        CHECK(itemext_split(t, "m/items.tsv", &rest, err, sizeof err) == 0);
        free(rest);
        free(t);
        CHECK(itemext_finalize(&g_itemext, err, sizeof err) == -1 && strstr(err, "m/items.tsv:") && strstr(err, "do not fit"));
    }
    itemext_reset();
    return g_failures != 0;
}
