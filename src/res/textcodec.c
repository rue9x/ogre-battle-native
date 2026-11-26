#include "res/textcodec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The one place the control codes are listed: code -> markup name and argument bytes (table at 00:E2AE).
static const struct { const char *name; int args; } codes[0x20] = {
    {"END", 0}, {"POS", 2}, {"WAITFLAG", 1}, {"NOP3", 0}, {"BTNMASK", 4}, {"WAITBTN", 0},
    {"WAITBTNCUR", 0}, {"CALL", 3}, {"JUMP", 3}, {"TAB", 0}, {"LF", 0}, {"HOME", 0},
    {"NOP12", 0}, {"NL", 0}, {"TALLOFF", 0}, {"TALLON", 0}, {"MARK", 0}, {"MARKAT", 2},
    {"CHOICES", 3}, {"SELECT", 0}, {"VAR", 1}, {"NUM", 1}, {"NUMW", 2}, {"ATTR", 1},
    {"RAW", 1}, {"RAW1", 1}, {"RAW2", 1}, {"RAW3", 1}, {"CURR", 0}, {"CURL", 0},
    {"CURU", 0}, {"CURD", 0},
};

int text_code_args(int code) { return code >= 0 && code < 0x20 ? codes[code].args : -1; }
const char *text_code_name(int code) { return code >= 0 && code < 0x20 ? codes[code].name : NULL; }

size_t text_string_length(const uint8_t *img, size_t size, size_t start) {
    size_t i = start;
    while (i < size) {
        uint8_t b = img[i++];
        if (b == 0) return i - start;
        if (b < 0x20) {
            i += (size_t)codes[b].args;
            if (i > size) return 0;
        }
    }
    return 0;
}

char *text_markup_decode(const uint8_t *b, size_t len) {
    size_t cap = len * 8 + 16, o = 0;       // worst case {NUMW 00 00} style growth stays below this
    char *out = malloc(cap);
    if (!out) return NULL;
    for (size_t i = 0; i < len;) {
        uint8_t c = b[i++];
        char t[96];
        int n;
        if (c < 0x20 && i + (size_t)codes[c].args <= len) {
            if (c == 0x00) n = snprintf(t, sizeof t, "{END}");
            else if (c == 0x0D) n = snprintf(t, sizeof t, "{NL}");
            else {
                n = snprintf(t, sizeof t, "{%s", codes[c].name);
                for (int k = 0; k < codes[c].args; k++) n += snprintf(t + n, sizeof t - (size_t)n, " %02X", b[i + (size_t)k]);
                n += snprintf(t + n, sizeof t - (size_t)n, "}");
                i += (size_t)codes[c].args;
            }
        } else if (c >= 0x20 && c < 0x7F && c != '{' && c != '}') {
            t[0] = (char)c;
            t[1] = 0;
            n = 1;
        } else {
            n = snprintf(t, sizeof t, "{%02X}", c);
        }
        if (o + (size_t)n + 1 > cap) {
            cap *= 2;
            char *p = realloc(out, cap);
            if (!p) { free(out); return NULL; }
            out = p;
        }
        memcpy(out + o, t, (size_t)n);
        o += (size_t)n;
    }
    out[o] = 0;
    return out;
}

static int hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// Parse 1 or 2 hex digits ending at the end of s (n chars). Returns the value or -1.
static int hexbyte(const char *s, size_t n) {
    if (n < 1 || n > 2) return -1;
    int v = 0;
    for (size_t i = 0; i < n; i++) {
        int h = hexval(s[i]);
        if (h < 0) return -1;
        v = v * 16 + h;
    }
    return v;
}

static void seterr(char *err, size_t errlen, const char *fmt, const char *a) {
    if (err && errlen) snprintf(err, errlen, fmt, a);
}

uint8_t *text_markup_encode(const char *markup, size_t *len, char *err, size_t errlen) {
    size_t n = strlen(markup);
    uint8_t *out = malloc(n + 1);       // every token is at least as long as the bytes it makes
    if (!out) { seterr(err, errlen, "out of memory%s", ""); return NULL; }
    size_t o = 0;
    for (const char *p = markup; *p; p++) {
        unsigned char c = (unsigned char)*p;
        if (c == '}') { seterr(err, errlen, "unmatched '}' in text (write it as {7D})%s", ""); goto fail; }
        if (c != '{') {
            if (c < 0x20 || c > 0x7E) { seterr(err, errlen, "raw control or non-ASCII byte in text (write it as {XX})%s", ""); goto fail; }
            out[o++] = c;
            continue;
        }
        const char *close = strchr(p, '}');
        if (!close) { seterr(err, errlen, "unterminated '{' in text%s", ""); goto fail; }
        char tok[128];
        size_t tl = (size_t)(close - p - 1);
        if (tl >= sizeof tok) { seterr(err, errlen, "markup token too long%s", ""); goto fail; }
        memcpy(tok, p + 1, tl);
        tok[tl] = 0;
        p = close;
        // split on spaces
        char *parts[8];
        int np = 0;
        for (char *q = strtok(tok, " "); q; q = strtok(NULL, " ")) {
            if (np == 8) { seterr(err, errlen, "too many arguments in {%s...}", tok); goto fail; }
            parts[np++] = q;
        }
        if (np == 0) { seterr(err, errlen, "empty {} in text%s", ""); goto fail; }
        int code = -1;
        for (int k = 0; k < 0x20; k++) if (!strcmp(parts[0], codes[k].name)) code = k;
        if (code >= 0) {
            if (np - 1 != codes[code].args) {
                char m[160];
                snprintf(m, sizeof m, "{%s} takes %d argument byte(s), got %d", codes[code].name, codes[code].args, np - 1);
                seterr(err, errlen, "%s", m);
                goto fail;
            }
            out[o++] = (uint8_t)code;
            for (int k = 1; k < np; k++) {
                int v = hexbyte(parts[k], strlen(parts[k]));
                if (v < 0) { seterr(err, errlen, "bad hex argument '%s'", parts[k]); goto fail; }
                out[o++] = (uint8_t)v;
            }
        } else if (np == 1 && strlen(parts[0]) == 2 && hexbyte(parts[0], 2) >= 0) {
            out[o++] = (uint8_t)hexbyte(parts[0], 2);
        } else {
            seterr(err, errlen, "unknown markup name '%s'", parts[0]);
            goto fail;
        }
    }
    *len = o;
    return out;
fail:
    free(out);
    return NULL;
}
