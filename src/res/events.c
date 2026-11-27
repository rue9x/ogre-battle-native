#include "res/events.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/fsutil.h"

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    if (!err || !errlen) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

#define BANK_OFF 0x30000u   // file offset = BANK_OFF + addr
#define NSTAGE 30
#define NSPECIAL 22
#define T_START 0x8782u
#define T_SCRIPT2 0x87BEu
#define T_TOWN 0x84AEu
#define T_LIST2 0x87FAu
#define T_SPECIAL 0xB950u
#define LISTS_FIRST 0x84EAu
#define LISTS_END 0x88E4u
#define NREG 2

static const struct { char name; unsigned lo, hi; } REG[NREG] = { { 'A', 0x88E4, 0xB950 }, { 'B', 0xB97C, 0xBD44 } };

// Argument layout per opcode 0x00..0x5A: b byte, w word, r signed rel8 branch (last).
static const char *const SPEC[0x5B] = {
    "", "r", "b", "b", "b", "b", "b", "b", "", "b", "ww", "b", "b", "b", "b", "b",
    "br", "br", "wwr", "wwr", "r", "r", "br", "br", "r", "r", "br", "br", "r", "r", "wr", "wr",
    "r", "r", "br", "br", "", "b", "", "", "", "", "br", "br", "br", "br", "r", "r",
    "r", "", "r", "r", "br", "br", "r", "r", "", "br", "br", "", "", "b", "b", "b",
    "b", "b", "b", "b", "b", "bb", "bb", "bb", "bb", "bb", "bb", "bb", "bb", "w", "w", "",
    "", "b", "", "", "b", "", "", "", "b", "b", "",
};

static const struct { const char *name; int op; } NAMED[] = {
    { "end", 0x00 }, { "end_flag", 0x5A }, { "jump", 0x01 }, { "if_flag", 0x1E }, { "if_not_flag", 0x1F },
    { "if_stage_flag", 0x20 }, { "show_picture", 0x42 }, { "show_picture_left", 0x41 }, { "show_picture_right", 0x43 },
    { "show_picture_framed", 0x44 }, { "picture_left", 0x0C }, { "picture_center", 0x0D }, { "picture_right", 0x0E },
    { "picture_framed", 0x0F }, { "say_ext", 0x03 }, { "if_not_stage_flag", 0x21 }, { "hide_left", 0x26 },
    { "hide_center", 0x27 }, { "hide_right", 0x28 }, { "hide_framed", 0x29 }, { "add_chaos_frame", 0x09 },
    { "if_chaos_frame_below", 0x10 }, { "if_chaos_frame_at_least", 0x11 }, { "if_goth_below", 0x12 }, { "if_goth_at_least", 0x13 }, { "if_choice_0", 0x2E },
    { "if_choice_1", 0x2F }, { "if_choice_2", 0x30 },
    { "if_in_army", 0x1A }, { "if_not_in_army", 0x1B },   // old names of 1A/1B, still accepted
    { "if_has_item", 0x1A }, { "if_not_has_item", 0x1B },
    { "take_item", 0x05 }, { "give_item", 0x06 }, { "give_item_99", 0x54 }, { "recruit", 0x07 },
    { "if_unit_leader", 0x16 }, { "if_not_unit_leader", 0x17 },
    { "if_choice_zero", 0x18 }, { "if_choice_nonzero", 0x19 },
    { "if_stage_flag_of", 0x22 }, { "if_not_stage_flag_of", 0x23 },
    { "if_char_in_unit", 0x2A }, { "if_char_not_in_unit", 0x2B },
    { "if_char_in_army", 0x2C }, { "if_char_not_in_army", 0x2D },
    { "fade_palette_left", 0x3D }, { "fade_palette_center", 0x3E }, { "fade_palette_right", 0x3F },
    { "fade_palette_framed", 0x40 },
    { "picture_left_pal", 0x45 }, { "picture_center_pal", 0x46 }, { "picture_right_pal", 0x47 },
    { "picture_framed_pal", 0x48 },
    { "show_picture_left_pal", 0x49 }, { "show_picture_pal", 0x4A }, { "show_picture_right_pal", 0x4B },
    { "show_picture_framed_pal", 0x4C },
    { "show_wide_picture", 0x4D }, { "show_wide_picture_b", 0x4E }, { "hide_wide_picture", 0x4F },
    { "hide_wide_picture_b", 0x50 }, { "play_scene_song", 0x53 },
};

static int rd16(const uint8_t *p) { return p[0] | p[1] << 8; }
static int is_img_ok(size_t size) { return size >= BANK_OFF + 0x10000u; }

// ---- table layout (from the image) ----

typedef struct {
    unsigned start[NSTAGE], script2[NSTAGE], special[NSPECIAL];
    unsigned town[NSTAGE], list2[NSTAGE];   // list start addresses
    int ntown[NSTAGE], nlist2[NSTAGE];      // list lengths
} Tables;

static int cmp_u(const void *a, const void *b) {
    unsigned x = *(const unsigned *)a, y = *(const unsigned *)b;
    return x < y ? -1 : x > y;
}

static int tables_read(const uint8_t *img, size_t size, Tables *t, char *err, size_t errlen) {
    if (!is_img_ok(size)) { seterr(err, errlen, "image too small for bank 07"); return -1; }
    const uint8_t *b = img + BANK_OFF;
    unsigned bound[2 * NSTAGE + 5];
    int nb = 0;
    for (int i = 0; i < NSTAGE; i++) {
        t->start[i] = (unsigned)rd16(b + T_START + 2 * i);
        t->script2[i] = (unsigned)rd16(b + T_SCRIPT2 + 2 * i);
        t->town[i] = (unsigned)rd16(b + T_TOWN + 2 * i);
        t->list2[i] = (unsigned)rd16(b + T_LIST2 + 2 * i);
        if (t->town[i] < LISTS_FIRST || t->town[i] >= LISTS_END || t->list2[i] < LISTS_FIRST || t->list2[i] >= LISTS_END ||
            ((t->town[i] | t->list2[i]) & 1)) {
            seterr(err, errlen, "stage %d: list pointer outside 07:%04X..%04X", i, LISTS_FIRST, LISTS_END);
            return -1;
        }
        bound[nb++] = t->town[i];
        bound[nb++] = t->list2[i];
    }
    for (int i = 0; i < NSPECIAL; i++) t->special[i] = (unsigned)rd16(b + T_SPECIAL + 2 * i);
    bound[nb++] = T_START;
    bound[nb++] = T_SCRIPT2;
    bound[nb++] = T_LIST2;
    bound[nb++] = 0x8836;
    bound[nb++] = LISTS_END;
    qsort(bound, (size_t)nb, sizeof *bound, cmp_u);
    for (int i = 0; i < NSTAGE; i++)
        for (int k = 0; k < 2; k++) {
            unsigned s = k ? t->list2[i] : t->town[i], e = 0;
            for (int j = 0; j < nb; j++)
                if (bound[j] > s) { e = bound[j]; break; }
            int n = (int)(e - s) / 2;
            if (k) t->nlist2[i] = n; else t->ntown[i] = n;
        }
    return 0;
}

// ---- export ----

typedef struct { char *p; size_t n, cap; } SB;

static void sb_put(SB *s, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void sb_put(SB *s, const char *fmt, ...) {
    char tmp[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (s->n + (size_t)n + 1 > s->cap) {
        s->cap = (s->n + (size_t)n + 1) * 2;
        s->p = realloc(s->p, s->cap);
    }
    memcpy(s->p + s->n, tmp, (size_t)n + 1);
    s->n += (size_t)n;
}

enum { C_NONE, C_OP, C_ARG };

typedef struct {
    uint8_t cov[0x10000];
    uint8_t lbl[0x10000];
    uint8_t len[0x10000];
} Walk;

static int region_of(unsigned a) {
    for (int r = 0; r < NREG; r++)
        if (a >= REG[r].lo && a < REG[r].hi) return r;
    return -1;
}

static int op_len(int op) {
    if (op >= 0x5B) return 1;
    int n = 1;
    for (const char *s = SPEC[op]; *s; s++) n += *s == 'w' ? 2 : 1;
    return n;
}

static int walk_script(const uint8_t *b, Walk *w, unsigned start, char *err, size_t errlen) {
    unsigned *todo = malloc(sizeof(unsigned) * 0x4000);
    int nt = 0, rc = -1;
    if (!todo) { seterr(err, errlen, "out of memory"); return -1; }
    todo[nt++] = start;
    w->lbl[start] = 1;
    while (nt) {
        unsigned a = todo[--nt];
        int reg = region_of(a);
        if (reg < 0) { seterr(err, errlen, "script address %04X is outside the script regions", a); goto done; }
        for (;;) {
            if (region_of(a) != reg) { seterr(err, errlen, "script runs out of its region at %04X", a); goto done; }
            if (w->cov[a] == C_ARG) { seterr(err, errlen, "jump into the middle of an instruction at %04X", a); goto done; }
            if (w->cov[a] == C_OP) break;
            int op = b[a], n = op_len(op);
            if (region_of(a + (unsigned)n - 1) != reg) { seterr(err, errlen, "instruction at %04X runs out of its region", a); goto done; }
            for (int i = 0; i < n; i++)
                if (w->cov[a + (unsigned)i]) { seterr(err, errlen, "instruction at %04X overlaps another", a); goto done; }
            w->cov[a] = C_OP;
            w->len[a] = (uint8_t)n;
            for (int i = 1; i < n; i++) w->cov[a + (unsigned)i] = C_ARG;
            if (op < 0x5B && strchr(SPEC[op], 'r')) {
                unsigned tg = (unsigned)((int)(a + (unsigned)n) + (int8_t)b[a + (unsigned)n - 1]);
                w->lbl[tg & 0xFFFF] = 1;
                if (nt >= 0x4000) { seterr(err, errlen, "too many branches"); goto done; }
                todo[nt++] = tg & 0xFFFF;
            }
            if (op == 0x00 || op == 0x5A || op == 0x01) break;
            a += (unsigned)n;
        }
    }
    rc = 0;
done:
    free(todo);
    return rc;
}

static void put_item(SB *s, const uint8_t *b, unsigned a, int n) {
    int op = b[a];
    const uint8_t *p = b + a + 1;
    if (op >= 0x60) { sb_put(s, "    say %d\n", op - 0x5F); return; }
    if (op >= 0x5B) { sb_put(s, "    nop %02X\n", op); return; }
    if (op == 0x0A) {
        sb_put(s, "    add_goth %u\n", (unsigned)(rd16(p) | (unsigned)rd16(p + 2) << 16));
        return;
    }
    if (op == 0x02 || op == 0x58 || op == 0x59) {
        sb_put(s, "    set_flag %X\n", p[0] + (op == 0x02 ? 0 : op == 0x58 ? 0x100 : 0x200));
        return;
    }
    const char *name = NULL;
    for (size_t i = 0; i < sizeof NAMED / sizeof *NAMED; i++)
        if (NAMED[i].op == op) name = NAMED[i].name;
    if (name) sb_put(s, "    %s", name);
    else sb_put(s, "    op_%02X", op);
    for (const char *sp = SPEC[op]; *sp; sp++) {
        if (*sp == 'b') { sb_put(s, " %02X", *p); p++; }
        else if (*sp == 'w') { sb_put(s, op == 0x1E || op == 0x1F ? " %X" : " %04X", rd16(p)); p += 2; }
        else { sb_put(s, " S%04X", (unsigned)((int)(a + (unsigned)n) + (int8_t)*p) & 0xFFFF); p++; }
    }
    sb_put(s, "\n");
}

int events_to_text(const uint8_t *img, size_t size, char **text, char *err, size_t errlen) {
    Tables t;
    if (tables_read(img, size, &t, err, errlen) != 0) return -1;
    const uint8_t *b = img + BANK_OFF;
    Walk *w = calloc(1, sizeof *w);
    SB s = { 0 };
    if (!w) { seterr(err, errlen, "out of memory"); return -1; }
    int rc = -1;
    for (int i = 0; i < NSTAGE; i++) {
        unsigned e[2] = { t.start[i], t.script2[i] };
        for (int k = 0; k < 2; k++)
            if (walk_script(b, w, e[k], err, errlen) != 0) goto done;
        for (int k = 0; k < t.ntown[i]; k++)
            if (walk_script(b, w, (unsigned)rd16(b + t.town[i] + 2 * (unsigned)k), err, errlen) != 0) goto done;
        for (int k = 0; k < t.nlist2[i]; k++)
            if (walk_script(b, w, (unsigned)rd16(b + t.list2[i] + 2 * (unsigned)k), err, errlen) != 0) goto done;
    }
    for (int i = 0; i < NSPECIAL; i++)
        if (walk_script(b, w, t.special[i], err, errlen) != 0) goto done;
    sb_put(&s, "; Stage event scripts (docs/EVENTS.md). Edit items in place; labels are free names.\n"
               "; Each region must keep its size: A = %04X..%04X, B = %04X..%04X. Tables at the end name the script\n"
               "; of every stage, town and special entry; their number cannot change.\n",
           REG[0].lo, REG[0].hi - 1, REG[1].lo, REG[1].hi - 1);
    for (int r = 0; r < NREG; r++) {
        sb_put(&s, "\nregion %c\n", REG[r].name);
        for (unsigned a = REG[r].lo; a < REG[r].hi;) {
            if (w->cov[a] == C_OP) {
                if (w->lbl[a]) sb_put(&s, "S%04X:\n", a);
                put_item(&s, b, a, w->len[a]);
                a += w->len[a];
            } else {
                unsigned n = 0;
                sb_put(&s, "    db");
                while (a < REG[r].hi && !w->cov[a] && n < 16) { sb_put(&s, " %02X", b[a]); a++; n++; }
                sb_put(&s, "\n");
            }
        }
    }
    sb_put(&s, "\ntables\n");
    for (int i = 0; i < NSTAGE; i++) sb_put(&s, "stage_start %d S%04X\n", i, t.start[i]);
    for (int i = 0; i < NSTAGE; i++) sb_put(&s, "stage_script2 %d S%04X\n", i, t.script2[i]);
    for (int i = 0; i < NSTAGE; i++)
        for (int k = 0; k < t.ntown[i]; k++) sb_put(&s, "town %d %d S%04X\n", i, k, rd16(b + t.town[i] + 2 * (unsigned)k));
    for (int i = 0; i < NSTAGE; i++)
        for (int k = 0; k < t.nlist2[i]; k++) sb_put(&s, "list2 %d %d S%04X\n", i, k, rd16(b + t.list2[i] + 2 * (unsigned)k));
    for (int i = 0; i < NSPECIAL; i++) sb_put(&s, "special %d S%04X\n", i, t.special[i]);
    *text = s.p;
    rc = 0;
done:
    if (rc != 0) free(s.p);
    free(w);
    return rc;
}

// ---- import ----

typedef struct {
    uint8_t bytes[16];
    int len, region;
    unsigned addr;
    int line;
    char target[48];   // branch label (last byte) or empty
} Item;

typedef struct { char name[48]; unsigned addr; int line; } Label;

typedef struct {
    int kind;   // 0 start 1 script2 2 special 3 town 4 list2
    int a, b, line;
    char label[48];
} TEntry;

typedef struct {
    Item *items; int nitems, capi;
    Label *labels; int nlabels, capl;
    TEntry *tes; int ntes, capt;
} Prog;

static int hexval(const char *s, unsigned long max, unsigned long *out) {
    if (!*s) return -1;
    char *end;
    unsigned long v = strtoul(s, &end, 16);
    if (*end || strlen(s) > 8 || v > max) return -1;
    *out = v;
    return 0;
}

static int decval(const char *s, unsigned long max, unsigned long *out) {
    if (!*s) return -1;
    char *end;
    unsigned long long v = strtoull(s, &end, 10);
    if (*end || strlen(s) > 10 || v > max) return -1;
    *out = (unsigned long)v;
    return 0;
}

static int is_ident(const char *s) {
    if (!isalpha((unsigned char)*s) && *s != '_') return 0;
    for (; *s; s++)
        if (!isalnum((unsigned char)*s) && *s != '_') return 0;
    return 1;
}

#define FAIL(...) do { snprintf(err, errlen, "%s:%d: ", fname, line); \
    size_t _l = strlen(err); snprintf(err + _l, errlen - _l, __VA_ARGS__); return -1; } while (0)

// Parse one item line (tokens tok[0..nt)) of a region into *it.
static int parse_item(char **tok, int nt, Item *it, const char *fname, int line, char *err, size_t errlen) {
    const char *m = tok[0];
    int argc = nt - 1;
    unsigned long v;
    memset(it->bytes, 0, sizeof it->bytes);
    it->target[0] = 0;
    if (!strcmp(m, "db")) {
        if (argc < 1 || argc > 16) FAIL("db takes 1..16 bytes");
        for (int i = 0; i < argc; i++) {
            if (hexval(tok[1 + i], 0xFF, &v) != 0) FAIL("bad byte '%s'", tok[1 + i]);
            it->bytes[i] = (uint8_t)v;
        }
        it->len = argc;
        return 0;
    }
    if (!strcmp(m, "say")) {
        if (argc != 1) FAIL("say takes 1 argument (string number 1..160)");
        if (decval(tok[1], 160, &v) != 0 || v < 1) FAIL("string number '%s' is not in 1..160", tok[1]);
        it->bytes[0] = (uint8_t)(v + 0x5F);
        it->len = 1;
        return 0;
    }
    if (!strcmp(m, "nop")) {
        if (argc != 1) FAIL("nop takes 1 argument (5B..5F)");
        if (hexval(tok[1], 0x5F, &v) != 0 || v < 0x5B) FAIL("nop takes 5B..5F, not '%s'", tok[1]);
        it->bytes[0] = (uint8_t)v;
        it->len = 1;
        return 0;
    }
    if (!strcmp(m, "add_goth")) {
        if (argc != 1) FAIL("add_goth takes 1 argument (decimal amount)");
        if (decval(tok[1], 0xFFFFFFFFul, &v) != 0) FAIL("bad Goth amount '%s'", tok[1]);
        it->bytes[0] = 0x0A;
        for (int i = 0; i < 4; i++) it->bytes[1 + i] = (uint8_t)(v >> (8 * i));
        it->len = 5;
        return 0;
    }
    if (!strcmp(m, "set_flag")) {
        if (argc != 1) FAIL("set_flag takes 1 argument (hex flag number)");
        if (hexval(tok[1], 0x2FF, &v) != 0) FAIL("flag '%s' is not in 0..2FF", tok[1]);
        it->bytes[0] = v < 0x100 ? 0x02 : v < 0x200 ? 0x58 : 0x59;
        it->bytes[1] = (uint8_t)v;
        it->len = 2;
        return 0;
    }
    int op = -1;
    for (size_t i = 0; i < sizeof NAMED / sizeof *NAMED; i++)
        if (!strcmp(m, NAMED[i].name)) op = NAMED[i].op;
    if (op < 0 && !strncmp(m, "op_", 3) && strlen(m) == 5 && hexval(m + 3, 0x5A, &v) == 0) op = (int)v;
    if (op < 0) FAIL("unknown opcode '%s'", m);
    const char *sp = SPEC[op];
    int need = (int)strlen(sp);
    if (argc != need) FAIL("%s takes %d argument%s, not %d", m, need, need == 1 ? "" : "s", argc);
    it->bytes[0] = (uint8_t)op;
    int n = 1, ai = 1;
    for (; *sp; sp++, ai++) {
        if (*sp == 'b') {
            if (hexval(tok[ai], 0xFF, &v) != 0) FAIL("bad byte '%s'", tok[ai]);
            it->bytes[n++] = (uint8_t)v;
        } else if (*sp == 'w') {
            if (hexval(tok[ai], 0xFFFF, &v) != 0) FAIL("bad word '%s'", tok[ai]);
            it->bytes[n++] = (uint8_t)v;
            it->bytes[n++] = (uint8_t)(v >> 8);
        } else {
            if (!is_ident(tok[ai]) || strlen(tok[ai]) >= sizeof it->target) FAIL("bad label '%s'", tok[ai]);
            strcpy(it->target, tok[ai]);
            n++;
        }
    }
    it->len = n;
    return 0;
}

static int find_label(const Prog *p, const char *name) {
    for (int i = 0; i < p->nlabels; i++)
        if (!strcmp(p->labels[i].name, name)) return i;
    return -1;
}

static int parse_listing(Prog *p, const char *text, const char *fname, char *err, size_t errlen) {
    int sect = -1;   // 0..NREG-1 region, NREG tables
    unsigned used[NREG] = { 0 };
    int seen[NREG + 1] = { 0 };
    char *copy = strdup(text);
    if (!copy) { seterr(err, errlen, "out of memory"); return -1; }
    int line = 0, rc = -1;
    char *next = copy;
    while (next && *next) {
        char *ln = next;
        next = strchr(ln, '\n');
        if (next) *next++ = 0;
        line++;
        char *c = strchr(ln, ';');
        if (c) *c = 0;
        char *tok[24];
        int nt = 0;
        char *sv = NULL;
        for (char *t = strtok_r(ln, " \t\r", &sv); t; t = strtok_r(NULL, " \t\r", &sv)) {
            if (nt == 24) FAIL("too many tokens");
            tok[nt++] = t;
        }
        if (!nt) continue;
        if (!strcmp(tok[0], "region")) {
            int r = nt == 2 ? (tok[1][0] == 'A' ? 0 : tok[1][0] == 'B' ? 1 : -1) : -1;
            if (r < 0 || tok[1][1]) FAIL("region must be A or B");
            if (seen[r]) FAIL("region %c appears twice", tok[1][0]);
            seen[r] = 1;
            sect = r;
            continue;
        }
        if (!strcmp(tok[0], "tables")) {
            if (nt != 1) FAIL("tables takes no arguments");
            if (seen[NREG]) FAIL("tables appears twice");
            seen[NREG] = 1;
            sect = NREG;
            continue;
        }
        if (sect < 0) FAIL("expected 'region A', 'region B' or 'tables' first");
        if (sect == NREG) {
            static const struct { const char *n; int kind, nargs; } TK[] = {
                { "stage_start", 0, 1 }, { "stage_script2", 1, 1 }, { "special", 2, 1 }, { "town", 3, 2 }, { "list2", 4, 2 },
            };
            int k = -1;
            for (int i = 0; i < 5; i++)
                if (!strcmp(tok[0], TK[i].n)) k = i;
            if (k < 0) FAIL("unknown table entry '%s'", tok[0]);
            if (nt != TK[k].nargs + 2) FAIL("%s takes %d numbers and a label", tok[0], TK[k].nargs);
            unsigned long a, b = 0;
            unsigned long lim = TK[k].kind == 2 ? NSPECIAL : NSTAGE;
            if (decval(tok[1], lim - 1, &a) != 0) FAIL("%s index '%s' is not in 0..%lu", tok[0], tok[1], lim - 1);
            if (TK[k].nargs == 2 && decval(tok[2], 255, &b) != 0) FAIL("bad list index '%s'", tok[2]);
            const char *lab = tok[nt - 1];
            if (!is_ident(lab) || strlen(lab) >= 48) FAIL("bad label '%s'", lab);
            if (p->ntes == p->capt) { p->capt = p->capt ? p->capt * 2 : 256; p->tes = realloc(p->tes, (size_t)p->capt * sizeof *p->tes); }
            TEntry *te = &p->tes[p->ntes++];
            te->kind = TK[k].kind; te->a = (int)a; te->b = (int)b; te->line = line;
            strcpy(te->label, lab);
            continue;
        }
        int ti = 0;
        // labels: "NAME:" optionally followed by an item
        size_t l0 = strlen(tok[0]);
        if (l0 && tok[0][l0 - 1] == ':') {
            tok[0][l0 - 1] = 0;
            if (!is_ident(tok[0])) FAIL("bad label '%s'", tok[0]);
            if (find_label(p, tok[0]) >= 0) FAIL("label %s defined twice", tok[0]);
            if (strlen(tok[0]) >= 48) FAIL("label too long");
            if (p->nlabels == p->capl) { p->capl = p->capl ? p->capl * 2 : 256; p->labels = realloc(p->labels, (size_t)p->capl * sizeof *p->labels); }
            Label *lb = &p->labels[p->nlabels++];
            strcpy(lb->name, tok[0]);
            lb->addr = REG[sect].lo + used[sect];
            lb->line = line;
            ti = 1;
            if (nt == 1) continue;
        }
        if (p->nitems == p->capi) { p->capi = p->capi ? p->capi * 2 : 4096; p->items = realloc(p->items, (size_t)p->capi * sizeof *p->items); }
        Item *it = &p->items[p->nitems];
        if (parse_item(tok + ti, nt - ti, it, fname, line, err, errlen) != 0) goto done;
        it->region = sect;
        it->addr = REG[sect].lo + used[sect];
        it->line = line;
        used[sect] += (unsigned)it->len;
        p->nitems++;
    }
    for (int r = 0; r < NREG; r++) {
        if (!seen[r]) { seterr(err, errlen, "%s: region %c is missing", fname, REG[r].name); goto done; }
        unsigned size = REG[r].hi - REG[r].lo;
        if (used[r] > size) {
            seterr(err, errlen, "%s: region %c is %u bytes too many (%u of %u)", fname, REG[r].name, used[r] - size, used[r], size);
            goto done;
        }
    }
    if (!seen[NREG]) { seterr(err, errlen, "%s: 'tables' section is missing", fname); goto done; }
    rc = 0;
done:
    free(copy);
    return rc;
}

int events_from_text(const char *text, uint8_t **img, size_t *size, const char *fname, char *err, size_t errlen) {
    Tables t;
    if (tables_read(*img, *size, &t, err, errlen) != 0) return -1;
    Prog p = { 0 };
    int rc = -1;
    uint8_t *out = NULL;
    if (parse_listing(&p, text, fname, err, errlen) != 0) goto done;
    out = malloc(0x10000);
    if (!out) { seterr(err, errlen, "out of memory"); goto done; }
    memcpy(out, *img + BANK_OFF, 0x10000);   // bank 07 working copy
    // items
    for (int i = 0; i < p.nitems; i++) {
        Item *it = &p.items[i];
        if (it->target[0]) {
            int li = find_label(&p, it->target);
            if (li < 0) { seterr(err, errlen, "%s:%d: unknown label '%s'", fname, it->line, it->target); goto done; }
            int rel = (int)p.labels[li].addr - (int)(it->addr + (unsigned)it->len);
            if (rel < -128 || rel > 127) {
                seterr(err, errlen, "%s:%d: branch to %s is out of range (%d bytes)", fname, it->line, it->target, rel);
                goto done;
            }
            it->bytes[it->len - 1] = (uint8_t)(int8_t)rel;
        }
        memcpy(out + it->addr, it->bytes, (size_t)it->len);
    }
    // tables: require exactly the set the image has
    unsigned char *seen = calloc(1, 5 * 64 * 64);
    static uint8_t wrote[0x10000];
    memset(wrote, 0, sizeof wrote);
    if (!seen) { seterr(err, errlen, "out of memory"); goto done; }
    for (int i = 0; i < p.ntes; i++) {
        TEntry *te = &p.tes[i];
        int lim = te->kind == 3 ? t.ntown[te->a] : te->kind == 4 ? t.nlist2[te->a] : 1;
        if (te->kind <= 2 ? 0 : te->b >= lim) {
            seterr(err, errlen, "%s:%d: %s %d has %d entries, no entry %d", fname, te->line, te->kind == 3 ? "town" : "list2", te->a, lim, te->b);
            free(seen);
            goto done;
        }
        int key = te->kind * 64 * 64 + te->a * 64 + (te->kind >= 3 ? te->b : 0);
        if (seen[key]) {
            seterr(err, errlen, "%s:%d: duplicate table entry", fname, te->line);
            free(seen);
            goto done;
        }
        seen[key] = 1;
        int li = find_label(&p, te->label);
        if (li < 0) {
            seterr(err, errlen, "%s:%d: unknown label '%s'", fname, te->line, te->label);
            free(seen);
            goto done;
        }
        unsigned addr = p.labels[li].addr, at;
        switch (te->kind) {
        case 0: at = T_START + 2 * (unsigned)te->a; break;
        case 1: at = T_SCRIPT2 + 2 * (unsigned)te->a; break;
        case 2: at = T_SPECIAL + 2 * (unsigned)te->a; break;
        case 3: at = t.town[te->a] + 2 * (unsigned)te->b; break;
        default: at = t.list2[te->a] + 2 * (unsigned)te->b; break;
        }
        if (wrote[at] && (out[at] != (uint8_t)addr || out[at + 1] != (uint8_t)(addr >> 8))) {
            seterr(err, errlen, "%s:%d: this list is shared with another entry that names a different script", fname, te->line);
            free(seen);
            goto done;
        }
        wrote[at] = 1;
        out[at] = (uint8_t)addr;
        out[at + 1] = (uint8_t)(addr >> 8);
    }
    {
        static const char *const KN[] = { "stage_start", "stage_script2", "special", "town", "list2" };
        for (int k = 0; k < 5; k++)
            for (int a = 0; a < (k == 2 ? NSPECIAL : NSTAGE); a++) {
                int n = k == 3 ? t.ntown[a] : k == 4 ? t.nlist2[a] : 1;
                for (int b = 0; b < n; b++)
                    if (!seen[k * 64 * 64 + a * 64 + (k >= 3 ? b : 0)]) {
                        if (k >= 3) seterr(err, errlen, "%s: table entry missing: %s %d %d", fname, KN[k], a, b);
                        else seterr(err, errlen, "%s: table entry missing: %s %d", fname, KN[k], a);
                        free(seen);
                        goto done;
                    }
            }
    }
    free(seen);
    memcpy(*img + BANK_OFF, out, 0x10000);
    rc = 0;
done:
    free(out);
    free(p.items);
    free(p.labels);
    free(p.tes);
    return rc;
}

// ---- installer ----

int events_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen) {
    char dir[1300], path[1400], e[300];
    snprintf(dir, sizeof dir, "%s/events", pack_dir);
    if (fs_mkdir_p(dir) != 0) { seterr(err, errlen, "cannot create %s", dir); return -1; }
    char *text;
    if (events_to_text(img, size, &text, e, sizeof e) != 0) { seterr(err, errlen, "events: %s", e); return -1; }
    int nscripts = 0;
    for (const char *p = text; (p = strstr(p, "\nS")) != NULL; p++) {
        const char *q = p + 2;
        while (isxdigit((unsigned char)*q)) q++;
        if (*q == ':') nscripts++;
    }
    snprintf(path, sizeof path, "%s/events.txt", dir);
    FILE *f = fopen(path, "wb");
    int ok = f && fputs(text, f) != EOF;
    if (f && fclose(f) != 0) ok = 0;
    free(text);
    if (!ok) { seterr(err, errlen, "cannot write %s", path); return -1; }
    snprintf(path, sizeof path, "%s/events.ini", dir);
    f = fopen(path, "wb");
    if (!f) { seterr(err, errlen, "cannot write %s", path); return -1; }
    fprintf(f, "; Stage event scripts exported as text (docs/EVENTS.md). Mods replace the whole listing with\n"
               "; [events] file = x.txt\n\n[events]\nfile = events.txt\n");
    for (int r = 0; r < NREG; r++)
        fprintf(f, "\n[region_%c]\nstart = 0x%04X\nsize = %u\n", REG[r].name, REG[r].lo, REG[r].hi - REG[r].lo);
    fprintf(f, "\n[scripts]\nlabels = %d\n", nscripts);
    if (fclose(f) != 0) { seterr(err, errlen, "cannot write %s", path); return -1; }
    return 0;
}
