#include "res/endrules.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/fsutil.h"

EndRules g_endrules;

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

void endrules_reset(void) { endrules_default(&g_endrules); }

static void add(EndRules *x, int ending, int stage, int smin, int nitems, const uint8_t *items, int nclasses,
                const uint8_t *classes, int sprite, int cmin) {
    EndRule *r = &x->r[x->n++];
    memset(r, 0, sizeof *r);
    r->ending = ending;
    r->stage = stage;
    r->score_min = smin;
    r->score_max = 255;
    r->nitems = nitems;
    if (nitems) memcpy(r->items, items, (size_t)nitems);
    r->nclasses = nclasses;
    if (nclasses) memcpy(r->classes, classes, (size_t)nclasses);
    r->sprite = sprite;
    r->cha_min = cmin;
    r->cha_max = 255;
}

// The flattened form of 05:B932 (docs/CAMPAIGN.md 4.2): the nested tests become ordered rules, first match wins.
void endrules_default(EndRules *x) {
    memset(x, 0, sizeof *x);
    // key items: 186 GRAIL, 187 ARMBAND, 188..199 the twelve gems, 7 BRUNHILD
    for (int i = 186; i <= 199; i++) x->keys[x->nkeys++] = (uint8_t)i;
    x->keys[x->nkeys++] = 7;
    static const uint8_t three[3] = { 186, 187, 7 };
    static const uint8_t both[2] = { 103, 99 };
    static const uint8_t c103[1] = { 103 }, c99[1] = { 99 }, c125[1] = { 125 };
    add(x, 12, 29, 0, 0, NULL, 0, NULL, -1, 0);
    add(x, 0, -1, 125, x->nkeys, x->keys, 2, both, -1, 0);
    add(x, 1, -1, 125, 3, three, 0, NULL, 0, 0);
    add(x, 2, -1, 125, 3, three, 0, NULL, -1, 0);
    add(x, 3, -1, 125, 0, NULL, 1, c103, 0, 0);
    add(x, 5, -1, 125, 0, NULL, 0, NULL, 0, 0);
    add(x, 4, -1, 125, 0, NULL, 1, c99, -1, 0);
    add(x, 6, -1, 125, 0, NULL, 0, NULL, -1, 0);
    add(x, 7, -1, 50, 0, NULL, 1, c99, -1, 0);
    add(x, 8, -1, 50, 0, NULL, 0, NULL, -1, 0);
    add(x, 9, -1, 0, 0, NULL, 1, c125, -1, 0);
    add(x, 10, -1, 0, 0, NULL, 0, NULL, -1, 50);
    add(x, 11, -1, 0, 0, NULL, 0, NULL, -1, 0);
}

// ---- text form ----

static char *trim(char *s) {
    while (*s == ' ' || *s == '\r') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\r')) *--e = 0;
    return s;
}

static int parse_num(const char *s, int lo, int hi, int *out) {
    char *end;
    long n = strtol(s, &end, 10);
    if (end == s || *end || n < lo || n > hi) return -1;
    *out = (int)n;
    return 0;
}

// comma separated ids 1..254 into dst (cap entries); empty text is an empty list
static int parse_list(char *s, uint8_t *dst, int cap, int *n) {
    *n = 0;
    if (!*s) return 0;
    for (char *tok = strtok(s, ","); tok; tok = strtok(NULL, ",")) {
        int v;
        if (parse_num(trim(tok), 1, 254, &v) != 0) return -1;
        if (*n >= cap) return -2;
        dst[(*n)++] = (uint8_t)v;
    }
    return 0;
}

enum { C_ENDING, C_STAGE, C_SMIN, C_SMAX, C_ITEMS, C_CLASSES, C_SPRITE, C_CMIN, C_CMAX, C_COUNT };
static const char *const col_names[C_COUNT] = { "ending", "stage", "score_min", "score_max", "items", "classes",
                                                "sprite", "cha_min", "cha_max" };

int endrules_parse(const char *text, const char *label, EndRules *out, char *err, size_t errlen) {
    EndRules x;
    endrules_default(&x);
    x.n = 0;
    int col[C_COUNT];
    for (int i = 0; i < C_COUNT; i++) col[i] = -1;
    int header = 0, ncol = 0;
    char *buf = strdup(text), *save = NULL;
    if (!buf) { seterr(err, errlen, "out of memory"); return -1; }
    int rc = -1;
    for (char *line = strtok_r(buf, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        char *p = line;
        while (*p == ' ' || *p == '\r') p++;
        if (!*p || *p == '#') continue;
        // strtok_r skips empty lines: the real line number counts the newlines before this one
        int ln = 1;
        for (const char *q = text; q < text + (line - buf); q++) ln += *q == '\n';
        char *f[16];
        int nf = 0;
        for (char *c = line;;) {
            if (nf >= 16) { seterr(err, errlen, "%s:%d: too many columns", label, ln); goto done; }
            f[nf++] = c;
            char *t = strchr(c, '\t');
            if (!t) break;
            *t = 0;
            c = t + 1;
        }
        for (int i = 0; i < nf; i++) f[i] = trim(f[i]);
        if (!strcmp(f[0], "keys")) {
            if (header) { seterr(err, errlen, "%s:%d: 'keys' must come before the header", label, ln); goto done; }
            int n;
            if (nf != 2 || parse_list(f[1], x.keys, ENDR_MAX_KEYS, &n) != 0 || n == 0) {
                seterr(err, errlen, "%s:%d: keys needs 1..%d item ids (1..254), comma separated", label, ln, ENDR_MAX_KEYS);
                goto done;
            }
            x.nkeys = n;
            continue;
        }
        if (!header) {
            for (int i = 0; i < nf; i++) {
                int k;
                for (k = 0; k < C_COUNT && strcmp(f[i], col_names[k]); k++) {}
                if (k == C_COUNT) { seterr(err, errlen, "%s:%d: unknown column '%s'", label, ln, f[i]); goto done; }
                if (col[k] >= 0) { seterr(err, errlen, "%s:%d: column '%s' twice", label, ln, f[i]); goto done; }
                col[k] = i;
            }
            if (col[C_ENDING] < 0) { seterr(err, errlen, "%s:%d: the header needs an 'ending' column", label, ln); goto done; }
            ncol = nf;
            header = 1;
            continue;
        }
        if (nf > ncol) { seterr(err, errlen, "%s:%d: %d columns, the header has %d", label, ln, nf, ncol); goto done; }
        while (nf < ncol) f[nf++] = (char *)"";   // empty cells at the end of a line may be left out
        if (x.n >= ENDR_MAX_RULES) { seterr(err, errlen, "%s:%d: more than %d rules", label, ln, ENDR_MAX_RULES); goto done; }
        EndRule *r = &x.r[x.n];
        memset(r, 0, sizeof *r);
        r->stage = -1; r->score_max = 255; r->sprite = -1; r->cha_max = 255;
        const char *cell[C_COUNT];
        for (int k = 0; k < C_COUNT; k++) cell[k] = col[k] >= 0 ? f[col[k]] : "";
        #define NUMCOL(k, dst, lo, hi) do { if (*cell[k] && parse_num(cell[k], lo, hi, &(dst)) != 0) { \
            seterr(err, errlen, "%s:%d: %s must be a number in %d..%d", label, ln, col_names[k], lo, hi); goto done; } } while (0)
        if (parse_num(cell[C_ENDING], 0, ENDR_MAX_ENDING, &r->ending) != 0) {
            seterr(err, errlen, "%s:%d: ending must be a number in 0..%d", label, ln, ENDR_MAX_ENDING);
            goto done;
        }
        NUMCOL(C_STAGE, r->stage, 0, 255);
        NUMCOL(C_SMIN, r->score_min, 0, 255);
        NUMCOL(C_SMAX, r->score_max, 0, 255);
        NUMCOL(C_CMIN, r->cha_min, 0, 255);
        NUMCOL(C_CMAX, r->cha_max, 0, 255);
        if (r->score_min > r->score_max || r->cha_min > r->cha_max) {
            seterr(err, errlen, "%s:%d: a minimum is above its maximum", label, ln);
            goto done;
        }
        if (*cell[C_SPRITE] && parse_num(cell[C_SPRITE], 0, 1, &r->sprite) != 0) {
            seterr(err, errlen, "%s:%d: sprite must be 0 (flag is 0) or 1 (flag is not 0), or empty", label, ln);
            goto done;
        }
        char tmp[200];
        for (int k = C_ITEMS; k <= C_CLASSES; k++) {
            snprintf(tmp, sizeof tmp, "%s", cell[k]);
            int res = k == C_ITEMS ? parse_list(tmp, r->items, ENDR_MAX_LIST, &r->nitems)
                                   : parse_list(tmp, r->classes, ENDR_MAX_LIST, &r->nclasses);
            if (res != 0) {
                seterr(err, errlen, "%s:%d: %s must be up to %d ids (1..254), comma separated", label, ln, col_names[k], ENDR_MAX_LIST);
                goto done;
            }
        }
        #undef NUMCOL
        x.n++;
    }
    if (!header || x.n == 0) { seterr(err, errlen, "%s: no rules (a header line and at least one rule are needed)", label); rc = -1; goto done; }
    {
        const EndRule *l = &x.r[x.n - 1];
        if (l->stage >= 0 || l->score_min > 0 || l->score_max < 255 || l->nitems || l->nclasses || l->sprite >= 0 || l->cha_min > 0 ||
            l->cha_max < 255) {
            seterr(err, errlen, "%s: the last rule must have no conditions, so that one rule always matches", label);
            rc = -1;
            goto done;
        }
    }
        x.custom = 1;
    *out = x;
    rc = 0;
done:
    free(buf);
    return rc;
}

static void put_list(char **p, const uint8_t *v, int n) {
    for (int i = 0; i < n; i++) *p += sprintf(*p, "%s%d", i ? "," : "", v[i]);
}

char *endrules_format(const EndRules *x) {
    char *s = malloc(8192 + (size_t)x->n * 160), *p = s;
    if (!s) return NULL;
    p += sprintf(p,
        "# Ending selection rules (docs/MODDING.md \"Ending rules\", docs/CAMPAIGN.md section 4.2).\n"
        "# The game scores key items held + Lord alignment + Chaos Frame (8-bit sum), then the first rule whose conditions\n"
        "# all hold gives the ending number (the n-th entry of the table `special`). Empty = no condition.\n"
        "# stage: stage number; score_min/score_max, cha_min/cha_max: inclusive ranges; items: all held; classes: all in\n"
        "# the army; sprite: 0 = the Lord's sprite flag is 0, 1 = it is not 0. The last rule must have no conditions.\n"
        "keys\t");
    put_list(&p, x->keys, x->nkeys);
    p += sprintf(p, "\n");
    for (int i = 0; i < C_COUNT; i++) p += sprintf(p, "%s%s", i ? "\t" : "", col_names[i]);
    p += sprintf(p, "\n");
    for (int i = 0; i < x->n; i++) {
        const EndRule *r = &x->r[i];
        p += sprintf(p, "%d\t", r->ending);
        if (r->stage >= 0) p += sprintf(p, "%d", r->stage);
        p += sprintf(p, "\t");
        if (r->score_min > 0) p += sprintf(p, "%d", r->score_min);
        p += sprintf(p, "\t");
        if (r->score_max < 255) p += sprintf(p, "%d", r->score_max);
        p += sprintf(p, "\t");
        put_list(&p, r->items, r->nitems);
        p += sprintf(p, "\t");
        put_list(&p, r->classes, r->nclasses);
        p += sprintf(p, "\t");
        if (r->sprite >= 0) p += sprintf(p, "%d", r->sprite);
        p += sprintf(p, "\t");
        if (r->cha_min > 0) p += sprintf(p, "%d", r->cha_min);
        p += sprintf(p, "\t");
        if (r->cha_max < 255) p += sprintf(p, "%d", r->cha_max);
        p += sprintf(p, "\n");
    }
    return s;
}

int endrules_write_pack(const char *pack_dir, char *err, size_t errlen) {
    char dir[1300], path[1400];
    snprintf(dir, sizeof dir, "%s/campaign", pack_dir);
    if (fs_mkdir_p(dir) != 0) { seterr(err, errlen, "cannot create %s", dir); return -1; }
    EndRules d;
    endrules_default(&d);
    char *t = endrules_format(&d);
    if (!t) { seterr(err, errlen, "out of memory"); return -1; }
    snprintf(path, sizeof path, "%s/endings.tsv", dir);
    FILE *f = fopen(path, "wb");
    int ok = f != NULL;
    if (ok) {
        ok = fwrite(t, 1, strlen(t), f) == strlen(t);
        if (fclose(f) != 0) ok = 0;
    }
    free(t);
    if (!ok) { seterr(err, errlen, "cannot write %s", path); return -1; }
    return 0;
}

// ---- evaluation (wram = bank 7E, offsets as the game's direct page / absolute addresses) ----

// 05:BA49: the item is in one of the 63 slots at $157E (word stride, low byte) or is carried by a unit ($F5BC,X of a
// slot X with a class at $07BA,X)
static int item_held(const uint8_t *w, int id) {
    for (int k = 0; k < 63; k++)
        if (w[0x157E + 2 * k] == id) return 1;
    for (int s = 0; s < 100; s++)
        if (w[0x7BA + s] && w[0xF5BC + s] == id) return 1;
    return 0;
}

// 05:BA05: a unit slot with this class id
static int class_present(const uint8_t *w, int id) {
    for (int s = 0; s < 100; s++)
        if (w[0x7BA + s] == id) return 1;
    return 0;
}

int endrules_score(const EndRules *x, const uint8_t *w) {
    int n = 0;
    for (int i = 0; i < x->nkeys; i++) n += item_held(w, x->keys[i]);
    return (n + w[0x0C1A] + w[0x157C]) & 0xff;
}

int endrules_select(const EndRules *x, const uint8_t *w) {
    int score = endrules_score(x, w);
    for (int i = 0; i < x->n; i++) {
        const EndRule *r = &x->r[i];
        if (r->stage >= 0 && w[0x15FC] != r->stage) continue;
        if (score < r->score_min || score > r->score_max) continue;
        if (r->sprite == 0 && w[0xF620] != 0) continue;
        if (r->sprite == 1 && w[0xF620] == 0) continue;
        if (w[0xF42C] < r->cha_min || w[0xF42C] > r->cha_max) continue;
        int ok = 1;
        for (int k = 0; k < r->nitems && ok; k++) ok = item_held(w, r->items[k]);
        for (int k = 0; k < r->nclasses && ok; k++) ok = class_present(w, r->classes[k]);
        if (ok) return r->ending;
    }
    return x->r[x->n - 1].ending;
}
