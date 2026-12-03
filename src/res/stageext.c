#include "res/stageext.h"
#include "res/music.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/dialogue.h"
#include "res/fsutil.h"
#include "res/lz.h"
#include "res/ini.h"
#include "res/table.h"

StageExt g_stageext[STAGEEXT_MAX];

// ROM tables indexed by stage that the new stage replaces (bank 00 / 05 / 11 addresses, see stageov.c)
#define MAP_RECORD 0xD2B7u        // 00:D2B7, 4 bytes per stage: width, height (32-tile units), address of the first block pointer
#define ROSTER_PTR 0xD353u        // 05:D353, one word per stage: the roster
#define NAME_PTR 0xEB7Au          // 11:EB7A, one word per stage: the stage name
#define TITLE_PTR 0xE9DBu         // 11:E9DB, one word per stage: the scene title
#define TOWN_LIST_PTR 0xD227u     // 05:D227, one word per stage: the town records (9 bytes, ended by FFFE)
#define MUSIC_TYPE 0xD443u        // 05:D443, one byte per stage: the music type
#define SCENE_MUSIC 0xAB26u       // 05:AB26, 2 bytes per row: upload, head
#define START_PTR 0x8782u         // 07:8782, one word per stage: the boss meeting script
#define SCRIPT2_PTR 0x87BEu       // 07:87BE, one word per stage: the script after the battle
#define TOWN_SCRIPTS 0x84AEu      // 07:84AE, one word per stage: the list of town scripts
#define LIST2_SCRIPTS 0x87FAu     // 07:87FA, one word per stage: the second list
#define SHOP_TABLE 0xCACAu        // 07:CACA, 5 bytes per shop number
#define UNIT_COUNT 0xD425u        // 05:D425, one byte per stage: the number of roster records the stage counts ($1632)
#define SLOT_LIST_PTR 0xD3CBu     // 05:D3CB, one word per stage: the list of 10 unit slots (x, y words) -> $1CC7, $1CDB
#define DAY_LIMIT 0xD173u         // 05:D173, one word per stage: the day limit ($1655, compared with the day count $1657)
#define TIME_OFFSET 0xD1AFu       // 05:D1AF, one signed byte per stage: added to / subtracted from the clock byte $1571 ($15FD)
#define RATING_TERMS 0xD407u      // 05:D407, one byte per stage: how many of the 3 measures 05:96DE takes the maximum of ($1631)
#define SWAP_HQ 0xD1CDu           // 05:D1CD, one byte per stage: nonzero swaps the first two locations (05:8147: the headquarters)
#define ENCOUNTER_TABLE 0xE69Fu   // 05:E69F, 9 bytes per stage: 3 x (terrain, level, class); 05:D38F points at the rows
#define GFX_RECORD_INDEX 0xCFF9u  // 00:CFF9, 1 byte per stage: the Mode 7 graphics record (tile set and terrain of the map)
#define DIALOGUE_PTR 0xFEB3u      // 00:FEB3, 3 bytes per stage: the dialogue block (117 + stage)
#define DIALOGUE_FIRST 117

void stageext_reset(void) {
    for (int i = 0; i < STAGEEXT_MAX; i++) {
        stagemap_new_free(&g_stageext[i].map);
        free(g_stageext[i].dialogue);
        events_stage_free(&g_stageext[i].ev);
    }
    memset(g_stageext, 0, sizeof g_stageext);
}

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

static void put16(uint8_t *p, unsigned v) {
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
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

// Split one TSV line at tabs into cells (modifies buf). Returns the cell count, -1 for too many.
static int split_tabs(char *buf, char **cell, int max) {
    int nc = 0;
    for (char *c = buf;; c++) {
        if (nc == max) return -1;
        cell[nc++] = c;
        while (*c && *c != '\t') c++;
        if (!*c) break;
        *c = 0;
    }
    return nc;
}

// Towns TSV: a header, then one row per record of `cities` (2..20). Columns: name (text) or name_ref (raw word), population,
// morale, compatibility, shop, town_type, base; id and stage are ignored. The first two records are the headquarters.
static int parse_towns(const char *text, const char *label, StageExt *x, char *err, size_t errlen) {
    static const char *const cols[] = { "name", "name_ref", "population", "morale", "compatibility", "shop", "town_type", "base" };
    enum { C_NAME, C_REF, C_POP, C_MORALE, C_COMPAT, C_SHOP, C_TYPE, C_BASE, NCOLS };
    int hdr = 0, line = 0, row = 0, colidx[16], ncol = 0, seen[NCOLS] = { 0 };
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
        int nc = split_tabs(buf, cell, 16);
        if (nc < 0) { seterr(err, errlen, "%s:%d: too many columns", label, line); return -1; }
        if (!hdr) {
            hdr = 1;
            ncol = nc;
            for (int i = 0; i < nc; i++) {
                colidx[i] = -2;
                if (!strcmp(cell[i], "id") || !strcmp(cell[i], "stage")) continue;
                for (int k = 0; k < NCOLS; k++)
                    if (!strcmp(cell[i], cols[k])) { colidx[i] = k; seen[k] = 1; }
                if (colidx[i] == -2) { seterr(err, errlen, "%s:%d: unknown column '%s'", label, line, cell[i]); return -1; }
            }
            for (int k = C_POP; k < NCOLS; k++)
                if (!seen[k]) { seterr(err, errlen, "%s:%d: missing column '%s'", label, line, cols[k]); return -1; }
            if (!seen[C_NAME] && !seen[C_REF]) { seterr(err, errlen, "%s:%d: needs a column 'name' or 'name_ref'", label, line); return -1; }
            continue;
        }
        if (row >= STAGEEXT_TOWNS_MAX) {
            seterr(err, errlen, "%s:%d: more than %d towns (the stage loader's arrays hold %d records)", label, line,
                   STAGEEXT_TOWNS_MAX, STAGEEXT_TOWNS_MAX);
            return -1;
        }
        if (nc != ncol) { seterr(err, errlen, "%s:%d: expected %d columns, found %d", label, line, ncol, nc); return -1; }
        uint8_t *r = x->town[row];
        memset(r, 0, STAGEEXT_TOWN_BYTES);
        x->town_namelen[row] = 0;
        for (int i = 0; i < nc; i++) {
            int k = colidx[i];
            if (k < 0) continue;
            long v;
            if (k == C_NAME) {
                size_t l = 0;
                char e[200];
                e[0] = 0;
                if (table_text_unescape(cell[i], x->town_name[row], &l, STAGEEXT_NAME_MAX, e, sizeof e) != 0 || !l) {
                    seterr(err, errlen, "%s:%d: name: %s", label, line, e[0] ? e : "must not be empty");
                    return -1;
                }
                x->town_namelen[row] = (int)l;
                continue;
            }
            long hi = k == C_REF || k == C_POP ? 65535 : 255;
            if (parse_int(cell[i], 0, hi, &v) != 0) {
                seterr(err, errlen, "%s:%d: column '%s': '%s' is not a number 0..%ld", label, line, cols[k], cell[i], hi);
                return -1;
            }
            if (k == C_SHOP && v != 255 && v >= STAGEEXT_SHOP_ROWS) {
                seterr(err, errlen, "%s:%d: shop must be 255 (none) or a shop number 0..%d", label, line, STAGEEXT_SHOP_ROWS - 1);
                return -1;
            }
            switch (k) {
            case C_REF: r[0] = (uint8_t)v; r[1] = (uint8_t)(v >> 8); break;
            case C_POP: r[2] = (uint8_t)v; r[3] = (uint8_t)(v >> 8); break;
            case C_MORALE: r[4] = (uint8_t)v; break;
            case C_COMPAT: r[5] = (uint8_t)v; break;
            case C_SHOP: r[6] = (uint8_t)v; break;
            case C_TYPE: r[7] = (uint8_t)v; break;
            default: r[8] = (uint8_t)v; break;
            }
        }
        if (x->town_namelen[row] && seen[C_REF]) { seterr(err, errlen, "%s:%d: give a name or a name_ref, not both", label, line); return -1; }
        row++;
    }
    if (!hdr) { seterr(err, errlen, "%s: no header line", label); return -1; }
    if (row < 2) { seterr(err, errlen, "%s: a stage needs at least 2 towns (the first two records are the headquarters)", label); return -1; }
    x->ntowns = row;
    return 0;
}

// Shops TSV: a header with `shop` (the number used in the `shop` column of the towns, 0..29) and item1 .. item5; one row per
// shop that the new stage replaces. An `id` column is ignored.
static int parse_shops(const char *text, const char *label, StageExt *x, char *err, size_t errlen) {
    int hdr = 0, line = 0, colidx[16], ncol = 0, seen[6] = { 0 };
    static const char *const cols[] = { "shop", "item1", "item2", "item3", "item4", "item5" };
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
        int nc = split_tabs(buf, cell, 16);
        if (nc < 0) { seterr(err, errlen, "%s:%d: too many columns", label, line); return -1; }
        if (!hdr) {
            hdr = 1;
            ncol = nc;
            for (int i = 0; i < nc; i++) {
                colidx[i] = -2;
                if (!strcmp(cell[i], "id")) continue;
                for (int k = 0; k < 6; k++)
                    if (!strcmp(cell[i], cols[k])) { colidx[i] = k; seen[k] = 1; }
                if (colidx[i] == -2) { seterr(err, errlen, "%s:%d: unknown column '%s'", label, line, cell[i]); return -1; }
            }
            for (int k = 0; k < 6; k++)
                if (!seen[k]) { seterr(err, errlen, "%s:%d: missing column '%s'", label, line, cols[k]); return -1; }
            continue;
        }
        if (nc != ncol) { seterr(err, errlen, "%s:%d: expected %d columns, found %d", label, line, ncol, nc); return -1; }
        long vals[6] = { 0 };
        for (int i = 0; i < nc; i++) {
            if (colidx[i] < 0) continue;
            long hi = colidx[i] == 0 ? STAGEEXT_SHOP_ROWS - 1 : 255;
            if (parse_int(cell[i], 0, hi, &vals[colidx[i]]) != 0) {
                seterr(err, errlen, "%s:%d: column '%s': '%s' is not a number 0..%ld", label, line, cols[colidx[i]], cell[i], hi);
                return -1;
            }
        }
        for (int k = 0; k < 5; k++) x->shops[vals[0]][k] = (uint8_t)vals[k + 1];
        x->shops_set |= 1u << vals[0];
    }
    if (!hdr) { seterr(err, errlen, "%s: no header line", label); return -1; }
    return 0;
}

// Encounters TSV: a header with terrain1 level1 class1 .. terrain3 level3 class3 (the columns of `encounters`; an `id` column is
// ignored) and one row, the 3 neutral monsters of the new stage.
static int parse_encounters(const char *text, const char *label, StageExt *x, char *err, size_t errlen) {
    static const char *const cols[9] = { "terrain1", "level1", "class1", "terrain2", "level2", "class2", "terrain3", "level3", "class3" };
    int hdr = 0, line = 0, colidx[16], ncol = 0, seen[9] = { 0 }, rows = 0;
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
        int nc = split_tabs(buf, cell, 16);
        if (nc < 0) { seterr(err, errlen, "%s:%d: too many columns", label, line); return -1; }
        if (!hdr) {
            hdr = 1;
            ncol = nc;
            for (int i = 0; i < nc; i++) {
                colidx[i] = -2;
                if (!strcmp(cell[i], "id")) continue;
                for (int k = 0; k < 9; k++)
                    if (!strcmp(cell[i], cols[k])) { colidx[i] = k; seen[k] = 1; }
                if (colidx[i] == -2) { seterr(err, errlen, "%s:%d: unknown column '%s'", label, line, cell[i]); return -1; }
            }
            for (int k = 0; k < 9; k++)
                if (!seen[k]) { seterr(err, errlen, "%s:%d: missing column '%s'", label, line, cols[k]); return -1; }
            continue;
        }
        if (nc != ncol) { seterr(err, errlen, "%s:%d: expected %d columns, found %d", label, line, ncol, nc); return -1; }
        if (++rows > 1) { seterr(err, errlen, "%s:%d: the new stage has one row of encounters, found a second", label, line); return -1; }
        for (int i = 0; i < nc; i++) {
            long v;
            if (colidx[i] < 0) continue;
            if (parse_int(cell[i], 0, 255, &v) != 0) {
                seterr(err, errlen, "%s:%d: column '%s': '%s' is not a number 0..255", label, line, cols[colidx[i]], cell[i]);
                return -1;
            }
            x->encounters[colidx[i]] = (uint8_t)v;
        }
    }
    if (!hdr) { seterr(err, errlen, "%s: no header line", label); return -1; }
    if (!rows) { seterr(err, errlen, "%s: no encounter row", label); return -1; }
    x->has_encounters = 1;
    return 0;
}

// Slots TSV: a header with the columns x and y (an `id` column is ignored) and exactly STAGEEXT_SLOTS rows: the unit slots the
// stage can use, as the loader 05:8000 copies them from the list at 05:D3CB (word per column, to $1CC7 and $1CDB; 00:BC0E stores
// them as the position words $1905 and $192D of the unit).
static int parse_slots(const char *text, const char *label, StageExt *x, char *err, size_t errlen) {
    int hdr = 0, line = 0, colidx[16], ncol = 0, seen[2] = { 0 }, rows = 0;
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
        int nc = split_tabs(buf, cell, 16);
        if (nc < 0) { seterr(err, errlen, "%s:%d: too many columns", label, line); return -1; }
        if (!hdr) {
            hdr = 1;
            ncol = nc;
            for (int i = 0; i < nc; i++) {
                colidx[i] = -2;
                if (!strcmp(cell[i], "id")) continue;
                if (!strcmp(cell[i], "x")) colidx[i] = 0;
                else if (!strcmp(cell[i], "y")) colidx[i] = 1;
                else { seterr(err, errlen, "%s:%d: unknown column '%s'", label, line, cell[i]); return -1; }
                seen[colidx[i]] = 1;
            }
            if (!seen[0] || !seen[1]) { seterr(err, errlen, "%s:%d: missing column '%s'", label, line, seen[0] ? "y" : "x"); return -1; }
            continue;
        }
        if (nc != ncol) { seterr(err, errlen, "%s:%d: expected %d columns, found %d", label, line, ncol, nc); return -1; }
        if (rows >= STAGEEXT_SLOTS) { seterr(err, errlen, "%s:%d: more than %d slots", label, line, STAGEEXT_SLOTS); return -1; }
        for (int i = 0; i < nc; i++) {
            long v;
            if (colidx[i] < 0) continue;
            if (parse_int(cell[i], 0, 65535, &v) != 0) {
                seterr(err, errlen, "%s:%d: column '%s': '%s' is not a number 0..65535", label, line, colidx[i] ? "y" : "x", cell[i]);
                return -1;
            }
            put16(x->slots + 4 * rows + 2 * colidx[i], (unsigned)v);
        }
        rows++;
    }
    if (!hdr) { seterr(err, errlen, "%s: no header line", label); return -1; }
    if (rows != STAGEEXT_SLOTS) { seterr(err, errlen, "%s: %d slots, the stage uses exactly %d", label, rows, STAGEEXT_SLOTS); return -1; }
    x->has_slots = 1;
    return 0;
}

int stageext_load(const char *dir, const char *label, const char *text, int id, const char *where, char *err, size_t errlen) {
    if (id < STAGEEXT_ID || id >= STAGEEXT_ID + STAGEEXT_MAX) {
        seterr(err, errlen, "%s: new stage id %d is not allowed: ids are %d..%d", where, id, STAGEEXT_ID, STAGEEXT_ID + STAGEEXT_MAX - 1);
        return -1;
    }
    if (g_stageext[id - STAGEEXT_ID].defined) {
        seterr(err, errlen, "%s: new stage id %d is already defined (%s)", where, id, g_stageext[id - STAGEEXT_ID].where);
        return -1;
    }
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
    char *maptext = NULL, *unitstext = NULL, *slotstext = NULL, *townstext = NULL, *shopstext = NULL, *enctext = NULL, *evtext = NULL;
    if (!s) { seterr(err, errlen, "%s: no [stage] section", label); goto done; }
    for (int i = 0; i < s->npairs; i++) {
        static const char *const known[] = { "name", "title", "base", "unlock_after", "x", "y", "label", "map", "units",
                                          "dialogue", "events", "music", "towns", "shops", "encounters", "unit_count", "slots", "tiles_from", "day_limit", "time_offset", "rating_terms", "swap_headquarters", NULL };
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
    if (id > STAGEEXT_ID && (!x.has_pos || !x.label[0])) {
        // only the first new stage has a hidden place of the original; the others are drawn by the engine (place34) and need both
        seterr(err, errlen, "%s:%d: new stage id %d needs x, y and label (its place on the world map)", label, s->line, id);
        goto done;
    }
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
    if ((v = ini_get(s, "dialogue"))) {
        if (read_text(dir, v, label, &x.dialogue, err, errlen) != 0) goto done;
        snprintf(x.dialogue_src, sizeof x.dialogue_src, "%s", v);
    }
    if ((v = ini_get(s, "events"))) {
        if (read_text(dir, v, label, &evtext, err, errlen) != 0) goto done;
        if (events_assemble_stage(evtext, v, STAGEEXT_WIN_BASE, &x.ev, err, errlen) != 0) goto done;
        x.has_events = 1;
        snprintf(x.events_src, sizeof x.events_src, "%s", v);
    }
    if ((v = ini_get(s, "music"))) {
        long up, hd;
        char buf[80], *sv = NULL, *a, *b;
        snprintf(buf, sizeof buf, "%s", v);
        a = strtok_r(buf, " \t,", &sv);
        b = a ? strtok_r(NULL, " \t,", &sv) : NULL;
        if (!b || strtok_r(NULL, " \t,", &sv) || parse_int(a, 0, 255, &up) != 0 || parse_int(b, 0, 255, &hd) != 0) {
            seterr(err, errlen, "%s:%d: music must be two numbers 0..255: the upload id (song + 4, 255 keeps the running song) and the head", label, s->line);
            goto done;
        }
        if (up != 255 && up > music_upload_limit()) {
            seterr(err, errlen, "%s:%d: music upload id %ld does not exist (the songs are uploads 4..23, the ending 24%s)", label, s->line, up,
                   music_upload_limit() >= MUSIC_NEW_UPLOAD ? ", the added song 37" : "; a [song] 33 section adds upload 37");
            goto done;
        }
        x.has_music = 1;
        x.music_upload = (uint8_t)up;
        x.music_head = (uint8_t)hd;
    }
    if ((v = ini_get(s, "towns"))) {
        if (read_text(dir, v, label, &townstext, err, errlen) != 0) goto done;
        if (parse_towns(townstext, v, &x, err, errlen) != 0) goto done;
        x.has_towns = 1;
    }
    if ((v = ini_get(s, "shops"))) {
        if (read_text(dir, v, label, &shopstext, err, errlen) != 0) goto done;
        if (parse_shops(shopstext, v, &x, err, errlen) != 0) goto done;
    }
    if ((v = ini_get(s, "tiles_from"))) {
        if (parse_int(v, 0, 29, &n) != 0) { seterr(err, errlen, "%s:%d: tiles_from must be a stage number 0..29", label, s->line); goto done; }
        x.has_tiles = 1;
        x.tiles_from = (uint8_t)n;
    }
    if ((v = ini_get(s, "encounters"))) {
        if (read_text(dir, v, label, &enctext, err, errlen) != 0) goto done;
        if (parse_encounters(enctext, v, &x, err, errlen) != 0) goto done;
    }
    if ((v = ini_get(s, "slots"))) {
        if (read_text(dir, v, label, &slotstext, err, errlen) != 0) goto done;
        if (parse_slots(slotstext, v, &x, err, errlen) != 0) goto done;
    }
    if ((v = ini_get(s, "unit_count"))) {
        long n;
        if (parse_int(v, 1, STAGEEXT_RECORDS, &n) != 0) {
            seterr(err, errlen, "%s:%d: unit_count must be a number 1..%d", label, s->line, STAGEEXT_RECORDS);
            goto done;
        }
        if (x.has_units) {
            int used = 0;
            for (int r = 0; r < STAGEEXT_RECORDS; r++) used += x.units[r][1] != 0xFF;
            if (n > used) {
                seterr(err, errlen, "%s:%d: unit_count %ld is more than the %d units of the roster", label, s->line, n, used);
                goto done;
            }
        }
        x.has_unit_count = 1;
        x.unit_count = (uint8_t)n;
    }
    if ((v = ini_get(s, "day_limit"))) {
        long n;
        if (parse_int(v, 1, 65535, &n) != 0) { seterr(err, errlen, "%s:%d: day_limit must be a number 1..65535", label, s->line); goto done; }
        x.has_day_limit = 1;
        x.day_limit = (uint16_t)n;
    }
    if ((v = ini_get(s, "time_offset"))) {
        long n;
        if (parse_int(v, -128, 127, &n) != 0) { seterr(err, errlen, "%s:%d: time_offset must be a number -128..127", label, s->line); goto done; }
        x.has_time_offset = 1;
        x.time_offset = (uint8_t)(int8_t)n;
    }
    if ((v = ini_get(s, "rating_terms"))) {
        long n;
        if (parse_int(v, 1, 3, &n) != 0) { seterr(err, errlen, "%s:%d: rating_terms must be a number 1..3", label, s->line); goto done; }
        x.has_rating_terms = 1;
        x.rating_terms = (uint8_t)n;
    }
    if ((v = ini_get(s, "swap_headquarters"))) {
        long n;
        if (parse_int(v, 0, 1, &n) != 0) { seterr(err, errlen, "%s:%d: swap_headquarters must be 0 or 1", label, s->line); goto done; }
        x.has_swap_hq = 1;
        x.swap_hq = (uint8_t)n;
    }
    snprintf(x.src, sizeof x.src, "%s", label);
    snprintf(x.where, sizeof x.where, "%s", where);
    x.id = id;
    x.defined = 1;
    g_stageext[id - STAGEEXT_ID] = x;
    rc = 0;
done:
    if (rc != 0) {
        stagemap_new_free(&x.map);
        free(x.dialogue);
        events_stage_free(&x.ev);
    }
    free(maptext);
    free(unitstext);
    free(townstext);
    free(shopstext);
    free(enctext);
    free(slotstext);
    free(evtext);
    ini_free(&ini);
    return rc;
}

static int win_alloc_in(StageExt *x, int b, size_t n, uint16_t *off) {
    if (x->win_used[b] + n > STAGEEXT_WIN_SIZE) return -1;
    *off = x->win_used[b];
    x->win_used[b] = (uint16_t)(x->win_used[b] + n);
    return 0;
}

static int win_alloc(StageExt *x, size_t n, int *bank, uint16_t *off) {
    for (int b = 0; b < STAGEEXT_WIN_BANKS; b++) {
        if (win_alloc_in(x, b, n, off) == 0) {
            *bank = b;
            return 0;
        }
    }
    return -1;
}

// Window banks: index 0 = bank 05 (roster, town records), 2 = bank 07 (scripts), 4 = bank 09 (town names).
#define WB_ROSTER 0
#define WB_SCRIPTS 2
#define WB_NAMES 4

int stageext_finalize(StageExt *x, uint8_t **img, size_t *size, char *err, size_t errlen) {
    if (!x->defined) return 0;
    x->labelbin_len = 0;
    if (x->id > STAGEEXT_ID) {          // the place's label list, served at 01:6000 (the other stages' labels are rows of the image)
        char e[200];
        size_t n = 0;
        uint8_t *tmp = malloc(2 * strlen(x->label) + 8);
        int bad = !tmp || table_sprites_parse(x->label, tmp, &n, e, sizeof e) != 0 || n > sizeof x->labelbin;
        if (!bad) memcpy(x->labelbin, tmp, n);
        free(tmp);
        if (bad) {
            seterr(err, errlen, "%s: label: %s", x->src, n > sizeof x->labelbin ? "too long (at most 128 bytes, about 25 letters)" : e);
            return -1;
        }
        x->labelbin_len = (int)n;
    }
    memset(x->win, 0, sizeof x->win);
    memset(x->win_used, 0, sizeof x->win_used);
    memset(x->ptrs, 0, sizeof x->ptrs);
    memset(x->text, 0, sizeof x->text);
    x->town_list = x->town_scripts = x->list2_scripts = x->slot_list = 0;
    x->has_dlg_ptr = 0;
    uint16_t off;
    if (x->has_units) {
        win_alloc_in(x, WB_ROSTER, STAGEEXT_RECORDS * STAGEEXT_RECORD_BYTES, &off);   // first: bank 05 at 6000
        for (int r = 0; r < STAGEEXT_RECORDS; r++) memcpy(x->win[WB_ROSTER] + off + r * STAGEEXT_RECORD_BYTES, x->units[r], STAGEEXT_RECORD_BYTES);
    }

    if (x->has_slots) {
        if (win_alloc_in(x, WB_ROSTER, sizeof x->slots, &off) != 0) {
            seterr(err, errlen, "%s: the unit slots do not fit the stage overlay", x->src);
            return -1;
        }
        memcpy(x->win[WB_ROSTER] + off, x->slots, sizeof x->slots);
        x->slot_list = (uint16_t)(STAGEEXT_WIN_BASE + off);
    }

    // Scripts (bank 07, from 6000: byte 0 is the script that only ends) and the lists of town scripts.
    if (x->has_events || x->has_towns) {
        size_t clen = x->has_events ? x->ev.len : 1;
        if (win_alloc_in(x, WB_SCRIPTS, clen, &off) != 0) {
            seterr(err, errlen, "%s: the scripts are too big for the stage overlay", x->events_src);
            return -1;
        }
        if (x->has_events) memcpy(x->win[WB_SCRIPTS], x->ev.code, clen);
        uint16_t base_list[2][EVSTAGE_MAX_TOWNS];
        int nbase[2] = { 0, 0 };
        if (img) {
            char e[300];
            for (int k = 0; k < 2; k++)
                if (events_base_list(*img, *size, x->base, k, base_list[k], &nbase[k], e, sizeof e) != 0) {
                    seterr(err, errlen, "%s: %s", x->src, e);
                    return -1;
                }
        }
        int sets = 0, ntown = 0;
        for (int k = 0; x->has_events && k < EVSTAGE_MAX_TOWNS; k++)
            if (x->ev.town_set[k] || x->ev.list2_set[k]) { sets = 1; ntown = k + 1; }
        if (x->has_towns) ntown = x->ntowns;
        else if (img && nbase[0] > ntown) ntown = nbase[0];
        if (x->has_towns || sets) {
            for (int k = 0; k < 2; k++) {
                const uint8_t *set = k ? x->ev.list2_set : x->ev.town_set;
                const uint16_t *own = k ? x->ev.list2 : x->ev.town;
                for (int i = 0; x->has_events && i < EVSTAGE_MAX_TOWNS; i++)
                    if (set[i] && i >= ntown) {
                        seterr(err, errlen, "%s: %s %d is set but the stage has %d towns", x->events_src, k ? "list2" : "town", i, ntown);
                        return -1;
                    }
                uint16_t lo;
                if (win_alloc_in(x, WB_SCRIPTS, 2 * (size_t)ntown, &lo) != 0) {
                    seterr(err, errlen, "%s: the scripts are too big for the stage overlay", x->events_src);
                    return -1;
                }
                for (int i = 0; i < ntown; i++) {
                    unsigned a = x->has_events && set[i] ? own[i] : i < nbase[k] ? base_list[k][i] : STAGEEXT_WIN_BASE;
                    put16(x->win[WB_SCRIPTS] + lo + 2 * i, a);
                }
                if (k) x->list2_scripts = (uint16_t)(STAGEEXT_WIN_BASE + lo);
                else x->town_scripts = (uint16_t)(STAGEEXT_WIN_BASE + lo);
            }
        }
    }

    // Town records (bank 05) and their names (bank 09: a word that points at the string, both in the window).
    if (x->has_towns) {
        uint16_t rec;
        if (win_alloc_in(x, WB_ROSTER, (size_t)x->ntowns * STAGEEXT_TOWN_BYTES + 2, &rec) != 0) {
            seterr(err, errlen, "%s: the town records do not fit the stage overlay", x->src);
            return -1;
        }
        for (int i = 0; i < x->ntowns; i++) {
            uint8_t *r = x->win[WB_ROSTER] + rec + i * STAGEEXT_TOWN_BYTES;
            memcpy(r, x->town[i], STAGEEXT_TOWN_BYTES);
            if (x->town_namelen[i]) {
                uint16_t so, po;
                if (win_alloc_in(x, WB_NAMES, (size_t)x->town_namelen[i] + 1, &so) != 0 || win_alloc_in(x, WB_NAMES, 2, &po) != 0) {
                    seterr(err, errlen, "%s: the town names do not fit the stage overlay", x->src);
                    return -1;
                }
                memcpy(x->win[WB_NAMES] + so, x->town_name[i], (size_t)x->town_namelen[i]);
                put16(x->win[WB_NAMES] + po, STAGEEXT_WIN_BASE + so);
                put16(r, STAGEEXT_WIN_BASE + po);
            }
        }
        x->win[WB_ROSTER][rec + x->ntowns * STAGEEXT_TOWN_BYTES] = 0xFE;      // the list ends with the word FFFE
        x->win[WB_ROSTER][rec + x->ntowns * STAGEEXT_TOWN_BYTES + 1] = 0xFF;
        x->town_list = (uint16_t)(STAGEEXT_WIN_BASE + rec);
    }

    // The dialogue block of the base stage with the mod's lines, compressed
    if (x->dialogue && img) {
        uint8_t *nb;
        size_t nlen, clen;
        char e[300];
        if (dialogue_build(*img, *size, DIALOGUE_FIRST + x->base, x->dialogue, x->dialogue_src, &nb, &nlen, e, sizeof e) != 0) {
            seterr(err, errlen, "%s", e);
            return -1;
        }
        if (nlen > DLG_ORIG_MAX) {
            // Over the game's unpack buffer: stored uncompressed in the added area of the image, where the hook on 05:9E85
            // serves its strings (core/itemov.c); the block pointer is the image address (LoROM, bank 30..3F).
            int k = lzblock_extra_add_raw(img, size, nb, nlen, x->dialogue_src, e, sizeof e);
            free(nb);
            size_t at;
            if (k < 0 || lzblock_extra_offset(k, &at) != 0) { seterr(err, errlen, "%s", e); return -1; }
            put16(x->dlg_ptr, 0x8000 | (at & 0x7FFF));
            x->dlg_ptr[2] = (uint8_t)(at >> 15);
            x->has_dlg_ptr = 1;
        } else {
            uint8_t *cb = lz_compress(nb, nlen, &clen);
            free(nb);
            int b;
            if (!cb) { seterr(err, errlen, "out of memory"); return -1; }
            if (win_alloc(x, clen, &b, &off) != 0) {
                seterr(err, errlen, "%s: the dialogue is %zu bytes compressed, too big for the stage overlay", x->dialogue_src, clen);
                free(cb);
                return -1;
            }
            memcpy(x->win[b] + off, cb, clen);
            free(cb);
            put16(x->dlg_ptr, STAGEEXT_WIN_BASE + off);
            x->dlg_ptr[2] = (uint8_t)(STAGEEXT_WIN_FIRST_BANK + b);
            x->has_dlg_ptr = 1;
        }
        x->has_dlg_ptr = 1;
    }

    if (x->has_map) {
        for (int i = 0; i < x->map.nblocks; i++) {
            int b;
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

// Is addr one of the n bytes of the row that starts at `at`? Then *out = bytes[addr - at].
static int row_byte(uint32_t addr, uint32_t at, const uint8_t *bytes, int n, uint8_t *out) {
    if (addr < at || addr >= at + (uint32_t)n) return 0;
    *out = bytes[addr - at];
    return 1;
}

// OGRE-90: the stage loader's read of the graphics record index (00:CFF9 + stage) answers with the row of tiles_from instead.
int stageext_redirect(const StageExt *x, uint32_t bank, uint32_t addr, uint32_t *to) {
    if (!x->defined || !x->has_tiles || (bank & 0x7f) != 0 || addr != GFX_RECORD_INDEX + x->base) return 0;
    *to = GFX_RECORD_INDEX + x->tiles_from;
    return 1;
}

int stageext_shadow(const StageExt *x, uint32_t bank, uint32_t addr, uint8_t *out) {
    if (!x->defined) return 0;
    bank &= 0x7f;
    uint32_t b = x->base;
    uint8_t w[4];
    if (bank == 0) {
        if (x->has_map) {
            uint8_t rec[4] = { (uint8_t)x->map.w, (uint8_t)x->map.h, (uint8_t)STAGEEXT_WIN_BASE, (uint8_t)(STAGEEXT_WIN_BASE >> 8) };
            if (row_byte(addr, MAP_RECORD + 4 * b, rec, 4, out)) return 1;
        }
        if (x->has_dlg_ptr && row_byte(addr, DIALOGUE_PTR + 3 * b, x->dlg_ptr, 3, out)) return 1;
        return 0;
    }
    if (bank == 5) {
        if (x->has_units) {
            put16(w, STAGEEXT_WIN_BASE);
            if (row_byte(addr, ROSTER_PTR + 2 * b, w, 2, out)) return 1;
        }
        if (x->has_unit_count && row_byte(addr, UNIT_COUNT + b, &x->unit_count, 1, out)) return 1;
        if (x->has_day_limit) {
            put16(w, x->day_limit);
            if (row_byte(addr, DAY_LIMIT + 2 * b, w, 2, out)) return 1;
        }
        if (x->has_time_offset && row_byte(addr, TIME_OFFSET + b, &x->time_offset, 1, out)) return 1;
        if (x->has_rating_terms && row_byte(addr, RATING_TERMS + b, &x->rating_terms, 1, out)) return 1;
        if (x->has_swap_hq && row_byte(addr, SWAP_HQ + b, &x->swap_hq, 1, out)) return 1;
        if (x->slot_list) {
            put16(w, x->slot_list);
            if (row_byte(addr, SLOT_LIST_PTR + 2 * b, w, 2, out)) return 1;
        }
        if (x->has_encounters && row_byte(addr, ENCOUNTER_TABLE + 9 * b, x->encounters, 9, out)) return 1;
        if (x->town_list) {
            put16(w, x->town_list);
            if (row_byte(addr, TOWN_LIST_PTR + 2 * b, w, 2, out)) return 1;
        }
        if (x->has_music) {
            w[0] = STAGEEXT_MUSIC_TYPE;
            if (row_byte(addr, MUSIC_TYPE + b, w, 1, out)) return 1;
            w[0] = x->music_upload;
            w[1] = x->music_head;
            if (row_byte(addr, SCENE_MUSIC + 2 * STAGEEXT_MUSIC_ROW, w, 2, out)) return 1;
        }
        return 0;
    }
    if (bank == 7) {
        if (x->has_events && x->ev.has_start) {
            put16(w, x->ev.start);
            if (row_byte(addr, START_PTR + 2 * b, w, 2, out)) return 1;
        }
        if (x->has_events && x->ev.has_script2) {
            put16(w, x->ev.script2);
            if (row_byte(addr, SCRIPT2_PTR + 2 * b, w, 2, out)) return 1;
        }
        if (x->town_scripts) {
            put16(w, x->town_scripts);
            if (row_byte(addr, TOWN_SCRIPTS + 2 * b, w, 2, out)) return 1;
        }
        if (x->list2_scripts) {
            put16(w, x->list2_scripts);
            if (row_byte(addr, LIST2_SCRIPTS + 2 * b, w, 2, out)) return 1;
        }
        for (int r = 0; x->shops_set && r < STAGEEXT_SHOP_ROWS; r++)
            if ((x->shops_set >> r & 1) && row_byte(addr, SHOP_TABLE + 5 * (uint32_t)r, x->shops[r], 5, out)) return 1;
        return 0;
    }
    if (bank == 0x11) {
        if (x->namelen) {
            put16(w, x->name_ptr);
            if (row_byte(addr, NAME_PTR + 2 * b, w, 2, out)) return 1;
        }
        if (x->titlelen) {
            put16(w, x->title_ptr);
            if (row_byte(addr, TITLE_PTR + 2 * b, w, 2, out)) return 1;
        }
    }
    return 0;
}

int stageext_unlocked(const StageExt *x, const uint8_t *flags) {
    for (int s = 0; s < 30; s++)
        if ((x->unlock >> s & 1) && !flags[s]) return 0;
    return 1;
}

// Every stage of the list is built; the ids must be 30, 31, ... without a gap.
int stageext_finalize_all(uint8_t **img, size_t *size, char *err, size_t errlen) {
    for (int i = 1; i < STAGEEXT_MAX; i++)
        if (g_stageext[i].defined && !g_stageext[i - 1].defined) {
            seterr(err, errlen, "%s: new stage id %d needs id %d first (ids are used in order, no gap)", g_stageext[i].where,
                   g_stageext[i].id, STAGEEXT_ID + i - 1);
            return -1;
        }
    for (int i = 0; i < STAGEEXT_MAX; i++)
        if (stageext_finalize(&g_stageext[i], img, size, err, errlen) != 0) return -1;
    return 0;
}
