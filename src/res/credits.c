#include "res/credits.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/fsutil.h"
#include "res/lzblock.h"

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

#define PAIRS (CREDITS_ROWS / 2)
#define MARK 0x00F0          // col 0 of a row: end of a credits page (05:C897..C91F)
#define APOS 0x203F
#define ATTR 0x2000          // attribute of the letters

static uint16_t W(const uint8_t *b, int row, int col) {
    const uint8_t *p = b + 2 * (row * CREDITS_COLS + col);
    return (uint16_t)(p[0] | p[1] << 8);
}
static void setW(uint8_t *b, int row, int col, uint16_t v) {
    uint8_t *p = b + 2 * (row * CREDITS_COLS + col);
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

// Letters: tiles 01..0F are B..P, 20..2A are Q..Z then A (verified against the rolls "OGRE BATTLE", "ACKY YOSHIDA").
static int glyph_of(int c) {
    if (c == 'A') return 0x2A;
    if (c >= 'B' && c <= 'P') return 0x01 + (c - 'B');
    if (c >= 'Q' && c <= 'Z') return 0x20 + (c - 'Q');
    return -1;
}
static int char_of(uint16_t u) {
    if (u >= ATTR + 0x01 && u <= ATTR + 0x0F) return 'B' + (u - ATTR - 0x01);
    if (u >= ATTR + 0x20 && u <= ATTR + 0x29) return 'Q' + (u - ATTR - 0x20);
    if (u == ATTR + 0x2A) return 'A';
    return -1;
}

// The background word of a pair: its most common word outside column 0.
static uint16_t pair_bg(const uint8_t *b, int p) {
    uint16_t best = 0;
    int bestn = -1;
    for (int r = 2 * p; r < 2 * p + 2; r++)
        for (int c = 1; c < CREDITS_COLS; c++) {
            uint16_t v = W(b, r, c);
            int n = 0;
            for (int r2 = 2 * p; r2 < 2 * p + 2; r2++)
                for (int c2 = 1; c2 < CREDITS_COLS; c2++) n += W(b, r2, c2) == v;
            if (n > bestn) { bestn = n; best = v; }
        }
    return best;
}

// Cell kinds of a pair, text of columns c0..c1. Returns 0 blank, 1 text, -1 not editable.
static int pair_text(const uint8_t *b, int p, uint16_t bg, int *c0, int *c1, char *text, size_t cap) {
    int r = 2 * p;
    if ((W(b, r, 0) != bg && W(b, r, 0) != MARK) || W(b, r + 1, 0) != bg) return -1;
    int first = -1, last = -1;
    for (int c = 1; c < CREDITS_COLS; c++)
        if (W(b, r, c) != bg || W(b, r + 1, c) != bg) { if (first < 0) first = c; last = c; }
    if (first < 0) return 0;
    char *o = text;
    for (int c = first; c <= last; c++) {
        uint16_t u = W(b, r, c), l = W(b, r + 1, c);
        if (u == bg && l == bg) *o++ = ' ';
        else if (u == APOS && l == bg) *o++ = '\'';
        else if (u == bg && l == APOS) *o++ = '.';
        else if (char_of(u) > 0 && l == (uint16_t)(u + 0x10)) *o++ = (char)char_of(u);
        else if (u != bg && l == (uint16_t)(u + 0x10)) o += sprintf(o, "{%04X}", u);
        else return -1;
        if ((size_t)(o - text) + 8 > cap) return -1;
    }
    *o = 0;
    *c0 = first;
    *c1 = last;
    return 1;
}

char *credits_format(const uint8_t *b) {
    size_t cap = 4096 + (size_t)PAIRS * 400;
    char *s = malloc(cap), *p = s;
    if (!s) return NULL;
    p += sprintf(p,
        "# Credits text (docs/MODDING.md \"Credits\", docs/CAMPAIGN.md 4.3). One line per pair of tile rows: row, column\n"
        "# (1..31, the screen is 32 tiles wide), text. Letters A-Z, space, ' and . are text. {HHHH} is a raw tile word (the\n"
        "# tile above; the one below is that + $10). A mod lists only the lines it changes; a listed row is replaced\n"
        "# whole. Rows can hold a blank pair too, to add a line. Page breaks and the graphics are not in this file.\n");
    for (int pr = 0; pr < PAIRS; pr++) {
        char text[400];
        int c0 = 0, c1 = 0;
        uint16_t bg = pair_bg(b, pr);
        int k = pair_text(b, pr, bg, &c0, &c1, text, sizeof text);
        if (k > 0) p += sprintf(p, "%d\t%d\t%s\n", 2 * pr, c0, text);
        else if (k < 0) p += sprintf(p, "# row %d: not text (graphics or other glyphs), not editable here\n", 2 * pr);
    }
    return s;
}

static uint8_t *load_block(const uint8_t *img, size_t size, char *err, size_t errlen) {
    char e[300];
    size_t n;
    uint8_t *d = lzblock_load(img, size, LZREF_SITES(LZB_CREDITS_SITES, LZB_CREDITS_SITE_COUNT), NULL, &n, NULL, e, sizeof e);
    if (!d) { seterr(err, errlen, "credits: %s", e); return NULL; }
    if (n != CREDITS_BYTES) {
        seterr(err, errlen, "credits: block is %zu bytes, expected %d", n, CREDITS_BYTES);
        free(d);
        return NULL;
    }
    return d;
}

int credits_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen) {
    char dir[1300], path[1400];
    snprintf(dir, sizeof dir, "%s/campaign", pack_dir);
    if (fs_mkdir_p(dir) != 0) { seterr(err, errlen, "cannot create %s", dir); return -1; }
    uint8_t *d = load_block(img, size, err, errlen);
    if (!d) return -1;
    char *t = credits_format(d);
    free(d);
    if (!t) { seterr(err, errlen, "out of memory"); return -1; }
    snprintf(path, sizeof path, "%s/credits.txt", dir);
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

static int parse_int(const char *s, long lo, long hi, long *out) {
    char *end;
    long n = strtol(s, &end, 10);
    if (end == s || *end || n < lo || n > hi) return -1;
    *out = n;
    return 0;
}

int credits_apply(uint8_t **img, size_t *size, const char *text, const char *label, char *err, size_t errlen) {
    uint8_t *d = load_block(*img, *size, err, errlen);
    if (!d) return -1;
    int rc = -1;
    uint8_t seen[PAIRS] = { 0 };
    uint8_t *orig = malloc(CREDITS_BYTES);
    char *buf = strdup(text), *save = NULL;
    if (!orig || !buf) { seterr(err, errlen, "out of memory"); goto done; }
    memcpy(orig, d, CREDITS_BYTES);
    for (char *line = strtok_r(buf, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
        int ln = 1;
        for (const char *q = text; q < text + (line - buf); q++) ln += *q == '\n';
        char *e = line + strlen(line);
        while (e > line && e[-1] == '\r') *--e = 0;
        if (!*line || *line == '#') continue;
        char *t1 = strchr(line, '\t'), *t2 = t1 ? strchr(t1 + 1, '\t') : NULL;
        if (!t2) { seterr(err, errlen, "%s:%d: expected row<TAB>col<TAB>text", label, ln); goto done; }
        *t1 = 0;
        *t2 = 0;
        long row, col;
        if (parse_int(line, 0, CREDITS_ROWS - 2, &row) != 0 || (row & 1)) {
            seterr(err, errlen, "%s:%d: row must be an even number in 0..%d (the upper row of a pair)", label, ln, CREDITS_ROWS - 2);
            goto done;
        }
        if (parse_int(t1 + 1, 1, CREDITS_COLS - 1, &col) != 0) {
            seterr(err, errlen, "%s:%d: col must be a number in 1..%d", label, ln, CREDITS_COLS - 1);
            goto done;
        }
        int p = (int)(row / 2);
        if (seen[p]) { seterr(err, errlen, "%s:%d: row %ld is listed twice", label, ln, row); goto done; }
        seen[p] = 1;
        uint16_t bg = pair_bg(orig, p);
        char tmp[400];
        int c0, c1;
        if (pair_text(orig, p, bg, &c0, &c1, tmp, sizeof tmp) < 0) {
            seterr(err, errlen, "%s:%d: row %ld is not text (graphics or other glyphs)", label, ln, row);
            goto done;
        }
        // cells of the new text: upper word, lower word
        uint16_t up[CREDITS_COLS + 1], lo[CREDITS_COLS + 1];
        int n = 0;
        for (const char *c = t2 + 1; *c;) {
            if (n >= CREDITS_COLS) break;
            if (*c == '{') {
                char *close;
                unsigned long v = strtoul(c + 1, &close, 16);
                if (close - (c + 1) != 4 || *close != '}') {
                    seterr(err, errlen, "%s:%d: bad raw tile word, expected {HHHH}", label, ln);
                    goto done;
                }
                up[n] = (uint16_t)v;
                lo[n++] = (uint16_t)(v + 0x10);
                c = close + 1;
                continue;
            }
            int ch = toupper((unsigned char)*c);
            if (ch == ' ') { up[n] = bg; lo[n++] = bg; }
            else if (ch == '\'') { up[n] = APOS; lo[n++] = bg; }
            else if (ch == '.') { up[n] = bg; lo[n++] = APOS; }
            else if (glyph_of(ch) >= 0) { up[n] = (uint16_t)(ATTR + glyph_of(ch)); lo[n] = (uint16_t)(up[n] + 0x10); n++; }
            else {
                seterr(err, errlen, "%s:%d: no glyph for '%c' (letters A-Z, space, ' and . only; {HHHH} for a raw tile)", label, ln, ch);
                goto done;
            }
            c++;
        }
        if (col + n > CREDITS_COLS) {
            seterr(err, errlen, "%s:%d: the text does not fit: column %ld + %d characters is past the 32 columns", label, ln, col, n);
            goto done;
        }
        for (int c = 1; c < CREDITS_COLS; c++) { setW(d, (int)row, c, bg); setW(d, (int)row + 1, c, bg); }
        for (int k = 0; k < n; k++) { setW(d, (int)row, (int)col + k, up[k]); setW(d, (int)row + 1, (int)col + k, lo[k]); }
    }
    {
        char what[700];
        snprintf(what, sizeof what, "%s: credits", label);
        rc = lzblock_store(img, size, LZREF_SITES(LZB_CREDITS_SITES, LZB_CREDITS_SITE_COUNT), d, CREDITS_BYTES, what, err, errlen);
    }
done:
    free(buf);
    free(orig);
    free(d);
    return rc;
}
