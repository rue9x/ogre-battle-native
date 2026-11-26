#include "res/ini.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char *dupn(const char *s, size_t n) {
    char *d = malloc(n + 1);
    if (d) { memcpy(d, s, n); d[n] = 0; }
    return d;
}

static IniSection *add_section(Ini *ini, const char *name, size_t n, int line) {
    IniSection *s = realloc(ini->sections, (ini->nsections + 1) * sizeof *s);
    if (!s) return NULL;
    ini->sections = s;
    s += ini->nsections;
    memset(s, 0, sizeof *s);
    s->name = dupn(name, n);
    s->line = line;
    if (!s->name) return NULL;
    ini->nsections++;
    return s;
}

static int add_pair(IniSection *s, const char *k, size_t kn, const char *v, size_t vn) {
    IniPair *p = realloc(s->pairs, (s->npairs + 1) * sizeof *p);
    if (!p) return -1;
    s->pairs = p;
    p += s->npairs;
    p->key = dupn(k, kn);
    p->value = dupn(v, vn);
    if (!p->key || !p->value) { free(p->key); free(p->value); return -1; }
    s->npairs++;
    return 0;
}

void ini_free(Ini *ini) {
    for (int i = 0; i < ini->nsections; i++) {
        IniSection *s = &ini->sections[i];
        for (int j = 0; j < s->npairs; j++) { free(s->pairs[j].key); free(s->pairs[j].value); }
        free(s->pairs);
        free(s->name);
    }
    free(ini->sections);
    ini->sections = NULL;
    ini->nsections = 0;
}

// Cut a trailing comment (';' or '#' preceded by whitespace) and trailing whitespace.
static size_t trim_end(const char *s, size_t n) {
    for (size_t i = 1; i < n; i++)
        if ((s[i] == ';' || s[i] == '#') && isspace((unsigned char)s[i - 1])) { n = i; break; }
    while (n && isspace((unsigned char)s[n - 1])) n--;
    return n;
}

int ini_parse(Ini *ini, const char *text, char *err, size_t errlen) {
    memset(ini, 0, sizeof *ini);
    IniSection *cur = NULL;
    int line = 0;
    const char *p = text;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        const char *next = eol ? eol + 1 : p + len;
        line++;
        while (len && isspace((unsigned char)*p)) { p++; len--; }
        if (len && *p != ';' && *p != '#') {
            size_t n = trim_end(p, len);
            if (p[0] == '[') {
                if (n < 2 || p[n - 1] != ']') {
                    snprintf(err, errlen, "line %d: malformed section header", line);
                    ini_free(ini);
                    return -1;
                }
                cur = add_section(ini, p + 1, n - 2, line);
            } else {
                const char *eq = memchr(p, '=', n);
                if (!eq) {
                    snprintf(err, errlen, "line %d: expected 'key = value'", line);
                    ini_free(ini);
                    return -1;
                }
                size_t kn = eq - p;
                while (kn && isspace((unsigned char)p[kn - 1])) kn--;
                const char *v = eq + 1;
                size_t vn = n - (v - p);
                while (vn && isspace((unsigned char)*v)) { v++; vn--; }
                if (!kn) {
                    snprintf(err, errlen, "line %d: empty key", line);
                    ini_free(ini);
                    return -1;
                }
                if (!cur) cur = add_section(ini, "", 0, line);
                if (cur && add_pair(cur, p, kn, v, vn) < 0) cur = NULL;
            }
            if (!cur) { snprintf(err, errlen, "out of memory"); ini_free(ini); return -1; }
        }
        p = next;
    }
    return 0;
}

int ini_load(Ini *ini, const char *path, char *err, size_t errlen) {
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(err, errlen, "cannot open %s", path); return -1; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *buf = n >= 0 ? malloc(n + 1) : NULL;
    if (!buf || fread(buf, 1, n, f) != (size_t)n) {
        fclose(f); free(buf);
        snprintf(err, errlen, "cannot read %s", path);
        return -1;
    }
    fclose(f);
    buf[n] = 0;
    int r = ini_parse(ini, buf, err, errlen);
    free(buf);
    return r;
}

const char *ini_get(const IniSection *s, const char *key) {
    for (int i = 0; i < s->npairs; i++)
        if (!strcmp(s->pairs[i].key, key)) return s->pairs[i].value;
    return NULL;
}
