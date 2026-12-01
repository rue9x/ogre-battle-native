#include "res/classext.h"
#include "res/sprites.h"
#include "res/table.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ClassExt g_classext;

#define NSTAT 6
static const char *const stat_names[NSTAT] = { "str", "agi", "int", "cha", "ali", "luk" };

void classext_reset(void) { memset(&g_classext, 0, sizeof g_classext); }

static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

typedef struct { char *p; size_t len, cap; } Buf;
static int buf_add(Buf *b, const char *s, size_t n) {
    if (b->len + n + 1 > b->cap) {
        size_t nc = b->cap ? b->cap * 2 : 1024;
        while (nc < b->len + n + 1) nc *= 2;
        char *p = realloc(b->p, nc);
        if (!p) return -1;
        b->p = p;
        b->cap = nc;
    }
    memcpy(b->p + b->len, s, n);
    b->len += n;
    b->p[b->len] = 0;
    return 0;
}

// decimal, or 0x hex when hex is set
static int parse_num(const char *s, long *v, int hex) {
    const char *p = s;
    long r = 0;
    if (hex && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')) {
        p += 2;
        if (!*p) return -1;
        for (; *p; p++) {
            int d = *p >= '0' && *p <= '9' ? *p - '0' : *p >= 'a' && *p <= 'f' ? *p - 'a' + 10 : *p >= 'A' && *p <= 'F' ? *p - 'A' + 10 : -1;
            if (d < 0) return -1;
            r = r * 16 + d;
            if (r > 1000000) return -1;
        }
        *v = r;
        return 0;
    }
    if (!*p) return -1;
    for (; *p; p++) {
        if (*p < '0' || *p > '9') return -1;
        r = r * 10 + (*p - '0');
        if (r > 1000000) return -1;
    }
    *v = r;
    return 0;
}

static const char *const grow_names[4] = { "hp_per_level", "str_per_level", "agi_per_level", "int_per_level" };
static const char *const res_names[6] = { "res_physical", "res_fire", "res_cold", "res_lightning", "res_black", "res_white" };
static const char *const own_names[CLASSEXT_NOWN] = { "movement", "weight", "cost", "cost_per_level", "attack_front", "attack_back",
                                                      "front_count", "back_count", "sprite", "map_sprite", "leader", "compatibility" };
static const long own_max[CLASSEXT_NOWN] = { 9, 255, 65535, 255, 255, 255, 15, 15, SPRITES_FIRST_SHEET + SPRITES_NSHEETS - 1, SPRITES_MAP_LAST, 1, 255 };
static const char *const req_names[4] = { "req_level", "req_ali_min", "req_ali_max", "req_cha_min" };

enum { C_ID, C_NAME, C_HP, C_STAT0, C_BASE = C_STAT0 + NSTAT, C_KIND, C_PAL, C_FLAGS, C_FROM, C_TO, C_GROW0, C_RES0 = C_GROW0 + 4,
       C_REQ0 = C_RES0 + 6, C_OWN0 = C_REQ0 + 4, C_COUNT = C_OWN0 + CLASSEXT_NOWN };

// Columns that only exist for new classes: cut out of the text that table_encode sees.
static int is_cut(const int *col, int k) {
    return k == col[C_BASE] || k == col[C_KIND] || k == col[C_PAL] || k == col[C_FLAGS] || k == col[C_FROM] || k == col[C_TO] ||
           k == col[C_OWN0 + CLASSEXT_OWN_SPRITE] || k == col[C_OWN0 + CLASSEXT_OWN_MAPSPRITE];
}

// A cell of class ids (1..101 regular, 126..254 new) separated by spaces, as a bit set and, when list is not NULL, in order
// (at most CLASSEXT_MAX_TARGETS, the size of the game's Change Class list). That a new id is defined is checked after all mods.
static int parse_id_list(const char *s, uint8_t bits[32], uint8_t *list, uint8_t *nlist, char *msg, size_t msglen) {
    memset(bits, 0, 32);
    if (nlist) *nlist = 0;
    const char *p = s;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        long v = 0;
        int nd = 0;
        for (; *p >= '0' && *p <= '9'; p++, nd++) { v = v * 10 + (*p - '0'); if (v > 1000) break; }
        if (!nd || (*p && *p != ' ') || v < 1 || (v > 101 && v < CLASSEXT_FIRST) || v > CLASSEXT_LAST) {
            snprintf(msg, msglen, "'%s' is not a list of class ids (1..101 or %d..%d) separated by spaces", s, CLASSEXT_FIRST, CLASSEXT_LAST);
            return -1;
        }
        if (list) {
            if (*nlist >= CLASSEXT_MAX_TARGETS) { snprintf(msg, msglen, "'%s' has more than %d classes", s, CLASSEXT_MAX_TARGETS); return -1; }
            list[(*nlist)++] = (uint8_t)v;
        }
        bits[v >> 3] |= (uint8_t)(1 << (v & 7));
    }
    return 0;
}

int classext_split(const char *text, const char *label, char **out, char *err, size_t errlen) {
    char *buf = strdup(text);
    Buf o = {0};
    char **cells = NULL, **hnames = NULL;
    int rc = -1;
    if (!buf || buf_add(&o, "", 0) != 0) { seterr(err, errlen, "out of memory"); goto done; }
    int hdr = 0, lineno = 0, ncell = 0;
    int col[C_COUNT];
    for (int i = 0; i < C_COUNT; i++) col[i] = -1;
    col[C_ID] = 0;
    char *pos = buf;
    while (*pos) {
        char *line = pos;
        char *nl = strchr(pos, '\n');
        if (nl) { *nl = 0; pos = nl + 1; } else pos += strlen(pos);
        size_t ll = strlen(line);
        if (ll && line[ll - 1] == '\r') line[--ll] = 0;
        lineno++;
        if (!ll || line[0] == '#') { buf_add(&o, line, ll); buf_add(&o, "\n", 1); continue; }
        int nc = 1;
        for (char *c = line; *c; c++) if (*c == '\t') nc++;
        char *q = line;
        if (!hdr) {
            hdr = lineno;
            ncell = nc;
            cells = malloc((size_t)ncell * sizeof *cells);
            hnames = malloc((size_t)ncell * sizeof *hnames);
            if (!cells || !hnames) { free(hnames); seterr(err, errlen, "out of memory"); goto done; }
            for (int k = 0; k < nc; k++) {
                char *tab = strchr(q, '\t');
                if (tab) *tab = 0;
                cells[k] = q;
                if (tab) q = tab + 1;
            }
            for (int k = 0; k < nc; k++) {
                hnames[k] = strdup(cells[k]);
                if (!strcmp(cells[k], "name")) col[C_NAME] = k;
                else if (!strcmp(cells[k], "hp")) col[C_HP] = k;
                else if (!strcmp(cells[k], "base_class")) col[C_BASE] = k;
                else if (!strcmp(cells[k], "name_kind")) col[C_KIND] = k;
                else if (!strcmp(cells[k], "palette")) col[C_PAL] = k;
                else if (!strcmp(cells[k], "flags")) col[C_FLAGS] = k;
                else if (!strcmp(cells[k], "change_from")) col[C_FROM] = k;
                else if (!strcmp(cells[k], "change_to")) col[C_TO] = k;
                for (int g = 0; g < 4; g++) { if (!strcmp(cells[k], grow_names[g])) col[C_GROW0 + g] = k; if (!strcmp(cells[k], req_names[g])) col[C_REQ0 + g] = k; }
                for (int g = 0; g < 6; g++) if (!strcmp(cells[k], res_names[g])) col[C_RES0 + g] = k;
                for (int g = 0; g < CLASSEXT_NOWN; g++) if (!strcmp(cells[k], own_names[g])) col[C_OWN0 + g] = k;
                for (int s = 0; s < NSTAT; s++) if (!strcmp(cells[k], stat_names[s])) col[C_STAT0 + s] = k;
            }
            for (int k = 0, first = 1; k < nc; k++) {
                if (is_cut(col, k)) continue;
                if (!first) buf_add(&o, "\t", 1);
                buf_add(&o, cells[k], strlen(cells[k]));
                first = 0;
            }
            buf_add(&o, "\n", 1);
            continue;
        }
        if (nc != ncell) {      // table_encode reports the wrong cell count with its own wording
            buf_add(&o, line, strlen(line));
            buf_add(&o, "\n", 1);
            continue;
        }
        for (int k = 0; k < nc; k++) {
            char *tab = strchr(q, '\t');
            if (tab) *tab = 0;
            cells[k] = q;
            if (tab) q = tab + 1;
        }
        long id;
        if (parse_num(cells[col[C_ID]], &id, 0) != 0 || id < 1) id = 1;      // table_encode reports the bad id
        if (id > CLASSEXT_LAST) {
            seterr(err, errlen, "%s:%d: id %ld is above %d, the last class id (new classes are %d..%d)", label, lineno, id,
                   CLASSEXT_LAST, CLASSEXT_FIRST, CLASSEXT_LAST);
            goto done;
        }
        if (id >= CLASSEXT_FIRST) {
            int ix = (int)id - CLASSEXT_FIRST;
            ClassExt *x = &g_classext;
            int fresh = !x->defined[ix];
            if (fresh) {
                static const int need[] = { C_NAME, C_HP, C_STAT0, C_STAT0 + 1, C_STAT0 + 2, C_STAT0 + 3, C_STAT0 + 4, C_STAT0 + 5, C_BASE };
                for (size_t i = 0; i < sizeof need / sizeof need[0]; i++) {
                    int c = need[i];
                    const char *nm = c == C_NAME ? "name" : c == C_HP ? "hp" : c == C_BASE ? "base_class" : stat_names[c - C_STAT0];
                    if (col[c] < 0) {
                        seterr(err, errlen, "%s:%d: new class %ld needs column '%s' (a new class has name, hp, str, agi, int, cha, ali, luk and base_class)",
                               label, lineno, id, nm);
                        goto done;
                    }
                    if (!*cells[col[c]]) {
                        seterr(err, errlen, "%s:%d: new class %ld: column '%s' is empty", label, lineno, id, nm);
                        goto done;
                    }
                }
                for (int s = 0; s < NSTAT; s++) x->stat[s][ix] = 0;
                x->name_kind[ix] = CLASSEXT_KIND_DEFAULT;
                x->has_palette[ix] = 0;
                for (int g = 0; g < 4; g++) { x->has_grow[g][ix] = 0; x->grow[g][ix] = 0; x->req[g][ix] = 0; }
                for (int g = 0; g < 6; g++) { x->has_res[g][ix] = 0; x->res[g][ix] = 0; }
                for (int g = 0; g < CLASSEXT_NOWN; g++) { x->has_own[g][ix] = 0; x->own[g][ix] = 0; }
                x->req[2][ix] = 255;          // req_ali_max: any alignment
                memset(x->change_from[ix], 0, sizeof x->change_from[ix]);
                x->has_change_to[ix] = 0;
                x->n_change_to[ix] = 0;
            }
            // every other column belongs to base_class
            for (int k = 0; k < nc; k++) {
                int known = k == col[C_ID] || k == col[C_NAME] || k == col[C_HP] || is_cut(col, k);
                for (int s = 0; s < NSTAT; s++) known |= k == col[C_STAT0 + s];
                for (int g = 0; g < 4; g++) known |= k == col[C_GROW0 + g] || k == col[C_REQ0 + g];
                for (int g = 0; g < 6; g++) known |= k == col[C_RES0 + g];
                for (int g = 0; g < CLASSEXT_NOWN; g++) known |= k == col[C_OWN0 + g];
                if (!known && *cells[k]) {
                    seterr(err, errlen, "%s:%d: column '%s' does not exist for new classes (ids %d..%d): a new class takes it from its base_class",
                           label, lineno, hnames[k], CLASSEXT_FIRST, CLASSEXT_LAST);
                    goto done;
                }
            }
            char e2[160];
            if (col[C_NAME] >= 0 && *cells[col[C_NAME]]) {
                size_t n;
                uint8_t tmp[CLASSEXT_NAME_MAX + 8];
                if (table_text_unescape(cells[col[C_NAME]], tmp, &n, sizeof tmp, e2, sizeof e2) != 0) {
                    seterr(err, errlen, "%s:%d: column 'name': %s", label, lineno, e2);
                    goto done;
                }
                if (n < 1 || n > CLASSEXT_NAME_MAX) {
                    seterr(err, errlen, "%s:%d: column 'name': a name is 1..%d bytes", label, lineno, CLASSEXT_NAME_MAX);
                    goto done;
                }
                memcpy(x->name[ix], tmp, n);
                x->name[ix][n] = 0;
                x->namelen[ix] = (uint8_t)n;
            }
            if (col[C_HP] >= 0 && *cells[col[C_HP]]) {
                long v;
                if (parse_num(cells[col[C_HP]], &v, 0) != 0) { seterr(err, errlen, "%s:%d: column 'hp': '%s' is not a number", label, lineno, cells[col[C_HP]]); goto done; }
                if (v > 65535) { seterr(err, errlen, "%s:%d: column 'hp': %ld is out of range 0..65535", label, lineno, v); goto done; }
                x->hp[ix] = (uint16_t)v;
            }
            for (int s = 0; s < NSTAT; s++) {
                int c = col[C_STAT0 + s];
                if (c < 0 || !*cells[c]) continue;
                long v;
                if (parse_num(cells[c], &v, 0) != 0) { seterr(err, errlen, "%s:%d: column '%s': '%s' is not a number", label, lineno, stat_names[s], cells[c]); goto done; }
                if (v > 255) { seterr(err, errlen, "%s:%d: column '%s': %ld is out of range 0..255", label, lineno, stat_names[s], v); goto done; }
                x->stat[s][ix] = (uint8_t)v;
            }
            if (col[C_BASE] >= 0 && *cells[col[C_BASE]]) {
                long v;
                if (parse_num(cells[col[C_BASE]], &v, 0) != 0 || v < 1 || v > 101) {
                    seterr(err, errlen, "%s:%d: column 'base_class': '%s' is not a class id in 1..101 (a new class takes its data from a regular class)",
                           label, lineno, cells[col[C_BASE]]);
                    goto done;
                }
                x->base_class[ix] = (uint8_t)v;
            }
            if (col[C_KIND] >= 0 && *cells[col[C_KIND]]) {
                long v;
                if (parse_num(cells[col[C_KIND]], &v, 0) != 0 || !(v == 0 || v == 1 || v == 2 || v == 4)) {
                    seterr(err, errlen, "%s:%d: column 'name_kind': '%s' is not 0, 1, 2 or 4", label, lineno, cells[col[C_KIND]]);
                    goto done;
                }
                x->name_kind[ix] = (uint8_t)v;
            }
            if (col[C_PAL] >= 0 && *cells[col[C_PAL]]) {
                long v;
                if (parse_num(cells[col[C_PAL]], &v, 1) != 0 || v > 65535) {
                    seterr(err, errlen, "%s:%d: column 'palette': '%s' is not a number in 0..65535 (decimal or 0x hex)", label, lineno, cells[col[C_PAL]]);
                    goto done;
                }
                x->palette[ix] = (uint16_t)v;
                x->has_palette[ix] = 1;
            }
            for (int g = 0; g < 4 + 4 + 6; g++) {      // growth, requirements, resistances: u8 columns
                int c = g < 4 ? col[C_GROW0 + g] : g < 8 ? col[C_REQ0 + g - 4] : col[C_RES0 + g - 8];
                const char *nm = g < 4 ? grow_names[g] : g < 8 ? req_names[g - 4] : res_names[g - 8];
                if (c < 0 || !*cells[c]) continue;
                long v;
                if (parse_num(cells[c], &v, 0) != 0) { seterr(err, errlen, "%s:%d: column '%s': '%s' is not a number", label, lineno, nm, cells[c]); goto done; }
                if (v > 255) { seterr(err, errlen, "%s:%d: column '%s': %ld is out of range 0..255", label, lineno, nm, v); goto done; }
                if (g < 4) { x->grow[g][ix] = (uint8_t)v; x->has_grow[g][ix] = 1; }
                else if (g < 8) x->req[g - 4][ix] = (uint8_t)v;
                else { x->res[g - 8][ix] = (uint8_t)v; x->has_res[g - 8][ix] = 1; }
            }
            for (int g = 0; g < CLASSEXT_NOWN; g++) {  // own movement, weight, cost, attacks, counts, sprites
                int c = col[C_OWN0 + g];
                if (c < 0 || !*cells[c]) continue;
                long v;
                if (parse_num(cells[c], &v, 0) != 0) { seterr(err, errlen, "%s:%d: column '%s': '%s' is not a number", label, lineno, own_names[g], cells[c]); goto done; }
                if (v > own_max[g]) { seterr(err, errlen, "%s:%d: column '%s': %ld is out of range 0..%ld", label, lineno, own_names[g], v, own_max[g]); goto done; }
                if (g == CLASSEXT_OWN_MAPSPRITE && v > 49 && v < SPRITES_MAP_FIRST) {
                    seterr(err, errlen, "%s:%d: column 'map_sprite': %ld is not a sprite (0..49 are the game's, %d..%d are new)", label, lineno, v,
                           SPRITES_MAP_FIRST, SPRITES_MAP_LAST);
                    goto done;
                }
                x->own[g][ix] = (uint16_t)v;
                x->has_own[g][ix] = 1;
            }
            if (col[C_FROM] >= 0 && *cells[col[C_FROM]]) {
                char msg[200];
                if (parse_id_list(cells[col[C_FROM]], x->change_from[ix], NULL, NULL, msg, sizeof msg) != 0) {
                    seterr(err, errlen, "%s:%d: column 'change_from': %s", label, lineno, msg);
                    goto done;
                }
            }
            if (col[C_TO] >= 0 && *cells[col[C_TO]]) {
                char msg[200];
                uint8_t bits[32];
                if (parse_id_list(cells[col[C_TO]], bits, x->change_to[ix], &x->n_change_to[ix], msg, sizeof msg) != 0) {
                    seterr(err, errlen, "%s:%d: column 'change_to': %s", label, lineno, msg);
                    goto done;
                }
                x->has_change_to[ix] = 1;
            }
            if (col[C_FLAGS] >= 0 && *cells[col[C_FLAGS]]) {
                long v;
                if (parse_num(cells[col[C_FLAGS]], &v, 0) != 0 || v != 0) {
                    seterr(err, errlen, "%s:%d: column 'flags': '%s' is not 0 (the column is reserved)", label, lineno, cells[col[C_FLAGS]]);
                    goto done;
                }
            }
            x->defined[ix] = 1;
            snprintf(x->src[ix], sizeof x->src[ix], "%s:%d", label, lineno);
            buf_add(&o, "\n", 1);        // keep the line numbering
            continue;
        }
        for (int k = 0; k < nc; k++) {
            if (is_cut(col, k) && *cells[k]) {
                seterr(err, errlen, "%s:%d: column '%s' only exists for new classes (ids %d..%d)", label, lineno, hnames[k],
                       CLASSEXT_FIRST, CLASSEXT_LAST);
                goto done;
            }
        }
        for (int k = 0, first = 1; k < nc; k++) {
            if (is_cut(col, k)) continue;
            if (!first) buf_add(&o, "\t", 1);
            buf_add(&o, cells[k], strlen(cells[k]));
            first = 0;
        }
        buf_add(&o, "\n", 1);
    }
    *out = o.p;
    o.p = NULL;
    rc = 0;
done:
    if (hnames) for (int k = 0; k < ncell; k++) free(hnames[k]);
    free(hnames);
    free(cells);
    free(o.p);
    free(buf);
    return rc;
}

int classext_finalize(ClassExt *x, char *err, size_t errlen) {
    int n = 0;
    for (int i = 0; i < CLASSEXT_MAX; i++) if (x->defined[i]) n = i + 1;
    x->n = 0;
    x->text_used = 0;
    for (int i = 0; i < n; i++) {
        if (!x->defined[i]) {
            seterr(err, errlen, "class %d is not defined (new classes must be consecutive from %d; a later row is defined at %s)",
                   CLASSEXT_FIRST + i, CLASSEXT_FIRST, x->src[n - 1]);
            return -1;
        }
        for (int id = CLASSEXT_FIRST; id <= CLASSEXT_LAST; id++) {        // a new id in change_from / change_to must be defined
            if (id < CLASSEXT_FIRST + n) continue;
            int bad = x->change_from[i][id >> 3] & (1 << (id & 7));
            for (int k = 0; k < x->n_change_to[i]; k++) bad |= x->change_to[i][k] == id;
            if (bad) {
                seterr(err, errlen, "%s: class %d in change_from / change_to is not defined (the new classes are %d..%d)", x->src[i], id,
                       CLASSEXT_FIRST, CLASSEXT_FIRST + n - 1);
                return -1;
            }
        }
        if (x->text_used + x->namelen[i] + 1 > CLASSEXT_TEXT_SIZE) {
            seterr(err, errlen, "%s: the names of the new classes do not fit (%d bytes in all)", x->src[i], CLASSEXT_TEXT_SIZE);
            return -1;
        }
        memcpy(x->text + x->text_used, x->name[i], x->namelen[i]);
        x->text[x->text_used + x->namelen[i]] = 0;
        x->ptr[i] = (uint16_t)(CLASSEXT_TEXT_BASE + x->text_used);
        x->text_used += x->namelen[i] + 1;
    }
    x->n = n;
    return 0;
}

int classext_index(const ClassExt *x, uint32_t id) {
    if (id < CLASSEXT_FIRST || id > CLASSEXT_LAST) return -1;
    int i = (int)(id - CLASSEXT_FIRST);
    return i < x->n ? i : -1;
}

int classext_text(const ClassExt *x, uint32_t a, uint8_t *out) {
    if (a < CLASSEXT_TEXT_BASE || a >= CLASSEXT_TEXT_BASE + (uint32_t)x->text_used) return 0;
    *out = x->text[a - CLASSEXT_TEXT_BASE];
    return 1;
}

int classext_req_ok(const ClassExt *x, int i, uint32_t level, uint32_t ali, uint32_t cha) {
    return level >= x->req[0][i] && cha >= x->req[3][i] && ali >= x->req[1][i] && ali <= x->req[2][i];
}
