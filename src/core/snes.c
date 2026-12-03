// Memory map (LoROM + 8KB battery SRAM), CPU-side I/O registers, scanline timing.
#include <string.h>
#include <stdio.h>
#include "cpu.h"
#include "res/events.h"

Cpu cpu;
uint64_t g_cyc, g_next_event;
uint8_t *g_rom;
uint32_t g_rom_size;
uint32_t g_rom_base_size;
uint8_t g_wram[0x20000];
uint8_t g_sram[0x2000];
uint8_t g_mdr;
uint8_t *g_rptr[4096];
uint8_t *g_fptr[4096];
uint8_t *g_wptr[4096];
uint8_t g_mspeed[4096];

uint32_t g_frame_count;
volatile int g_frame_done;
uint16_t g_vcounter;
uint64_t g_line_base;
uint8_t g_nmi_pending, g_irq_line;
uint16_t g_joy[2];
int g_sram_dirty;

static uint8_t nmitimen, memsel, wrio = 0xff;
static uint8_t rdnmi, timeup;
static uint16_t htime = 0x1ff, vtime = 0x1ff;
static uint8_t wrmpya = 0xff;
static uint16_t wrdiv = 0xffff, rddiv, rdmpy;
static uint16_t joy_auto[4];
static uint8_t joy_latch;
static uint32_t joy_shift[2];
static uint32_t wram_addr;
static int hblank_done;
static int render_done; // the line's pixels are drawn at RENDER_START of the line (not saved: derived on load)
static uint64_t irq_time;
static int irq_done;

static uint32_t rom_offset(uint32_t bank, uint32_t addr) {
    uint32_t o = ((bank & 0x7f) << 15) | (addr & 0x7fff);
    if (o >= g_rom_size) {
        // Past the end of the image: mirror as the original cartridge did, even when mods have
        // grown the image (g_rom_base_size is the size before mods; 0 = same as g_rom_size).
        uint32_t n = g_rom_base_size ? g_rom_base_size : g_rom_size;
        if (n == 0x180000 && o < 0x200000) o = 0x100000 + ((o - 0x100000) % 0x80000);
        else o %= n;
    }
    return o;
}

static int is_sys_bank(uint32_t b) { return (b & 0x7f) < 0x40; }

void mem_update_speed(void) {
    for (uint32_t b = 0; b < 256; b++) {
        for (uint32_t p = 0; p < 16; p++) {
            uint32_t pg = b << 4 | p;
            uint8_t sp = 8;
            if (b == 0x7e || b == 0x7f) sp = 8;
            else if (is_sys_bank(b)) {
                if (p >= 2 && p <= 5) sp = 6;
                else if (p >= 8 && b >= 0x80 && (memsel & 1)) sp = 6;
            } else if (b >= 0xc0 && (memsel & 1)) {
                if (!((b & 0x7f) >= 0x70 && (b & 0x7f) < 0x7e && p < 8)) sp = 6;
            }
            g_mspeed[pg] = sp;
        }
    }
}

void mem_init(void) {
    for (uint32_t b = 0; b < 256; b++) {
        for (uint32_t p = 0; p < 16; p++) {
            uint32_t pg = b << 4 | p;
            uint8_t *r = NULL, *w = NULL;
            if (b == 0x7e || b == 0x7f) {
                r = w = g_wram + ((b & 1) << 16) + (p << 12);
            } else if (is_sys_bank(b)) {
                if (p < 2) r = w = g_wram + (p << 12);
                else if (p >= 8) r = g_rom + rom_offset(b, p << 12);
            } else if ((b & 0x7f) >= 0x70) {
                if (p < 8) r = w = g_sram + ((p & 1) << 12);
                else r = g_rom + rom_offset(b, p << 12);
            } else {
                r = g_rom + rom_offset(b, (p << 12) | 0x8000);
            }
            g_rptr[pg] = r;
            g_fptr[pg] = r;
            g_wptr[pg] = w;
        }
    }
    itemov_mem_init();
    stageov_mem_init();
    mem_update_speed();
}

static void joy_auto_read(void) {
    joy_auto[0] = g_joy[0];
    joy_auto[1] = g_joy[1];
    joy_shift[0] = 0;
    joy_shift[1] = 0;
}

int g_joy_trace;
int g_diag; // --diag: record accesses to unmapped system registers
static struct { uint32_t a; uint32_t pc; uint32_t n; uint8_t w; } diag_tab[32];
static int diag_n;
static void diag_note(uint32_t lo, int w) {
    for (int i = 0; i < diag_n; i++)
        if (diag_tab[i].a == lo && diag_tab[i].w == w) { diag_tab[i].n++; return; }
    if (diag_n < 32) { diag_tab[diag_n].a = lo; diag_tab[diag_n].w = w; diag_tab[diag_n].n = 1;
                       diag_tab[diag_n++].pc = cpu.pb << 16 | cpu.pc; }
}
static int reg_unmapped(uint32_t lo) {
    return (lo >= 0x2200 && lo < 0x4000) || (lo >= 0x4220 && lo < 0x4300) || (lo >= 0x4380 && lo < 0x6000);
}
void diag_report(void) {
    for (int i = 0; i < diag_n; i++)
        fprintf(stderr, "diag: unmapped %s %04X x%u first pc=%06X\n", diag_tab[i].w ? "write" : "read", diag_tab[i].a,
                diag_tab[i].n, diag_tab[i].pc);
}
uint8_t mmio_read(uint32_t a) {
    uint32_t b = a >> 16, lo = a & 0xffff;
    if (g_itemov_on) { uint8_t v; if (itemov_try(a, &v)) return v; }
    if (g_classov_on) { uint8_t v; if (classov_text_try(a, &v)) return v; }
    if (g_stageov_on) { uint8_t v; if (stageov_try(a & 0xffffff, &v)) return v; }
    if (g_place[0].enabled) { uint8_t v; if (place34_try(a & 0xffffff, &v)) return g_mdr = v; }
    if (g_events_overflow.len && (b & 0x7f) == 7 && lo >= EVOVER_LO && lo < EVOVER_LO + g_events_overflow.len)
        return g_mdr = g_events_overflow.data[lo - EVOVER_LO];   // event scripts that did not fit the ROM regions
    if (g_joy_trace && ((lo >= 0x4218 && lo <= 0x421f) || lo == 0x4016 || lo == 0x4017 || lo == 0x4212))
        fprintf(stderr, "joyread %04X pc=%02X:%04X\n", lo, cpu.pb, cpu.pc);
    if (!is_sys_bank(b) || lo < 0x2000 || lo >= 0x6000) return g_mdr;
    if (g_diag && reg_unmapped(lo)) diag_note(lo, 0);
    uint8_t v = g_mdr;
    if (lo >= 0x2100 && lo < 0x2140) {
        v = ppu_read(lo & 0xff);
    } else if (lo >= 0x2140 && lo < 0x2180) {
        v = apu_read_port(lo & 3);
    } else if (lo == 0x2180) {
        v = g_wram[wram_addr];
        wram_addr = (wram_addr + 1) & 0x1ffff;
    } else if (lo == 0x4016 || lo == 0x4017) {
        g_cyc += 6;
        int p = lo & 1;
        uint32_t bit;
        if (joy_shift[p] < 16) bit = (g_joy[p] >> (15 - joy_shift[p])) & 1;
        else bit = 1;
        if (!joy_latch) joy_shift[p]++;
        v = (g_mdr & 0xfc) | bit | (p ? 0x1c : 0);
    } else if (lo >= 0x4000 && lo < 0x4200) {
        g_cyc += 6;
    } else if (lo >= 0x4210 && lo < 0x4220) {
        switch (lo) {
        case 0x4210: v = (rdnmi << 7) | 0x02 | (g_mdr & 0x70); rdnmi = 0; break;
        case 0x4211: v = (timeup << 7) | (g_mdr & 0x7f); timeup = 0; g_irq_line = 0; break;
        case 0x4212: {
            uint64_t h = g_cyc - g_line_base;
            int vb = g_vcounter >= (g_ppu_overscan ? 240 : 225);
            int hb = h >= HBLANK_START || h < 16;
            int busy = (nmitimen & 1) && g_vcounter >= (g_ppu_overscan ? 240 : 225) &&
                       g_vcounter <= (g_ppu_overscan ? 242 : 227);
            v = (vb << 7) | (hb << 6) | busy | (g_mdr & 0x3e);
            break;
        }
        case 0x4213: v = wrio; break;
        case 0x4214: v = rddiv & 0xff; break;
        case 0x4215: v = rddiv >> 8; break;
        case 0x4216: v = rdmpy & 0xff; break;
        case 0x4217: v = rdmpy >> 8; break;
        case 0x4218: v = joy_auto[0] & 0xff; break;
        case 0x4219: v = joy_auto[0] >> 8; break;
        case 0x421a: v = joy_auto[1] & 0xff; break;
        case 0x421b: v = joy_auto[1] >> 8; break;
        default: v = 0; break;
        }
    } else if (lo >= 0x4300 && lo < 0x4380) {
        v = dma_read(lo & 0xff);
    }
    g_mdr = v;
    return v;
}

static void compute_irq_time(int from_write);

void mmio_write(uint32_t a, uint8_t v) {
    uint32_t b = a >> 16, lo = a & 0xffff;
    if (!is_sys_bank(b) || lo < 0x2000 || lo >= 0x6000) return;
    if (g_diag && reg_unmapped(lo)) diag_note(lo, 1);
    if (lo >= 0x2100 && lo < 0x2140) {
        ppu_write(lo & 0xff, v);
    } else if (lo >= 0x2140 && lo < 0x2180) {
        apu_write_port(lo & 3, v);
    } else if (lo >= 0x2180 && lo < 0x2184) {
        switch (lo) {
        case 0x2180: g_wram[wram_addr] = v; wram_addr = (wram_addr + 1) & 0x1ffff; break;
        case 0x2181: wram_addr = (wram_addr & 0x1ff00) | v; break;
        case 0x2182: wram_addr = (wram_addr & 0x100ff) | (v << 8); break;
        case 0x2183: wram_addr = (wram_addr & 0x0ffff) | ((v & 1) << 16); break;
        }
    } else if (lo == 0x4016) {
        g_cyc += 6;
        if (joy_latch && !(v & 1)) { joy_shift[0] = joy_shift[1] = 0; }
        joy_latch = v & 1;
        if (joy_latch) { joy_shift[0] = joy_shift[1] = 0; }
    } else if (lo >= 0x4000 && lo < 0x4200) {
        g_cyc += 6;
    } else if (lo >= 0x4200 && lo < 0x4220) {
        switch (lo) {
        case 0x4200: {
            uint8_t old = nmitimen;
            nmitimen = v;
            if (!(old & 0x80) && (v & 0x80) && rdnmi) { g_nmi_pending = 1; g_next_event = g_cyc; }
            if (!(v & 0x30)) { g_irq_line = 0; timeup = 0; }
            compute_irq_time(1);
            break;
        }
        case 0x4201: wrio = v; break;
        case 0x4202: wrmpya = v; break;
        case 0x4203: rdmpy = wrmpya * v; break;
        case 0x4204: wrdiv = (wrdiv & 0xff00) | v; break;
        case 0x4205: wrdiv = (wrdiv & 0x00ff) | (v << 8); break;
        case 0x4206:
            if (v == 0) { rddiv = 0xffff; rdmpy = wrdiv; }
            else { rddiv = wrdiv / v; rdmpy = wrdiv % v; }
            break;
        case 0x4207: htime = (htime & 0x100) | v; compute_irq_time(1); break;
        case 0x4208: htime = (htime & 0xff) | ((v & 1) << 8); compute_irq_time(1); break;
        case 0x4209: vtime = (vtime & 0x100) | v; compute_irq_time(1); break;
        case 0x420a: vtime = (vtime & 0xff) | ((v & 1) << 8); compute_irq_time(1); break;
        case 0x420b: dma_run(v); break;
        case 0x420c: g_hdmaen = v; break;
        case 0x420d: memsel = v; mem_update_speed(); break;
        default: break;
        }
    } else if (lo >= 0x4300 && lo < 0x4380) {
        dma_write(lo & 0xff, v);
    }
}

// ------------------------------------------------------------------ timing
static int vblank_line(void) { return g_ppu_overscan ? 240 : 225; }

static void compute_irq_time(int from_write) {
    irq_time = 0;
    int mode = (nmitimen >> 4) & 3;
    if (!mode) return;
    if ((mode & 2) && g_vcounter != vtime) return;
    uint64_t h = (mode & 1) ? (uint64_t)htime * 4 + 14 : 10;
    if ((mode & 1) && htime > 339) return;
    uint64_t t = g_line_base + h;
    irq_time = t;
    irq_done = from_write && g_cyc > t;
    if (t < g_next_event) g_next_event = t;
}

static void start_line(void) {
    uint16_t v = g_vcounter;
    hblank_done = 0;
    render_done = 1;
    irq_done = 0;
    if (v == 0) {
        rdnmi = 0;
        g_frame_count++;
        hdma_init();
    } else if (v < vblank_line()) {
        render_done = 0;
    } else if (v == vblank_line()) {
        ppu_vblank_start();
        rdnmi = 1;
        if (nmitimen & 0x80) g_nmi_pending = 1;
        if (nmitimen & 1) joy_auto_read();
        g_frame_done = 1;
    }
    compute_irq_time(0);
}

void timing_reset(void) {
    g_cyc = 0;
    g_line_base = 0;
    g_vcounter = 0;
    nmitimen = 0;
    rdnmi = 0;
    start_line();
    g_next_event = 0;
}

void process_events(void) {
    for (;;) {
        uint64_t hb = g_line_base + HBLANK_START;
        uint64_t le = g_line_base + MASTER_PER_LINE;
        uint64_t best = le;
        int which = 2;
        uint64_t rs = g_line_base + RENDER_START;
        if (!render_done && rs < best) { best = rs; which = 3; }
        if (!hblank_done && hb < best) { best = hb; which = 0; }
        if (irq_time && !irq_done && irq_time < best) { best = irq_time; which = 1; }
        if (g_cyc < best) { g_next_event = best; return; }
        if (which == 3) {
            render_done = 1;
            ppu_render_line(g_vcounter);
        } else if (which == 0) {
            hblank_done = 1;
            if (g_vcounter <= (vblank_line() - 1) && g_hdmaen) hdma_run();
        } else if (which == 1) {
            irq_done = 1;
            timeup = 1;
            g_irq_line = 1;
        } else {
            g_line_base = le;
            g_vcounter++;
            if (g_vcounter >= LINES_PER_FRAME) g_vcounter = 0;
            start_line();
        }
    }
}

uint16_t snes_hcounter(void) { return (uint16_t)((g_cyc - g_line_base) / 4); }

void snes_state(StateIO *s) {
    SIO(s, cpu); SIO(s, g_cyc); SIO(s, g_next_event); SIO(s, g_wram); SIO(s, g_sram); SIO(s, g_mdr);
    SIO(s, g_frame_count); SIO(s, g_vcounter); SIO(s, g_line_base); SIO(s, g_nmi_pending); SIO(s, g_irq_line);
    SIO(s, nmitimen); SIO(s, memsel); SIO(s, wrio); SIO(s, rdnmi); SIO(s, timeup); SIO(s, htime); SIO(s, vtime);
    SIO(s, wrmpya); SIO(s, wrdiv); SIO(s, rddiv); SIO(s, rdmpy); SIO(s, joy_auto); SIO(s, joy_latch);
    SIO(s, joy_shift); SIO(s, wram_addr); SIO(s, hblank_done); SIO(s, irq_time); SIO(s, irq_done);
    if (!s->save) {
        mem_update_speed();
        render_done = g_cyc - g_line_base >= RENDER_START;
    }
}
