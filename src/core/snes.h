// Core shared state for the Ogre Battle native runtime.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

// ---------------------------------------------------------------- CPU state
typedef struct {
    uint16_t a, x, y, s, d, pc;
    uint8_t db, pb;
    uint8_t fn, fv, fm, fx, fd, fi, fz, fc, e; // unpacked flags (0/1)
    uint8_t wai, stp;
} Cpu;

extern Cpu cpu;
extern uint64_t g_cyc;        // master clock counter
extern uint64_t g_next_event; // next master clock at which events must be serviced

// ---------------------------------------------------------------- memory
extern uint8_t *g_rom;
extern uint32_t g_rom_size;
extern uint32_t g_rom_base_size; // image size before mods grew it (mirroring past the end)
extern uint8_t g_wram[0x20000];
extern uint8_t g_sram[0x2000];
extern uint8_t g_mdr; // open bus

extern uint8_t *g_rptr[4096]; // 4KB pages for data reads, NULL => MMIO / unmapped / special read (item overlay)
extern uint8_t *g_fptr[4096]; // the same pages for instruction fetch and the overlay's own ROM reads: never special
extern uint8_t *g_wptr[4096];
extern uint8_t g_mspeed[4096];

uint8_t mmio_read(uint32_t a);
void mmio_write(uint32_t a, uint8_t v);
void mem_init(void);
void mem_update_speed(void);
// Item table overlay (src/core/itemov.c): mods that add items 201..254. Pages of the item tables get a NULL
// g_rptr entry so data reads reach mmio_read -> itemov_try; fetches keep using g_fptr.
extern int g_itemov_on;
void atkov_install(void);           // after the mods are applied and g_rom is set
void musicov_install(void);        // the added song (OGRE-113)
void itemov_install(void);          // after the mods are applied and g_rom is set
void itemov_mem_init(void);         // at the end of mem_init
int itemov_try(uint32_t a, uint8_t *out);
// New classes (src/core/classov.c): hooks on unit creation etc., and the name text at 11:6000..7FFF.
extern int g_classov_on;
void classov_install(void);         // after the mods are applied
int classov_text_try(uint32_t a, uint8_t *out);
// A stage added by a mod (src/core/stageov.c): hooks on the world map and memory windows / table shadows.
extern int g_stageov_on;
void stageov_install(void);         // after the mods are applied
void stageov_mem_init(void);        // at the end of mem_init
int stageov_try(uint32_t a, uint8_t *out);

// World-map place objects 34..39 (OGRE-105, OGRE-109, OGRE-110, OGRE-124, OGRE-127, OGRE-128, src/core/place34.c). Set up before place34_install; `enabled` = 0 leaves the map as it is.
#define PLACE_MAX 6                     // places: object 34 + i, stage number 31 + i
#define PLACE_FRAME 0x80                // label frame of place i is PLACE_FRAME + i (the original uses frames 1..52)
#define PLACE_LABEL_BASE 0x6000u        // the label list of place i is read from here + 0x80 * i in bank 01 (unmapped on the cartridge)
#define PLACE_LABEL_SIZE 0x80u
typedef struct {
    int enabled;
    uint8_t x, y;                       // position of the place on the scroll (like a row of the `locations` table)
    uint8_t label[PLACE_LABEL_SIZE];    // label list, format of docs/CAMPAIGN.md section 3
    int label_len;
    uint32_t state_addr;                // WRAM byte holding the marker state: 0 hidden, 1 selectable, 2 cleared
    uint32_t select_addr;               // WRAM byte counted up when the place is selected (0 = none)
} Place34;
extern Place34 g_place[PLACE_MAX];
void place34_install(void);
int place34_try(uint32_t a, uint8_t *out);
// Ending selection rules (src/core/endov.c): replaces the selector 05:B932 when a mod has [endings].
void endov_install(void);           // after the mods are applied

#ifdef OGRE_WATCH
extern uint32_t g_watch_lo, g_watch_hi;
void watch_hit(uint32_t a);
#endif
static inline uint8_t rd8(uint32_t a) {
    a &= 0xffffff;
#ifdef OGRE_WATCH
    if (a >= g_watch_lo && a <= g_watch_hi) watch_hit(a);
#endif
    uint32_t pg = a >> 12;
    g_cyc += g_mspeed[pg];
    uint8_t *p = g_rptr[pg];
    if (p) return g_mdr = p[a & 0xfff];
    return mmio_read(a);
}
static inline void wr8(uint32_t a, uint8_t v) {
    a &= 0xffffff;
    uint32_t pg = a >> 12;
    g_cyc += g_mspeed[pg];
    g_mdr = v;
    uint8_t *p = g_wptr[pg];
    if (p) { p[a & 0xfff] = v; return; }
    mmio_write(a, v);
}
// instruction stream fetch (no open-bus update)
static inline uint8_t fetch8_at(uint32_t a) {
    a &= 0xffffff;
    uint32_t pg = a >> 12;
    g_cyc += g_mspeed[pg];
    uint8_t *p = g_fptr[pg];
    if (p) return p[a & 0xfff];
    return mmio_read(a);
}
// cost of fetching n instruction bytes at a (used by recompiled code)
#define FETCH_CYC(addr, n) (g_cyc += (uint64_t)(n) * g_mspeed[((addr) & 0xffffff) >> 12])

// ---------------------------------------------------------------- PPU / timing
#define MASTER_PER_LINE 1364
#define LINES_PER_FRAME 262
#define HBLANK_START 1096
// first visible dot (22) of a line: the PPU takes the register state of a line here, so a write the CPU makes up to then
// (e.g. the IRQ handler that ends the previous line's work) still applies to the line
#define RENDER_START 88

extern uint32_t g_frame_count;
extern int g_trace_cgram, g_cgram_dma;
extern volatile int g_frame_done;
extern uint16_t g_vcounter;
extern uint64_t g_line_base;
extern uint8_t g_nmi_pending, g_irq_line;

void timing_reset(void);
void soft_reset(void);          // reset button: CPU, PPU, APU, timing; WRAM and SRAM kept
void request_soft_reset(void);  // soft_reset at the start of the next frame (safe from a hook)
void process_events(void);

// PPU
void ppu_reset(void);
int ppu_screen_on(void); // 1 when the screen is not in forced blank (INIDISP bit 7 clear)
uint8_t ppu_read(uint16_t reg);
void ppu_write(uint16_t reg, uint8_t v);
void ppu_render_line(int line); // line 1..224
void ppu_latch_hv(void);
void ppu_vblank_start(void);
extern uint32_t g_framebuf[256 * 240];
extern uint8_t g_ppu_overscan;

// DMA
void dma_write(uint16_t reg, uint8_t v);
uint8_t dma_read(uint16_t reg);
void dma_run(uint8_t mask);
void hdma_init(void);
void hdma_run(void);
extern uint8_t g_hdmaen;

// APU
void apu_reset(void);
uint8_t apu_read_port(int port);
void apu_write_port(int port, uint8_t v);
void apu_sync(void);
int apu_take_samples(int16_t *out, int max_frames);

// input
extern uint16_t g_joy[2];

// recomp dispatch
typedef void (*BlockFn)(void);
BlockFn recomp_lookup(uint32_t key);
void recomp_init(void);
void interp_block(void);
int interp_one(void);

// helpers
static inline uint32_t cpu_key(void) {
    return ((uint32_t)cpu.pb << 16) | cpu.pc | ((uint32_t)cpu.fm << 24) | ((uint32_t)cpu.fx << 25) |
           ((uint32_t)cpu.e << 26);
}

// save states: symmetric serializer (save when s->save, else load)
typedef struct { uint8_t *buf; size_t pos, cap; int save; int err; } StateIO;
static inline void sio(StateIO *s, void *p, size_t n) {
    if (s->save) {
        if (s->pos + n > s->cap) { s->err = 1; return; }
        for (size_t i = 0; i < n; i++) s->buf[s->pos + i] = ((uint8_t *)p)[i];
    } else {
        if (s->pos + n > s->cap) { s->err = 1; return; }
        for (size_t i = 0; i < n; i++) ((uint8_t *)p)[i] = s->buf[s->pos + i];
    }
    s->pos += n;
}
#define SIO(s, v) sio((s), &(v), sizeof(v))
void snes_state(StateIO *s);
void ppu_state(StateIO *s);
void dma_state(StateIO *s);
void apu_state(StateIO *s);
