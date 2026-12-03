#include "res/table.h"
#include "res/music.h"
#include "res/textcodec.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------------------------------------------------------------- helpers

typedef struct { char *p; size_t len, cap; } SBuf;

static int sb_add(SBuf *b, const char *s, size_t n) {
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
static int sb_puts(SBuf *b, const char *s) { return sb_add(b, s, strlen(s)); }

static int col_width(ColKind k) { return (k == COL_U16 || k == COL_S16 || k == COL_COLOR || k == COL_BITS) ? 2 : 1; }
static int col_signed(ColKind k) { return k == COL_S8 || k == COL_S16; }
static int col_blob(ColKind k) { return k == COL_TEXT || k == COL_LIST || k == COL_MSG || k == COL_STRS || k == COL_SPRITES; }
static int col_numeric(ColKind k) { return k == COL_U8 || k == COL_S8 || k == COL_U16 || k == COL_S16 || k == COL_COLOR || k == COL_BITS; }

static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

// ---------------------------------------------------------------- ranges

static uint32_t col_stride(const TableColumn *c) { return c->stride ? c->stride : (uint32_t)col_width(c->kind); }

// Image offset of entry id (1-based) of a numeric column.
static uint32_t col_addr(const TableColumn *c, int id) {
    if (c->offsets) return c->offsets[id - 1] + c->offset;
    return c->offset + (uint32_t)(id - 1) * col_stride(c);
}

static int cmp_range(const void *a, const void *b) {
    const TableRange *x = a, *y = b;
    return x->offset < y->offset ? -1 : x->offset > y->offset;
}

int table_ranges(const TableSchema *s, TableRange *out, int max) {
    // Collect every run of bytes, then sort and merge touching runs, so interleaved (strided)
    // columns that together fill a block of records come out as one range.
    size_t cap = 0;
    for (int i = 0; i < s->ncols; i++) cap += s->cols[i].count + 2;
    TableRange *r = malloc((cap ? cap : 1) * sizeof *r);
    if (!r) return -1;
    size_t nr = 0;
    for (int i = 0; i < s->ncols; i++) {
        const TableColumn *c = &s->cols[i];
        if (col_numeric(c->kind)) {
            uint32_t w = (uint32_t)col_width(c->kind), st = col_stride(c);
            if (st == w && !c->offsets) {
                r[nr].offset = c->offset;
                r[nr++].len = (uint32_t)c->count * w;
            } else {
                for (int k = 0; k < c->count; k++) { r[nr].offset = col_addr(c, k + 1); r[nr++].len = w; }
            }
        } else if (col_blob(c->kind)) {
            if (c->kind != COL_STRS && c->kind != COL_SPRITES) {   // STRS has no pointer table; sprite labels leave theirs in the raw image (it carries the stored order)
                r[nr].offset = c->offset;
                r[nr++].len = (uint32_t)(c->count * 2);
            }
            r[nr].offset = c->block_start;
            r[nr++].len = c->block_end - c->block_start;
        }
    }
    qsort(r, nr, sizeof *r, cmp_range);
    int n = 0;
    TableRange cur = {0, 0};
    for (size_t k = 0; k < nr; k++) {
        if (!r[k].len) continue;
        if (cur.len && r[k].offset <= cur.offset + cur.len) {
            uint32_t e = r[k].offset + r[k].len;
            if (e > cur.offset + cur.len) cur.len = e - cur.offset;
            continue;
        }
        if (cur.len) { if (n < max) out[n] = cur; n++; }
        cur = r[k];
    }
    if (cur.len) { if (n < max) out[n] = cur; n++; }
    free(r);
    return n;
}

static int check_fit(const TableSchema *s, size_t size, char *err, size_t errlen) {
    TableRange r[64];
    int n = table_ranges(s, r, 64);
    if (n < 0 || n > 64) { seterr(err, errlen, "table %s: too many ranges", s->name); return -1; }
    for (int i = 0; i < n; i++)
        if ((uint64_t)r[i].offset + r[i].len > size) {
            seterr(err, errlen, "table %s: range 0x%X+0x%X does not fit the image (size 0x%zX)", s->name,
                   r[i].offset, r[i].len, size);
            return -1;
        }
    for (int i = 0; i < s->ncols; i++)
        if (s->cols[i].kind == COL_BITS && (s->cols[i].width < 1 || s->cols[i].shift < 0 || s->cols[i].shift + s->cols[i].width > 16)) {
            seterr(err, errlen, "table %s: column %s has a bad bit field", s->name, s->cols[i].name);
            return -1;
        }
    for (int i = 0; i < s->ncols; i++)
        if (s->cols[i].count > s->rows) {
            seterr(err, errlen, "table %s: column %s has more entries than rows", s->name, s->cols[i].name);
            return -1;
        }
    return 0;
}

// ---------------------------------------------------------------- text escapes

char *table_text_escape(const uint8_t *s, size_t n) {
    SBuf b = {0};
    if (sb_add(&b, "", 0) != 0) return NULL;
    for (size_t i = 0; i < n; i++) {
        uint8_t c = s[i];
        if (c < 0x20 || c > 0x7E || c == '{' || c == '}' || (c == ' ' && (i == 0 || i == n - 1))) {
            char t[8];
            snprintf(t, sizeof t, "{%02X}", c);
            if (sb_puts(&b, t) != 0) { free(b.p); return NULL; }
        } else if (sb_add(&b, (const char *)&c, 1) != 0) {
            free(b.p);
            return NULL;
        }
    }
    return b.p;
}

static int hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int table_text_unescape(const char *cell, uint8_t *out, size_t *n, size_t outcap, char *err, size_t errlen) {
    size_t o = 0;
    for (const char *p = cell; *p; p++) {
        uint8_t v;
        if (*p == '{') {
            int h1 = hexval(p[1]), h2 = h1 >= 0 ? hexval(p[2]) : -1;
            if (h2 < 0 || p[3] != '}') { seterr(err, errlen, "bad {XX} escape in text"); return -1; }
            v = (uint8_t)(h1 * 16 + h2);
            if (v == 0) { seterr(err, errlen, "text cannot contain a NUL byte"); return -1; }
            p += 3;
        } else if (*p == '}') {
            seterr(err, errlen, "unmatched '}' in text (write it as {7D})");
            return -1;
        } else if ((uint8_t)*p < 0x20) {
            seterr(err, errlen, "control character in text (write it as {XX})");
            return -1;
        } else {
            v = (uint8_t)*p;
        }
        if (o >= outcap) { seterr(err, errlen, "text too long"); return -1; }
        out[o++] = v;
    }
    *n = o;
    return 0;
}

// ---------------------------------------------------------------- text block access

// Sprite-text list at img[st..end): 00 X Y, then pieces 89 tile16 dx dy (more follow) ending with 09 tile16.
// Returns its byte length, or 0 if it does not have exactly that form.
static uint32_t sprites_len(const uint8_t *img, uint32_t st, uint32_t end) {
    uint32_t o = st;
    if (o + 3 > end || img[o] != 0) return 0;
    o += 3;
    for (;;) {
        if (o + 3 > end) return 0;
        if (img[o] == 0x09) return o + 3 - st;
        if (img[o] != 0x89 || o + 5 > end) return 0;
        o += 5;
    }
}

static int sprites_cell(const uint8_t *p, uint32_t l, SBuf *b) {
    char t[48];
    snprintf(t, sizeof t, "@%d", (int8_t)p[1]);
    sb_puts(b, t);
    if (p[2]) { snprintf(t, sizeof t, ",%d", (int8_t)p[2]); sb_puts(b, t); }
    for (uint32_t o = 3; o < l;) {
        unsigned tile = p[o + 1] | (p[o + 2] << 8);
        if (p[o] == 0x09) { snprintf(t, sizeof t, " %X", tile); o += 3; sb_puts(b, t); continue; }
        snprintf(t, sizeof t, " %X:%d", tile, (int8_t)p[o + 3]);
        sb_puts(b, t);
        if (p[o + 4]) { snprintf(t, sizeof t, ",%d", (int8_t)p[o + 4]); sb_puts(b, t); }
        o += 5;
    }
    return 0;
}

// Parse a sprite-text cell (see table.h) into bytes. out needs 3 + 5 * pieces bytes (strlen(cell) is plenty).
int table_sprites_parse(const char *cell, uint8_t *out, size_t *n, char *err, size_t errlen) {
    const char *p = cell;
    size_t k = 0;
    long v, w;
    char *e;
    if (*p++ != '@') { seterr(err, errlen, "a sprite label starts with @X (the start offset)"); return -1; }
    v = strtol(p, &e, 10);
    if (e == p || v < -128 || v > 127) { seterr(err, errlen, "bad start offset"); return -1; }
    p = e;
    w = 0;
    if (*p == ',') { w = strtol(p + 1, &e, 10); if (e == p + 1 || w < -128 || w > 127) { seterr(err, errlen, "bad start offset"); return -1; } p = e; }
    out[k++] = 0; out[k++] = (uint8_t)v; out[k++] = (uint8_t)w;
    int pieces = 0;
    while (*p) {
        if (*p++ != ' ') { seterr(err, errlen, "pieces must be separated by single spaces"); return -1; }
        long tile = strtol(p, &e, 16);
        if (e == p || *p == '-' || *p == '+' || tile < 0 || tile > 0x1FF) { seterr(err, errlen, "bad tile (hex 0..1FF)"); return -1; }
        p = e;
        pieces++;
        if (*p == ':') {
            long dx = strtol(p + 1, &e, 10), dy = 0;
            if (e == p + 1 || dx < -128 || dx > 127) { seterr(err, errlen, "bad advance after tile %lX", tile); return -1; }
            p = e;
            if (*p == ',') { dy = strtol(p + 1, &e, 10); if (e == p + 1 || dy < -128 || dy > 127) { seterr(err, errlen, "bad advance after tile %lX", tile); return -1; } p = e; }
            out[k++] = 0x89; out[k++] = (uint8_t)(tile & 0xFF); out[k++] = (uint8_t)(tile >> 8);
            out[k++] = (uint8_t)dx; out[k++] = (uint8_t)dy;
            if (!*p) { seterr(err, errlen, "the last piece has no advance"); return -1; }
        } else {
            if (*p) { seterr(err, errlen, "only the last piece may have no advance (tile %lX)", tile); return -1; }
            out[k++] = 0x09; out[k++] = (uint8_t)(tile & 0xFF); out[k++] = (uint8_t)(tile >> 8);
        }
    }
    if (!pieces) { seterr(err, errlen, "a label needs at least one piece"); return -1; }
    *n = k;
    return 0;
}


// Locate the string for id (1-based) in the image as it stands. Returns 0, -1 with err.
static int text_at(const TableColumn *c, const uint8_t *img, int id, uint32_t *start, uint32_t *len,
                   char *err, size_t errlen, const char *tname) {
    if (c->kind == COL_STRS) {      // no pointers: skip id - 1 strings
        uint32_t st = c->block_start;
        for (int k = 1; k < id; k++) {
            while (st < c->block_end && img[st]) st++;
            st++;
        }
        uint32_t e = st;
        while (e < c->block_end && img[e]) e++;
        if (st >= c->block_end || e >= c->block_end) {
            seterr(err, errlen, "%s.%s id %d: string is not terminated in its block", tname, c->name, id);
            return -1;
        }
        *start = st;
        *len = e - st;
        return 0;
    }
    uint32_t pp = c->offset + (uint32_t)(id - 1) * 2;
    unsigned p = img[pp] | (img[pp + 1] << 8);
    if (p < 0x8000) { seterr(err, errlen, "%s.%s id %d: bad pointer 0x%04X", tname, c->name, id, p); return -1; }
    uint32_t st = c->bank_base + (p - 0x8000);
    if (st < c->block_start || st >= c->block_end) {
        seterr(err, errlen, "%s.%s id %d: string is outside its text block", tname, c->name, id);
        return -1;
    }
    uint32_t e = st;
    if (c->kind == COL_SPRITES) {
        uint32_t sl = sprites_len(img, st, c->block_end);
        if (!sl) { seterr(err, errlen, "%s.%s id %d: not a valid sprite label", tname, c->name, id); return -1; }
        *start = st;
        *len = sl;
        return 0;
    }
    if (c->kind == COL_MSG) {
        size_t tl = text_string_length(img, c->block_end, st);
        e = tl ? st + (uint32_t)tl - 1 : c->block_end;      // e = the END byte
    } else {
        while (e < c->block_end && img[e]) e++;
    }
    if (e >= c->block_end) { seterr(err, errlen, "%s.%s id %d: string is not terminated in its block", tname, c->name, id); return -1; }
    *start = st;
    *len = e - st;
    return 0;
}

// ---------------------------------------------------------------- decode

// Message cell text: markup, with a space at either end written as {20} (spreadsheets strip it).
char *table_msg_cell(const uint8_t *s, size_t l) {
    char *m = text_markup_decode(s, l);
    if (!m) return NULL;
    size_t n = strlen(m);
    char *o = malloc(n + 13);
    if (!o) { free(m); return NULL; }
    size_t k = 0, from = 0;
    if (n && m[0] == ' ') { memcpy(o, "{20}", 4); k = 4; from = 1; }
    size_t to = n;
    int tail = n > from && m[n - 1] == ' ';
    if (tail) to = n - 1;
    memcpy(o + k, m + from, to - from);
    k += to - from;
    if (tail) { memcpy(o + k, "{20}", 4); k += 4; }
    o[k] = 0;
    free(m);
    return o;
}

int table_decode(const TableSchema *s, const uint8_t *img, size_t size, char **out, size_t *len,
                 char *err, size_t errlen) {
    if (check_fit(s, size, err, errlen) != 0) return -1;
    SBuf b = {0};
    int rc = -1;
    sb_add(&b, "", 0);
    // header
    sb_puts(&b, "id");
    for (int i = 0; i < s->ncols; i++) { sb_puts(&b, "\t"); sb_puts(&b, s->cols[i].name); }
    sb_puts(&b, "\n");

    // verify text layout up front
    for (int i = 0; i < s->ncols; i++) {
        const TableColumn *c = &s->cols[i];
        if (!col_blob(c->kind)) continue;
        uint32_t expect = c->block_start;
        if (c->kind == COL_MSG) {       // strings may share tails: only bounds here, the round trip below checks the rest
            for (int id = 1; id <= c->count; id++) {
                uint32_t st, l;
                if (text_at(c, img, id, &st, &l, err, errlen, s->name) != 0) goto done;
            }
            continue;
        }
        if (c->kind == COL_SPRITES) {   // any order, but together they must fill the block from its start
            uint32_t *sts = malloc((size_t)c->count * sizeof *sts), *lns = malloc((size_t)c->count * sizeof *lns);
            int bad = !sts || !lns;
            if (bad) seterr(err, errlen, "out of memory");
            for (int id = 1; !bad && id <= c->count; id++)
                bad = text_at(c, img, id, &sts[id - 1], &lns[id - 1], err, errlen, s->name) != 0;
            while (!bad && expect < c->block_end) {
                int hit = -1;
                for (int k = 0; k < c->count; k++) if (sts[k] == expect) hit = k;
                if (hit < 0) break;
                expect += lns[hit];
            }
            if (!bad && expect > c->block_end) { seterr(err, errlen, "%s.%s: labels overrun the block", s->name, c->name); bad = 1; }
            for (uint32_t k = expect; !bad && k < c->block_end; k++)
                if (img[k]) { seterr(err, errlen, "%s.%s: labels are not packed from the start of the block", s->name, c->name); bad = 1; }
            if (!bad) for (int k = 0; k < c->count; k++)
                if (sts[k] >= expect) { seterr(err, errlen, "%s.%s: labels are not packed from the start of the block", s->name, c->name); bad = 1; }
            free(sts); free(lns);
            if (bad) goto done;
            continue;
        }
        for (int id = 1; id <= c->count; id++) {
            uint32_t st, l;
            if (text_at(c, img, id, &st, &l, err, errlen, s->name) != 0) goto done;
            if (st != expect) {
                seterr(err, errlen, "%s.%s id %d: strings are not packed in id order", s->name, c->name, id);
                goto done;
            }
            expect = st + l + 1;
        }
        if (expect > c->block_end) { seterr(err, errlen, "%s.%s: strings overrun the block", s->name, c->name); goto done; }
        for (uint32_t k = expect; k < c->block_end; k++)
            if (img[k]) { seterr(err, errlen, "%s.%s: non-zero data after the last string", s->name, c->name); goto done; }
    }

    for (int id = 1; id <= s->rows; id++) {
        char num[32];
        snprintf(num, sizeof num, "%d", id);
        sb_puts(&b, num);
        for (int i = 0; i < s->ncols; i++) {
            const TableColumn *c = &s->cols[i];
            sb_puts(&b, "\t");
            if (c->kind == COL_INFO) {
                char cell[256] = "";
                if (c->info) c->info(img, size, id, cell, sizeof cell);
                char *e = table_text_escape((const uint8_t *)cell, strlen(cell));
                if (!e) goto done;
                sb_puts(&b, e);
                free(e);
            } else if (id > c->count) {
                // empty cell
            } else if (col_blob(c->kind)) {
                uint32_t st, l;
                if (text_at(c, img, id, &st, &l, err, errlen, s->name) != 0) goto done;
                if (c->kind == COL_LIST) {
                    for (uint32_t k = 0; k < l; k++) {
                        snprintf(num, sizeof num, k ? " %u" : "%u", img[st + k]);
                        sb_puts(&b, num);
                    }
                } else if (c->kind == COL_SPRITES) {
                    sprites_cell(img + st, l, &b);
                } else if (c->kind == COL_MSG) {
                    char *m = table_msg_cell(img + st, l);
                    if (!m) { seterr(err, errlen, "out of memory"); goto done; }
                    sb_puts(&b, m);
                    free(m);
                } else {
                    char *e = table_text_escape(img + st, l);
                    if (!e) goto done;
                    sb_puts(&b, e);
                    free(e);
                }
            } else {
                const uint8_t *p = img + col_addr(c, id);
                int v;
                if (c->kind == COL_COLOR) {
                    unsigned w = (unsigned)(p[0] | (p[1] << 8));
                    if (w & 0x8000) {
                        seterr(err, errlen, "%s.%s id %d: colour 0x%04X has bit 15 set (cannot round-trip)", s->name,
                               c->name, id, w);
                        goto done;
                    }
                    unsigned r = w & 31, g = (w >> 5) & 31, bl = (w >> 10) & 31;
                    snprintf(num, sizeof num, "#%02X%02X%02X", (r << 3) | (r >> 2), (g << 3) | (g >> 2),
                             (bl << 3) | (bl >> 2));
                    sb_puts(&b, num);
                    continue;
                }
                switch (c->kind) {
                case COL_BITS: v = ((p[0] | (p[1] << 8)) >> c->shift) & ((1 << c->width) - 1); break;
                case COL_U8: v = p[0]; break;
                case COL_S8: v = (int8_t)p[0]; break;
                case COL_U16: v = p[0] | (p[1] << 8); break;
                default: v = (int16_t)(p[0] | (p[1] << 8)); break;
                }
                snprintf(num, sizeof num, "%d", v);
                sb_puts(&b, num);
            }
        }
        sb_puts(&b, "\n");
    }
    if (!b.p) { seterr(err, errlen, "out of memory"); goto done; }
    // message columns: the decoded cells must re-encode to the original block and pointers
    for (int i = 0; i < s->ncols; i++) {
        const TableColumn *c = &s->cols[i];
        if (c->kind != COL_MSG) continue;
        uint8_t *copy = malloc(size);
        if (!copy) { seterr(err, errlen, "out of memory"); goto done; }
        memcpy(copy, img, size);
        char e2[200] = "";
        int bad = table_encode(s, b.p, s->name, copy, size, 0, e2, sizeof e2) != 0;
        if (bad) seterr(err, errlen, "%s.%s: decoded text does not re-encode (%s)", s->name, c->name, e2);
        else if (memcmp(copy + c->offset, img + c->offset, (size_t)c->count * 2) ||
                 memcmp(copy + c->block_start, img + c->block_start, c->block_end - c->block_start)) {
            seterr(err, errlen, "%s.%s: decoded text does not re-encode to the original bytes", s->name, c->name);
            bad = 1;
        }
        free(copy);
        if (bad) goto done;
    }
    rc = 0;
done:
    if (rc != 0) { free(b.p); return -1; }
    *out = b.p;
    *len = b.len;
    return 0;
}

// ---------------------------------------------------------------- encode

typedef struct { uint8_t *data; size_t len; int set; int line; } TextCell;

static int parse_int(const char *s, long *v) {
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

// List cell: decimal values 1..255 separated by single spaces. Writes the bytes to out (room for
// strlen(cell) + 1) and sets *n. Returns 0, or -1 with a message in err.
static int list_parse(const char *cell, uint8_t *out, size_t *n, char *err, size_t errlen) {
    size_t k = 0;
    const char *p = cell;
    while (*p) {
        if (k && *p++ != ' ') { seterr(err, errlen, "values must be separated by single spaces"); return -1; }
        long v = 0;
        int digits = 0;
        while (*p >= '0' && *p <= '9') {
            v = v * 10 + (*p++ - '0');
            if (v > 1000) v = 1000;
            digits++;
        }
        if (!digits) { seterr(err, errlen, "expected a number in the list"); return -1; }
        if (v < 1 || v > 255) { seterr(err, errlen, "list value out of range 1..255"); return -1; }
        out[k++] = (uint8_t)v;
    }
    *n = k;
    return 0;
}

void (*g_table_touch)(const TableSchema *s, long id, const TableColumn *c, int line);

int table_encode(const TableSchema *s, const char *text, const char *fname, uint8_t *img, size_t size,
                 int overlay, char *err, size_t errlen) {
    if (check_fit(s, size, err, errlen) != 0) return -1;
    int rc = -1;
    char *buf = strdup(text);
    int *hcol = NULL;          // header cell -> schema column (-1 = id, -2 = ignored info)
    char **cells = NULL;
    char *seen = calloc((size_t)s->rows + 1, 1);
    int *present = calloc((size_t)s->ncols, sizeof *present);
    TextCell **tc = calloc((size_t)s->ncols, sizeof *tc);
    int ncell = 0, hdr_line = 0, lineno = 0, nseen = 0;
    if (!buf || !seen || !present || !tc) { seterr(err, errlen, "out of memory"); goto done; }

    char *pos = buf;
    while (*pos) {
        char *line = pos;
        char *nl = strchr(pos, '\n');
        if (nl) { *nl = 0; pos = nl + 1; } else pos += strlen(pos);
        size_t ll = strlen(line);
        if (ll && line[ll - 1] == '\r') line[--ll] = 0;
        lineno++;
        if (!ll || line[0] == '#') continue;

        if (!hdr_line) {                        // header
            hdr_line = lineno;
            ncell = 1;
            for (char *q = line; *q; q++) if (*q == '\t') ncell++;
            hcol = malloc((size_t)ncell * sizeof *hcol);
            cells = malloc((size_t)ncell * sizeof *cells);
            if (!hcol || !cells) { seterr(err, errlen, "out of memory"); goto done; }
            char *q = line;
            for (int k = 0; k < ncell; k++) {
                char *tab = strchr(q, '\t');
                if (tab) *tab = 0;
                if (k == 0) {
                    if (strcmp(q, "id")) { seterr(err, errlen, "%s:%d: first column must be 'id'", fname, lineno); goto done; }
                    hcol[k] = -1;
                } else {
                    int ci = -1;
                    for (int i = 0; i < s->ncols; i++)
                        if (!strcmp(s->cols[i].name, q) || (s->col_alias && s->col_alias[i] && !strcmp(s->col_alias[i], q))) ci = i;
                    if (ci < 0) { seterr(err, errlen, "%s:%d: unknown column '%s'", fname, lineno, q); goto done; }
                    if (present[ci]) { seterr(err, errlen, "%s:%d: duplicate column '%s'", fname, lineno, q); goto done; }
                    present[ci] = 1;
                    hcol[k] = s->cols[ci].kind == COL_INFO ? -2 : ci;
                    if (col_blob(s->cols[ci].kind)) {
                        tc[ci] = calloc((size_t)s->rows + 1, sizeof **tc);
                        if (!tc[ci]) { seterr(err, errlen, "out of memory"); goto done; }
                    }
                }
                if (tab) q = tab + 1;
            }
            if (!overlay)
                for (int i = 0; i < s->ncols; i++)
                    if (s->cols[i].kind != COL_INFO && !present[i]) {
                        seterr(err, errlen, "%s:%d: missing column '%s'", fname, lineno, s->cols[i].name);
                        goto done;
                    }
            continue;
        }

        // data row
        int nc = 1;
        for (char *q = line; *q; q++) if (*q == '\t') nc++;
        if (nc != ncell) { seterr(err, errlen, "%s:%d: expected %d cells, found %d", fname, lineno, ncell, nc); goto done; }
        char *q = line;
        for (int k = 0; k < ncell; k++) {
            char *tab = strchr(q, '\t');
            if (tab) *tab = 0;
            cells[k] = q;
            if (tab) q = tab + 1;
        }
        long id = 0;
        if (s->row_alias)
            for (int i = 0; i < s->rows; i++)
                if (s->row_alias[i] && !strcmp(s->row_alias[i], cells[0])) id = i + 1;
        if (!id && (parse_int(cells[0], &id) != 0 || id < 1 || id > s->rows)) {
            seterr(err, errlen, "%s:%d: id '%s' is not in 1..%d", fname, lineno, cells[0], s->rows);
            goto done;
        }
        if (seen[id]) { seterr(err, errlen, "%s:%d: duplicate id %ld", fname, lineno, id); goto done; }
        seen[id] = 1;
        nseen++;
        for (int k = 1; k < ncell; k++) {
            int ci = hcol[k];
            if (ci < 0) continue;
            const TableColumn *c = &s->cols[ci];
            const char *cell = cells[k];
            if (!*cell) {
                if (!overlay && id <= c->count && !col_blob(c->kind)) {
                    seterr(err, errlen, "%s:%d: id %ld column '%s' needs a value", fname, lineno, id, c->name);
                    goto done;
                }
                if (!overlay && id <= c->count && col_blob(c->kind)) {   // full table: empty text/list
                    tc[ci][id].set = 1;
                    tc[ci][id].line = lineno;
                    tc[ci][id].data = calloc(1, 1);
                    if (!tc[ci][id].data) { seterr(err, errlen, "out of memory"); goto done; }
                }
                continue;
            }
            if (id > c->count) {
                seterr(err, errlen, "%s:%d: column '%s' has only %d entries, id %ld must be empty", fname, lineno,
                       c->name, c->count, id);
                goto done;
            }
            if (g_table_touch) g_table_touch(s, id, c, lineno);
            if (col_blob(c->kind)) {
                uint8_t *d;
                size_t n;
                char e2[200] = "out of memory";
                if (c->kind == COL_MSG) {
                    d = text_markup_encode(cell, &n, e2, sizeof e2);
                    // with the END that is added, the cell must be exactly one string
                    if (d) {
                        d[n] = 0;               // text_markup_encode leaves room for it
                        if (text_string_length(d, n + 1, 0) != n + 1) {
                            seterr(e2, sizeof e2, "END inside the text (it is added automatically) or truncated arguments");
                            free(d);
                            d = NULL;
                        }
                    }
                } else if (c->kind == COL_SPRITES) {
                    d = malloc(strlen(cell) + 8);
                    if (d && table_sprites_parse(cell, d, &n, e2, sizeof e2) != 0) { free(d); d = NULL; }
                } else {
                    d = malloc(strlen(cell) + 1);
                    if (d && (c->kind == COL_LIST ? list_parse(cell, d, &n, e2, sizeof e2)
                                                  : table_text_unescape(cell, d, &n, strlen(cell), e2, sizeof e2)) != 0) {
                        free(d);
                        d = NULL;
                    }
                }
                if (!d) {
                    seterr(err, errlen, "%s:%d: column '%s': %s", fname, lineno, c->name, e2);
                    goto done;
                }
                tc[ci][id].data = d;
                tc[ci][id].len = n;
                tc[ci][id].set = 1;
                tc[ci][id].line = lineno;
            } else if (c->kind == COL_COLOR) {
                unsigned ch[3] = {0, 0, 0};
                int ok = strlen(cell) == 7 && cell[0] == '#';
                for (int j = 0; ok && j < 3; j++) {
                    int h1 = hexval(cell[1 + 2 * j]), h2 = hexval(cell[2 + 2 * j]);
                    if (h1 < 0 || h2 < 0) ok = 0;
                    else ch[j] = (unsigned)(h1 * 16 + h2) >> 3;
                }
                if (!ok) {
                    seterr(err, errlen, "%s:%d: column '%s': '%s' is not a colour (expected #RRGGBB)", fname, lineno,
                           c->name, cell);
                    goto done;
                }
                unsigned w = ch[0] | (ch[1] << 5) | (ch[2] << 10);
                uint8_t *p = img + col_addr(c, id);
                p[0] = (uint8_t)(w & 0xFF);
                p[1] = (uint8_t)(w >> 8);
            } else {
                long v;
                long lo, hi;
                int w = col_width(c->kind);
                if (c->kind == COL_BITS) { lo = 0; hi = (1L << c->width) - 1; }
                else if (col_signed(c->kind)) { lo = -(1L << (8 * w - 1)); hi = (1L << (8 * w - 1)) - 1; }
                else { lo = 0; hi = (1L << (8 * w)) - 1; }
                if (parse_int(cell, &v) != 0) {
                    seterr(err, errlen, "%s:%d: column '%s': '%s' is not a number", fname, lineno, c->name, cell);
                    goto done;
                }
                if (v < lo || v > hi) {
                    seterr(err, errlen, "%s:%d: column '%s': %ld is out of range %ld..%ld", fname, lineno, c->name,
                           v, lo, hi);
                    goto done;
                }
                if (c->check) {
                    const char *why = c->check(v);
                    if (why) {
                        seterr(err, errlen, "%s:%d: column '%s': %ld %s", fname, lineno, c->name, v, why);
                        goto done;
                    }
                }
                if (c->upload && !(c->upload == 2 && v == 255) && v > music_upload_limit()) {
                    seterr(err, errlen, "%s:%d: column '%s': upload id %ld does not exist (the songs are uploads 4..23, the ending 24%s)",
                           fname, lineno, c->name, v, music_upload_limit() >= MUSIC_NEW_UPLOAD ? ", the added song 37" : "; a [song] 33 section adds upload 37");
                    goto done;
                }
                uint8_t *p = img + col_addr(c, id);
                if (c->kind == COL_BITS) {      // read-modify-write: the other fields of the word stay
                    unsigned mask = ((1u << c->width) - 1) << c->shift;
                    unsigned word = (unsigned)(p[0] | (p[1] << 8));
                    v = (long)((word & ~mask) | (((unsigned)v << c->shift) & mask));
                }
                p[0] = (uint8_t)(v & 0xFF);
                if (w == 2) p[1] = (uint8_t)((v >> 8) & 0xFF);
            }
        }
    }
    if (!hdr_line) { seterr(err, errlen, "%s:1: empty table (no header)", fname); goto done; }
    if (!overlay && nseen != s->rows) {
        for (int id = 1; id <= s->rows; id++)
            if (!seen[id]) { seterr(err, errlen, "%s: missing id %d (%d of %d rows present)", fname, id, nseen, s->rows); goto done; }
    }

    // text columns: re-pack the block
    for (int i = 0; i < s->ncols; i++) {
        const TableColumn *c = &s->cols[i];
        if (!col_blob(c->kind) || !present[i]) continue;
        int any = 0;
        for (int id = 1; id <= c->count; id++) if (tc[i][id].set) any = 1;
        if (!any) continue;
        // current strings (before the block is touched)
        uint8_t *nb = calloc(c->block_end - c->block_start, 1);
        uint32_t *starts = malloc((size_t)c->count * sizeof *starts);
        if (!nb || !starts) { free(nb); free(starts); seterr(err, errlen, "out of memory"); goto done; }
        uint32_t used = 0, prev_len = 0;
        int ok = 1;
        int *order = malloc((size_t)c->count * sizeof *order);   // ids in the order they are stored
        if (!order) { free(nb); free(starts); seterr(err, errlen, "out of memory"); goto done; }
        for (int k = 0; k < c->count; k++) order[k] = k + 1;
        if (c->kind == COL_SPRITES) {       // keep the stored order (labels need not be in id order)
            for (int a = 1; a < c->count; a++) {
                int idv = order[a];
                uint32_t sa = img[c->offset + (idv - 1) * 2] | (img[c->offset + (idv - 1) * 2 + 1] << 8);
                int b2 = a - 1;
                while (b2 >= 0 && (uint32_t)(img[c->offset + (order[b2] - 1) * 2] | (img[c->offset + (order[b2] - 1) * 2 + 1] << 8)) > sa) {
                    order[b2 + 1] = order[b2];
                    b2--;
                }
                order[b2 + 1] = idv;
            }
        }
        for (int ix = 0; ix < c->count && ok; ix++) {
            int id = order[ix];
            const uint8_t *d;
            uint32_t l;
            if (tc[i][id].set) {
                d = tc[i][id].data; l = (uint32_t)tc[i][id].len;
                if (c->max_len && l > c->max_len) {
                    seterr(err, errlen, "%s:%d: text in column '%s' is %u bytes, the longest allowed is %u (id %d)", fname,
                           tc[i][id].line, c->name, l, c->max_len, id);
                    ok = 0;
                    break;
                }
            } else {
                uint32_t st;
                if (text_at(c, img, id, &st, &l, err, errlen, s->name) != 0) { ok = 0; break; }
                d = img + st;
            }
            if (c->kind == COL_MSG && id > 1) {     // the string is the tail of the previous one: point into it
                uint32_t ps = starts[id - 2] - c->block_start, pl = prev_len;   // bytes in nb, without the END
                if (l > 0 && l <= pl) {   // an empty message is never shared (the game stores each one)
                    uint32_t t = pl - l, q = 0;
                    while (q < t) { uint8_t b = nb[ps + q++]; if (b < 0x20) q += (uint32_t)text_code_args(b); }
                    if (q == t && !memcmp(nb + ps + t, d, l + 1u)) {
                        starts[id - 1] = starts[id - 2] + t;
                        prev_len = l;
                        continue;
                    }
                }
            }
            if (used + l + (c->kind == COL_SPRITES ? 0 : 1) > c->block_end - c->block_start) {
                seterr(err, errlen, "%s:%d: text in column '%s' does not fit its block (%u bytes) at id %d", fname,
                       tc[i][id].set ? tc[i][id].line : hdr_line, c->name, c->block_end - c->block_start, id);
                ok = 0;
                break;
            }
            memcpy(nb + used, d, l);
            prev_len = l;
            starts[id - 1] = c->block_start + used;
            used += l + (c->kind == COL_SPRITES ? 0 : 1);
        }
        free(order);
        if (ok) {
            memcpy(img + c->block_start, nb, c->block_end - c->block_start);
            for (int id = 1; id <= c->count && c->kind != COL_STRS; id++) {
                uint32_t off = starts[id - 1] - c->bank_base;
                uint32_t p = 0x8000 + off;
                if (starts[id - 1] < c->bank_base || off >= 0x8000) {
                    seterr(err, errlen, "%s: column '%s' string is outside the 16-bit bank window", fname, c->name);
                    ok = 0;
                    break;
                }
                img[c->offset + (id - 1) * 2] = (uint8_t)(p & 0xFF);
                img[c->offset + (id - 1) * 2 + 1] = (uint8_t)(p >> 8);
            }
        }
        free(nb);
        free(starts);
        if (!ok) goto done;
    }
    rc = 0;
done:
    if (tc) {
        for (int i = 0; i < s->ncols; i++)
            if (tc[i]) {
                for (int id = 0; id <= s->rows; id++) free(tc[i][id].data);
                free(tc[i]);
            }
    }
    free(tc);
    free(present);
    free(seen);
    free(cells);
    free(hcol);
    free(buf);
    return rc;
}
