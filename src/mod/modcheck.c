// Mod check report (OGRE-65): per-mod change list and overlap detection over the touches that
// mod.c collects while it applies the mods.
#include <stdlib.h>
#include <string.h>
#include "mod/mod.h"

static int cmp_touch(const void *pa, const void *pb) {
    const ModTouch *a = *(ModTouch *const *)pa, *b = *(ModTouch *const *)pb;
    int c = strcmp(a->group, b->group);
    if (c) return c;
    c = strcmp(a->item, b->item);
    if (c) return c;
    return a->mod - b->mod;
}

static void where(char *out, size_t n, const ModReport *rep, const ModTouch *t) {
    if (t->line) snprintf(out, n, "%s (%s) at %s:%d", rep->mods[t->mod].name, rep->mods[t->mod].dir, t->file, t->line);
    else snprintf(out, n, "%s (%s) at %s", rep->mods[t->mod].name, rep->mods[t->mod].dir, t->file);
}

static void add(const ModReport *rep, ModConflict **out, int *n, int *cap, const ModTouch *a, const ModTouch *b) {
    if (a->mod == b->mod) return;
    if (a->mod > b->mod) { const ModTouch *t = a; a = b; b = t; }
    const char *item = *a->item ? a->item : b->item;
    char what[260];
    if (*item) snprintf(what, sizeof what, "%s: %s", a->group, item);
    else snprintf(what, sizeof what, "%s (whole list)", a->group);
    if (!*a->item != !*b->item) {   // one side is a whole list: say so
        size_t l = strlen(what);
        snprintf(what + l, sizeof what - l, " (the other mod replaces the whole list)");
    }
    for (int i = 0; i < *n; i++)   // the same two mods and item once
        if ((*out)[i].mod_a == a->mod && (*out)[i].mod_b == b->mod && !strcmp((*out)[i].what, what)) return;
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 16; *out = realloc(*out, (size_t)*cap * sizeof **out); }
    ModConflict *c = &(*out)[(*n)++];
    c->mod_a = a->mod;
    c->mod_b = b->mod;
    snprintf(c->what, sizeof c->what, "%s", what);
    where(c->where_a, sizeof c->where_a, rep, a);
    where(c->where_b, sizeof c->where_b, rep, b);
}

int mod_report_conflicts(const ModReport *rep, ModConflict **out) {
    *out = NULL;
    int n = 0, cap = 0;
    if (rep->nt < 2) return 0;
    const ModTouch **idx = malloc((size_t)rep->nt * sizeof *idx);
    for (int i = 0; i < rep->nt; i++) idx[i] = &rep->t[i];
    qsort(idx, (size_t)rep->nt, sizeof *idx, cmp_touch);
    // same group and item
    for (int i = 0; i < rep->nt;) {
        int j = i;
        while (j < rep->nt && !strcmp(idx[j]->group, idx[i]->group) && !strcmp(idx[j]->item, idx[i]->item)) j++;
        for (int a = i; a < j; a++)
            for (int b = a + 1; b < j; b++) add(rep, out, &n, &cap, idx[a], idx[b]);
        i = j;
    }
    // a whole-list touch against every item of its group
    for (int w = 0; w < rep->nt; w++) {
        if (*rep->t[w].item) continue;
        for (int k = 0; k < rep->nt; k++)
            if (*rep->t[k].item && !strcmp(rep->t[k].group, rep->t[w].group)) add(rep, out, &n, &cap, &rep->t[w], &rep->t[k]);
    }
    free(idx);
    return n;
}

// One line per group: "table classes: 3 items: id 1 hp, id 2 hp, ..."
static void print_mod(const ModReport *rep, int m, FILE *out) {
    char done[64][100];
    int nd = 0;
    for (int i = 0; i < rep->nt; i++) {
        const ModTouch *t = &rep->t[i];
        if (t->mod != m) continue;
        int seen = 0;
        for (int d = 0; d < nd; d++) if (!strcmp(done[d], t->group)) seen = 1;
        if (seen || nd == 64) continue;
        snprintf(done[nd++], sizeof done[0], "%s", t->group);
        int cnt = 0, shown = 0;
        for (int k = i; k < rep->nt; k++) if (rep->t[k].mod == m && !strcmp(rep->t[k].group, t->group)) cnt++;
        if (cnt == 1 && !*t->item) { fprintf(out, "    %s (whole list)\n", t->group); continue; }
        fprintf(out, "    %s: %d item%s:", t->group, cnt, cnt == 1 ? "" : "s");
        for (int k = i; k < rep->nt && shown < 6; k++)
            if (rep->t[k].mod == m && !strcmp(rep->t[k].group, t->group)) { fprintf(out, "%s %s", shown ? "," : "", *rep->t[k].item ? rep->t[k].item : "(whole list)"); shown++; }
        if (cnt > shown) fprintf(out, ", ... (%d more)", cnt - shown);
        fputc('\n', out);
    }
}

int mod_report_print(const ModReport *rep, FILE *out) {
    fprintf(out, "mods in load order (priority, then directory name; a later mod overrides an earlier one):\n");
    if (!rep->nmods) fprintf(out, "  (none)\n");
    for (int i = 0; i < rep->nmods; i++) {
        const ModInfo *m = &rep->mods[i];
        fprintf(out, "  %d. %s (%s) priority %d%s\n", i + 1, m->name, m->dir, m->priority, m->enabled ? "" : " - disabled, skipped");
        if (m->enabled) print_mod(rep, i, out);
    }
    ModConflict *c;
    int nc = mod_report_conflicts(rep, &c);
    if (!nc) fprintf(out, "conflicts: none\n");
    else fprintf(out, "conflicts: %d (the later mod wins)\n", nc);
    for (int i = 0; i < nc; i++)
        fprintf(out, "  %s\n    first:  %s\n    later:  %s\n", c[i].what, c[i].where_a, c[i].where_b);
    free(c);
    for (int i = 0; i < rep->nerr; i++) fprintf(out, "error: %s\n", rep->errors[i]);
    return rep->nerr;
}
