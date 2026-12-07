// Block dispatcher: runs statically recompiled blocks, falls back to the
// interpreter for code the recompiler has not seen, services interrupts.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "snes.h"
#include "recomp.h"
#include "hooks.h"

static uint32_t *ht_keys;
static BlockFn *ht_fns;
static uint32_t ht_mask;
int g_use_recomp = 1;
int g_interp_log;
FILE *g_cov_file;
static uint8_t *cov_seen; // bitmap over 2^27 keys would be big; use hash set
static uint32_t *cov_keys;
static uint32_t cov_mask = (1u << 20) - 1;
uint64_t g_stat_recomp, g_stat_interp;

static inline uint32_t hsh(uint32_t k) { k ^= k >> 16; k *= 0x7feb352d; k ^= k >> 15; k *= 0x846ca68b; k ^= k >> 16; return k; }

void recomp_init(void) {
    uint32_t n = 0;
    for (int t = 0; rc_tables[t]; t++)
        for (const RecompEntry *e = rc_tables[t]; e->fn; e++) n++;
    uint32_t cap = 1;
    while (cap < n * 2 + 16) cap <<= 1;
    ht_mask = cap - 1;
    ht_keys = calloc(cap, sizeof(uint32_t));
    ht_fns = calloc(cap, sizeof(BlockFn));
    for (int t = 0; rc_tables[t]; t++)
        for (const RecompEntry *e = rc_tables[t]; e->fn; e++) {
            uint32_t k = e->key | 0x80000000u, i = hsh(k) & ht_mask;
            while (ht_keys[i] && ht_keys[i] != k) i = (i + 1) & ht_mask;
            ht_keys[i] = k;
            ht_fns[i] = e->fn;
        }
    cov_keys = calloc(cov_mask + 1, sizeof(uint32_t));
    (void)cov_seen;
    fprintf(stderr, "recomp: %u blocks loaded\n", n);
    hooks_install_all();
}

BlockFn recomp_lookup(uint32_t key) {
    uint32_t k = key | 0x80000000u, i = hsh(k) & ht_mask;
    while (ht_keys[i]) {
        if (ht_keys[i] == k) return ht_fns[i];
        i = (i + 1) & ht_mask;
    }
    return NULL;
}

static void cov_note(uint32_t key) {
    uint32_t k = key | 0x80000000u, i = hsh(k) & cov_mask;
    while (cov_keys[i]) {
        if (cov_keys[i] == k) return;
        i = (i + 1) & cov_mask;
    }
    cov_keys[i] = k;
    fprintf(g_cov_file, "%08X\n", key);
}

static int is_rom_code(uint32_t pc24) {
    uint32_t b = pc24 >> 16;
    if ((pc24 & 0xffff) < 0x8000) return 0;
    if (b == 0x7e || b == 0x7f) return 0;
    return 1;
}

static void run_block(void) {
    if (!cpu.e) {
        uint32_t key = cpu_key();
        HookFn hook = hook_find(key);
        if (hook && hook()) return; // a native module handled this point of the game
        if (g_use_recomp) {
            BlockFn f = recomp_lookup(key);
            if (f) { g_stat_recomp++; f(); return; }
        }
        if (g_cov_file && is_rom_code(key & 0xffffff)) cov_note(key);
    }
    g_stat_interp++;
    if (g_interp_log) {
        static uint32_t seen[65536];
        uint32_t k = cpu_key() & 0x7ffffff, i = (k * 2654435761u) >> 16;
        while (seen[i] && seen[i] != (k | 0x80000000u)) i = (i + 1) & 0xffff;
        if (!seen[i]) { seen[i] = k | 0x80000000u; fprintf(stderr, "interp %08X\n", k); }
    }
    interp_block();
}

void cpu_reset(void) {
    memset(&cpu, 0, sizeof cpu);
    cpu.e = 1;
    cpu.fm = cpu.fx = 1;
    cpu.fi = 1;
    cpu.s = 0x1ff;
    cpu.pc = rd16(0xfffc);
}

// Console reset: CPU, PPU, APU and timing restart; WRAM and SRAM keep their contents, like the reset button.
void soft_reset(void) {
    ppu_reset();
    apu_reset();
    timing_reset();
    cpu_reset();
}

static int reset_requested;
void request_soft_reset(void) { reset_requested = 1; }

void run_frame(void) {
    if (reset_requested) { reset_requested = 0; soft_reset(); }
    g_frame_done = 0;
    while (!g_frame_done) {
        if (g_cyc >= g_next_event) process_events();
        if (g_nmi_pending) {
            g_nmi_pending = 0;
            cpu.wai = 0;
            g_cyc += 12;
            cpu_interrupt(0xffea, 0xfffa);
        } else if (g_irq_line && !cpu.fi) {
            cpu.wai = 0;
            g_cyc += 12;
            cpu_interrupt(0xffee, 0xfffe);
        }
        if (cpu.wai) {
            if (g_irq_line) cpu.wai = 0;
            else { if (g_cyc < g_next_event) g_cyc = g_next_event; continue; }
        }
        if (cpu.stp) { if (g_cyc < g_next_event) g_cyc = g_next_event; continue; }
        run_block();
    }
    apu_sync();
}

#ifdef OGRE_WATCH
uint32_t g_watch_lo = 0xffffffff, g_watch_hi = 0;
void watch_hit(uint32_t a) { fprintf(stderr, "watch %06X pc=%02X:%04X\n", a, cpu.pb, cpu.pc); }
#endif
