// General-purpose DMA and HDMA (8 channels).
#include <stdio.h>
#include "cpu.h"
#include "snes.h"

typedef struct {
    uint8_t dmap, bbad, a1b, dasb, ntrl, unused;
    uint16_t a1t, das, a2a;
    uint8_t done, do_transfer;
} Chan;

static Chan ch[8];
extern int ppu_cgaddr(void);
uint8_t g_hdmaen;

static const uint8_t pat_len[8] = {1, 2, 2, 4, 4, 4, 2, 4};
static const uint8_t pat_off[8][4] = {
    {0, 0, 0, 0}, {0, 1, 0, 1}, {0, 0, 0, 0}, {0, 0, 1, 1},
    {0, 1, 2, 3}, {0, 1, 0, 1}, {0, 0, 0, 0}, {0, 0, 1, 1},
};

uint8_t dma_read(uint16_t reg) {
    Chan *c = &ch[(reg >> 4) & 7];
    switch (reg & 0xf) {
    case 0x0: return c->dmap;
    case 0x1: return c->bbad;
    case 0x2: return c->a1t & 0xff;
    case 0x3: return c->a1t >> 8;
    case 0x4: return c->a1b;
    case 0x5: return c->das & 0xff;
    case 0x6: return c->das >> 8;
    case 0x7: return c->dasb;
    case 0x8: return c->a2a & 0xff;
    case 0x9: return c->a2a >> 8;
    case 0xa: return c->ntrl;
    default: return c->unused;
    }
}

void dma_write(uint16_t reg, uint8_t v) {
    Chan *c = &ch[(reg >> 4) & 7];
    switch (reg & 0xf) {
    case 0x0: c->dmap = v; break;
    case 0x1: c->bbad = v; break;
    case 0x2: c->a1t = (c->a1t & 0xff00) | v; break;
    case 0x3: c->a1t = (c->a1t & 0x00ff) | (v << 8); break;
    case 0x4: c->a1b = v; break;
    case 0x5: c->das = (c->das & 0xff00) | v; break;
    case 0x6: c->das = (c->das & 0x00ff) | (v << 8); break;
    case 0x7: c->dasb = v; break;
    case 0x8: c->a2a = (c->a2a & 0xff00) | v; break;
    case 0x9: c->a2a = (c->a2a & 0x00ff) | (v << 8); break;
    case 0xa: c->ntrl = v; break;
    default: c->unused = v; break;
    }
}

// A-bus address valid for DMA? (B-bus registers and DMA regs are not reachable via A bus)
static int abus_valid(uint32_t a) {
    uint32_t b = a >> 16, lo = a & 0xffff;
    if ((b & 0x7f) < 0x40) {
        if (lo >= 0x2100 && lo < 0x2200) return 0;
        if (lo >= 0x4300 && lo < 0x4380) return 0;
        if (lo == 0x420b || lo == 0x420c) return 0;
    }
    return 1;
}

static void transfer(int dir_b_to_a, uint32_t abus, uint8_t bbus) {
    uint32_t baddr = 0x2100 | bbus;
    if (!dir_b_to_a) {
        uint8_t v = abus_valid(abus) ? rd8(abus) : g_mdr;
        wr8(baddr, v);
    } else {
        uint8_t v = rd8(baddr);
        if (abus_valid(abus)) wr8(abus, v);
    }
}

void dma_run(uint8_t mask) {
    g_cyc += 8;
    for (int i = 0; i < 8; i++) {
        if (!(mask & (1 << i))) continue;
        Chan *c = &ch[i];
        g_cyc += 8;
        int mode = c->dmap & 7;
        int dir = c->dmap >> 7;
        int fixed = c->dmap & 0x08;
        int dec = c->dmap & 0x10;
        uint32_t count = c->das ? c->das : 0x10000;
        int k = 0;
        int logged = g_trace_cgram && !dir && c->bbad == 0x22;
        if (logged) {
            fprintf(stderr, "cgram frame %u pc %02X:%04X dma src %02X:%04X idx %02X..%02X (%u bytes)\n", g_frame_count, cpu.pb,
                    cpu.pc, c->a1b, c->a1t, ppu_cgaddr(), (ppu_cgaddr() + (int)(count / 2) - 1 + (count & 1)) & 0xff, count);
            g_cgram_dma = 1;
        }
        while (count--) {
            uint64_t save = g_cyc;
            transfer(dir, ((uint32_t)c->a1b << 16) | c->a1t, c->bbad + pat_off[mode][k & 3]);
            g_cyc = save + 8;
            k++;
            if (!fixed) c->a1t += dec ? -1 : 1;
        }
        c->das = 0;
        if (logged) g_cgram_dma = 0;
    }
    if (g_cyc < g_next_event) return;
}

void hdma_init(void) {
    for (int i = 0; i < 8; i++) {
        Chan *c = &ch[i];
        c->done = 1;
        if (!(g_hdmaen & (1 << i))) continue;
        c->done = 0;
        if (g_trace_cgram && (c->bbad == 0x22 || (c->bbad == 0x21 && (c->dmap & 7) >= 2)))
            fprintf(stderr, "cgram frame %u pc %02X:%04X hdma table %02X:%04X (per-line CGRAM writes, mode %d bbad %02X)\n",
                    g_frame_count, cpu.pb, cpu.pc, c->a1b, c->a1t, c->dmap & 7, c->bbad);
        c->a2a = c->a1t;
        uint32_t bank = (uint32_t)c->a1b << 16;
        c->ntrl = rd8(bank | c->a2a++);
        if (c->dmap & 0x40) {
            uint8_t l = rd8(bank | c->a2a++);
            uint8_t h = rd8(bank | c->a2a++);
            c->das = l | (h << 8);
        }
        if (c->ntrl == 0) c->done = 1;
        c->do_transfer = 1;
    }
}

void hdma_run(void) {
    uint64_t save = g_cyc;
    int any = 0;
    for (int i = 0; i < 8; i++) {
        Chan *c = &ch[i];
        if (!(g_hdmaen & (1 << i)) || c->done) continue;
        any = 1;
        g_cgram_dma = g_trace_cgram && (c->bbad == 0x22 || (c->bbad == 0x21 && (c->dmap & 7) >= 2));   // HDMA: logged once at hdma_init
        uint32_t bank = (uint32_t)c->a1b << 16;
        int mode = c->dmap & 7;
        int dir = c->dmap >> 7;
        if (c->do_transfer) {
            for (int k = 0; k < pat_len[mode]; k++) {
                uint32_t abus;
                if (c->dmap & 0x40) abus = ((uint32_t)c->dasb << 16) | c->das++;
                else abus = bank | c->a2a++;
                transfer(dir, abus, c->bbad + pat_off[mode][k]);
            }
        }
        c->ntrl--;
        c->do_transfer = (c->ntrl & 0x80) != 0;
        if ((c->ntrl & 0x7f) == 0) {
            c->ntrl = rd8(bank | c->a2a++);
            if (c->dmap & 0x40) {
                uint8_t l = rd8(bank | c->a2a++);
                uint8_t h = rd8(bank | c->a2a++);
                c->das = l | (h << 8);
            }
            if (c->ntrl == 0) c->done = 1;
            c->do_transfer = 1;
        }
    }
    g_cgram_dma = 0;
    g_cyc = save + (any ? 18 * 8 : 0);
}

void dma_state(StateIO *s) { SIO(s, ch); SIO(s, g_hdmaen); }
