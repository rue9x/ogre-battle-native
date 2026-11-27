// Ending selection rules (OGRE-60): the default rules against the original selector 05:B932 (the 13 cases of
// tests/run_ending_check.py, on a synthetic work RAM), the text form and its errors, and a changed rule.
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/endrules.h"

static uint8_t wram[0x20000];

// state: stage, items held (word slots at $157E), classes (unit slots from 90 on), Chaos Frame, alignment, charisma, sprite flag
static void setup(int stage, const int *items, int ni, const int *classes, int nc, int chaos, int ali, int cha, int sprite) {
    memset(wram, 0, sizeof wram);
    wram[0x15FC] = (uint8_t)stage;
    for (int i = 0; i < ni; i++) { wram[0x157E + 2 * i] = (uint8_t)items[i]; wram[0x157F + 2 * i] = 1; }
    for (int i = 0; i < nc; i++) wram[0x7BA + 90 + i] = (uint8_t)classes[i];
    wram[0x157C] = (uint8_t)chaos;
    wram[0x0C1A] = (uint8_t)ali;
    wram[0xF42C] = (uint8_t)cha;
    wram[0xF620] = (uint8_t)sprite;
}

int main(void) {
    char err[400];
    EndRules d;
    endrules_default(&d);
    CHECK(d.n == 13 && d.nkeys == 15 && !d.custom);

    static const int three[3] = { 186, 187, 7 };
    int all[15];
    for (int i = 0; i < 14; i++) all[i] = 186 + i;
    all[14] = 7;
    // The values of a fresh game: Chaos Frame 50, alignment 50, charisma 50 give score 100 (the 50..124 band), as in the
    // checks of docs/CAMPAIGN.md 4.6: they use 75 + 50 = 125 for the top band.
    struct { int n, stage; const int *it; int ni; int cl[2]; int nc; int chaos, ali, cha, sprite; } C[] = {
        { 6, 24, 0, 0, {0}, 0, 75, 50, 50, 1 },
        { 8, 24, 0, 0, {0}, 0, 0, 50, 50, 1 },
        { 10, 24, 0, 0, {0}, 0, 0, 0, 50, 1 },
        { 11, 24, 0, 0, {0}, 0, 0, 0, 0, 1 },
        { 9, 24, 0, 0, { 125 }, 1, 0, 0, 50, 1 },
        { 7, 24, 0, 0, { 99 }, 1, 0, 50, 50, 1 },
        { 3, 24, 0, 0, { 103 }, 1, 75, 50, 50, 0 },
        { 5, 24, 0, 0, {0}, 0, 75, 50, 50, 0 },
        { 4, 24, 0, 0, { 99 }, 1, 75, 50, 50, 1 },
        { 1, 24, three, 3, {0}, 0, 75, 50, 50, 0 },
        { 2, 24, three, 3, {0}, 0, 75, 50, 50, 1 },
        { 0, 24, all, 15, { 99, 103 }, 2, 75, 50, 50, 1 },
        { 12, 29, 0, 0, {0}, 0, 75, 50, 50, 1 },
    };
    for (size_t i = 0; i < sizeof C / sizeof C[0]; i++) {
        setup(C[i].stage, C[i].it, C[i].ni, C[i].cl, C[i].nc, C[i].chaos, C[i].ali, C[i].cha, C[i].sprite);
        CHECK(endrules_select(&d, wram) == C[i].n);
    }
    // the score: items count once (slot or carried), the sum wraps at 8 bits
    setup(24, three, 3, NULL, 0, 10, 20, 0, 1);
    CHECK(endrules_score(&d, wram) == 33);
    wram[0x7BA + 5] = 1; wram[0xF5BC + 5] = 188;       // carried by a unit
    wram[0x7BA + 6] = 0; wram[0xF5BC + 6] = 189;       // a slot without a unit does not count
    CHECK(endrules_score(&d, wram) == 34);
    wram[0x157C] = 250;
    CHECK(endrules_score(&d, wram) == ((34 - 10 + 250) & 0xff));
    // item 200 (ALL GEM) is not a key item
    setup(24, (const int[]){ 200 }, 1, NULL, 0, 0, 0, 0, 1);
    CHECK(endrules_score(&d, wram) == 0);

    // text round trip
    char *t = endrules_format(&d);
    CHECK(t != NULL);
    EndRules p;
    CHECK(endrules_parse(t, "d.tsv", &p, err, sizeof err) == 0);
    CHECK(p.custom && p.n == d.n && p.nkeys == d.nkeys && !memcmp(p.keys, d.keys, (size_t)d.nkeys));
    for (int i = 0; i < d.n; i++) {
        CHECK(p.r[i].ending == d.r[i].ending && p.r[i].stage == d.r[i].stage && p.r[i].score_min == d.r[i].score_min);
        CHECK(p.r[i].nitems == d.r[i].nitems && p.r[i].nclasses == d.r[i].nclasses && p.r[i].sprite == d.r[i].sprite);
        CHECK(p.r[i].cha_min == d.r[i].cha_min && p.r[i].cha_max == d.r[i].cha_max && p.r[i].score_max == d.r[i].score_max);
    }
    free(t);

    // a changed rule: the top band starts at 100
    const char *mod = "ending\tscore_min\tclasses\n"
                      "6\t100\t\n"
                      "3\t0\t7\n"
                      "2\t\t\n";
    EndRules m;
    CHECK(endrules_parse(mod, "m.tsv", &m, err, sizeof err) == 0 && m.n == 3);
    setup(24, NULL, 0, NULL, 0, 50, 50, 50, 1);
    CHECK(endrules_select(&m, wram) == 6);
    setup(24, NULL, 0, (const int[]){ 7 }, 1, 0, 50, 50, 1);
    CHECK(endrules_select(&m, wram) == 3);
    setup(24, NULL, 0, NULL, 0, 0, 50, 50, 1);
    CHECK(endrules_select(&m, wram) == 2);
    CHECK(m.nkeys == 15);                                  // keys not given: the default set

    // own key items
    const char *mod2 = "keys\t5,6\nending\titems\n4\t5,6\n1\t\n";
    EndRules k;
    CHECK(endrules_parse(mod2, "k.tsv", &k, err, sizeof err) == 0 && k.nkeys == 2);
    setup(24, (const int[]){ 5, 6 }, 2, NULL, 0, 0, 0, 0, 0);
    CHECK(endrules_score(&k, wram) == 2 && endrules_select(&k, wram) == 4);

    // errors name the file and line
    CHECK(endrules_parse("ending\n3\tx\n", "e.tsv", &m, err, sizeof err) != 0 && strstr(err, "e.tsv:1") && strstr(err, "unknown column"));
    CHECK(endrules_parse("ending\n30\n", "e.tsv", &m, err, sizeof err) != 0 && strstr(err, "e.tsv:2") && strstr(err, "0..21"));
    CHECK(endrules_parse("ending\tscore_min\n3\t300\n", "e.tsv", &m, err, sizeof err) != 0 && strstr(err, "e.tsv:2"));
    CHECK(endrules_parse("ending\tscore_min\tscore_max\n3\t90\t10\n4\t\t\n", "e.tsv", &m, err, sizeof err) != 0 && strstr(err, "above"));
    CHECK(endrules_parse("ending\tscore_min\n3\t10\n", "e.tsv", &m, err, sizeof err) != 0 && strstr(err, "last rule"));
    CHECK(endrules_parse("ending\titems\n3\t1,2,x\n4\t\n", "e.tsv", &m, err, sizeof err) != 0 && strstr(err, "items"));
    CHECK(endrules_parse("ending\tsprite\n3\t2\n4\t\n", "e.tsv", &m, err, sizeof err) != 0 && strstr(err, "sprite"));
    CHECK(endrules_parse("# nothing\n", "e.tsv", &m, err, sizeof err) != 0 && strstr(err, "no rules"));
    CHECK(endrules_parse("ending\n3\textra\n", "e.tsv", &m, err, sizeof err) != 0 && strstr(err, "columns"));
    return 0;
}
