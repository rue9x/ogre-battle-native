#include "res/itemext.h"
#include "res/table.h"
#include "res/textcodec.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ItemExt g_itemext;

static const char *const stat_names[ITEMEXT_STATS] = {
    "str", "int", "res_physical", "res_fire", "res_cold", "res_lightning", "res_black", "res_white",
};
// operand of the long reader -> kind
static const struct { uint32_t operand; int kind; } kinds[] = {
    { 0xBD44, ITEMEXT_K_NAME }, { 0xC610, ITEMEXT_K_VALUE }, { 0xC518, ITEMEXT_K_TYPE },
    { 0xC7A2, ITEMEXT_K_STAT0 }, { 0xC807, ITEMEXT_K_STAT0 + 1 }, { 0xC86C, ITEMEXT_K_STAT0 + 2 },
    { 0xC8D1, ITEMEXT_K_STAT0 + 3 }, { 0xC936, ITEMEXT_K_STAT0 + 4 }, { 0xC99B, ITEMEXT_K_STAT0 + 5 },
    { 0xCA00, ITEMEXT_K_STAT0 + 6 }, { 0xCA65, ITEMEXT_K_STAT0 + 7 },
    { 0xC479, ITEMEXT_K_ROM },          // town kind text pointers (not an item table)
    { 0xCACA, ITEMEXT_K_ROM },          // shop rows: the overlay text window covers their addresses
};

void itemext_reset(void) { memset(&g_itemext, 0, sizeof g_itemext); }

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

static int parse_num(const char *s, long *v) {
    const char *p = s;
    int neg = 0;
    if (*p == '-') { neg = 1; p++; }
    if (!*p) return -1;
    long r = 0;
    for (; *p; p++) {
        if (*p < '0' || *p > '9') return -1;
        r = r * 10 + (*p - '0');
        if (r > 1000000) return -1;
    }
    *v = neg ? -r : r;
    return 0;
}

static const struct { const char *name; uint8_t like; } effects[ITEMEXT_EFFECTS] = {
    {NULL, 0}, {"heal_hp", 166}, {"raise_str", 159}, {"raise_agi", 160}, {"raise_int", 161}, {"raise_cha", 162},
    {"raise_ali", 163}, {"raise_luk", 164},
    {"hp_up", 158}, {"cure", 165}, {"revive", 167},      // no amount: the original routine alone (OGRE-87)
    {"lower_str", 159}, {"lower_agi", 160}, {"lower_int", 161}, {"lower_cha", 162}, {"lower_ali", 163}, {"lower_luk", 164},   // OGRE-94
};

static int effect_by_name(const char *n) {
    for (int k = 1; k < ITEMEXT_EFFECTS; k++) if (!strcmp(effects[k].name, n)) return k;
    return -1;
}

static const char *effect_list(void) {
    return "heal_hp, raise_str, raise_agi, raise_int, raise_cha, raise_ali, raise_luk, hp_up, cure, revive, lower_str, lower_agi, lower_int, lower_cha, lower_ali, lower_luk";
}

int itemext_split(const char *text, const char *label, char **out, char *err, size_t errlen) {
    char *buf = strdup(text);
    Buf o = {0};
    char **cells = NULL;
    int rc = -1;
    if (!buf || buf_add(&o, "", 0) != 0) { seterr(err, errlen, "out of memory"); goto done; }
    int hdr = 0, lineno = 0, ncell = 0;
    int col_id = 0, col_type = -1, col_like = -1, col_effect = -1, col_amount = -1;
    int col_stat[ITEMEXT_STATS], col_name = -1, col_value = -1, col_desc = -1;
    char *pos = buf;
    for (int i = 0; i < ITEMEXT_STATS; i++) col_stat[i] = -1;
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
            if (!cells) { seterr(err, errlen, "out of memory"); goto done; }
            for (int k = 0; k < nc; k++) {
                char *tab = strchr(q, '\t');
                if (tab) *tab = 0;
                cells[k] = q;
                if (tab) q = tab + 1;
            }
            for (int k = 0; k < nc; k++) {
                if (!strcmp(cells[k], "type")) col_type = k;
                else if (!strcmp(cells[k], "like")) col_like = k;
                else if (!strcmp(cells[k], "effect")) col_effect = k;
                else if (!strcmp(cells[k], "amount")) col_amount = k;
                else if (!strcmp(cells[k], "name")) col_name = k;
                else if (!strcmp(cells[k], "value")) col_value = k;
                else if (!strcmp(cells[k], "description")) col_desc = k;
                for (int s = 0; s < ITEMEXT_STATS; s++) if (!strcmp(cells[k], stat_names[s])) col_stat[s] = k;
            }
            // the header without the type column
            for (int k = 0, first = 1; k < nc; k++) {
                if (k == col_type || k == col_like || k == col_desc || k == col_effect || k == col_amount) continue;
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
        if (parse_num(cells[col_id], &id) != 0 || id < 1) {   // table_encode reports the bad id
            id = 1;
        }
        if (id > ITEMEXT_LAST) {
            seterr(err, errlen, "%s:%d: id %ld is above %d, the last item id (new items are %d..%d)", label, lineno, id,
                   ITEMEXT_LAST, ITEMEXT_FIRST, ITEMEXT_LAST);
            goto done;
        }
        if (id >= ITEMEXT_FIRST) {
            int ix = (int)id - ITEMEXT_FIRST;
            ItemExt *x = &g_itemext;
            int fresh = !x->defined[ix];
            // every column of a new item must be there and filled
            if (fresh) {
                const char *miss = NULL;
                if (col_name < 0) miss = "name";
                else if (col_value < 0) miss = "value";
                for (int s = 0; !miss && s < ITEMEXT_STATS; s++) if (col_stat[s] < 0) miss = stat_names[s];
                if (miss) {
                    seterr(err, errlen, "%s:%d: new item %ld needs column '%s' (a new item has every column)", label,
                           lineno, id, miss);
                    goto done;
                }
                if (!*cells[col_name]) { seterr(err, errlen, "%s:%d: new item %ld: column 'name' is empty", label, lineno, id); goto done; }
                if (!*cells[col_value]) { seterr(err, errlen, "%s:%d: new item %ld: column 'value' is empty", label, lineno, id); goto done; }
                for (int s = 0; s < ITEMEXT_STATS; s++)
                    if (!*cells[col_stat[s]]) {
                        seterr(err, errlen, "%s:%d: new item %ld: column '%s' is empty", label, lineno, id, stat_names[s]);
                        goto done;
                    }
                for (int s = 0; s < ITEMEXT_STATS; s++) x->stat[s][ix] = 0;
                x->type[ix] = ITEMEXT_TYPE_DEFAULT;
                x->like[ix] = 0;
                x->effect[ix] = 0;
                x->amount[ix] = 0;
                x->amount_max[ix] = 0;
                x->desclen[ix] = 0;
            }
            char e2[160];
            if (col_name >= 0 && *cells[col_name]) {
                size_t n;
                uint8_t tmp[ITEMEXT_NAME_MAX + 8];
                if (table_text_unescape(cells[col_name], tmp, &n, sizeof tmp, e2, sizeof e2) != 0) {
                    seterr(err, errlen, "%s:%d: column 'name': %s", label, lineno, e2);
                    goto done;
                }
                if (n < 1 || n > ITEMEXT_NAME_MAX) {
                    seterr(err, errlen, "%s:%d: column 'name': a name is 1..%d bytes", label, lineno, ITEMEXT_NAME_MAX);
                    goto done;
                }
                memcpy(x->name[ix], tmp, n);
                x->name[ix][n] = 0;
                x->namelen[ix] = (uint8_t)n;
            }
            if (col_value >= 0 && *cells[col_value]) {
                long v;
                if (parse_num(cells[col_value], &v) != 0) { seterr(err, errlen, "%s:%d: column 'value': '%s' is not a number", label, lineno, cells[col_value]); goto done; }
                if (v < 0 || v > 65535) { seterr(err, errlen, "%s:%d: column 'value': %ld is out of range 0..65535", label, lineno, v); goto done; }
                x->value[ix] = (uint16_t)v;
            }
            for (int s = 0; s < ITEMEXT_STATS; s++) {
                if (col_stat[s] < 0 || !*cells[col_stat[s]]) continue;
                long v;
                if (parse_num(cells[col_stat[s]], &v) != 0) { seterr(err, errlen, "%s:%d: column '%s': '%s' is not a number", label, lineno, stat_names[s], cells[col_stat[s]]); goto done; }
                if (v < -128 || v > 127) { seterr(err, errlen, "%s:%d: column '%s': %ld is out of range -128..127", label, lineno, stat_names[s], v); goto done; }
                x->stat[s][ix] = (int8_t)v;
            }
            if (col_type >= 0 && *cells[col_type]) {
                long v;
                if (parse_num(cells[col_type], &v) != 0 || v < 0 || v > ITEMEXT_TYPE_MAX) {
                    seterr(err, errlen, "%s:%d: column 'type': '%s' is not a number in 0..%d", label, lineno, cells[col_type], ITEMEXT_TYPE_MAX);
                    goto done;
                }
                x->type[ix] = (uint8_t)v;
            }
            if (col_like >= 0 && *cells[col_like]) {
                long v;
                if (parse_num(cells[col_like], &v) != 0 || v < 1 || v > ITEMEXT_LIKE_MAX) {
                    seterr(err, errlen, "%s:%d: column 'like': '%s' is not an original item id in 1..%d", label, lineno, cells[col_like], ITEMEXT_LIKE_MAX);
                    goto done;
                }
                x->like[ix] = (uint8_t)v;
            }
            if (col_effect >= 0 && *cells[col_effect]) {
                int k = effect_by_name(cells[col_effect]);
                if (k < 0) {
                    seterr(err, errlen, "%s:%d: column 'effect': '%s' is not an effect kind (%s)", label, lineno, cells[col_effect], effect_list());
                    goto done;
                }
                x->effect[ix] = (uint8_t)k;
            }
            if (col_amount >= 0 && *cells[col_amount]) {
                // `A` (fixed) or `A..B` (OGRE-111: a random value in A..B, stat kinds only; checked below with the kind)
                char buf[64], *dots;
                snprintf(buf, sizeof buf, "%s", cells[col_amount]);
                dots = strstr(buf, "..");
                long v, w = 0;
                if (dots) *dots = 0;
                if (parse_num(buf, &v) != 0 || v < 1 || v > ITEMEXT_AMOUNT_MAX || (dots && (parse_num(dots + 2, &w) != 0 || w < 1 || w > ITEMEXT_AMOUNT_MAX))) {
                    seterr(err, errlen, "%s:%d: column 'amount': '%s' is not %s in 1..%d", label, lineno, cells[col_amount], dots ? "a range A..B of numbers" : "a number", ITEMEXT_AMOUNT_MAX);
                    goto done;
                }
                if (!dots) w = v;
                else if (v > w) {
                    seterr(err, errlen, "%s:%d: column 'amount': '%s' is a range with the first number above the second", label, lineno, cells[col_amount]);
                    goto done;
                }
                x->amount[ix] = (uint8_t)v;
                x->amount_max[ix] = (uint8_t)w;
            }
            if (x->amount_max[ix] != x->amount[ix] && x->effect[ix] == 1) {   // heal_hp; the amount-less kinds report their own error below
                seterr(err, errlen, "%s:%d: new item %ld: effect '%s' takes one amount, not a range (a range is for the raise_* and lower_* kinds)", label, lineno, id, effects[x->effect[ix]].name);
                goto done;
            }
            if (x->effect[ix] && x->like[ix]) {
                seterr(err, errlen, "%s:%d: new item %ld has both 'like' and 'effect' (use one: like copies an original item, effect has its own amount)", label, lineno, id);
                goto done;
            }
            if (x->effect[ix] >= ITEMEXT_FIRST_PLAIN && x->effect[ix] < ITEMEXT_FIRST_LOWER && x->amount[ix]) {
                seterr(err, errlen, "%s:%d: new item %ld: effect '%s' has no amount (the original routine decides; remove the 'amount')", label, lineno, id, effects[x->effect[ix]].name);
                goto done;
            }
            if (x->effect[ix] && (x->effect[ix] < ITEMEXT_FIRST_PLAIN || x->effect[ix] >= ITEMEXT_FIRST_LOWER) && !x->amount[ix]) {
                seterr(err, errlen, "%s:%d: new item %ld has an 'effect' and needs an 'amount' (1..%d)", label, lineno, id, ITEMEXT_AMOUNT_MAX);
                goto done;
            }
            if (!x->effect[ix] && x->amount[ix]) {
                seterr(err, errlen, "%s:%d: new item %ld has an 'amount' without an 'effect'", label, lineno, id);
                goto done;
            }
            if (col_desc >= 0 && *cells[col_desc]) {
                size_t n;
                uint8_t *d = text_markup_encode(cells[col_desc], &n, e2, sizeof e2);
                if (!d) { seterr(err, errlen, "%s:%d: column 'description': %s", label, lineno, e2); goto done; }
                if (n < 1 || n > ITEMEXT_DESC_MAX) {
                    free(d);
                    seterr(err, errlen, "%s:%d: column 'description': a description is 1..%d bytes", label, lineno, ITEMEXT_DESC_MAX);
                    goto done;
                }
                d[n] = 0;
                if (text_string_length(d, n + 1, 0) != n + 1) {
                    free(d);
                    seterr(err, errlen, "%s:%d: column 'description': END inside the text (it is added automatically) or truncated arguments", label, lineno);
                    goto done;
                }
                memcpy(x->desc[ix], d, n + 1);
                x->desclen[ix] = (uint8_t)n;
                free(d);
            }
            x->defined[ix] = 1;
            snprintf(x->src[ix], sizeof x->src[ix], "%s:%d", label, lineno);
            buf_add(&o, "\n", 1);        // keep the line numbering
            continue;
        }
        if (col_type >= 0 && *cells[col_type]) {
            seterr(err, errlen, "%s:%d: column 'type' only exists for new items (ids %d..%d)", label, lineno,
                   ITEMEXT_FIRST, ITEMEXT_LAST);
            goto done;
        }
        if (col_like >= 0 && *cells[col_like]) {
            seterr(err, errlen, "%s:%d: column 'like' only exists for new items (ids %d..%d)", label, lineno,
                   ITEMEXT_FIRST, ITEMEXT_LAST);
            goto done;
        }
        if ((col_effect >= 0 && *cells[col_effect]) || (col_amount >= 0 && *cells[col_amount])) {
            seterr(err, errlen, "%s:%d: columns 'effect' and 'amount' only exist for new items (ids %d..%d)", label, lineno,
                   ITEMEXT_FIRST, ITEMEXT_LAST);
            goto done;
        }
        if (col_desc >= 0 && *cells[col_desc]) {
            seterr(err, errlen, "%s:%d: column 'description' only exists for new items (ids %d..%d)", label, lineno,
                   ITEMEXT_FIRST, ITEMEXT_LAST);
            goto done;
        }
        for (int k = 0, first = 1; k < nc; k++) {
            if (k == col_type || k == col_like || k == col_desc || k == col_effect || k == col_amount) continue;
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
    free(cells);
    free(o.p);
    free(buf);
    return rc;
}

int itemext_finalize(ItemExt *x, char *err, size_t errlen) {
    int n = 0;
    for (int i = 0; i < ITEMEXT_MAX; i++) if (x->defined[i]) n = i + 1;
    x->n = 0;
    x->text_used = 0;
    for (int i = 0; i < n; i++) {
        if (!x->defined[i]) {
            seterr(err, errlen, "item %d is not defined (new items must be consecutive from %d; a later row is defined at %s)",
                   ITEMEXT_FIRST + i, ITEMEXT_FIRST, x->src[n - 1]);
            return -1;
        }
        int dl = x->desclen[i] ? x->desclen[i] + 1 : 1;     // no description: one END byte
        if (x->text_used + x->namelen[i] + 1 + dl > ITEMEXT_TEXT_SIZE) {
            seterr(err, errlen, "%s: the names and descriptions of the new items do not fit (%d bytes in all)", x->src[i], ITEMEXT_TEXT_SIZE);
            return -1;
        }
        memcpy(x->text + x->text_used, x->name[i], x->namelen[i]);
        x->text[x->text_used + x->namelen[i]] = 0;
        x->ptr[i] = (uint16_t)(ITEMEXT_TEXT_BASE + x->text_used);
        x->text_used += x->namelen[i] + 1;
        if (x->desclen[i]) memcpy(x->text + x->text_used, x->desc[i], dl);
        else x->text[x->text_used] = 0;
        x->descptr[i] = (uint16_t)(ITEMEXT_TEXT_BASE + x->text_used);
        x->text_used += dl;
    }
    x->n = n;
    return 0;
}

int itemext_kind(uint32_t operand) {
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++)
        if (kinds[i].operand == operand) return kinds[i].kind;
    return ITEMEXT_K_NONE;
}

int itemext_read(const ItemExt *x, int kind, uint32_t idx, uint8_t *out) {
    if (!x->n) return 0;
    if (kind == ITEMEXT_K_NAME || kind == ITEMEXT_K_VALUE) {
        uint32_t id = idx >> 1;                      // word entries: index = 2 * id + byte
        if (id < ITEMEXT_FIRST || id > ITEMEXT_LAST || (int)(id - ITEMEXT_FIRST) >= x->n) return 0;
        uint32_t w = kind == ITEMEXT_K_NAME ? x->ptr[id - ITEMEXT_FIRST] : x->value[id - ITEMEXT_FIRST];
        *out = (uint8_t)(idx & 1 ? w >> 8 : w);
        return 1;
    }
    uint32_t id = idx;                               // byte entries
    if (kind == ITEMEXT_K_TYPE) {
        if (id < ITEMEXT_FIRST || id > ITEMEXT_LAST || (int)(id - ITEMEXT_FIRST) >= x->n) return 0;
        *out = x->type[id - ITEMEXT_FIRST];
        return 1;
    }
    if (kind < ITEMEXT_K_STAT0 || kind >= ITEMEXT_K_STAT0 + ITEMEXT_STATS) return 0;
    int s = kind - ITEMEXT_K_STAT0;
    if (id >= ITEMEXT_FIRST && id <= ITEMEXT_LAST) {
        *out = (uint8_t)(int)(((int)(id - ITEMEXT_FIRST) < x->n) ? x->stat[s][id - ITEMEXT_FIRST] : 0);
        return 1;
    }
    return 0;
}

int itemext_like(const ItemExt *x, int id) {
    if (id < ITEMEXT_FIRST || id > ITEMEXT_LAST || id - ITEMEXT_FIRST >= x->n) return 0;
    return x->like[id - ITEMEXT_FIRST];
}

uint16_t itemext_desc_ptr(const ItemExt *x, int id) {
    if (id < ITEMEXT_FIRST || id > ITEMEXT_LAST || id - ITEMEXT_FIRST >= x->n) return 0;
    return x->descptr[id - ITEMEXT_FIRST];
}

int itemext_text(const ItemExt *x, uint32_t a, uint8_t *out) {
    if (a >= ITEMEXT_VALUE_BASE && a < ITEMEXT_VALUE_BASE + 2u * (uint32_t)x->n) {   // value table, read through a pointer
        uint32_t i = a - ITEMEXT_VALUE_BASE;
        uint16_t v = x->value[i >> 1];
        *out = (uint8_t)(i & 1 ? v >> 8 : v);
        return 1;
    }
    if (a < ITEMEXT_TEXT_BASE || a >= ITEMEXT_TEXT_BASE + (uint32_t)x->text_used) return 0;
    *out = x->text[a - ITEMEXT_TEXT_BASE];
    return 1;
}

int itemext_effect(const ItemExt *x, int id, int *template_id, int *amount, int *amount_max) {
    if (id < ITEMEXT_FIRST || id > ITEMEXT_LAST || id - ITEMEXT_FIRST >= x->n) return 0;
    int ix = id - ITEMEXT_FIRST, k = x->effect[ix];
    if (!k) return 0;
    *template_id = effects[k].like;
    *amount = x->amount[ix];
    *amount_max = x->amount_max[ix];
    return k;
}
