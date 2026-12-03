#include "res/modsave.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ModSlot g_modsave[MODSAVE_SLOTS];

void modsave_reset(void) { memset(g_modsave, 0, sizeof g_modsave); }

int modsave_slot_used(int slot) { return slot >= 0 && slot < MODSAVE_SLOTS && g_modsave[slot].n > 0; }

void modsave_clear_slot(int slot) {
    if (slot >= 0 && slot < MODSAVE_SLOTS) memset(&g_modsave[slot], 0, sizeof g_modsave[slot]);
}

int modsave_get(int slot, const char *key, int *val) {
    if (slot < 0 || slot >= MODSAVE_SLOTS) return 0;
    for (int i = 0; i < g_modsave[slot].n; i++)
        if (!strcmp(g_modsave[slot].e[i].key, key)) { *val = g_modsave[slot].e[i].val; return 1; }
    return 0;
}

static int key_ok(const char *k) {
    size_t n = strlen(k);
    if (!n || n >= MODSAVE_KEY) return 0;
    for (; *k; k++)
        if (!((*k >= 'a' && *k <= 'z') || (*k >= 'A' && *k <= 'Z') || (*k >= '0' && *k <= '9') || *k == '.' || *k == '_')) return 0;
    return 1;
}

int modsave_put(int slot, const char *key, int val) {
    if (slot < 0 || slot >= MODSAVE_SLOTS || !key_ok(key)) return 0;
    ModSlot *s = &g_modsave[slot];
    for (int i = 0; i < s->n; i++)
        if (!strcmp(s->e[i].key, key)) { s->e[i].val = val; return 1; }
    if (s->n >= MODSAVE_MAX) return 0;
    strcpy(s->e[s->n].key, key);
    s->e[s->n++].val = val;
    return 1;
}

int modsave_parse(const char *text) {
    int version = 0;
    char head[16];
    int used = 0;
    if (sscanf(text, "%15s %d%n", head, &version, &used) != 2 || strcmp(head, "ogre-mods") || version != 1) return 0;
    modsave_reset();
    const char *p = text + used;
    for (;;) {
        while (*p == '\n' || *p == '\r') p++;
        if (!*p) break;
        char line[160];
        size_t n = strcspn(p, "\r\n");
        if (n >= sizeof line) n = sizeof line - 1;
        memcpy(line, p, n);
        line[n] = 0;
        p += strcspn(p, "\r\n");
        int slot, val;
        char key[MODSAVE_KEY + 8];
        if (sscanf(line, "slot %d %47s %d", &slot, key, &val) == 3) modsave_put(slot, key, val);
    }
    return 1;
}

size_t modsave_format(char *buf, size_t cap) {
    size_t pos = 0;
    int n = snprintf(buf, cap, "ogre-mods 1\n");
    if (n < 0 || (size_t)n >= cap) return 0;
    pos = (size_t)n;
    for (int s = 0; s < MODSAVE_SLOTS; s++)
        for (int i = 0; i < g_modsave[s].n; i++) {
            n = snprintf(buf + pos, cap - pos, "slot %d %s %d\n", s, g_modsave[s].e[i].key, g_modsave[s].e[i].val);
            if (n < 0 || (size_t)n >= cap - pos) return 0;
            pos += (size_t)n;
        }
    return pos;
}

unsigned modsave_hash(void) {
    unsigned h = 2166136261u;
    for (int s = 0; s < MODSAVE_SLOTS; s++) {
        h = (h ^ (unsigned)(s + 1)) * 16777619u;
        for (int i = 0; i < g_modsave[s].n; i++) {
            for (const char *k = g_modsave[s].e[i].key; *k; k++) h = (h ^ (unsigned char)*k) * 16777619u;
            h = (h ^ (unsigned)g_modsave[s].e[i].val) * 16777619u;
        }
    }
    return h;
}
