// S-PPU: registers, VRAM/CGRAM/OAM ports and a per-scanline renderer
// (BG modes 0-7, sprites, windows, color math, mosaic, brightness).
#include <string.h>
#include <stdio.h>
#include "snes.h"
#include "cpu.h"
#include "hdtext.h"

uint32_t g_framebuf[256 * 240];
uint8_t g_ppu_overscan;
int g_trace_cgram;      // --trace-cgram: log CGRAM writes (debug only)
int g_cgram_dma;        // set while dma.c logs a whole CGRAM DMA

static uint8_t vram[0x10000];
static uint16_t cgram[256];
static uint8_t oam[544];

static uint8_t inidisp = 0x80, obsel, bgmode, mosaic, bgsc[4], bgnba[2], vmain, m7sel;
static uint8_t w12sel, w34sel, wobjsel, wh[4], wbglog, wobjlog, tm, ts, tmw, tsw, cgwsel, cgadsub, setini;
static uint8_t coldata_r, coldata_g, coldata_b;
static uint16_t oamaddr_reg, oamaddr;
static uint8_t oam_latch, oam_prio;
static uint16_t bghofs[4], bgvofs[4];
static uint8_t ofs_latch, hofs_latch;
static uint16_t vaddr, vram_buf;
static int16_t m7a, m7b, m7c, m7d, m7x, m7y, m7hofs, m7vofs;
static uint8_t m7_latch;
static uint16_t cgaddr;
static uint8_t cg_latch;
static uint16_t hlatch, vlatch;
static uint8_t hflip, vflip, latched;
static uint8_t ppu1_mdr, ppu2_mdr;
static uint8_t range_over, time_over;
static uint16_t mosaic_start_line;

extern uint16_t snes_hcounter(void);

int ppu_screen_on(void) { return !(inidisp & 0x80); }

void ppu_reset(void) {
    memset(vram, 0, sizeof vram);
    memset(cgram, 0, sizeof cgram);
    memset(oam, 0, sizeof oam);
    inidisp = 0x80;
}

static uint16_t vram_remap(uint16_t a) {
    switch ((vmain >> 2) & 3) {
    case 1: return (a & 0xff00) | ((a & 0x001f) << 3) | ((a >> 5) & 7);
    case 2: return (a & 0xfe00) | ((a & 0x003f) << 3) | ((a >> 6) & 7);
    case 3: return (a & 0xfc00) | ((a & 0x007f) << 3) | ((a >> 7) & 7);
    }
    return a;
}
static uint16_t vram_inc(void) {
    static const uint16_t inc[4] = {1, 32, 128, 128};
    return inc[vmain & 3];
}
static inline uint16_t vword(uint16_t wa) {
    wa &= 0x7fff;
    return vram[wa * 2] | (vram[wa * 2 + 1] << 8);
}

void ppu_latch_hv(void) {
    hlatch = snes_hcounter();
    vlatch = g_vcounter;
    latched = 1;
}

void ppu_vblank_start(void) {
    if (!(inidisp & 0x80)) oamaddr = oamaddr_reg << 1;
    range_over = time_over = 0;
}

uint8_t ppu_read(uint16_t reg) {
    switch (reg) {
    case 0x34: case 0x35: case 0x36: {
        int32_t r = (int32_t)m7a * (int8_t)(m7b >> 8);
        return ppu1_mdr = (r >> ((reg - 0x34) * 8)) & 0xff;
    }
    case 0x37: ppu_latch_hv(); return g_mdr;
    case 0x38: {
        uint16_t a = oamaddr;
        uint8_t v = (a & 0x200) ? oam[0x200 | (a & 0x1f)] : oam[a];
        oamaddr = (oamaddr + 1) & 0x3ff;
        return ppu1_mdr = v;
    }
    case 0x39: {
        uint8_t v = vram_buf & 0xff;
        if (!(vmain & 0x80)) { vram_buf = vword(vram_remap(vaddr)); vaddr += vram_inc(); }
        return ppu1_mdr = v;
    }
    case 0x3a: {
        uint8_t v = vram_buf >> 8;
        if (vmain & 0x80) { vram_buf = vword(vram_remap(vaddr)); vaddr += vram_inc(); }
        return ppu1_mdr = v;
    }
    case 0x3b: {
        uint8_t v;
        if (!(cgaddr & 1)) v = cgram[(cgaddr >> 1) & 0xff] & 0xff;
        else v = ((cgram[(cgaddr >> 1) & 0xff] >> 8) & 0x7f) | (ppu2_mdr & 0x80);
        cgaddr = (cgaddr + 1) & 0x1ff;
        return ppu2_mdr = v;
    }
    case 0x3c: {
        uint8_t v = hflip ? ((hlatch >> 8) & 1) | (ppu2_mdr & 0xfe) : hlatch & 0xff;
        hflip ^= 1;
        return ppu2_mdr = v;
    }
    case 0x3d: {
        uint8_t v = vflip ? ((vlatch >> 8) & 1) | (ppu2_mdr & 0xfe) : vlatch & 0xff;
        vflip ^= 1;
        return ppu2_mdr = v;
    }
    case 0x3e: return ppu1_mdr = (time_over << 7) | (range_over << 6) | (ppu1_mdr & 0x10) | 0x01;
    case 0x3f: {
        uint8_t v = (latched << 6) | (ppu2_mdr & 0x20) | 0x03;
        hflip = vflip = 0;
        latched = 0;
        return ppu2_mdr = v;
    }
    }
    // write-only registers: PPU1 open bus for $2104-$2106,$2108-$210a,$2114-$2116,$2118-$211a,$2124-$2126,$2128-$212a
    return ppu1_mdr;
}

void ppu_write(uint16_t reg, uint8_t v) {
    switch (reg) {
    case 0x00:
        if ((inidisp & 0x80) && !(v & 0x80) && g_vcounter == (g_ppu_overscan ? 240 : 225))
            oamaddr = oamaddr_reg << 1;
        inidisp = v;
        break;
    case 0x01: obsel = v; break;
    case 0x02: oamaddr_reg = (oamaddr_reg & 0x100) | v; oamaddr = oamaddr_reg << 1; break;
    case 0x03: oamaddr_reg = (oamaddr_reg & 0xff) | ((v & 1) << 8); oam_prio = v >> 7; oamaddr = oamaddr_reg << 1; break;
    case 0x04:
        if (oamaddr & 0x200) oam[0x200 | (oamaddr & 0x1f)] = v;
        else if (!(oamaddr & 1)) oam_latch = v;
        else { oam[oamaddr - 1] = oam_latch; oam[oamaddr] = v; }
        oamaddr = (oamaddr + 1) & 0x3ff;
        break;
    case 0x05: bgmode = v; break;
    case 0x06: mosaic = v; mosaic_start_line = g_vcounter; break;
    case 0x07: case 0x08: case 0x09: case 0x0a: bgsc[reg - 7] = v; break;
    case 0x0b: bgnba[0] = v; break;
    case 0x0c: bgnba[1] = v; break;
    case 0x0d: case 0x0f: case 0x11: case 0x13: {
        int n = (reg - 0x0d) >> 1;
        bghofs[n] = (v << 8) | (ofs_latch & ~7) | (hofs_latch & 7);
        ofs_latch = v;
        hofs_latch = v;
        if (n == 0) { m7hofs = (int16_t)((v << 8) | m7_latch); m7_latch = v; }
        break;
    }
    case 0x0e: case 0x10: case 0x12: case 0x14: {
        int n = (reg - 0x0e) >> 1;
        bgvofs[n] = (v << 8) | ofs_latch;
        ofs_latch = v;
        if (n == 0) { m7vofs = (int16_t)((v << 8) | m7_latch); m7_latch = v; }
        break;
    }
    case 0x15: vmain = v; break;
    case 0x16: vaddr = (vaddr & 0xff00) | v; vram_buf = vword(vram_remap(vaddr)); break;
    case 0x17: vaddr = (vaddr & 0x00ff) | (v << 8); vram_buf = vword(vram_remap(vaddr)); break;
    case 0x18: {
        uint16_t a = vram_remap(vaddr) & 0x7fff;
        vram[a * 2] = v;
        if (!(vmain & 0x80)) vaddr += vram_inc();
        break;
    }
    case 0x19: {
        uint16_t a = vram_remap(vaddr) & 0x7fff;
        vram[a * 2 + 1] = v;
        if (vmain & 0x80) vaddr += vram_inc();
        break;
    }
    case 0x1a: m7sel = v; break;
    case 0x1b: m7a = (int16_t)((v << 8) | m7_latch); m7_latch = v; break;
    case 0x1c: m7b = (int16_t)((v << 8) | m7_latch); m7_latch = v; break;
    case 0x1d: m7c = (int16_t)((v << 8) | m7_latch); m7_latch = v; break;
    case 0x1e: m7d = (int16_t)((v << 8) | m7_latch); m7_latch = v; break;
    case 0x1f: m7x = (int16_t)((v << 8) | m7_latch); m7_latch = v; break;
    case 0x20: m7y = (int16_t)((v << 8) | m7_latch); m7_latch = v; break;
    case 0x21: cgaddr = v << 1; break;
    case 0x22:
        if (!(cgaddr & 1)) cg_latch = v;
        else {
            cgram[(cgaddr >> 1) & 0xff] = ((v & 0x7f) << 8) | cg_latch;
            if (g_trace_cgram && !g_cgram_dma)
                fprintf(stderr, "cgram frame %u pc %02X:%04X write idx %02X = %04X\n", g_frame_count, cpu.pb, cpu.pc,
                        (cgaddr >> 1) & 0xff, cgram[(cgaddr >> 1) & 0xff]);
        }
        cgaddr = (cgaddr + 1) & 0x1ff;
        break;
    case 0x23: w12sel = v; break;
    case 0x24: w34sel = v; break;
    case 0x25: wobjsel = v; break;
    case 0x26: case 0x27: case 0x28: case 0x29: wh[reg - 0x26] = v; break;
    case 0x2a: wbglog = v; break;
    case 0x2b: wobjlog = v; break;
    case 0x2c: tm = v; break;
    case 0x2d: ts = v; break;
    case 0x2e: tmw = v; break;
    case 0x2f: tsw = v; break;
    case 0x30: cgwsel = v; break;
    case 0x31: cgadsub = v; break;
    case 0x32:
        if (v & 0x20) coldata_r = v & 0x1f;
        if (v & 0x40) coldata_g = v & 0x1f;
        if (v & 0x80) coldata_b = v & 0x1f;
        break;
    case 0x33: setini = v; g_ppu_overscan = (v >> 2) & 1; break;
    }
}

// ------------------------------------------------------------------ rendering
enum { L_BG1, L_BG2, L_BG3, L_BG4, L_OBJ, L_BACK };

static uint16_t lcol[5][256];
static uint8_t lpri[5][256];
static uint8_t lopq[5][256];
static uint8_t objpal_hi[256];
static uint8_t win[6][256];

static void calc_window(int layer, uint8_t sel, uint8_t logic) {
    uint8_t *out = win[layer];
    int e1 = sel & 2, i1 = sel & 1, e2 = sel & 8, i2 = sel & 4;
    if (!e1 && !e2) { memset(out, 0, 256); return; }
    for (int x = 0; x < 256; x++) {
        int a = (x >= wh[0] && x <= wh[1]) ^ (i1 ? 1 : 0);
        int b = (x >= wh[2] && x <= wh[3]) ^ (i2 ? 1 : 0);
        int r;
        if (e1 && !e2) r = a;
        else if (!e1 && e2) r = b;
        else switch (logic & 3) {
            case 0: r = a | b; break;
            case 1: r = a & b; break;
            case 2: r = a ^ b; break;
            default: r = !(a ^ b); break;
        }
        out[x] = r;
    }
}

static inline int decode_px(uint16_t charword, int bpp, int fx, int fy) {
    // charword: word address of the tile; fx,fy 0..7 (already flipped)
    int c = 0;
    int bit = 7 - fx;
    for (int p = 0; p < bpp; p += 2) {
        uint16_t w = vword(charword + fy + p * 4);
        c |= ((w >> bit) & 1) << p;
        c |= ((w >> (8 + bit)) & 1) << (p + 1);
    }
    return c;
}

static uint16_t direct_color(int c, int pal) {
    int r = ((c & 7) << 2) | ((pal & 1) << 1);
    int g = ((c >> 3) & 7) << 2 | (pal & 2);
    int b = ((c >> 6) & 3) << 3 | (pal & 4);
    return r | (g << 5) | (b << 10);
}

// --- HD font: note the tiles that show a glyph of the system font (see hdtext.h)
int g_hd_text;
static uint64_t hd_hash[256];   // FNV-1a of the 16 bytes of each reference font tile, 0 = not an HD glyph
static HdCell hd_cells[HD_MAX_CELLS];
static int hd_ncells;

static uint64_t hd_tile_hash(const uint8_t *t) {
    uint64_t h = 1469598103934665603ull;
    for (int i = 0; i < 16; i++) h = (h ^ t[i]) * 1099511628211ull;
    return h ? h : 1;
}
void ppu_hd_set_font(const uint8_t *font) {
    memset(hd_hash, 0, sizeof hd_hash);
    for (int c = '0'; c <= 'Z'; c++)
        if (c <= '9' || c >= 'A') hd_hash[c] = hd_tile_hash(font + c * 16);
    hd_hash['-'] = hd_tile_hash(font + '-' * 16);
}
int ppu_hd_cells(const HdCell **cells) { *cells = hd_cells; return hd_ncells; }

static void hd_note(int x, int y, uint16_t cw, int bpp) {
    if (hd_ncells >= HD_MAX_CELLS) return;
    uint8_t t[16];
    for (int k = 0; k < 16; k++) t[k] = vram[((cw << 1) + k) & 0xffff];
    uint64_t h = hd_tile_hash(t);
    for (int c = '-'; c <= 'Z'; c++)
        if (hd_hash[c] == h) {
            HdCell *e = &hd_cells[hd_ncells++];
            e->x = (uint8_t)x; e->y = (uint8_t)y; e->ch = (uint8_t)c;
            for (int fy = 0; fy < 8; fy++)
                for (int fx = 0; fx < 8; fx++) e->px[fy * 8 + fx] = (uint8_t)decode_px(cw, bpp, fx, fy);
            return;
        }
}

static void render_bg(int n, int bpp, int line) {
    uint16_t *col = lcol[n];
    uint8_t *pri = lpri[n], *opq = lopq[n];
    memset(opq, 0, 256);
    int hires = (bgmode & 7) == 5 || (bgmode & 7) == 6;
    int big = (bgmode >> (4 + n)) & 1;
    int tw = big ? 16 : 8;
    int th = tw;
    int twx = hires ? 16 : tw;
    uint8_t sc = bgsc[n];
    uint16_t mapbase = (sc & 0xfc) << 8;
    int w64 = sc & 1, h64 = (sc >> 1) & 1;
    uint16_t charbase = ((bgnba[n >> 1] >> ((n & 1) * 4)) & 0xf) << 12;
    int hofs = bghofs[n] & 0x3ff, vofs = bgvofs[n] & 0x3ff;
    int msz = (mosaic & (1 << n)) ? (mosaic >> 4) + 1 : 1;
    int mline = line;
    if (msz > 1) mline = line - ((line - 1) % msz);
    int py = (mline + vofs);
    int mode = bgmode & 7;
    int direct = (cgwsel & 1) && bpp == 8 && (mode == 3 || mode == 4);
    int opt = (mode == 2 || mode == 4 || mode == 6) && n < 2;
    int palbase = (mode == 0) ? n * 32 : 0;
    int mapw = (w64 ? 64 : 32) * twx, maph = (h64 ? 64 : 32) * th;
    uint32_t row_key = 0xffffffffu;
    uint8_t row[8];
    for (int x = 0; x < 256; x++) {
        int mx = x - (x % msz);
        int hx = hofs, vy = py;
        if (opt && mx >= 8) {
            // offset-per-tile from BG3 tilemap
            int col8 = ((mx - 8 + (bghofs[2] & 7)) >> 3);
            uint16_t base3 = (bgsc[2] & 0xfc) << 8;
            int ox = ((bghofs[2] >> 3) + col8) & 31;
            int oy = (bgvofs[2] >> 3) & 31;
            uint16_t ho = vword(base3 + oy * 32 + ox);
            if (mode == 4) {
                if (ho & 0x8000) { if (ho & (0x2000 << n)) vy = (ho & 0x3ff) + mline; }
                else if (ho & (0x2000 << n)) hx = (ho & 0x3f8) | (hofs & 7);
            } else {
                uint16_t vo = vword(base3 + ((oy + 1) & 31) * 32 + ox);
                if (ho & (0x2000 << n)) hx = (ho & 0x3f8) | (hofs & 7);
                if (vo & (0x2000 << n)) vy = (vo & 0x3ff) + mline;
            }
        }
        int px = hires ? (mx * 2 + hx) : (mx + hx);
        px &= mapw - 1;
        int yy = vy & (maph - 1);
        int tx = px / twx, ty = yy / th;
        int scr = ((tx >> 5) & 1) * 1 + (((ty >> 5) & 1) ? (w64 ? 2 : 1) : 0);
        uint16_t ent = vword(mapbase + scr * 0x400 + (ty & 31) * 32 + (tx & 31));
        int tile = ent & 0x3ff;
        int pal = (ent >> 10) & 7;
        int fx = px % twx, fy = yy % th;
        if (ent & 0x4000) fx = twx - 1 - fx;
        if (ent & 0x8000) fy = th - 1 - fy;
        if (twx == 16) { tile += fx >> 3; fx &= 7; }
        if (th == 16) { tile += (fy >> 3) << 4; fy &= 7; }
        tile &= 0x3ff;
        uint16_t cw = charbase + tile * bpp * 4;
        uint32_t key = ((uint32_t)cw << 3 | fy) & 0x7ffff;
        if (key != row_key) {
            row_key = key;
            for (int k = 0; k < 8; k++) row[k] = decode_px(cw, bpp, k, fy);
        }
        if (g_hd_text && bpp <= 4 && !hires && !big && msz == 1 && fx == 0 && fy == 0 && !(ent & 0xc000))
            hd_note(x, line - 1, cw, bpp);
        int c = row[fx];
        if (!c) continue;
        opq[x] = 1;
        pri[x] = (ent >> 13) & 1;
        if (bpp == 2) col[x] = cgram[palbase + pal * 4 + c];
        else if (bpp == 4) col[x] = cgram[pal * 16 + c];
        else col[x] = direct ? direct_color(c, pal) : cgram[c];
    }
}

// per-line Mode 7 transform of the most recent frame (for screen<->map conversion)
static int32_t m7l_bx[240], m7l_by[240], m7l_a[240], m7l_c[240];
static uint8_t m7l_on[240];
static void m7_line_params(int line, int32_t *pbx, int32_t *pby) {
    int yy = (m7sel & 2) ? 255 - line : line;
    int cx = ((int32_t)m7x << 19) >> 19, cy = ((int32_t)m7y << 19) >> 19;
    int ho = ((int32_t)m7hofs << 19) >> 19, vo = ((int32_t)m7vofs << 19) >> 19;
    int ox = ho - cx, oy = vo - cy;
    ox = (ox & 0x2000) ? (ox | ~0x3ff) : (ox & 0x3ff);
    oy = (oy & 0x2000) ? (oy | ~0x3ff) : (oy & 0x3ff);
    *pbx = ((m7a * ox) & ~63) + ((m7b * oy) & ~63) + ((m7b * yy) & ~63) + (cx << 8);
    *pby = ((m7c * ox) & ~63) + ((m7d * oy) & ~63) + ((m7d * yy) & ~63) + (cy << 8);
}

// screen (x, row) -> mode 7 map coordinates using the last frame; returns 0 if not mode 7 there
int ppu_m7_to_map(int x, int row, int *mx, int *my) {
    int line = row + 1;
    if (line < 1 || line > 224 || !m7l_on[line]) return 0;
    int xx = (m7sel & 1) ? 255 - x : x;
    *mx = (m7l_bx[line] + m7l_a[line] * xx) >> 8;
    *my = (m7l_by[line] + m7l_c[line] * xx) >> 8;
    return 1;
}
int ppu_bgmode(void) { return bgmode & 7; }

// sprite geometry + a palette-independent hash of its pixels (identifies cursor graphics)
int ppu_sprite_info(int i, int *px, int *py, int *pw, int *ph, uint32_t *hash) {
    static const uint8_t ow[8][2] = {{8, 16}, {8, 32}, {8, 64}, {16, 32}, {16, 64}, {32, 64}, {16, 32}, {16, 32}};
    static const uint8_t oh[8][2] = {{8, 16}, {8, 32}, {8, 64}, {16, 32}, {16, 64}, {32, 64}, {32, 64}, {32, 32}};
    int sz = obsel >> 5;
    int hi = (oam[0x200 + (i >> 2)] >> ((i & 3) * 2)) & 3;
    int w = ow[sz][hi >> 1], h = oh[sz][hi >> 1];
    int x = oam[i * 4] | ((hi & 1) << 8);
    if (x >= 256) x -= 512;
    int y = oam[i * 4 + 1];
    if (y >= 224) y -= 256;
    *px = x; *py = y; *pw = w; *ph = h;
    if (hash) {
        uint16_t base = (obsel & 7) << 13;
        uint16_t gap = (((obsel >> 3) & 3) + 1) << 12;
        int tile = oam[i * 4 + 2], attr = oam[i * 4 + 3];
        uint16_t tb = base + ((attr & 1) ? gap : 0);
        uint32_t hsh = 2166136261u;
        for (int ty = 0; ty < h; ty++)
            for (int tx = 0; tx < w; tx++) {
                int t = ((((tile >> 4) + (ty >> 3)) & 0xf) << 4) | (((tile & 0xf) + (tx >> 3)) & 0xf);
                int c = decode_px((tb + t * 16) & 0x7fff, 4, tx & 7, ty & 7);
                hsh = (hsh ^ (uint32_t)c) * 16777619u;
            }
        *hash = hsh;
    }
    return x > -w && x < 256 && y > -h && y < 224;
}

static void render_mode7(int line) {
    memset(lopq[0], 0, 256);
    memset(lopq[1], 0, 256);
    int extbg = setini & 0x40;
    int msz = (mosaic & 1) ? (mosaic >> 4) + 1 : 1;
    int mline = line;
    if (msz > 1) mline = line - ((line - 1) % msz);
    int yy = (m7sel & 2) ? 255 - mline : mline;
    int cx = ((int32_t)m7x << 19) >> 19, cy = ((int32_t)m7y << 19) >> 19;
    int ho = ((int32_t)m7hofs << 19) >> 19, vo = ((int32_t)m7vofs << 19) >> 19;
    int ox = ho - cx, oy = vo - cy;
    ox = (ox & 0x2000) ? (ox | ~0x3ff) : (ox & 0x3ff);
    oy = (oy & 0x2000) ? (oy | ~0x3ff) : (oy & 0x3ff);
    int bx = ((m7a * ox) & ~63) + ((m7b * oy) & ~63) + ((m7b * yy) & ~63) + (cx << 8);
    int by = ((m7c * ox) & ~63) + ((m7d * oy) & ~63) + ((m7d * yy) & ~63) + (cy << 8);
    int over = m7sel >> 6;
    int direct = cgwsel & 1;
    for (int x = 0; x < 256; x++) {
        int mx = x - (x % msz);
        int xx = (m7sel & 1) ? 255 - mx : mx;
        int X = (bx + m7a * xx) >> 8;
        int Y = (by + m7c * xx) >> 8;
        int c;
        int outside = (X & ~1023) || (Y & ~1023);
        if (outside && over == 2) continue;
        if (outside && over == 3) {
            c = vram[((Y & 7) * 8 + (X & 7)) * 2 + 1];
        } else {
            int tile = vram[(((Y >> 3) & 127) * 128 + ((X >> 3) & 127)) * 2];
            c = vram[(tile * 64 + (Y & 7) * 8 + (X & 7)) * 2 + 1];
        }
        if (c) {
            lopq[0][x] = 1;
            lpri[0][x] = 0;
            lcol[0][x] = direct ? direct_color(c, 0) : cgram[c];
        }
        if (extbg && (c & 0x7f)) {
            lopq[1][x] = 1;
            lpri[1][x] = c >> 7;
            lcol[1][x] = cgram[c & 0x7f];
        }
    }
}

static const uint8_t obj_w[8][2] = {{8, 16}, {8, 32}, {8, 64}, {16, 32}, {16, 64}, {32, 64}, {16, 32}, {16, 32}};
static const uint8_t obj_h[8][2] = {{8, 16}, {8, 32}, {8, 64}, {16, 32}, {16, 64}, {32, 64}, {32, 64}, {32, 32}};

static void render_obj(int line) {
    uint16_t *col = lcol[L_OBJ];
    uint8_t *pri = lpri[L_OBJ], *opq = lopq[L_OBJ];
    memset(opq, 0, 256);
    int sz = obsel >> 5;
    uint16_t base = (obsel & 7) << 13;
    uint16_t gap = (((obsel >> 3) & 3) + 1) << 12;
    int first = oam_prio ? (oamaddr >> 2) & 0x7f : 0;
    int list[32], cnt = 0;
    int row = line - 1;
    for (int k = 0; k < 128 && cnt < 32; k++) {
        int i = (first + k) & 0x7f;
        int hi = (oam[0x200 + (i >> 2)] >> ((i & 3) * 2)) & 3;
        int w = obj_w[sz][hi >> 1], h = obj_h[sz][hi >> 1];
        int x = oam[i * 4] | ((hi & 1) << 8);
        if (x >= 256) x -= 512;
        if (x <= -w) continue;
        int y = oam[i * 4 + 1];
        int dy = (row - y) & 0xff;
        if (dy >= h) continue;
        list[cnt++] = i;
    }
    if (cnt == 32) range_over = 1;
    // draw back to front so lower indices end up on top
    for (int k = cnt - 1; k >= 0; k--) {
        int i = list[k];
        int hi = (oam[0x200 + (i >> 2)] >> ((i & 3) * 2)) & 3;
        int w = obj_w[sz][hi >> 1], h = obj_h[sz][hi >> 1];
        int x = oam[i * 4] | ((hi & 1) << 8);
        if (x >= 256) x -= 512;
        int y = oam[i * 4 + 1];
        int tile = oam[i * 4 + 2];
        int attr = oam[i * 4 + 3];
        int dy = (row - y) & 0xff;
        if (attr & 0x80) dy = h - 1 - dy;
        int pal = (attr >> 1) & 7;
        int prio = (attr >> 4) & 3;
        uint16_t tb = base + ((attr & 1) ? gap : 0);
        for (int sx = 0; sx < w; sx++) {
            int px = x + sx;
            if (px < 0 || px > 255) continue;
            int fx = (attr & 0x40) ? w - 1 - sx : sx;
            int t = ((((tile >> 4) + (dy >> 3)) & 0xf) << 4) | (((tile & 0xf) + (fx >> 3)) & 0xf);
            uint16_t cw = (tb + t * 16) & 0x7fff;
            int c = decode_px(cw, 4, fx & 7, dy & 7);
            if (!c) continue;
            opq[px] = 1;
            pri[px] = prio;
            col[px] = cgram[128 + pal * 16 + c];
            objpal_hi[px] = pal >= 4;
        }
    }
}

typedef struct { uint8_t layer, pri; } PEnt;
static const PEnt pr_mode0[] = {{4,3},{0,1},{1,1},{4,2},{0,0},{1,0},{4,1},{2,1},{3,1},{4,0},{2,0},{3,0}};
static const PEnt pr_mode1h[] = {{2,1},{4,3},{0,1},{1,1},{4,2},{0,0},{1,0},{4,1},{4,0},{2,0}};
static const PEnt pr_mode1[] = {{4,3},{0,1},{1,1},{4,2},{0,0},{1,0},{4,1},{2,1},{4,0},{2,0}};
static const PEnt pr_mode2[] = {{4,3},{0,1},{4,2},{1,1},{4,1},{0,0},{4,0},{1,0}};
static const PEnt pr_mode6[] = {{4,3},{0,1},{4,2},{4,1},{0,0},{4,0}};
static const PEnt pr_mode7[] = {{4,3},{4,2},{4,1},{0,0},{4,0}};
static const PEnt pr_mode7e[] = {{4,3},{4,2},{1,1},{4,1},{0,0},{4,0},{1,0}};

static inline int pick(const PEnt *pl, int n, int x, uint8_t mask) {
    for (int k = 0; k < n; k++) {
        int L = pl[k].layer;
        if (!(mask & (1 << L))) continue;
        if (lopq[L][x] && lpri[L][x] == pl[k].pri) return L;
    }
    return L_BACK;
}

void ppu_trace_line(int line);
int g_ppu_skip_render;
// per-scanline display state of the most recent frame (the game changes modes and scroll
// mid-frame with HDMA, e.g. text windows above the Mode 7 map)
static uint8_t line_mode[240];
static uint16_t line_hofs[240][4], line_vofs[240][4];
int ppu_line_state(int line, int *mode, int layer, int *hofs, int *vofs) {
    if (line < 1 || line > 224) return 0;
    *mode = line_mode[line];
    *hofs = line_hofs[line][layer & 3];
    *vofs = line_vofs[line][layer & 3];
    return 1;
}
void ppu_render_line(int line) {
    ppu_trace_line(line);
    if (line == 1) hd_ncells = 0;
    line_mode[line] = bgmode & 7;
    for (int n = 0; n < 4; n++) { line_hofs[line][n] = bghofs[n] & 0x3ff; line_vofs[line][n] = bgvofs[n] & 0x3ff; }
    m7l_on[line] = (bgmode & 7) == 7 && !(inidisp & 0x80);
    if (m7l_on[line]) { m7_line_params(line, &m7l_bx[line], &m7l_by[line]); m7l_a[line] = m7a; m7l_c[line] = m7c; }
    if (g_ppu_skip_render) return;
    uint32_t *out = &g_framebuf[(line - 1) * 256];
    if (inidisp & 0x80) { memset(out, 0, 256 * 4); return; }
    int mode = bgmode & 7;
    const PEnt *pl; int pn;
    static const uint8_t bpps[8][4] = {{2,2,2,2},{4,4,2,0},{4,4,0,0},{8,4,0,0},{8,2,0,0},{4,2,0,0},{4,0,0,0},{0,0,0,0}};
    uint8_t used = tm | ts;
    if (mode == 7) {
        if (used & 3) render_mode7(line);
    } else {
        for (int n = 0; n < 4; n++) {
            if (bpps[mode][n] && (used & (1 << n))) render_bg(n, bpps[mode][n], line);
            else memset(lopq[n], 0, 256);
        }
    }
    if (used & 0x10) render_obj(line); else memset(lopq[L_OBJ], 0, 256);
    switch (mode) {
    case 0: pl = pr_mode0; pn = 12; break;
    case 1: if (bgmode & 8) { pl = pr_mode1h; pn = 10; } else { pl = pr_mode1; pn = 10; } break;
    case 6: pl = pr_mode6; pn = 6; break;
    case 7: if (setini & 0x40) { pl = pr_mode7e; pn = 7; } else { pl = pr_mode7; pn = 5; } break;
    default: pl = pr_mode2; pn = 8; break;
    }
    calc_window(0, w12sel & 0xf, wbglog);
    calc_window(1, w12sel >> 4, wbglog >> 2);
    calc_window(2, w34sel & 0xf, wbglog >> 4);
    calc_window(3, w34sel >> 4, wbglog >> 6);
    calc_window(4, wobjsel & 0xf, wobjlog);
    calc_window(5, wobjsel >> 4, wobjlog >> 2);
    int bright = inidisp & 0xf;
    uint16_t fixed = coldata_r | (coldata_g << 5) | (coldata_b << 10);
    int clipm = cgwsel >> 6, prevm = (cgwsel >> 4) & 3;
    for (int x = 0; x < 256; x++) {
        uint8_t mm = tm, sm = ts;
        for (int L = 0; L < 5; L++) {
            if ((tmw >> L) & 1 && win[L][x]) mm &= ~(1 << L);
            if ((tsw >> L) & 1 && win[L][x]) sm &= ~(1 << L);
        }
        int Lm = pick(pl, pn, x, mm);
        uint16_t cm = Lm == L_BACK ? cgram[0] : lcol[Lm][x];
        int cw = win[5][x];
        int clip = clipm == 3 || (clipm == 1 && !cw) || (clipm == 2 && cw);
        int prevent = prevm == 3 || (prevm == 1 && !cw) || (prevm == 2 && cw);
        int en = (cgadsub >> (Lm == L_BACK ? 5 : Lm)) & 1;
        if (Lm == L_OBJ && !objpal_hi[x]) en = 0;
        if (clip) cm = 0;
        if (en && !prevent) {
            uint16_t cs;
            int half = (cgadsub >> 6) & 1;
            if (cgwsel & 2) {
                int Ls = pick(pl, pn, x, sm);
                if (Ls == L_BACK) { cs = fixed; half = 0; }
                else cs = lcol[Ls][x];
            } else cs = fixed;
            if (clip) half = 0;
            int r = cm & 31, g = (cm >> 5) & 31, b = (cm >> 10) & 31;
            int r2 = cs & 31, g2 = (cs >> 5) & 31, b2 = (cs >> 10) & 31;
            if (cgadsub & 0x80) { r -= r2; g -= g2; b -= b2; if (r < 0) r = 0; if (g < 0) g = 0; if (b < 0) b = 0; }
            else { r += r2; g += g2; b += b2; }
            if (half) { r >>= 1; g >>= 1; b >>= 1; }
            if (r > 31) r = 31; if (g > 31) g = 31; if (b > 31) b = 31;
            cm = r | (g << 5) | (b << 10);
        }
        int r = cm & 31, g = (cm >> 5) & 31, b = (cm >> 10) & 31;
        r = r * bright / 15; g = g * bright / 15; b = b * bright / 15;
        out[x] = 0xff000000u | ((uint32_t)((r << 3) | (r >> 2)) << 16) | ((uint32_t)((g << 3) | (g >> 2)) << 8) | ((b << 3) | (b >> 2));
    }
}

// debug access
uint8_t *ppu_vram(void) { return vram; }
int ppu_cgaddr(void) { return (cgaddr >> 1) & 0xff; }
uint16_t *ppu_cgram(void) { return cgram; }
uint8_t *ppu_oam(void) { return oam; }

int g_ppu_trace;
void ppu_trace_line(int line) {
    if (!g_ppu_trace) return;
    fprintf(stderr, "L%3d ini=%02X mode=%02X tm=%02X ts=%02X tmw=%02X tsw=%02X w12=%02X w34=%02X wobj=%02X wh=%3d,%3d,%3d,%3d log=%02X/%02X cgw=%02X cgad=%02X m7sel=%02X a=%d b=%d c=%d d=%d x=%d y=%d h=%d v=%d bg1sc=%02X\n",
            line, inidisp, bgmode, tm, ts, tmw, tsw, w12sel, w34sel, wobjsel, wh[0], wh[1], wh[2], wh[3], wbglog, wobjlog,
            cgwsel, cgadsub, m7sel, m7a, m7b, m7c, m7d, m7x, m7y, m7hofs, m7vofs, bgsc[0]);
}

void ppu_state(StateIO *s) {
    SIO(s, vram); SIO(s, cgram); SIO(s, oam); SIO(s, inidisp); SIO(s, obsel); SIO(s, bgmode); SIO(s, mosaic);
    SIO(s, bgsc); SIO(s, bgnba); SIO(s, vmain); SIO(s, m7sel); SIO(s, w12sel); SIO(s, w34sel); SIO(s, wobjsel);
    SIO(s, wh); SIO(s, wbglog); SIO(s, wobjlog); SIO(s, tm); SIO(s, ts); SIO(s, tmw); SIO(s, tsw); SIO(s, cgwsel);
    SIO(s, cgadsub); SIO(s, setini); SIO(s, coldata_r); SIO(s, coldata_g); SIO(s, coldata_b);
    SIO(s, oamaddr_reg); SIO(s, oamaddr); SIO(s, oam_latch); SIO(s, oam_prio); SIO(s, bghofs); SIO(s, bgvofs);
    SIO(s, ofs_latch); SIO(s, hofs_latch); SIO(s, vaddr); SIO(s, vram_buf); SIO(s, m7a); SIO(s, m7b); SIO(s, m7c);
    SIO(s, m7d); SIO(s, m7x); SIO(s, m7y); SIO(s, m7hofs); SIO(s, m7vofs); SIO(s, m7_latch); SIO(s, cgaddr);
    SIO(s, cg_latch); SIO(s, hlatch); SIO(s, vlatch); SIO(s, hflip); SIO(s, vflip); SIO(s, latched);
    SIO(s, ppu1_mdr); SIO(s, ppu2_mdr); SIO(s, range_over); SIO(s, time_over); SIO(s, mosaic_start_line);
    SIO(s, g_ppu_overscan); SIO(s, g_framebuf);
}

// scroll offsets of background layer n (0..3), as the PPU uses them for rendering
void ppu_bg_scroll(int n, int *h, int *v) {
    *h = bghofs[n & 3] & 0x3ff;
    *v = bgvofs[n & 3] & 0x3ff;
}
