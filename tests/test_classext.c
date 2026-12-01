// New classes (OGRE-52): TSV split, finalize, lookups. No game data.
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/classext.h"

static const char *HDR = "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tname_kind\tpalette\tflags\tattack_front\n";

static char *tsv(const char *rows) {
    char *s = malloc(strlen(HDR) + strlen(rows) + 1);
    strcpy(s, HDR);
    strcat(s, rows);
    return s;
}

static int split(const char *rows, const char *label, char **rest, char *err) {
    char *t = tsv(rows);
    classext_reset();
    int rc = classext_split(t, label, rest, err, 300);
    free(t);
    return rc;
}

int main(void) {
    char err[300], *rest = NULL;
    CHECK(split("1\tFIGHTER\t100\t1\t2\t3\t4\t5\t6\t\t\t\t\t7\n"
                "126\tZOLA\t300\t50\t51\t52\t53\t54\t55\t12\t\t0x1234\t\t\n"
                "127\tBO\t99\t1\t2\t3\t4\t5\t6\t2\t0\t\t0\t\n", "m/classes.tsv", &rest, err) == 0);
    CHECK(rest && strstr(rest, "FIGHTER") && !strstr(rest, "ZOLA") && !strstr(rest, "base_class") && strstr(rest, "attack_front"));
    int lines = 0;
    for (char *p = rest; *p; p++) lines += *p == '\n';
    CHECK(lines == 4);
    free(rest);
    CHECK(classext_finalize(&g_classext, err, sizeof err) == 0 && g_classext.n == 2);
    CHECK(g_classext.hp[0] == 300 && g_classext.stat[0][0] == 50 && g_classext.stat[5][0] == 55 && g_classext.base_class[0] == 12);
    CHECK(g_classext.name_kind[0] == CLASSEXT_KIND_DEFAULT && g_classext.name_kind[1] == 0);
    CHECK(g_classext.has_palette[0] && g_classext.palette[0] == 0x1234 && !g_classext.has_palette[1]);
    CHECK(g_classext.ptr[0] == CLASSEXT_TEXT_BASE && g_classext.ptr[1] == CLASSEXT_TEXT_BASE + 5);
    uint8_t v;
    CHECK(classext_text(&g_classext, CLASSEXT_TEXT_BASE, &v) == 1 && v == 'Z');
    CHECK(classext_text(&g_classext, CLASSEXT_TEXT_BASE + 4, &v) == 1 && v == 0);
    CHECK(classext_text(&g_classext, CLASSEXT_TEXT_BASE + 8, &v) == 0 && classext_text(&g_classext, 0x8000, &v) == 0);
    CHECK(classext_index(&g_classext, 126) == 0 && classext_index(&g_classext, 127) == 1);
    CHECK(classext_index(&g_classext, 128) == -1 && classext_index(&g_classext, 125) == -1 && classext_index(&g_classext, 255) == -1);

    // a later mod changes one cell
    char *t = tsv("126\t\t301\t\t\t\t\t\t\t\t\t\t\t\n");
    CHECK(classext_split(t, "b/classes.tsv", &rest, err, sizeof err) == 0 && g_classext.hp[0] == 301 && g_classext.stat[0][0] == 50);
    free(rest);
    free(t);

    // errors name file:line
    CHECK(split("255\tX\t1\t1\t1\t1\t1\t1\t1\t1\t\t\t\t\n", "e.tsv", &rest, err) == -1 && strstr(err, "e.tsv:2:") && strstr(err, "255"));
    CHECK(split("126\tX\t1\t1\t1\t1\t1\t1\t1\t\t\t\t\t\n", "e.tsv", &rest, err) == -1 && strstr(err, "e.tsv:2:") && strstr(err, "'base_class'"));
    CHECK(split("126\tX\t1\t1\t1\t1\t1\t1\t1\t102\t\t\t\t\n", "e.tsv", &rest, err) == -1 && strstr(err, "base_class") && strstr(err, "1..101"));
    CHECK(split("126\tX\t1\t1\t1\t1\t1\t1\t1\t5\t3\t\t\t\n", "e.tsv", &rest, err) == -1 && strstr(err, "name_kind"));
    CHECK(split("126\tX\t1\t1\t1\t1\t1\t1\t1\t5\t\t\t1\t\n", "e.tsv", &rest, err) == -1 && strstr(err, "flags"));
    CHECK(split("126\tX\t1\t1\t1\t1\t1\t1\t1\t5\t\t\t\t9\n", "e.tsv", &rest, err) == 0);    // attack_front is an own column since OGRE-64
    free(rest);
    CHECK(g_classext.has_own[CLASSEXT_OWN_ATK_FRONT][0] && g_classext.own[CLASSEXT_OWN_ATK_FRONT][0] == 9);
    CHECK(split("126\tX\t1\t1\t1\t1\t1\t1\t\t5\t\t\t\t\n", "e.tsv", &rest, err) == -1 && strstr(err, "e.tsv:2:") && strstr(err, "'luk'"));
    CHECK(split("126\tX\t70000\t1\t1\t1\t1\t1\t1\t5\t\t\t\t\n", "e.tsv", &rest, err) == -1 && strstr(err, "'hp'"));
    CHECK(split("126\tX\t1\t300\t1\t1\t1\t1\t1\t5\t\t\t\t\n", "e.tsv", &rest, err) == -1 && strstr(err, "'str'"));
    CHECK(split("126\tTHIS NAME IS TOO LONG\t1\t1\t1\t1\t1\t1\t1\t5\t\t\t\t\n", "e.tsv", &rest, err) == -1 && strstr(err, "'name'"));
    CHECK(split("1\tF\t1\t1\t1\t1\t1\t1\t1\t5\t\t\t\t\n", "e.tsv", &rest, err) == -1 && strstr(err, "only exists for new classes"));
    // gap
    CHECK(split("127\tX\t1\t1\t1\t1\t1\t1\t1\t5\t\t\t\t\n", "e.tsv", &rest, err) == 0);
    free(rest);
    CHECK(classext_finalize(&g_classext, err, sizeof err) == -1 && strstr(err, "class 126 is not defined"));
    // missing column in the header
    classext_reset();
    CHECK(classext_split("id\tname\thp\n126\tX\t5\n", "n.tsv", &rest, err, sizeof err) == -1 && strstr(err, "n.tsv:2:") && strstr(err, "'str'"));
    classext_reset();
    // phase 2 columns: change_from, req_*, own growth and resistances
    classext_reset();
    {
        char *t2 = malloc(600);
        strcpy(t2, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tchange_from\treq_level\treq_ali_max\thp_per_level\tres_cold\n"
                   "126\tZOLA\t300\t50\t51\t52\t53\t54\t55\t12\t1 2 101\t4\t80\t9\t77\n"
                   "127\tBO\t99\t1\t2\t3\t4\t5\t6\t2\t\t\t\t\t\n");
        CHECK(classext_split(t2, "p2.tsv", &rest, err, sizeof err) == 0);
        free(rest);
        free(t2);
        CHECK(classext_finalize(&g_classext, err, sizeof err) == 0);
        const ClassExt *x = &g_classext;
        CHECK(x->change_from[0][0] == 0x06 && x->change_from[0][12] == 0x20 && x->change_from[1][0] == 0);
        CHECK(x->has_grow[0][0] && x->grow[0][0] == 9 && !x->has_grow[1][0] && !x->has_grow[0][1]);
        CHECK(x->has_res[2][0] && x->res[2][0] == 77 && !x->has_res[2][1]);
        CHECK(x->req[0][0] == 4 && x->req[2][0] == 80 && x->req[2][1] == 255 && x->req[1][0] == 0);
        CHECK(classext_req_ok(x, 0, 4, 0, 0) && !classext_req_ok(x, 0, 3, 0, 0) && !classext_req_ok(x, 0, 4, 81, 0));
    }
    classext_reset();
    {   // OGRE-61: own movement, weight, cost and cost_per_level
        char *t4 = malloc(400);
        strcpy(t4, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tmovement\tweight\tcost\tcost_per_level\n"
                   "126\tZOLA\t300\t50\t51\t52\t53\t54\t55\t12\t7\t250\t1234\t50\n"
                   "127\tBO\t99\t1\t2\t3\t4\t5\t6\t2\t\t\t\t\n");
        CHECK(classext_split(t4, "m.tsv", &rest, err, sizeof err) == 0);
        free(rest);
        CHECK(classext_finalize(&g_classext, err, sizeof err) == 0);
        const ClassExt *x = &g_classext;
        CHECK(x->has_own[0][0] && x->own[0][0] == 7 && x->own[1][0] == 250 && x->own[2][0] == 1234 && x->own[3][0] == 50);
        CHECK(!x->has_own[0][1] && !x->has_own[2][1]);
        strcpy(t4, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tmovement\n126\tX\t1\t1\t1\t1\t1\t1\t1\t5\t10\n");
        classext_reset();
        CHECK(classext_split(t4, "m2.tsv", &rest, err, sizeof err) == -1 && strstr(err, "movement") && strstr(err, "m2.tsv:2:"));
        free(t4);
    }
    classext_reset();
    {   // OGRE-81: own leader flag (0/1) and compatibility (0..255)
        char *t6 = malloc(400);
        strcpy(t6, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tleader\tcompatibility\n"
                   "126\tZOLA\t300\t50\t51\t52\t53\t54\t55\t1\t1\t77\n"
                   "127\tBO\t99\t1\t2\t3\t4\t5\t6\t2\t0\t\n"
                   "128\tCY\t99\t1\t2\t3\t4\t5\t6\t3\t\t255\n");
        CHECK(classext_split(t6, "m.tsv", &rest, err, sizeof err) == 0);
        free(rest);
        CHECK(classext_finalize(&g_classext, err, sizeof err) == 0);
        const ClassExt *x = &g_classext;
        CHECK(x->has_own[CLASSEXT_OWN_LEADER][0] && x->own[CLASSEXT_OWN_LEADER][0] == 1 && x->own[CLASSEXT_OWN_COMPAT][0] == 77);
        CHECK(x->has_own[CLASSEXT_OWN_LEADER][1] && x->own[CLASSEXT_OWN_LEADER][1] == 0 && !x->has_own[CLASSEXT_OWN_COMPAT][1]);
        CHECK(!x->has_own[CLASSEXT_OWN_LEADER][2] && x->own[CLASSEXT_OWN_COMPAT][2] == 255);
        strcpy(t6, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tleader\n126\tX\t1\t1\t1\t1\t1\t1\t1\t5\t2\n");
        classext_reset();
        CHECK(classext_split(t6, "m3.tsv", &rest, err, sizeof err) == -1 && strstr(err, "leader") && strstr(err, "0..1") && strstr(err, "m3.tsv:2:"));
        strcpy(t6, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tcompatibility\n126\tX\t1\t1\t1\t1\t1\t1\t1\t5\t256\n");
        classext_reset();
        CHECK(classext_split(t6, "m4.tsv", &rest, err, sizeof err) == -1 && strstr(err, "compatibility") && strstr(err, "0..255"));
        free(t6);
    }
    classext_reset();
    {   // OGRE-64: own attacks, attack counts and sprite sheets (sprite and map_sprite exist only for new classes)
        char *t5 = malloc(600);
        strcpy(t5, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tattack_front\tattack_back\tfront_count\tback_count\tsprite\tmap_sprite\n"
                   "126\tZOLA\t300\t50\t51\t52\t53\t54\t55\t12\t102\t66\t5\t6\t12\t13\n"
                   "127\tBO\t99\t1\t2\t3\t4\t5\t6\t2\t\t\t\t\t\t\n");
        CHECK(classext_split(t5, "m.tsv", &rest, err, sizeof err) == 0);
        free(rest);
        CHECK(classext_finalize(&g_classext, err, sizeof err) == 0);
        const ClassExt *x = &g_classext;
        CHECK(x->has_own[CLASSEXT_OWN_ATK_FRONT][0] && x->own[CLASSEXT_OWN_ATK_FRONT][0] == 102 && x->own[CLASSEXT_OWN_ATK_BACK][0] == 66);
        CHECK(x->own[CLASSEXT_OWN_FRONT_COUNT][0] == 5 && x->own[CLASSEXT_OWN_BACK_COUNT][0] == 6);
        CHECK(x->own[CLASSEXT_OWN_SPRITE][0] == 12 && x->own[CLASSEXT_OWN_MAPSPRITE][0] == 13);
        CHECK(!x->has_own[CLASSEXT_OWN_ATK_FRONT][1] && !x->has_own[CLASSEXT_OWN_SPRITE][1] && !x->has_own[CLASSEXT_OWN_FRONT_COUNT][1]);
        strcpy(t5, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tfront_count\n126\tX\t1\t1\t1\t1\t1\t1\t1\t5\t16\n");
        classext_reset();
        CHECK(classext_split(t5, "m3.tsv", &rest, err, sizeof err) == -1 && strstr(err, "front_count") && strstr(err, "m3.tsv:2:"));
        strcpy(t5, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tsprite\n126\tX\t1\t1\t1\t1\t1\t1\t1\t5\t66\n");
        classext_reset();
        CHECK(classext_split(t5, "m4.tsv", &rest, err, sizeof err) == -1 && strstr(err, "sprite") && strstr(err, "out of range"));
        // OGRE-69: sheets 50..65 and map sprites 52..61 are the new art of mods; map sprites 50 and 51 are not sprites
        strcpy(t5, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tsprite\tmap_sprite\n126\tX\t1\t1\t1\t1\t1\t1\t1\t5\t65\t61\n");
        classext_reset();
        CHECK(classext_split(t5, "m4.tsv", &rest, err, sizeof err) == 0);
        free(rest);
        CHECK(g_classext.own[CLASSEXT_OWN_SPRITE][0] == 65 && g_classext.own[CLASSEXT_OWN_MAPSPRITE][0] == 61);
        strcpy(t5, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tmap_sprite\n126\tX\t1\t1\t1\t1\t1\t1\t1\t5\t51\n");
        classext_reset();
        CHECK(classext_split(t5, "m4.tsv", &rest, err, sizeof err) == -1 && strstr(err, "map_sprite") && strstr(err, "not a sprite"));
        strcpy(t5, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tmap_sprite\n126\tX\t1\t1\t1\t1\t1\t1\t1\t5\t62\n");
        classext_reset();
        CHECK(classext_split(t5, "m4.tsv", &rest, err, sizeof err) == -1 && strstr(err, "out of range"));
        strcpy(t5, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tsprite\n1\tF\t1\t1\t1\t1\t1\t1\t1\t5\t3\n");
        classext_reset();
        CHECK(classext_split(t5, "m5.tsv", &rest, err, sizeof err) == -1 && strstr(err, "only exists for new classes"));
        free(t5);
    }
    classext_reset();
    {
        char *t3 = malloc(300);
        strcpy(t3, "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tchange_from\n126\tX\t1\t1\t1\t1\t1\t1\t1\t5\t1 110\n");
        classext_reset();
        CHECK(classext_split(t3, "e.tsv", &rest, err, sizeof err) == -1 && strstr(err, "change_from") && strstr(err, "e.tsv:2:"));
        free(t3);
    }
    classext_reset();
    // OGRE-83: change_to (ordered, regular or new ids) and new ids in change_from
    {
        const char *h = "id\tname\thp\tstr\tagi\tint\tcha\tali\tluk\tbase_class\tchange_from\tchange_to\n";
        char t[400];
        snprintf(t, sizeof t, "%s126\tA\t1\t1\t1\t1\t1\t1\t1\t5\t127\t4 127 2\n127\tB\t1\t1\t1\t1\t1\t1\t1\t5\t\t\n", h);
        CHECK(classext_split(t, "t.tsv", &rest, err, sizeof err) == 0);
        free(rest);
        CHECK(classext_finalize(&g_classext, err, sizeof err) == 0);
        const ClassExt *x = &g_classext;
        CHECK(x->has_change_to[0] && x->n_change_to[0] == 3 && x->change_to[0][0] == 4 && x->change_to[0][1] == 127 && x->change_to[0][2] == 2);
        CHECK(!x->has_change_to[1] && (x->change_from[0][127 >> 3] & (1 << (127 & 7))));
        classext_reset();
        snprintf(t, sizeof t, "%s126\tA\t1\t1\t1\t1\t1\t1\t1\t5\t\t4 128\n", h);   // 128 is not defined
        CHECK(classext_split(t, "u.tsv", &rest, err, sizeof err) == 0);
        free(rest);
        CHECK(classext_finalize(&g_classext, err, sizeof err) == -1 && strstr(err, "u.tsv:2") && strstr(err, "128"));
        classext_reset();
        snprintf(t, sizeof t, "%s126\tA\t1\t1\t1\t1\t1\t1\t1\t5\t\t4 110\n", h);   // 102..125 are not classes a mod can name
        CHECK(classext_split(t, "v.tsv", &rest, err, sizeof err) == -1 && strstr(err, "change_to") && strstr(err, "v.tsv:2:"));
    }
    classext_reset();
    {
        char *t = tsv("126\tZOLA\t300\t50\t51\t52\t53\t54\t55\t12\t\t0x1234\t\t\n");
        CHECK(classext_split(t, "a/classes.tsv", &rest, err, sizeof err) == 0);
        free(rest);
        free(t);
        CHECK(classext_finalize(&g_classext, err, sizeof err) == 0);
    }

    return g_failures != 0;
}
