#include "res/stageext.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/fsutil.h"
#include "res/ini.h"
#include "res/table.h"

StageExt g_stageext;

// ROM tables indexed by stage that the new stage replaces (bank 00 / 05 / 11 addresses, see stageov.c)
#define MAP_RECORD 0xD2B7u        // 00:D2B7, 4 bytes per stage: width, height (32-tile units), address of the first block pointer
#define ROSTER_PTR 0xD353u        // 05:D353, one word per stage: the roster
#define NAME_PTR 0xEB7Au          // 11:EB7A, one word per stage: the stage name
#define TITLE_PTR 0xE9DBu         // 11:E9DB, one word per stage: the scene title

void stageext_reset(void) {
    stagemap_new_free(&g_stageext.map);
    memset(&g_stageext, 0, sizeof g_stageext);
}

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

static int parse_int(const char *s, long lo, long hi, long *v) {
    char *end;
    long n = strtol(s, &end, 10);
    if (end == s || *end || n < lo || n > hi) return -1;
    *v = n;
    return 0;
}

static int read_text(const char *dir, const char *name, const char *label, char **out, char *err, size_t errlen) {
    if (strstr(name, "..") || name[0] == '/') {
        seterr(err, errlen, "%s: file '%s' must stay inside the mod directory", label, name);
        return -1;
    }
    char path[1500];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    uint8_t *buf;
    size_t len;
    if (fs_read_file(path, &buf, &len) != 0) { seterr(err, errlen, "%s: cannot read %s", label, name); return -1; }
    if (strlen((char *)buf) != len) { free(buf); seterr(err, errlen, "%s: %s contains a NUL byte", label, name); return -1; }
    *out = (char *)buf;
    return 0;
}

// Units TSV: a header with the columns class, b0, b2 .. b10 (and optionally id, ignored), then one row per roster record
// (up to 10). The columns are those of the `stage_units` table. Records that are not listed are unused (class 255).
static int parse_units(const char *text, const char *label, uint8_t out[STAGEEXT_RECORDS][STAGEEXT_RECORD_BYTES],
                       char *err, size_t errlen) {
    static const char *const cols[STAGEEXT_RECORD_BYTES] = { "b0", "class", "b2", "b3", "b4", "b5", "b6", "b7", "b8", "b9", "b10" };
    for (int r = 0; r < STAGEEXT_RECORDS; r++) {
        memset(out[r], 0xFF, STAGEEXT_RECORD_BYTES);
        out[r][9] = out[r][10] = 0;
    }
    int hdr = 0, line = 0, row = 0, colidx[16], ncol = 0;
    for (const char *p = text; *p;) {
        const char *nl = strchr(p, '\n');
        size_t n = nl ? (size_t)(nl - p) : strlen(p);
        line++;
        char buf[512];
        size_t m = n < sizeof buf - 1 ? n : sizeof buf - 1;
        memcpy(buf, p, m);
        buf[m] = 0;
        p += n + (nl ? 1 : 0);
        if (m && buf[m - 1] == '\r') buf[--m] = 0;
        if (!m || buf[0] == '#') continue;
        char *cell[16];
        int nc = 0;
        for (char *c = buf;; c++) {
            if (nc == 16) { seterr(err, errlen, "%s:%d: too many columns", label, line); return -1; }
            cell[nc++] = c;
            while (*c && *c != '\t') c++;
            if (!*c) break;
            *c = 0;
        }
        if (!hdr) {
            hdr = 1;
            ncol = nc;
            int seen[STAGEEXT_RECORD_BYTES] = { 0 };
            for (int i = 0; i < nc; i++) {
                colidx[i] = -2;
                if (!strcmp(cell[i], "id")) continue;
                for (int k = 0; k < STAGEEXT_RECORD_BYTES; k++)
                    if (!strcmp(cell[i], cols[k])) { colidx[i] = k; seen[k] = 1; }
                if (colidx[i] == -2) { seterr(err, errlen, "%s:%d: unknown column '%s'", label, line, cell[i]); return -1; }
            }
            for (int k = 0; k < STAGEEXT_RECORD_BYTES; k++)
                if (!seen[k]) { seterr(err, errlen, "%s:%d: missing column '%s'", label, line, cols[k]); return -1; }
            continue;
        }
        if (row >= STAGEEXT_RECORDS) { seterr(err, errlen, "%s:%d: more than %d records", label, line, STAGEEXT_RECORDS); return -1; }
        if (nc != ncol) { seterr(err, errlen, "%s:%d: expected %d columns, found %d", label, line, ncol, nc); return -1; }
        for (int i = 0; i < nc; i++) {
            if (colidx[i] < 0) continue;
            long v;
            if (parse_int(cell[i], 0, 255, &v) != 0) {
                seterr(err, errlen, "%s:%d: column '%s': '%s' is not a number 0..255", label, line, cols[colidx[i]], cell[i]);
                return -1;
            }
            out[row][colidx[i]] = (uint8_t)v;
        }
        row++;
    }
    if (!hdr) { seterr(err, errlen, "%s: no header line", label); return -1; }
    return 0;
}

int stageext_load(const char *dir, const char *label, const char *text, char *err, size_t errlen) {
    Ini ini;
    char e[300];
    if (ini_parse(&ini, text, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); return -1; }
    const IniSection *s = NULL;
    for (int i = 0; i < ini.nsections; i++) {
        if (!strcmp(ini.sections[i].name, "stage")) { s = &ini.sections[i]; break; }
    }
    int rc = -1;
    StageExt x;
    memset(&x, 0, sizeof x);
    char *maptext = NULL, *unitstext = NULL;
    if (!s) { seterr(err, errlen, "%s: no [stage] section", label); goto done; }
    for (int i = 0; i < s->npairs; i++) {
        static const char *const known[] = { "name", "title", "base", "unlock_after", "x", "y", "label", "map", "units", NULL };
        int ok = 0;
        for (int k = 0; known[k]; k++) ok |= !strcmp(s->pairs[i].key, known[k]);
        if (!ok) { seterr(err, errlen, "%s:%d: unknown key '%s' in [stage]", label, s->line, s->pairs[i].key); goto done; }
    }
    const char *v;
    long n;
    if (!(v = ini_get(s, "base"))) { seterr(err, errlen, "%s:%d: [stage] needs 'base' (the stage whose tables it reads, 0..29)", label, s->line); goto done; }
    if (parse_int(v, 0, 29, &n) != 0) { seterr(err, errlen, "%s:%d: base must be a stage number 0..29", label, s->line); goto done; }
    x.base = (uint8_t)n;
    if ((v = ini_get(s, "name"))) {
        size_t l = 0;
        e[0] = 0;
        if (table_text_unescape(v, x.name, &l, STAGEEXT_TEXT_MAX, e, sizeof e) != 0 || !l) {
            seterr(err, errlen, "%s:%d: name: %s", label, s->line, e[0] ? e : "must not be empty");
            goto done;
        }
        x.namelen = (int)l;
    }
    if ((v = ini_get(s, "title"))) {
        size_t l = 0;
        e[0] = 0;
        if (table_text_unescape(v, x.title, &l, STAGEEXT_TEXT_MAX, e, sizeof e) != 0 || !l) {
            seterr(err, errlen, "%s:%d: title: %s", label, s->line, e[0] ? e : "must not be empty");
            goto done;
        }
        x.titlelen = (int)l;
    }
    if ((v = ini_get(s, "unlock_after"))) {
        char buf[200];
        snprintf(buf, sizeof buf, "%s", v);
        for (char *t = strtok(buf, " ,\t"); t; t = strtok(NULL, " ,\t")) {
            if (parse_int(t, 0, 29, &n) != 0) {
                seterr(err, errlen, "%s:%d: unlock_after: '%s' is not a stage number 0..29", label, s->line, t);
                goto done;
            }
            x.unlock |= 1u << n;
        }
    }
    const char *xv = ini_get(s, "x"), *yv = ini_get(s, "y");
    if (xv || yv) {
        long px, py;
        if (!xv || !yv || parse_int(xv, 0, 255, &px) != 0 || parse_int(yv, 0, 255, &py) != 0) {
            seterr(err, errlen, "%s:%d: x and y must both be given, numbers 0..255", label, s->line);
            goto done;
        }
        x.has_pos = 1;
        x.x = (int)px;
        x.y = (int)py;
    }
    if ((v = ini_get(s, "label"))) snprintf(x.label, sizeof x.label, "%s", v);
    if ((v = ini_get(s, "map"))) {
        if (read_text(dir, v, label, &maptext, err, errlen) != 0) goto done;
        if (stagemap_new(maptext, v, &x.map, err, errlen) != 0) goto done;
        x.has_map = 1;
    }
    if ((v = ini_get(s, "units"))) {
        if (read_text(dir, v, label, &unitstext, err, errlen) != 0) goto done;
        if (parse_units(unitstext, v, x.units, err, errlen) != 0) goto done;
        x.has_units = 1;
    }
    snprintf(x.src, sizeof x.src, "%s", label);
    x.defined = 1;
    stageext_reset();
    g_stageext = x;
    rc = 0;
done:
    if (rc != 0) stagemap_new_free(&x.map);
    free(maptext);
    free(unitstext);
    ini_free(&ini);
    return rc;
}

static int win_alloc(StageExt *x, size_t n, int *bank, uint16_t *off) {
    for (int b = 0; b < STAGEEXT_WIN_BANKS; b++) {
        if (x->win_used[b] + n <= STAGEEXT_WIN_SIZE) {
            *bank = b;
            *off = x->win_used[b];
            x->win_used[b] = (uint16_t)(x->win_used[b] + n);
            return 0;
        }
    }
    return -1;
}

int stageext_finalize(StageExt *x, char *err, size_t errlen) {
    if (!x->defined) return 0;
    memset(x->win, 0, sizeof x->win);
    memset(x->win_used, 0, sizeof x->win_used);
    memset(x->ptrs, 0, sizeof x->ptrs);
    memset(x->text, 0, sizeof x->text);
    if (x->has_units) {
        int b;
        uint16_t off;
        win_alloc(x, STAGEEXT_RECORDS * STAGEEXT_RECORD_BYTES, &b, &off);   // first: bank 05 at 6000
        for (int r = 0; r < STAGEEXT_RECORDS; r++) memcpy(x->win[b] + off + r * STAGEEXT_RECORD_BYTES, x->units[r], STAGEEXT_RECORD_BYTES);
    }
    if (x->has_map) {
        for (int i = 0; i < x->map.nblocks; i++) {
            int b;
            uint16_t off;
            if (win_alloc(x, x->map.len[i], &b, &off) != 0) {
                seterr(err, errlen, "%s: the map is too big for the stage overlay (%zu bytes of compressed block %d did not fit)",
                       x->src, x->map.len[i], i);
                return -1;
            }
            memcpy(x->win[b] + off, x->map.blocks[i], x->map.len[i]);
            uint32_t a = STAGEEXT_WIN_BASE + off;
            x->ptrs[3 * i] = (uint8_t)a;
            x->ptrs[3 * i + 1] = (uint8_t)(a >> 8);
            x->ptrs[3 * i + 2] = (uint8_t)(STAGEEXT_WIN_FIRST_BANK + b);
        }
    }
    size_t t = 0;
    if (x->namelen) {
        x->name_ptr = (uint16_t)(STAGEEXT_TEXT_BASE + t);
        memcpy(x->text + t, x->name, (size_t)x->namelen);
        t += (size_t)x->namelen + 1;
    }
    if (x->titlelen) {
        x->title_ptr = (uint16_t)(STAGEEXT_TEXT_BASE + t);
        memcpy(x->text + t, x->title, (size_t)x->titlelen);
        t += (size_t)x->titlelen + 1;
    }
    return 0;
}

int stageext_window(const StageExt *x, uint32_t bank, uint32_t addr, uint8_t *out) {
    if (!x->defined) return 0;
    bank &= 0x7f;
    if (bank == 0 && addr >= STAGEEXT_WIN_BASE && addr < STAGEEXT_WIN_BASE + sizeof x->ptrs) {
        *out = x->ptrs[addr - STAGEEXT_WIN_BASE];
        return 1;
    }
    if (bank >= STAGEEXT_WIN_FIRST_BANK && bank < STAGEEXT_WIN_FIRST_BANK + STAGEEXT_WIN_BANKS && addr >= STAGEEXT_WIN_BASE &&
        addr < STAGEEXT_WIN_BASE + STAGEEXT_WIN_SIZE) {
        int b = (int)bank - STAGEEXT_WIN_FIRST_BANK;
        if (addr - STAGEEXT_WIN_BASE >= x->win_used[b]) return 0;
        *out = x->win[b][addr - STAGEEXT_WIN_BASE];
        return 1;
    }
    if (bank == 0x11 && addr >= STAGEEXT_TEXT_BASE && addr < STAGEEXT_TEXT_BASE + STAGEEXT_TEXT_SIZE) {
        *out = x->text[addr - STAGEEXT_TEXT_BASE];
        return 1;
    }
    return 0;
}

int stageext_shadow(const StageExt *x, uint32_t bank, uint32_t addr, uint8_t *out) {
    if (!x->defined) return 0;
    bank &= 0x7f;
    uint32_t b = x->base;
    if (bank == 0 && x->has_map && addr >= MAP_RECORD + 4 * b && addr < MAP_RECORD + 4 * b + 4) {
        uint8_t rec[4] = { (uint8_t)x->map.w, (uint8_t)x->map.h, (uint8_t)STAGEEXT_WIN_BASE, (uint8_t)(STAGEEXT_WIN_BASE >> 8) };
        *out = rec[addr - MAP_RECORD - 4 * b];
        return 1;
    }
    if (bank == 5 && x->has_units && addr >= ROSTER_PTR + 2 * b && addr < ROSTER_PTR + 2 * b + 2) {
        *out = (uint8_t)((STAGEEXT_WIN_BASE >> (8 * (addr - ROSTER_PTR - 2 * b))) & 0xff);
        return 1;
    }
    if (bank == 0x11 && x->namelen && addr >= NAME_PTR + 2 * b && addr < NAME_PTR + 2 * b + 2) {
        *out = (uint8_t)(x->name_ptr >> (8 * (addr - NAME_PTR - 2 * b)));
        return 1;
    }
    if (bank == 0x11 && x->titlelen && addr >= TITLE_PTR + 2 * b && addr < TITLE_PTR + 2 * b + 2) {
        *out = (uint8_t)(x->title_ptr >> (8 * (addr - TITLE_PTR - 2 * b)));
        return 1;
    }
    return 0;
}

int stageext_unlocked(const StageExt *x, const uint8_t *flags) {
    for (int s = 0; s < 30; s++)
        if ((x->unlock >> s & 1) && !flags[s]) return 0;
    return 1;
}
