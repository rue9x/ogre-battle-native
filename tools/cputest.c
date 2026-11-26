// Runs the generated 65816 interpreter against SingleStepTests vectors (native mode).
// build: cc -O2 -Isrc tools/cputest.c build/gen/interp.c -o build/cputest
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"

Cpu cpu;
uint64_t g_cyc, g_next_event;
uint8_t g_mdr;
uint8_t *g_rptr[4096], *g_wptr[4096], g_mspeed[4096];
static uint8_t *mem;
uint8_t mmio_read(uint32_t a) { return mem[a & 0xffffff]; }
void mmio_write(uint32_t a, uint8_t v) { mem[a & 0xffffff] = v; }

static const char *mn[256];
int main(int argc, char **argv) {
    mem = calloc(1 << 24, 1);
    for (int i = 0; i < 4096; i++) g_rptr[i] = g_wptr[i] = mem + i * 4096;
    FILE *f = fopen(argv[1], "r");
    if (!f) return 1;
    static char line[1 << 16];
    long total = 0, fails = 0;
    long opfail[256] = {0}, optotal[256] = {0};
    int shown[256] = {0};
    while (fgets(line, sizeof line, f)) {
        unsigned v[10], fv[10]; int n, fn;
        char *p = line;
        int off;
        for (int i = 0; i < 10; i++) { sscanf(p, "%u%n", &v[i], &off); p += off; }
        sscanf(p, "%d%n", &n, &off); p += off;
        static unsigned ra[4096], rv[4096], fa[4096], fvv[4096];
        for (int i = 0; i < n; i++) { sscanf(p, "%u %u%n", &ra[i], &rv[i], &off); p += off; mem[ra[i]] = rv[i]; }
        p = strchr(p, '|') + 1;
        for (int i = 0; i < 10; i++) { sscanf(p, "%u%n", &fv[i], &off); p += off; }
        sscanf(p, "%d%n", &fn, &off); p += off;
        for (int i = 0; i < fn; i++) { sscanf(p, "%u %u%n", &fa[i], &fvv[i], &off); p += off; }
        memset(&cpu, 0, sizeof cpu);
        cpu.pc = v[0]; cpu.s = v[1]; cpu.a = v[3]; cpu.x = v[4]; cpu.y = v[5]; cpu.db = v[6]; cpu.d = v[7]; cpu.pb = v[8]; cpu.e = v[9];
        set_p(v[2]);
        uint8_t op = mem[((uint32_t)cpu.pb << 16) | cpu.pc];
        { uint16_t pc0 = cpu.pc; interp_one(); if (op == 0x44 || op == 0x54) for (int k = 0; k < 0x10000 && cpu.pc == pc0; k++) interp_one(); }
        int bad = 0;
        char why[256] = "";
        unsigned got[10] = {cpu.pc, cpu.s, get_p(), cpu.a, cpu.x, cpu.y, cpu.db, cpu.d, cpu.pb, cpu.e};
        static const char *kn[10] = {"pc", "s", "p", "a", "x", "y", "dbr", "d", "pbr", "e"};
        for (int i = 0; i < 10; i++) if (got[i] != fv[i]) { bad = 1; snprintf(why + strlen(why), sizeof why - strlen(why), "%s:%X!=%X ", kn[i], got[i], fv[i]); }
        for (int i = 0; i < fn; i++) if (mem[fa[i]] != fvv[i]) { bad = 1; snprintf(why + strlen(why), sizeof why - strlen(why), "m[%06X]:%02X!=%02X ", fa[i], mem[fa[i]], fvv[i]); }
        total++; optotal[op]++;
        if (bad) {
            fails++; opfail[op]++;
            if (shown[op]++ < 2) printf("FAIL op %02X p=%02X: %s\n", op, v[2], why);
        }
        for (int i = 0; i < n; i++) mem[ra[i]] = 0;
        for (int i = 0; i < fn; i++) mem[fa[i]] = 0;
    }
    (void)mn;
    printf("total %ld, failed %ld\n", total, fails);
    for (int i = 0; i < 256; i++) if (opfail[i]) printf("  op %02X: %ld/%ld failed\n", i, opfail[i], optotal[i]);
    return fails != 0;
}
