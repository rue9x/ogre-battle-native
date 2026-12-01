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
#define NBASE 2    // regions A and B: the scripts of the cartridge
#define NREG 3     // region C: the overflow area served by the engine (EVOVER_LO..), optional in a listing

static const struct { char name; unsigned lo, hi; } REG[NREG] = { { 'A', 0x88E4, 0xB950 }, { 'B', 0xB97C, 0xBD44 }, { 'C', EVOVER_LO, EVOVER_LO + EVOVER_SIZE } };

EventsOverflow g_events_overflow;
void events_overflow_reset(void) { memset(&g_events_overflow, 0, sizeof g_events_overflow); }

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
    { "add_alignment", 0x0B }, { "if_alignment_below", 0x39 }, { "if_alignment_at_least", 0x3A },
    { "ask", 0x04 }, { "ask_retry", 0x25 }, { "if_lord_unit", 0x14 }, { "if_not_lord_unit", 0x15 },
    { "if_boss_fought", 0x1C }, { "if_boss_not_fought", 0x1D }, { "if_lord_sprite_zero", 0x32 },
    { "if_lord_sprite_nonzero", 0x33 }, { "if_cannot_recruit", 0x34 }, { "if_can_recruit", 0x35 },
    { "if_dark", 0x36 }, { "if_not_dark", 0x37 }, { "end_remove_unit", 0x38 }, { "end_hide_unit", 0x08 },
    { "end_hide_unit_b", 0x3C }, { "clear_picture_area", 0x3B }, { "find_random_item", 0x24 },
    { "nop_31", 0x31 }, { "set_unit_sprite", 0x51 }, { "begin_battle", 0x52 }, { "scene_begin", 0x55 },
    { "credits", 0x56 }, { "scene_end", 0x57 },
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
    uint8_t *b = malloc(0x10000);   // bank 07 as the game sees it: the image plus the overflow area
    Walk *w = calloc(1, sizeof *w);
    SB s = { 0 };
    if (!w || !b) { free(w); free(b); seterr(err, errlen, "out of memory"); return -1; }
    memcpy(b, img + BANK_OFF, 0x10000);
    memcpy(b + EVOVER_LO, g_events_overflow.data, EVOVER_SIZE);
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
        unsigned end = REG[r].hi;
        if (r >= NBASE) {   // the overflow area is listed only when scripts live there
            end = REG[r].lo;
            for (unsigned a = REG[r].lo; a < REG[r].hi; a++)
                if (w->cov[a]) end = a + 1;
            if (end == REG[r].lo) continue;
        }
        sb_put(&s, "\nregion %c\n", REG[r].name);
        for (unsigned a = REG[r].lo; a < end;) {
            if (w->cov[a] == C_OP) {
                if (w->lbl[a]) sb_put(&s, "S%04X:\n", a);
                put_item(&s, b, a, w->len[a]);
                a += w->len[a];
            } else {
                unsigned n = 0;
                sb_put(&s, "    db");
                while (a < end && !w->cov[a] && n < 16) { sb_put(&s, " %02X", b[a]); a++; n++; }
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
    free(b);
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
            int r = nt == 2 ? (tok[1][0] == 'A' ? 0 : tok[1][0] == 'B' ? 1 : tok[1][0] == 'C' ? 2 : -1) : -1;
            if (r < 0 || tok[1][1]) FAIL("region must be A, B or C");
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
        if (!seen[r] && r < NBASE) { seterr(err, errlen, "%s: region %c is missing", fname, REG[r].name); goto done; }
        unsigned size = REG[r].hi - REG[r].lo;
        if (used[r] > size) {
            if (r >= NBASE) {
                seterr(err, errlen, "%s: the overflow area (region C) is %u bytes too many (%u of %u)", fname, used[r] - size, used[r], size);
                goto done;
            }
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

static int events_from_full(const char *text, uint8_t **img, size_t *size, const char *fname, char *err, size_t errlen) {
    Tables t;
    if (tables_read(*img, *size, &t, err, errlen) != 0) return -1;
    Prog p = { 0 };
    int rc = -1;
    uint8_t *out = NULL;
    if (parse_listing(&p, text, fname, err, errlen) != 0) goto done;
    out = malloc(0x10000);
    if (!out) { seterr(err, errlen, "out of memory"); goto done; }
    memcpy(out, *img + BANK_OFF, 0x10000);   // bank 07 working copy
    EventsOverflow ov = { { 0 }, 0 };        // region C, never part of the image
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
        if (it->addr >= EVOVER_LO && it->addr < EVOVER_LO + EVOVER_SIZE) memcpy(ov.data + (it->addr - EVOVER_LO), it->bytes, (size_t)it->len);
        else memcpy(out + it->addr, it->bytes, (size_t)it->len);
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
    for (int i = 0; i < p.nitems; i++)
        if (p.items[i].region == 2 && p.items[i].addr + (unsigned)p.items[i].len - EVOVER_LO > ov.len)
            ov.len = p.items[i].addr + (unsigned)p.items[i].len - EVOVER_LO;
    g_events_overflow = ov;
    rc = 0;
done:
    free(out);
    free(p.items);
    free(p.labels);
    free(p.tes);
    return rc;
}

// ---- partial overlays ----
// A file with `script NAME` sections (and no `region` lines) replaces or adds single scripts. It is turned into a
// full listing from the current image and imported by events_from_full, so every check of the full form applies.

typedef struct { char *s; int orig; } PLine;
typedef struct {
    char name[48];
    int region, line;
    unsigned addr, slot, csize;
    int changed, isnew, dropped, reach, ovf;
    PLine *ln;
    int nln, cap;
} Chunk;
typedef struct { Chunk *c; int n, cap; } Chunks;
typedef struct { char *s; int orig; } TLine;
typedef struct { TLine *t; int n, cap; } TLines;
typedef struct { char *name; int chunk; } LabelRef;

static void pl_add(Chunk *c, const char *s, int orig) {
    if (c->nln == c->cap) { c->cap = c->cap ? c->cap * 2 : 16; c->ln = realloc(c->ln, (size_t)c->cap * sizeof *c->ln); }
    c->ln[c->nln].s = strdup(s);
    c->ln[c->nln].orig = orig;
    c->nln++;
}

static void pl_free(Chunk *c) {
    for (int i = 0; i < c->nln; i++) free(c->ln[i].s);
    free(c->ln);
    c->ln = NULL;
    c->nln = c->cap = 0;
}

static Chunk *chunks_add(Chunks *cs) {
    if (cs->n == cs->cap) { cs->cap = cs->cap ? cs->cap * 2 : 64; cs->c = realloc(cs->c, (size_t)cs->cap * sizeof *cs->c); }
    Chunk *c = &cs->c[cs->n++];
    memset(c, 0, sizeof *c);
    return c;
}

static void tl_add(TLines *tl, const char *s, int orig) {
    if (tl->n == tl->cap) { tl->cap = tl->cap ? tl->cap * 2 : 128; tl->t = realloc(tl->t, (size_t)tl->cap * sizeof *tl->t); }
    tl->t[tl->n].s = strdup(s);
    tl->t[tl->n].orig = orig;
    tl->n++;
}

// Cut the comment, split at blanks (modifies ln). Returns the token count, -1 for too many.
static int tokenize(char *ln, char **tok, int max) {
    char *c = strchr(ln, ';');
    if (c) *c = 0;
    int nt = 0;
    char *sv = NULL;
    for (char *t = strtok_r(ln, " \t\r", &sv); t; t = strtok_r(NULL, " \t\r", &sv)) {
        if (nt == max) return -1;
        tok[nt++] = t;
    }
    return nt;
}

// "S88E4": the name the exporter gives a script at an address.
static int is_addr_name(const char *s) {
    if (s[0] != 'S' || strlen(s) != 5) return 0;
    for (int i = 1; i < 5; i++)
        if (!isxdigit((unsigned char)s[i])) return 0;
    return 1;
}

static int cmp_lref(const void *a, const void *b) { return strcmp(((const LabelRef *)a)->name, ((const LabelRef *)b)->name); }

static int lref_find(const LabelRef *l, int n, const char *name) {
    int lo = 0, hi = n - 1;
    while (lo <= hi) {
        int m = (lo + hi) / 2, c = strcmp(name, l[m].name);
        if (!c) return l[m].chunk;
        if (c < 0) hi = m - 1; else lo = m + 1;
    }
    return -1;
}

typedef struct { char *p; size_t n, cap; int *map; int nmap, capmap; } Emit;

static void emit(Emit *e, const char *s, int orig) {
    size_t l = strlen(s);
    if (e->n + l + 2 > e->cap) { e->cap = (e->n + l + 2) * 2; e->p = realloc(e->p, e->cap); }
    memcpy(e->p + e->n, s, l);
    e->p[e->n + l] = '\n';
    e->p[e->n + l + 1] = 0;
    e->n += l + 1;
    if (e->nmap == e->capmap) { e->capmap = e->capmap ? e->capmap * 2 : 1024; e->map = realloc(e->map, (size_t)e->capmap * sizeof *e->map); }
    e->map[e->nmap++] = orig;
}

static void emit_pad(Emit *e, unsigned n) {
    while (n) {
        unsigned k = n > 16 ? 16 : n;
        char buf[16 * 3 + 8] = "    db";
        for (unsigned i = 0; i < k; i++) strcat(buf, " 00");
        emit(e, buf, 0);
        n -= k;
    }
}

// Parse the partial file. Scripts go to *P, table lines to *O.
static int parse_partial_in(char *copy, const Chunks *base, Chunks *P, TLines *O, const char *fname, char *err, size_t errlen) {
    int line = 0, rc = -1, in_tables = 0;
    Chunk *cur = NULL;
    char *next = copy;
    while (next && *next) {
        char *ln = next;
        next = strchr(ln, '\n');
        if (next) *next++ = 0;
        line++;
        char *cc = strchr(ln, ';');
        if (cc) *cc = 0;
        char *raw = strdup(ln);
        char *tok[24];
        int nt = tokenize(ln, tok, 24);
        if (nt < 0) { free(raw); FAIL("too many tokens"); }
        if (!nt) { free(raw); continue; }
        if (!strcmp(tok[0], "region")) {
            free(raw);
            FAIL("'region' is the full listing form; a partial file has only 'script NAME' sections and 'tables'");
        }
        if (!strcmp(tok[0], "tables")) {
            free(raw);
            if (nt != 1) { FAIL("tables takes no arguments"); }
            if (in_tables) { FAIL("tables appears twice"); }
            in_tables = 1;
            continue;
        }
        if (in_tables) {
            if (nt < 3) { free(raw); FAIL("table lines look like 'stage_start 0 NAME'"); }
            tl_add(O, raw, line);
            free(raw);
            continue;
        }
        if (!strcmp(tok[0], "script")) {
            free(raw);
            if (nt < 2 || nt > 3) { FAIL("script takes a name and optionally a region (A or B)"); }
            if (!is_ident(tok[1]) || strlen(tok[1]) >= sizeof cur->name) { FAIL("bad script name '%s'", tok[1]); }
            int reg = -1;
            if (nt == 3) {
                reg = tok[2][0] == 'A' ? 0 : tok[2][0] == 'B' ? 1 : -1;
                if (reg < 0 || tok[2][1]) { FAIL("region must be A or B"); }
            }
            int exists = 0;
            for (int i = 0; i < base->n; i++)
                if (base->c[i].name[0] && !strcmp(base->c[i].name, tok[1])) exists = 1;
            if (is_addr_name(tok[1]) && !exists) {
               
                FAIL("no script at %s (names of the form S<hex> are addresses in the current image; give a new script another name)", tok[1]);
            }
            for (int i = 0; i < P->n; i++)
                if (!strcmp(P->c[i].name, tok[1])) { FAIL("script %s defined twice", tok[1]); }
            cur = chunks_add(P);
            snprintf(cur->name, sizeof cur->name, "%s", tok[1]);
            cur->region = reg;
            cur->line = line;
            char lab[64];
            snprintf(lab, sizeof lab, "%s:", tok[1]);
            pl_add(cur, lab, line);
            continue;
        }
        if (!cur) { free(raw); FAIL("expected 'script NAME' before items"); }
        int ti = tok[0][strlen(tok[0]) - 1] == ':';
        pl_add(cur, raw, line);
        free(raw);
        if (ti && nt == 1) continue;
        Item it;
        if (parse_item(tok + ti, nt - ti, &it, fname, line, err, errlen) != 0) goto done;
        cur->csize += (unsigned)it.len;
    }
    rc = 0;
done:
    return rc;
}

static int parse_partial(const char *text, const Chunks *base, Chunks *P, TLines *O, const char *fname, char *err, size_t errlen) {
    char *copy = strdup(text);
    if (!copy) { seterr(err, errlen, "out of memory"); return -1; }
    int rc = parse_partial_in(copy, base, P, O, fname, err, errlen);
    free(copy);
    return rc;
}

static int events_from_partial(const char *text, uint8_t **img, size_t *size, const char *fname, char *err, size_t errlen) {
    char *btxt = NULL;
    if (events_to_text(*img, *size, &btxt, err, errlen) != 0) return -1;
    Chunks B = { 0 }, P = { 0 };
    TLines TL = { 0 }, O = { 0 };
    Emit em = { 0 };
    LabelRef *labs = NULL;
    char **keep = NULL, **bl = NULL;
    int *work_q = NULL;
    int nlabs = 0, nkeep = 0, rc = -1;

    // --- split the exported listing into per-script chunks and table lines
    int nl = 0, capl = 0;
    for (char *p = btxt; p && *p;) {
        char *e = strchr(p, '\n');
        if (e) *e++ = 0;
        if (nl == capl) { capl = capl ? capl * 2 : 4096; bl = realloc(bl, (size_t)capl * sizeof *bl); }
        bl[nl++] = p;
        p = e;
    }
    int tstart = nl;
    for (int i = 0; i < nl; i++)
        if (!strcmp(bl[i], "tables")) tstart = i;
    for (int i = tstart + 1; i < nl; i++)
        if (bl[i][0]) tl_add(&TL, bl[i], 0);
    int reg = -1, cc = -1;
    for (int i = 0; i < tstart; i++) {
        const char *s = bl[i];
        if (!s[0] || s[0] == ';') continue;
        if (!strncmp(s, "region ", 7)) { reg = s[7] - 'A'; cc = -1; continue; }
        int entry = 0;
        if (strlen(s) == 6 && s[5] == ':') {   // "S88E4:" and named by a table entry
            for (int k = 0; k < TL.n && !entry; k++) {
                const char *lab = strrchr(TL.t[k].s, ' ') + 1;
                entry = !strncmp(lab, s, 5) && !lab[5];
            }
        }
        if (entry) {
            Chunk *c = chunks_add(&B);
            snprintf(c->name, sizeof c->name, "%.5s", s);
            c->region = reg;
            c->addr = (unsigned)strtoul(s + 1, NULL, 16);
            cc = B.n - 1;
        } else if (cc < 0) {
            Chunk *c = chunks_add(&B);   // lines before the first script of a region
            c->region = reg;
            c->addr = REG[reg].lo;
            cc = B.n - 1;
        }
        pl_add(&B.c[cc], s, 0);
    }
    for (int i = 0; i < B.n; i++) {
        unsigned end = REG[B.c[i].region].hi;
        if (i + 1 < B.n && B.c[i + 1].region == B.c[i].region) end = B.c[i + 1].addr;
        B.c[i].slot = end - B.c[i].addr;
    }

    // --- the partial file, merged into the chunk list
    if (parse_partial(text, &B, &P, &O, fname, err, errlen) != 0) goto done;
    for (int i = 0; i < P.n; i++) {
        Chunk *p = &P.c[i];
        int bi = -1;
        for (int k = 0; k < B.n; k++)
            if (B.c[k].name[0] && !strcmp(B.c[k].name, p->name)) bi = k;
        if (bi >= 0) {
            Chunk *b = &B.c[bi];
            if (p->region >= 0 && p->region != b->region) {
                seterr(err, errlen, "%s:%d: script %s lives in region %c", fname, p->line, p->name, REG[b->region].name);
                goto done;
            }
            pl_free(b);
            b->ln = p->ln; b->nln = p->nln; b->cap = p->cap;
            p->ln = NULL; p->nln = p->cap = 0;
            b->csize = p->csize;
            b->changed = 1;
        } else {
            Chunk *b = chunks_add(&B);
            *b = *p;
            memset(p, 0, sizeof *p);
            if (b->region < 0) b->region = 0;
            b->isnew = b->changed = 1;
        }
    }
    for (int i = 0; i < O.n; i++) {   // table lines replace the entry they name, or are added (and rejected by the import)
        char *a = strdup(O.t[i].s), *tk[24];
        int nt = tokenize(a, tk, 24), hit = -1;
        for (int k = 0; k < TL.n && hit < 0 && nt > 0; k++) {
            char *b = strdup(TL.t[k].s), *tb[24];
            if (tokenize(b, tb, 24) == nt) {
                int same = 1;
                for (int j = 0; j < nt - 1; j++)
                    if (strcmp(tk[j], tb[j])) same = 0;
                if (same) hit = k;
            }
            free(b);
        }
        free(a);
        if (hit >= 0) { free(TL.t[hit].s); TL.t[hit].s = strdup(O.t[i].s); TL.t[hit].orig = O.t[i].orig; }
        else tl_add(&TL, O.t[i].s, O.t[i].orig);
    }

    // --- reachability from the tables
    int nlab = 1;
    for (int i = 0; i < B.n; i++) nlab += B.c[i].nln;
    labs = malloc((size_t)nlab * sizeof *labs);
    keep = malloc((size_t)nlab * sizeof *keep);
    work_q = malloc((size_t)(B.n + 1) * sizeof *work_q);
    int nq = 0;
    for (int i = 0; i < B.n; i++)
        for (int k = 0; k < B.c[i].nln; k++) {
            char *a = strdup(B.c[i].ln[k].s), *tk[24];
            int nt = tokenize(a, tk, 24);
            if (nt > 0 && tk[0][strlen(tk[0]) - 1] == ':') {
                tk[0][strlen(tk[0]) - 1] = 0;
                keep[nkeep] = strdup(tk[0]);
                labs[nlabs].name = keep[nkeep++];
                labs[nlabs++].chunk = i;
            }
            free(a);
        }
    qsort(labs, (size_t)nlabs, sizeof *labs, cmp_lref);
    for (int i = 0; i < TL.n; i++) {
        char *a = strdup(TL.t[i].s), *tk[24];
        int nt = tokenize(a, tk, 24);
        int ci = nt > 0 ? lref_find(labs, nlabs, tk[nt - 1]) : -1;
        free(a);
        if (ci >= 0 && !B.c[ci].reach) { B.c[ci].reach = 1; work_q[nq++] = ci; }
    }
    for (int i = 0; i < B.n; i++)
        if (!B.c[i].name[0] && !B.c[i].reach) { B.c[i].reach = 1; work_q[nq++] = i; }
    while (nq) {
        int ci = work_q[--nq];
        for (int k = 0; k < B.c[ci].nln; k++) {
            char *a = strdup(B.c[ci].ln[k].s), *tk[24];
            int nt = tokenize(a, tk, 24);
            for (int j = 0; j < nt; j++) {
                int t = lref_find(labs, nlabs, tk[j]);
                if (t >= 0 && !B.c[t].reach) { B.c[t].reach = 1; work_q[nq++] = t; }
            }
            free(a);
        }
    }

    // --- layout: every script stays where it is when the changed ones fit their old space (padded with 00),
    // otherwise the regions are packed. Unreachable scripts are dropped.
    int compact = 0;
    for (int i = 0; i < B.n; i++) {
        Chunk *c = &B.c[i];
        c->dropped = !c->reach;
        if (c->reach && c->changed && (c->isnew || c->csize > c->slot)) compact = 1;
    }
    // A script that grew past its space, or a new one, that does not fit the regions even packed goes to region C, the
    // overflow area; every other script stays in place (second pass).
    char e2[400] = "";
    int ok = 0;
    for (int pass = 0; pass < 2; pass++) {
        if (pass) {
            compact = 0;
            int any = 0;
            for (int i = 0; i < B.n; i++) {
                Chunk *c = &B.c[i];
                c->ovf = c->reach && c->changed && c->region < NBASE && (c->isnew || c->csize > c->slot);
                any |= c->ovf;
            }
            if (!any) break;   // nothing could move: the first error stands
        }
        em.n = 0;
        em.nmap = 0;
        if (em.p) em.p[0] = 0;
        for (int r = 0; r < NREG; r++) {
            if (r >= NBASE) {   // region C is listed when scripts live there or move there
                int any = 0;
                for (int i = 0; i < B.n; i++) any |= (B.c[i].region == r && !B.c[i].dropped) || B.c[i].ovf;
                if (!any) break;
            }
            char hdr[16];
            snprintf(hdr, sizeof hdr, "region %c", REG[r].name);
            emit(&em, hdr, 0);
            int last = -1;
            for (int i = 0; i < B.n; i++)
                if (r < NBASE && B.c[i].region == r && !B.c[i].dropped) last = i;
            for (int i = 0; i < B.n; i++) {
                Chunk *c = &B.c[i];
                if (r >= NBASE ? !(c->region == r || c->ovf) : c->region != r) continue;
                if (compact && i == last && !c->changed) {   // packing: zero fill at the end of a region is free space
                    while (c->nln > 1) {
                        const char *z = c->ln[c->nln - 1].s;
                        while (*z == ' ') z++;
                        if (strncmp(z, "db", 2)) break;
                        z += 2;
                        while (*z == ' ' || !strncmp(z, "00", 2)) z += *z == ' ' ? 1 : 2;
                        if (*z) break;
                        free(c->ln[--c->nln].s);
                    }
                }
                if (c->dropped || (r < NBASE && c->ovf)) {   // the script's old space stays as it was; region C is always packed
                    if (!compact && !c->isnew && r < NBASE) emit_pad(&em, c->slot);
                    continue;
                }
                for (int k = 0; k < c->nln; k++) emit(&em, c->ln[k].s, c->ln[k].orig);
                if (!compact && c->changed && r < NBASE) emit_pad(&em, c->slot - c->csize);
            }
        }
        emit(&em, "tables", 0);
        for (int i = 0; i < TL.n; i++) emit(&em, TL.t[i].s, TL.t[i].orig);

        if (events_from_full(em.p, img, size, fname, e2, sizeof e2) == 0) { ok = 1; break; }
    }
    if (!ok) {
        size_t fl = strlen(fname);
        if (!strncmp(e2, fname, fl) && e2[fl] == ':' && isdigit((unsigned char)e2[fl + 1])) {
            char *end;
            long n = strtol(e2 + fl + 1, &end, 10);
            int orig = n >= 1 && n <= em.nmap ? em.map[n - 1] : 0;
            if (*end == ':') end++;
            while (*end == ' ') end++;
            if (orig > 0) seterr(err, errlen, "%s:%d: %s", fname, orig, end);
            else seterr(err, errlen, "%s: %s", fname, end);
        } else {
            seterr(err, errlen, "%s", e2);
        }
        goto done;
    }
    rc = 0;
done:
    for (int i = 0; i < B.n; i++) pl_free(&B.c[i]);
    for (int i = 0; i < P.n; i++) pl_free(&P.c[i]);
    for (int i = 0; i < TL.n; i++) free(TL.t[i].s);
    for (int i = 0; i < O.n; i++) free(O.t[i].s);
    for (int i = 0; i < nkeep; i++) free(keep[i]);
    free(keep); free(work_q); free(B.c); free(P.c); free(TL.t); free(O.t); free(em.p); free(em.map); free(labs); free(bl); free(btxt);
    return rc;
}

// Partial form: a `script` or `tables` line and no `region` line.
static int is_partial(const char *text) {
    int script = 0;
    for (const char *p = text; *p;) {
        while (*p == ' ' || *p == '\t') p++;
        if (!strncmp(p, "script", 6) && (p[6] == ' ' || p[6] == '\t')) script = 1;
        if (!strncmp(p, "tables", 6) && (p[6] == '\n' || p[6] == '\r' || p[6] == ' ' || p[6] == ';' || !p[6])) script = 1;
        if (!strncmp(p, "region", 6) && (p[6] == ' ' || p[6] == '\t')) return 0;
        const char *e = strchr(p, '\n');
        if (!e) break;
        p = e + 1;
    }
    return script;
}

int events_from_text(const char *text, uint8_t **img, size_t *size, const char *fname, char *err, size_t errlen) {
    if (is_partial(text)) return events_from_partial(text, img, size, fname, err, errlen);
    return events_from_full(text, img, size, fname, err, errlen);
}

// ---- scripts of a stage added by a mod (OGRE-71) ----
// The scripts of a new stage are not written into the image: they are assembled here into one block that the stage
// overlay (src/core/stageov.c) serves from a window of bank 07 (docs/MODDING.md "New stages"). The file has the
// partial form of an [events] file (`script NAME` sections, items as above, labels local to the file) and a `tables`
// section with the entries of the new stage, without a stage number:
//   stage_start L   stage_script2 L   town K L   list2 K L   opening L
// The first byte of the block is a script that only ends (`end`), used for entries a file does not name.

static const struct { const char *n; int kind, nargs; } ST_TK[] = {
    { "stage_start", 0, 0 }, { "stage_script2", 1, 0 }, { "town", 3, 1 }, { "list2", 4, 1 }, { "opening", 5, 0 },
};

void events_stage_free(EventsStage *e) {
    free(e->code);
    memset(e, 0, sizeof *e);
}

#define FAILG(...) do { snprintf(err, errlen, "%s:%d: ", fname, line); \
    size_t _l = strlen(err); snprintf(err + _l, errlen - _l, __VA_ARGS__); goto done; } while (0)

int events_assemble_stage(const char *text, const char *fname, uint16_t org, EventsStage *out, char *err, size_t errlen) {
    memset(out, 0, sizeof *out);
    Prog p = { 0 };
    char *copy = strdup(text);
    if (!copy) { seterr(err, errlen, "out of memory"); return -1; }
    int line = 0, rc = -1, in_tables = 0, in_script = 0;
    unsigned used = 1;   // byte 0 is the script that only ends
    for (char *next = copy; next && *next;) {
        char *ln = next;
        next = strchr(ln, '\n');
        if (next) *next++ = 0;
        line++;
        char *tok[24];
        int nt = tokenize(ln, tok, 24);
        if (nt < 0) FAILG("too many tokens");
        if (!nt) continue;
        if (!strcmp(tok[0], "region")) FAILG("'region' is the full listing form; this file has 'script NAME' sections and 'tables'");
        if (!strcmp(tok[0], "tables")) {
            if (nt != 1) FAILG("tables takes no arguments");
            if (in_tables) FAILG("tables appears twice");
            in_tables = 1;
            continue;
        }
        if (in_tables) {
            int k = -1;
            for (int i = 0; i < 5; i++)
                if (!strcmp(tok[0], ST_TK[i].n)) k = i;
            if (k < 0) FAILG("unknown table entry '%s' (stage_start, stage_script2, town, list2, opening)", tok[0]);
            if (nt != ST_TK[k].nargs + 2) FAILG("%s takes %s a label", tok[0], ST_TK[k].nargs ? "a number and" : "only");
            unsigned long b = 0;
            if (ST_TK[k].nargs && decval(tok[1], EVSTAGE_MAX_TOWNS - 1, &b) != 0)
                FAILG("%s index '%s' is not in 0..%d", tok[0], tok[1], EVSTAGE_MAX_TOWNS - 1);
            const char *lab = tok[nt - 1];
            if (!is_ident(lab) || strlen(lab) >= 48) FAILG("bad label '%s'", lab);
            if (p.ntes == p.capt) { p.capt = p.capt ? p.capt * 2 : 32; p.tes = realloc(p.tes, (size_t)p.capt * sizeof *p.tes); }
            TEntry *te = &p.tes[p.ntes++];
            te->kind = ST_TK[k].kind; te->a = 0; te->b = (int)b; te->line = line;
            strcpy(te->label, lab);
            continue;
        }
        int ti = 0;
        if (!strcmp(tok[0], "script")) {
            if (nt != 2) FAILG("script takes a name");
            if (!is_ident(tok[1]) || strlen(tok[1]) >= 48) FAILG("bad script name '%s'", tok[1]);
            if (find_label(&p, tok[1]) >= 0) FAILG("label %s defined twice", tok[1]);
            if (p.nlabels == p.capl) { p.capl = p.capl ? p.capl * 2 : 64; p.labels = realloc(p.labels, (size_t)p.capl * sizeof *p.labels); }
            Label *lb = &p.labels[p.nlabels++];
            strcpy(lb->name, tok[1]);
            lb->addr = org + used;
            lb->line = line;
            in_script = 1;
            continue;
        }
        if (!in_script) FAILG("expected 'script NAME' before items");
        size_t l0 = strlen(tok[0]);
        if (l0 && tok[0][l0 - 1] == ':') {
            tok[0][l0 - 1] = 0;
            if (!is_ident(tok[0])) FAILG("bad label '%s'", tok[0]);
            if (find_label(&p, tok[0]) >= 0) FAILG("label %s defined twice", tok[0]);
            if (strlen(tok[0]) >= 48) FAILG("label too long");
            if (p.nlabels == p.capl) { p.capl = p.capl ? p.capl * 2 : 64; p.labels = realloc(p.labels, (size_t)p.capl * sizeof *p.labels); }
            Label *lb = &p.labels[p.nlabels++];
            strcpy(lb->name, tok[0]);
            lb->addr = org + used;
            lb->line = line;
            ti = 1;
            if (nt == 1) continue;
        }
        if (p.nitems == p.capi) { p.capi = p.capi ? p.capi * 2 : 256; p.items = realloc(p.items, (size_t)p.capi * sizeof *p.items); }
        Item *it = &p.items[p.nitems];
        if (parse_item(tok + ti, nt - ti, it, fname, line, err, errlen) != 0) goto done;
        it->addr = org + used;
        it->line = line;
        used += (unsigned)it->len;
        p.nitems++;
        if (used > 0x2000) FAILG("the scripts are more than 8192 bytes");
    }
    out->code = calloc(1, used);
    if (!out->code) { seterr(err, errlen, "out of memory"); goto done; }
    out->len = used;
    out->org = org;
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
        memcpy(out->code + (it->addr - org), it->bytes, (size_t)it->len);
    }
    for (int i = 0; i < p.ntes; i++) {
        TEntry *te = &p.tes[i];
        int li = find_label(&p, te->label);
        if (li < 0) { seterr(err, errlen, "%s:%d: unknown label '%s'", fname, te->line, te->label); goto done; }
        uint16_t a = (uint16_t)p.labels[li].addr;
        switch (te->kind) {
        case 0: out->has_start = 1; out->start = a; break;
        case 1: out->has_script2 = 1; out->script2 = a; break;
        case 5: out->has_opening = 1; out->opening = a; break;
        case 3:
            if (out->town_set[te->b]) { seterr(err, errlen, "%s:%d: town %d is set twice", fname, te->line, te->b); goto done; }
            out->town_set[te->b] = 1; out->town[te->b] = a; break;
        default:
            if (out->list2_set[te->b]) { seterr(err, errlen, "%s:%d: list2 %d is set twice", fname, te->line, te->b); goto done; }
            out->list2_set[te->b] = 1; out->list2[te->b] = a; break;
        }
    }
    rc = 0;
done:
    free(copy);
    free(p.items);
    free(p.labels);
    free(p.tes);
    if (rc != 0) events_stage_free(out);
    return rc;
}

#undef FAILG

int events_base_list(const uint8_t *img, size_t size, int stage, int second, uint16_t *ptrs, int *n, char *err, size_t errlen) {
    Tables t;
    if (stage < 0 || stage >= NSTAGE) { seterr(err, errlen, "stage %d is not 0..29", stage); return -1; }
    if (tables_read(img, size, &t, err, errlen) != 0) return -1;
    unsigned at = second ? t.list2[stage] : t.town[stage];
    int cnt = second ? t.nlist2[stage] : t.ntown[stage];
    if (cnt > EVSTAGE_MAX_TOWNS) cnt = EVSTAGE_MAX_TOWNS;
    for (int i = 0; i < cnt; i++) ptrs[i] = (uint16_t)rd16(img + BANK_OFF + at + 2 * (unsigned)i);
    *n = cnt;
    return 0;
}

int events_base_script(const uint8_t *img, size_t size, int stage, int script2, uint16_t *addr, char *err, size_t errlen) {
    Tables t;
    if (stage < 0 || stage >= NSTAGE) { seterr(err, errlen, "stage %d is not 0..29", stage); return -1; }
    if (tables_read(img, size, &t, err, errlen) != 0) return -1;
    *addr = (uint16_t)(script2 ? t.script2[stage] : t.start[stage]);
    return 0;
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
    for (int r = 0; r < NBASE; r++)
        fprintf(f, "\n[region_%c]\nstart = 0x%04X\nsize = %u\n", REG[r].name, REG[r].lo, REG[r].hi - REG[r].lo);
    fprintf(f, "\n[scripts]\nlabels = %d\n", nscripts);
    if (fclose(f) != 0) { seterr(err, errlen, "cannot write %s", path); return -1; }
    return 0;
}
