// Event script listing: synthetic bank 07 image (no game data).
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "mod/mod.h"
#include "res/events.h"
#include "res/fsutil.h"

#define IMG 0x40000u
#define OFF 0x30000u

static void w16(uint8_t *img, unsigned addr, unsigned v) {
    img[OFF + addr] = (uint8_t)v;
    img[OFF + addr + 1] = (uint8_t)(v >> 8);
}

// Tables at the documented addresses: stages 0 and 1 have their own one-entry lists, stages 2..29 share one.
static uint8_t *make_image(void) {
    uint8_t *img = calloc(1, IMG);
    for (int i = 0; i < 30; i++) {
        w16(img, 0x8782 + 2 * i, 0x88E4);
        w16(img, 0x87BE + 2 * i, 0x88E4);
        w16(img, 0x84AE + 2 * i, i == 0 ? 0x877C : i == 1 ? 0x877E : 0x8780);
        w16(img, 0x87FA + 2 * i, i == 0 ? 0x88DE : i == 1 ? 0x88E0 : 0x88E2);
    }
    for (int i = 0; i < 22; i++) w16(img, 0xB950 + 2 * i, 0xB97C);
    return img;
}

static const char *const SCRIPTS =
    "; test\nregion A\nLstart:\n    if_not_flag 214 Lb\n    set_flag 215\n    set_flag 115\n    set_flag 2FF\n"
    "    op_42 2F\n    say 1\n    nop 5B\n    add_goth 1000\n    op_10 05 Lb\n    op_12 1234 5678 Lb\n    op_14 Lb\n"
    "    op_45 01 02\n    op_4D ABCD\n    op_08\n    jump Lc\nLb:\n    say 160\n    end\nLc:\n    end_flag\n    db 00 FF\n"
    "region B\nLsp:\n    say 1 ; hi\n    end\n";

// Full listing: SCRIPTS plus the tables section.
static char *listing(void) {
    size_t cap = 16384;
    char *s = malloc(cap);
    strcpy(s, SCRIPTS);
    strcat(s, "tables\n");
    char line[80];
    for (int i = 0; i < 30; i++) { snprintf(line, sizeof line, "stage_start %d Lstart\nstage_script2 %d Lb\n", i, i); strcat(s, line); }
    for (int i = 0; i < 30; i++) {
        snprintf(line, sizeof line, "town %d 0 Lstart\nlist2 %d 0 Lc\n", i, i);
        strcat(s, line);
    }
    for (int i = 0; i < 22; i++) { snprintf(line, sizeof line, "special %d Lsp\n", i); strcat(s, line); }
    return s;
}

static char *repl(const char *s, const char *from, const char *to) {
    const char *p = strstr(s, from);
    char *r = malloc(strlen(s) + strlen(to) + 1);
    if (!p) { strcpy(r, s); return r; }
    memcpy(r, s, (size_t)(p - s));
    strcpy(r + (p - s), to);
    strcat(r, p + strlen(from));
    return r;
}

// Apply text to a copy of the base image; returns the result code and the image.
static int apply(const uint8_t *base, const char *text, uint8_t **out, char *err) {
    uint8_t *img = malloc(IMG);
    memcpy(img, base, IMG);
    size_t sz = IMG;
    int rc = events_from_text(text, &img, &sz, "t.txt", err, 300);
    if (rc != 0) CHECK(!memcmp(img, base, IMG));   // unchanged on error
    *out = img;
    return rc;
}

static int fails(const uint8_t *base, const char *text, const char *needle) {
    uint8_t *o;
    char err[300] = "";
    int rc = apply(base, text, &o, err);
    free(o);
    if (rc == 0 || !strstr(err, needle)) fprintf(stderr, "wanted '%s', got rc=%d '%s'\n", needle, rc, err);
    return rc != 0 && strstr(err, needle) != NULL && strstr(err, "t.txt") != NULL;
}

static unsigned rd(const uint8_t *img, unsigned addr) { return img[OFF + addr] | (unsigned)img[OFF + addr + 1] << 8; }

int main(int argc, char **argv) {
    (void)argc;
    char err[300];
    uint8_t *base = make_image(), *a, *b, *c;
    char *txt = listing();
    CHECK(apply(base, txt, &a, err) == 0);
    static const uint8_t want[] = { 0x1F, 0x14, 0x02, 0x23, 0x59, 0x15, 0x58, 0x15, 0x59, 0xFF, 0x42, 0x2F, 0x60, 0x5B,
        0x0A, 0xE8, 0x03, 0x00, 0x00, 0x10, 0x05, 0x11, 0x12, 0x34, 0x12, 0x78, 0x56, 0x0B, 0x14, 0x09, 0x45, 0x01,
        0x02, 0x4D, 0xCD, 0xAB, 0x08, 0x01, 0x02, 0xFF, 0x00, 0x5A, 0x00, 0xFF };
    CHECK(!memcmp(a + OFF + 0x88E4, want, sizeof want));
    CHECK(!memcmp(a + OFF + 0xB97C, "\x60\x00", 2));
    // tables
    CHECK(rd(a, 0x8782) == 0x88E4 && rd(a, 0x87BE + 58) == 0x890B && rd(a, 0x877C) == 0x88E4 && rd(a, 0x8780) == 0x88E4);
    CHECK(rd(a, 0x88DE) == 0x890D && rd(a, 0x88E2) == 0x890D && rd(a, 0xB950 + 42) == 0xB97C);

    // export then import reproduces the image; the text is stable
    char *t2, *t3;
    CHECK(events_to_text(a, IMG, &t2, err, sizeof err) == 0);
    CHECK(strstr(t2, "S88E4:") && strstr(t2, "if_not_flag 214 S890B") && strstr(t2, "add_goth 1000") &&
          strstr(t2, "set_flag 2FF") && strstr(t2, "if_goth_below 1234 5678 S890B") && strstr(t2, "town 29 0 S88E4") &&
          strstr(t2, "special 21 SB97C") && strstr(t2, "    db 00 FF"));
    CHECK(apply(base, t2, &b, err) == 0 && !memcmp(a, b, IMG));
    CHECK(events_to_text(b, IMG, &t3, err, sizeof err) == 0 && !strcmp(t2, t3));
    free(b); free(t3);

    // named opcodes: the names import to their opcode and export again; the old if_in_army names still import
    {
        static const char *const NM = "    take_item 8F\n    give_item 6A\n    give_item_99 9B\n    recruit 01\n    if_unit_leader 50 Lb\n"
            "    if_choice_nonzero Lb\n    if_stage_flag_of 01 Lb\n    if_char_in_unit 50 Lb\n    if_char_not_in_army 6A Lb\n"
            "    if_has_item 77 Lb\n    if_in_army 78 Lb\n    fade_palette_center 05\n    picture_center_pal 2F 05\n"
            "    show_wide_picture 470E\n    hide_wide_picture\n    play_scene_song\n";
        char *ne = repl(txt, "    op_08\n", NM);
        char *x1, *x2;
        CHECK(apply(base, ne, &b, err) == 0);
        static const uint8_t nb[] = { 0x05, 0x8F, 0x06, 0x6A, 0x54, 0x9B, 0x07, 0x01 };
        const uint8_t *q = b + OFF + 0x88E4 + 36;   // after the 36 bytes of SCRIPTS before op_08
        CHECK(!memcmp(q, nb, 8) && q[8] == 0x16 && q[9] == 0x50 && q[11] == 0x19 && q[13] == 0x22 && q[14] == 0x01);
        CHECK(events_to_text(b, IMG, &x1, err, sizeof err) == 0);
        CHECK(strstr(x1, "    take_item 8F\n") && strstr(x1, "    give_item_99 9B\n") && strstr(x1, "    recruit 01\n") &&
              strstr(x1, "    if_has_item 78 ") && strstr(x1, "    if_char_not_in_army 6A ") &&
              strstr(x1, "    picture_center_pal 2F 05\n") && strstr(x1, "    show_wide_picture 470E\n") &&
              strstr(x1, "    play_scene_song\n") && !strstr(x1, "if_in_army"));
        CHECK(apply(base, x1, &c, err) == 0 && !memcmp(c, b, IMG));
        CHECK(events_to_text(c, IMG, &x2, err, sizeof err) == 0 && !strcmp(x1, x2));
        free(c); free(x1); free(x2); free(b); free(ne);
    }
    // opcodes named in OGRE-63: each name gives the same bytes as its op_XX form, and the export uses the name
    {
        static const char *const NA = "    add_alignment 05\n    if_alignment_below 10 Lb\n    if_alignment_at_least 10 Lb\n    ask 0C\n"
            "    ask_retry 0C\n    if_lord_unit Lb\n    if_not_lord_unit Lb\n    if_boss_fought Lb\n    if_boss_not_fought Lb\n"
            "    if_lord_sprite_zero Lb\n    if_lord_sprite_nonzero Lb\n    if_cannot_recruit 01 Lb\n    if_can_recruit 01 Lb\n"
            "    if_dark Lb\n    if_not_dark Lb\n    clear_picture_area\n    find_random_item\n    nop_31\n    set_unit_sprite 02\n"
            "    begin_battle\n    scene_begin\n    credits\n    scene_end\n    end_hide_unit_b\n    end_remove_unit\n    end_hide_unit\n";
        static const char *const OP = "    op_0B 05\n    op_39 10 Lb\n    op_3A 10 Lb\n    op_04 0C\n    op_25 0C\n    op_14 Lb\n    op_15 Lb\n"
            "    op_1C Lb\n    op_1D Lb\n    op_32 Lb\n    op_33 Lb\n    op_34 01 Lb\n    op_35 01 Lb\n    op_36 Lb\n    op_37 Lb\n"
            "    op_3B\n    op_24\n    op_31\n    op_51 02\n    op_52\n    op_55\n    op_56\n    op_57\n    op_3C\n    op_38\n    op_08\n";
        char *n1 = repl(txt, "    op_08\n", NA), *n2 = repl(txt, "    op_08\n", OP), *x1;
        CHECK(apply(base, n1, &b, err) == 0 && apply(base, n2, &c, err) == 0 && !memcmp(b, c, IMG));
        CHECK(events_to_text(c, IMG, &x1, err, sizeof err) == 0);
        CHECK(strstr(x1, "    add_alignment 05\n") && strstr(x1, "    if_alignment_at_least 10 ") && strstr(x1, "    ask_retry 0C\n") &&
              strstr(x1, "    if_boss_fought ") && strstr(x1, "    if_can_recruit 01 ") && strstr(x1, "    begin_battle\n") &&
              strstr(x1, "    credits\n") && strstr(x1, "    end_remove_unit\n") && !strstr(x1, "op_0B") && !strstr(x1, "op_52"));
        free(x1); free(b); free(c); free(n1); free(n2);
    }
    // edit: change a say
    char *e = repl(txt, "say 160", "say 7");
    CHECK(apply(base, e, &b, err) == 0 && b[OFF + 0x890B] == 0x5F + 7 && b[OFF + 0x88E4] == 0x1F);
    free(b); free(e);
    // edit: add an item; later labels move, branches and tables follow
    e = repl(txt, "Lb:\n", "Lb:\n    nop 5C\n");
    CHECK(apply(base, e, &b, err) == 0);
    CHECK(b[OFF + 0x890B] == 0x5C && b[OFF + 0x890C] == 0xFF && b[OFF + 0x88E7] == 0x23 + 0 && b[OFF + 0x890A] == 0x03);
    CHECK(rd(b, 0x87BE) == 0x890B && rd(b, 0x88E2) == 0x890E);
    free(b); free(e);
    // edit: rename a label everywhere
    e = repl(txt, "Lc:", "Ltail:");
    char *e2 = repl(e, "jump Lc", "jump Ltail");
    free(e);
    e = e2;
    for (int i = 0; i < 40; i++) { e2 = repl(e, " Lc\n", " Ltail\n"); free(e); e = e2; }
    CHECK(apply(base, e, &b, err) == 0 && !memcmp(a, b, IMG));
    free(b); free(e);

    // errors (each leaves the image unchanged)
    e = repl(txt, "jump Lc", "jump Lnope");
    CHECK(fails(base, e, "unknown label 'Lnope'"));
    free(e);
    e = repl(txt, "op_45 01 02", "op_45 01");
    CHECK(fails(base, e, "takes 2 arguments, not 1"));
    free(e);
    e = repl(txt, "nop 5B", "frob 5B");
    CHECK(fails(base, e, "unknown opcode 'frob'"));
    free(e);
    e = repl(txt, "set_flag 2FF", "set_flag 300");
    CHECK(fails(base, e, "not in 0..2FF"));
    free(e);
    e = repl(txt, "say 160", "say 161");
    CHECK(fails(base, e, "1..160"));
    free(e);
    {   // branch out of range: pad between the first branch and its target
        char *pad = calloc(1, 4000);
        for (int i = 0; i < 130; i++) strcat(pad, "    nop 5B\n");
        strcat(pad, "    op_08\n");
        e = repl(txt, "    op_08\n", pad);
        CHECK(fails(base, e, "out of range"));
        free(e); free(pad);
        // region overflow
        pad = calloc(1, 60000);
        for (int i = 0; i < 800; i++) strcat(pad, "    db 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00\n");
        strcat(pad, "region B\n");
        e = repl(txt, "region B\n", pad);
        CHECK(fails(base, e, "region A is"));
        free(e); free(pad);
    }
    e = repl(txt, "special 3 Lsp\n", "");
    CHECK(fails(base, e, "missing: special 3"));
    free(e);
    e = repl(txt, "town 2 0 Lstart\n", "town 2 1 Lstart\n");
    CHECK(fails(base, e, "no entry 1"));
    free(e);
    e = repl(txt, "town 2 0 Lstart\n", "town 2 0 Lb\n");   // list shared with stages 3..29
    CHECK(fails(base, e, "shared"));
    free(e);
    e = repl(txt, "stage_start 4 Lstart\n", "stage_start 4 Lstart\nstage_start 4 Lstart\n");
    CHECK(fails(base, e, "duplicate"));
    free(e);
    e = repl(txt, "region B\n", "region A\n");
    CHECK(fails(base, e, "appears twice"));
    free(e);
    // error line numbers
    e = repl(txt, "nop 5B", "frob 5B");
    {
        uint8_t *o;
        CHECK(apply(base, e, &o, err) != 0 && strstr(err, "t.txt:10:"));
        free(o);
    }
    free(e);

    // partial overlays: single scripts by label on top of the current image
    {
        uint8_t *x, *y, *z;
        char *tx, *ty;
        // same size: only that script changes
        CHECK(apply(a, "script S890B\n    say 7\n    end\n", &x, err) == 0);
        CHECK(x[OFF + 0x890B] == 0x5F + 7 && x[OFF + 0x890C] == 0);
        x[OFF + 0x890B] = a[OFF + 0x890B];
        CHECK(!memcmp(x, a, IMG));
        free(x);
        // shorter: stays in place, padded
        CHECK(apply(a, "; one\nscript S890B\n    end\n", &x, err) == 0);
        CHECK(x[OFF + 0x890B] == 0 && x[OFF + 0x890C] == 0 && rd(x, 0x87BE + 58) == 0x890B && rd(x, 0x88E2) == 0x890D);
        free(x);
        // longer: later scripts move, tables and branches follow
        CHECK(apply(a, "script S890B\n    say 1\n    say 2\n    say 3\n    end\n", &x, err) == 0);
        CHECK(x[OFF + 0x890B] == 0x60 && x[OFF + 0x890E] == 0 && rd(x, 0x88E2) == 0x890F && rd(x, 0x87BE) == 0x890B);
        CHECK(x[OFF + 0x890F] == 0x5A && x[OFF + 0x88E7] == 0x23 + 0);   // if_not_flag branch is unchanged
        free(x);
        // new script plus a table line; the grown layout is packed
        CHECK(apply(a, "script S890D\n    end_flag\nscript Mynew\n    say 3\nloop:\n    jump loop\ntables\nstage_start 5 Mynew\n", &x, err) == 0);
        CHECK(rd(x, 0x8782 + 10) == 0x890E && x[OFF + 0x890D] == 0x5A && x[OFF + 0x890E] == 0x62 && x[OFF + 0x890F] == 1 &&
              x[OFF + 0x8910] == 0xFE && rd(x, 0x8782) == 0x88E4);
        free(x);
        // tables only: entries are repointed at existing scripts
        CHECK(apply(a, "tables\nstage_start 5 S890B\ntown 0 0 S890D\n", &x, err) == 0);
        CHECK(rd(x, 0x8782 + 10) == 0x890B && rd(x, 0x8782) == 0x88E4 && rd(x, 0x877C) == 0x890D);
        CHECK(!memcmp(x + OFF + 0x88E4, a + OFF + 0x88E4, 0x890D - 0x88E4));
        free(x);
        CHECK(fails(a, "tables\nstage_start 5 Nope\n", "t.txt:2: unknown label 'Nope'"));
        // two mods on different scripts both take effect (the second sees the image of the first)
        CHECK(apply(a, "script S890B\n    say 7\n    end\n", &x, err) == 0);
        CHECK(apply(x, "script S88E4\n    end\n", &y, err) == 0);
        CHECK(y[OFF + 0x88E4] == 0 && y[OFF + 0x890B] == 0x5F + 7);
        // the later mod wins on the same script
        CHECK(apply(y, "script S890B\n    say 9\n    end\n", &z, err) == 0 && z[OFF + 0x890B] == 0x5F + 9 && z[OFF + 0x88E4] == 0);
        free(x); free(y); free(z);
        // a script no table or branch reaches any more is dropped
        {
            char *p = malloc(8192);
            strcpy(p, "script S88E4\n    end\ntables\n");
            for (int i = 0; i < 30; i++) {
                char l[48];
                snprintf(l, sizeof l, "stage_script2 %d S88E4\n", i);
                strcat(p, l);
            }
            CHECK(apply(a, p, &x, err) == 0);
            CHECK(x[OFF + 0x88E4] == 0 && x[OFF + 0x890B] == 0 && x[OFF + 0x890C] == 0 && rd(x, 0x87BE + 8) == 0x88E4 && rd(x, 0x88E2) == 0x890D);
            free(x); free(p);
        }
        // partial result exports and re-imports as a full listing
        CHECK(apply(a, "script S890B\n    say 1\n    say 2\n    say 3\n    end\n", &x, err) == 0);
        CHECK(events_to_text(x, IMG, &tx, err, sizeof err) == 0 && apply(base, tx, &y, err) == 0);
        CHECK(events_to_text(y, IMG, &ty, err, sizeof err) == 0 && !strcmp(tx, ty));
        free(x); free(y); free(tx); free(ty);
        // errors name the partial file and line
        CHECK(fails(a, "script S890B\n    jump Lnope\n", "t.txt:2: unknown label 'Lnope'"));
        CHECK(fails(a, "script S890B\n    end\ntables\nstage_start 0 Nope\n", "t.txt:4: unknown label 'Nope'"));
        CHECK(fails(a, "script S9999\n    end\n", "t.txt:1: no script at S9999"));
        CHECK(fails(a, "script S890B\n    frob\n", "t.txt:2: unknown opcode"));
        CHECK(fails(a, "script S890B\n    end\nscript S890B\n    end\n", "t.txt:3: script S890B defined twice"));
        CHECK(fails(a, "script S890B B\n    end\n", "t.txt:1: script S890B lives in region A"));
        CHECK(fails(a, "script N\n    end\ntables\ntown 0 5 S88E4\n", "t.txt:4: town 0 has 1 entries, no entry 5"));
        // a new script that does not fit the regions goes to the overflow area (region C, 07:4400): not in the image
        {
            char *big = malloc(200000);
            strcpy(big, "script Big\n");
            for (int i = 0; i < 5000; i++) strcat(big, " nop 5B\n");
            strcat(big, "    say 4\n    end\ntables\nstage_start 3 Big\n");
            events_overflow_reset();
            CHECK(apply(a, big, &x, err) == 0);
            CHECK(g_events_overflow.len == 5002 && rd(x, 0x8782 + 6) == EVOVER_LO && g_events_overflow.data[0] == 0x5B &&
                  g_events_overflow.data[5000] == 0x5F + 4 && g_events_overflow.data[5001] == 0);
            CHECK(!memcmp(x + OFF + 0x88E4, a + OFF + 0x88E4, 0x890D - 0x88E4));   // the regions keep their scripts
            // the listing shows region C; a second mod changes another script and keeps the first mod's overflow
            CHECK(events_to_text(x, IMG, &tx, err, sizeof err) == 0 && strstr(tx, "\nregion C\n") && strstr(tx, "stage_start 3 S4400"));
            CHECK(apply(x, "script S890B\n    say 7\n    end\n", &y, err) == 0 && g_events_overflow.len == 5002 && rd(y, 0x8782 + 6) == EVOVER_LO);
            // a full listing re-imports it
            CHECK(apply(base, tx, &z, err) == 0 && g_events_overflow.len == 5002 && rd(z, 0x8782 + 6) == EVOVER_LO);
            free(x); free(y); free(z); free(tx);
            // a script grown past its slot moves to the overflow area when the packed regions do not fit; others stay
            strcpy(big, "script SB97C\n");
            for (int i = 0; i < 5000; i++) strcat(big, " nop 5B\n");
            strcat(big, "    end\n");
            events_overflow_reset();
            CHECK(apply(a, big, &x, err) == 0 && g_events_overflow.len == 5001 && rd(x, 0xB950) == EVOVER_LO &&
                  rd(x, 0xB950 + 42) == EVOVER_LO && rd(x, 0x88E2) == 0x890D && x[OFF + 0xB97C] == 0 && x[OFF + 0xB97D] == 0);
            free(x);
            // more than the overflow area holds is a true limit
            for (int i = 0; i < 7500; i++) strcat(big, " nop 5B\n");
            CHECK(fails(a, big, "overflow area"));
            events_overflow_reset();
            free(big);
        }
    }

    // [events] mod
    char root[1024], p[1200];
    snprintf(root, sizeof root, "%s.tmp", argv[0]);
    fs_rmtree(root);
    snprintf(p, sizeof p, "%s/m", root);
    fs_mkdir_p(p);
    snprintf(p, sizeof p, "%s/m/mod.ini", root);
    FILE *f = fopen(p, "wb");
    fputs("[mod]\nname = ev\n[events]\nfile = e.txt\n", f);
    fclose(f);
    e = repl(txt, "say 160", "say 9");
    snprintf(p, sizeof p, "%s/m/e.txt", root);
    f = fopen(p, "wb");
    fputs(e, f);
    fclose(f);
    free(e);
    c = malloc(IMG);
    memcpy(c, a, IMG);
    size_t sz = IMG;
    CHECK(mod_apply_all(root, NULL, 0, &c, &sz, NULL, err, sizeof err) == 0 && c[OFF + 0x890B] == 0x5F + 9);
    // bad listing: mod error names the mod file and line
    snprintf(p, sizeof p, "%s/m/e.txt", root);
    f = fopen(p, "wb");
    fputs("region A\n    frob\n", f);
    fclose(f);
    CHECK(mod_apply_all(root, NULL, 0, &c, &sz, NULL, err, sizeof err) != 0 && strstr(err, "mods/m/e.txt:2:") &&
          strstr(err, "unknown opcode") && c[OFF + 0x890B] == 0x5F + 9);
    snprintf(p, sizeof p, "%s/m/mod.ini", root);
    f = fopen(p, "wb");
    fputs("[events]\nname = x\n", f);
    fclose(f);
    CHECK(mod_apply_all(root, NULL, 0, &c, &sz, NULL, err, sizeof err) != 0 && strstr(err, "[events] needs 'file'"));
    fs_rmtree(root);
    free(c); free(a); free(t2); free(txt); free(base);
    return g_failures != 0;
}
