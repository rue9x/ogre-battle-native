#include "res/attackname.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/lzblock.h"

int g_attackname_extra;
int g_attackpal_extra;
uint32_t g_attackname_len;

AttackExt g_attackext;

void attackname_reset(void) {
    memset(&g_attackext, 0, sizeof g_attackext);
    g_attackname_extra = 0;
    g_attackpal_extra = 0;
    g_attackname_len = 0;
}

uint32_t attackname_address(void) {
    size_t off;
    if (!g_attackname_extra || lzblock_extra_offset(g_attackname_extra - 1, &off) != 0) return 0;
    off += 4;                                       // the strings follow the 4-byte block header
    return ((uint32_t)(off >> 15) << 16) | 0x8000u | (uint32_t)(off & 0x7FFF);
}

int attackname_apply(const TableSchema *s, const char *text, const char *label, uint8_t **img, size_t *size, char *err,
                     size_t errlen) {
    const TableColumn *code = &s->cols[0], *name = &s->cols[1];
    uint32_t orig = name->block_end - name->block_start, wide = (uint32_t)name->count * (ATTACKNAME_MAX_LEN + 1);
    if (name->block_start + wide > *size) { snprintf(err, errlen, "%s: image too small for the attack names", label); return -1; }
    // Encode into a copy where the block is as wide as the longest allowed names, so that the packing code is the one of
    // every other string table; the copy holds the names of the earlier mods, wherever they are stored.
    uint8_t *tmp = malloc(*size);
    if (!tmp) { snprintf(err, errlen, "out of memory"); return -1; }
    memcpy(tmp, *img, *size);
    if (g_attackname_extra) {
        size_t off;
        if (lzblock_extra_offset(g_attackname_extra - 1, &off) != 0) { free(tmp); snprintf(err, errlen, "%s: lost the added name block", label); return -1; }
        memcpy(tmp + name->block_start, *img + off + 4, g_attackname_len);
    }
    TableColumn cols[2] = { *code, *name };
    cols[1].block_end = name->block_start + wide;
    TableSchema ws = *s;
    ws.cols = cols;
    int rc = table_encode(&ws, text, label, tmp, *size, 1, err, errlen);
    if (rc == 0) {
        uint32_t total = 0;
        for (int k = 0; k < name->count; k++) total += (uint32_t)strlen((char *)tmp + name->block_start + total) + 1;
        memcpy(*img + code->offset, tmp + code->offset, (size_t)code->count);
        if (total <= orig) {
            memcpy(*img + name->block_start, tmp + name->block_start, orig);   // zero padded as table_encode does
            g_attackname_extra = 0;
        } else {
            int k = lzblock_extra_add_raw(img, size, tmp + name->block_start, total, label, err, errlen);
            if (k < 0) rc = -1;
            else {
                g_attackname_extra = k + 1;
                g_attackname_len = total;
            }
        }
    }
    free(tmp);
    return rc;
}

// ---- new attack codes (OGRE-95)
#define NAME_CODES 0xE3BDu          // 54 codes, FF end (01:E3BD)
#define NAME_COUNT 54
#define EFFECT_CODES 0x1954Bu       // 67 codes (03:954B)
#define EFFECT_COUNT 67

static int in_list(const uint8_t *img, size_t size, uint32_t off, int count, int code) {
    if (off + (size_t)count > size) return 0;
    for (int i = 0; i < count; i++) if (img[off + i] == code) return 1;
    return 0;
}

int attackext_find(uint8_t code) {
    for (int i = 0; i < g_attackext.n; i++) if (g_attackext.code[i] == code) return i;
    return -1;
}

static int num(const char *s, int *v) {
    char *e;
    long x = strtol(s, &e, 10);
    if (e == s || *e) return -1;
    *v = (int)x;
    return 0;
}

static int hex1(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// 16 colours "#RRGGBB" separated by spaces -> BGR555 (channel >> 3, as the COL_COLOR cells of the table schemas).
static int parse_palette(char *cell, uint16_t out[16], const char *label, int lineno, char *err, size_t errlen) {
    int n = 0;
    for (char *t = strtok(cell, " "); t; t = strtok(NULL, " "), n++) {
        unsigned ch[3] = {0, 0, 0};
        int ok = strlen(t) == 7 && t[0] == '#';
        for (int j = 0; ok && j < 3; j++) {
            int h1 = hex1(t[1 + 2 * j]), h2 = hex1(t[2 + 2 * j]);
            if (h1 < 0 || h2 < 0) ok = 0;
            else ch[j] = (unsigned)(h1 * 16 + h2) >> 3;
        }
        if (!ok) { snprintf(err, errlen, "%s:%d: palette colour '%s' is not a colour (expected #RRGGBB)", label, lineno, t); return -1; }
        if (n < 16) out[n] = (uint16_t)(ch[0] | (ch[1] << 5) | (ch[2] << 10));
    }
    if (n != 16) { snprintf(err, errlen, "%s:%d: palette has %d colours, expected 16", label, lineno, n); return -1; }
    return 0;
}

int attackext_parse(const uint8_t *img, size_t size, const char *text, const char *label, char *err, size_t errlen) {
    char *buf = strdup(text);
    if (!buf) { snprintf(err, errlen, "out of memory"); return -1; }
    int cc = -1, cn = -1, cf = -1, cp = -1, ncol = 0, lineno = 0, rc = 0;
    char *pos = buf;
    while (*pos && rc == 0) {
        char *line = pos, *nl = strchr(pos, '\n');
        if (nl) { *nl = 0; pos = nl + 1; } else pos += strlen(pos);
        size_t ll = strlen(line);
        if (ll && line[ll - 1] == '\r') line[--ll] = 0;
        lineno++;
        if (!ll || line[0] == '#') continue;
        char *cell[16];
        int nc = 0;
        for (char *q = line;; ) {
            if (nc == 16) { nc = 17; break; }
            cell[nc++] = q;
            char *t = strchr(q, '\t');
            if (!t) break;
            *t = 0;
            q = t + 1;
        }
        if (nc > 16) { snprintf(err, errlen, "%s:%d: too many columns", label, lineno); rc = -1; break; }
        if (ncol == 0) {
            ncol = nc;
            for (int k = 0; k < nc; k++) {
                if (!strcmp(cell[k], "code")) cc = k;
                else if (!strcmp(cell[k], "name")) cn = k;
                else if (!strcmp(cell[k], "effect_from")) cf = k;
                else if (!strcmp(cell[k], "palette")) cp = k;
                else { snprintf(err, errlen, "%s:%d: unknown column '%s' (code, name, effect_from, palette)", label, lineno, cell[k]); rc = -1; }
            }
            if (rc == 0 && (cc < 0 || cn < 0 || cf < 0)) { snprintf(err, errlen, "%s:%d: the header needs the columns code, name and effect_from", label, lineno); rc = -1; }
            continue;
        }
        if (nc != ncol) { snprintf(err, errlen, "%s:%d: %d cells, the header has %d", label, lineno, nc, ncol); rc = -1; break; }
        int code, from;
        if (num(cell[cc], &code) != 0 || code < 1 || code > 254) { snprintf(err, errlen, "%s:%d: code '%s' is not a number in 1..254", label, lineno, cell[cc]); rc = -1; break; }
        if (num(cell[cf], &from) != 0 || from < 0 || from > 254) { snprintf(err, errlen, "%s:%d: effect_from '%s' is not a number in 0..254", label, lineno, cell[cf]); rc = -1; break; }
        size_t nlen = strlen(cell[cn]);
        if (!nlen) { snprintf(err, errlen, "%s:%d: the name is empty", label, lineno); rc = -1; break; }
        if (nlen > ATTACKNAME_MAX_LEN) { snprintf(err, errlen, "%s:%d: name '%s' is %zu bytes, the longest allowed is %d", label, lineno, cell[cn], nlen, ATTACKNAME_MAX_LEN); rc = -1; break; }
        if (in_list(img, size, NAME_CODES, NAME_COUNT, code) || in_list(img, size, EFFECT_CODES, EFFECT_COUNT, code)) {
            snprintf(err, errlen, "%s:%d: code %d is used by an original attack", label, lineno, code); rc = -1; break;
        }
        int d = attackext_find((uint8_t)code);
        if (d >= 0) { snprintf(err, errlen, "%s:%d: code %d is defined twice (first at %s)", label, lineno, code, g_attackext.src[d]); rc = -1; break; }
        if (!in_list(img, size, EFFECT_CODES, EFFECT_COUNT, from)) {
            snprintf(err, errlen, "%s:%d: effect_from %d is not in the attack effect list", label, lineno, from); rc = -1; break;
        }
        if (g_attackext.n >= ATTACKEXT_MAX) { snprintf(err, errlen, "%s:%d: more than %d new attack codes", label, lineno, ATTACKEXT_MAX); rc = -1; break; }
        uint16_t pal[16];
        int hp = cp >= 0 && cell[cp][0];
        if (hp && parse_palette(cell[cp], pal, label, lineno, err, errlen) != 0) { rc = -1; break; }
        int i = g_attackext.n++;
        g_attackext.has_pal[i] = (uint8_t)hp;
        if (hp) memcpy(g_attackext.pal[i], pal, sizeof pal);
        g_attackext.code[i] = (uint8_t)code;
        g_attackext.from[i] = (uint8_t)from;
        strcpy(g_attackext.name[i], cell[cn]);
        snprintf(g_attackext.src[i], sizeof g_attackext.src[i], "%s:%d", label, lineno);
    }
    if (rc == 0 && ncol == 0) { snprintf(err, errlen, "%s: no header line", label); rc = -1; }
    free(buf);
    return rc;
}

int attackext_finalize(uint8_t **img, size_t *size, char *err, size_t errlen) {
    if (!g_attackext.n) return 0;
    const uint8_t *src;
    size_t off = 0x8BF4Au;
    if (g_attackname_extra) {
        if (lzblock_extra_offset(g_attackname_extra - 1, &off) != 0) { snprintf(err, errlen, "attacks: lost the added name block"); return -1; }
        off += 4;
    }
    src = *img + off;
    size_t total = 0;
    for (int k = 0; k < NAME_COUNT; k++) {
        if (off + total >= *size) { snprintf(err, errlen, "attacks: image too small for the attack names"); return -1; }
        total += strlen((const char *)src + total) + 1;
    }
    uint8_t *tmp = malloc(total + (size_t)g_attackext.n * (ATTACKNAME_MAX_LEN + 1));
    if (!tmp) { snprintf(err, errlen, "out of memory"); return -1; }
    memcpy(tmp, src, total);
    size_t len = total;
    for (int i = 0; i < g_attackext.n; i++) {
        size_t l = strlen(g_attackext.name[i]) + 1;
        memcpy(tmp + len, g_attackext.name[i], l);
        len += l;
    }
    int k = lzblock_extra_add_raw(img, size, tmp, len, "attacks", err, errlen);
    free(tmp);
    if (k < 0) return -1;
    g_attackname_extra = k + 1;
    g_attackname_len = (uint32_t)len;
    uint8_t pb[ATTACKEXT_MAX * 32];
    size_t pl = 0;
    for (int i = 0; i < g_attackext.n; i++) {
        if (!g_attackext.has_pal[i]) continue;
        for (int c = 0; c < 16; c++) { pb[pl++] = (uint8_t)g_attackext.pal[i][c]; pb[pl++] = (uint8_t)(g_attackext.pal[i][c] >> 8); }
    }
    if (pl) {
        k = lzblock_extra_add_raw(img, size, pb, pl, "attacks palettes", err, errlen);
        if (k < 0) return -1;
        g_attackpal_extra = k + 1;
    }
    return 0;
}

uint32_t attackext_palette_address(int k) {
    size_t off;
    if (k < 0 || k >= g_attackext.n || !g_attackext.has_pal[k] || !g_attackpal_extra ||
        lzblock_extra_offset(g_attackpal_extra - 1, &off) != 0) return 0;
    for (int i = 0; i < k; i++) off += g_attackext.has_pal[i] ? 32 : 0;
    off += 4;
    return ((uint32_t)(off >> 15) << 16) | 0x8000u | (uint32_t)(off & 0x7FFF);
}
