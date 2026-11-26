// 65816 helper semantics shared by the interpreter and the recompiled code.
#pragma once
#include "snes.h"

#define IO() (g_cyc += 6)
#define DPIO() do { if (cpu.d & 0xff) IO(); } while (0)

static inline uint16_t rd16(uint32_t a) { uint8_t l = rd8(a); return l | (rd8(a + 1) << 8); }
static inline uint16_t rd16_0(uint32_t a) { uint8_t l = rd8(a & 0xffff); return l | (rd8((a + 1) & 0xffff) << 8); }
static inline uint32_t rd24_0(uint32_t a) {
    uint32_t l = rd16_0(a);
    return l | ((uint32_t)rd8((a + 2) & 0xffff) << 16);
}
static inline void wr16(uint32_t a, uint16_t v) { wr8(a, v & 0xff); wr8(a + 1, v >> 8); }
static inline void wr16_0(uint32_t a, uint16_t v) { wr8(a & 0xffff, v & 0xff); wr8((a + 1) & 0xffff, v >> 8); }

static inline void push8(uint8_t v) {
    wr8(cpu.s, v);
    cpu.s--;
    if (cpu.e) cpu.s = 0x100 | (cpu.s & 0xff);
}
static inline uint8_t pull8(void) {
    cpu.s++;
    if (cpu.e) cpu.s = 0x100 | (cpu.s & 0xff);
    return rd8(cpu.s);
}
static inline void push16(uint16_t v) { push8(v >> 8); push8(v & 0xff); }
static inline uint16_t pull16(void) { uint8_t l = pull8(); return l | (pull8() << 8); }

static inline uint8_t get_p(void) {
    return (cpu.fn << 7) | (cpu.fv << 6) | (cpu.fm << 5) | (cpu.fx << 4) | (cpu.fd << 3) | (cpu.fi << 2) |
           (cpu.fz << 1) | cpu.fc;
}
static inline void set_p(uint8_t v) {
    cpu.fn = v >> 7 & 1; cpu.fv = v >> 6 & 1; cpu.fm = v >> 5 & 1; cpu.fx = v >> 4 & 1;
    cpu.fd = v >> 3 & 1; cpu.fi = v >> 2 & 1; cpu.fz = v >> 1 & 1; cpu.fc = v & 1;
    if (cpu.e) { cpu.fm = 1; cpu.fx = 1; }
    if (cpu.fx) { cpu.x &= 0xff; cpu.y &= 0xff; }
}

#define NZ8(v) do { uint8_t _t = (uint8_t)(v); cpu.fz = _t == 0; cpu.fn = _t >> 7; } while (0)
#define NZ16(v) do { uint16_t _t = (uint16_t)(v); cpu.fz = _t == 0; cpu.fn = _t >> 15; } while (0)
#define SETA8(v) (cpu.a = (cpu.a & 0xff00) | (uint8_t)(v))

static inline void adc8(uint8_t v) {
    uint8_t a = cpu.a & 0xff;
    int r;
    if (!cpu.fd) {
        r = a + v + cpu.fc;
        cpu.fv = (~(a ^ v) & (a ^ r) & 0x80) != 0;
    } else {
        r = (a & 0x0f) + (v & 0x0f) + cpu.fc;
        if (r > 0x09) r += 0x06;
        cpu.fc = r > 0x0f;
        r = (a & 0xf0) + (v & 0xf0) + (cpu.fc << 4) + (r & 0x0f);
        cpu.fv = (~(a ^ v) & (a ^ r) & 0x80) != 0;
        if (r > 0x9f) r += 0x60;
    }
    cpu.fc = r > 0xff;
    SETA8(r);
    NZ8(r);
}
static inline void adc16(uint16_t v) {
    uint16_t a = cpu.a;
    int r;
    if (!cpu.fd) {
        r = a + v + cpu.fc;
        cpu.fv = (~(a ^ v) & (a ^ r) & 0x8000) != 0;
    } else {
        r = (a & 0x000f) + (v & 0x000f) + cpu.fc;
        if (r > 0x0009) r += 0x0006;
        cpu.fc = r > 0x000f;
        r = (a & 0x00f0) + (v & 0x00f0) + (cpu.fc << 4) + (r & 0x000f);
        if (r > 0x009f) r += 0x0060;
        cpu.fc = r > 0x00ff;
        r = (a & 0x0f00) + (v & 0x0f00) + (cpu.fc << 8) + (r & 0x00ff);
        if (r > 0x09ff) r += 0x0600;
        cpu.fc = r > 0x0fff;
        r = (a & 0xf000) + (v & 0xf000) + (cpu.fc << 12) + (r & 0x0fff);
        cpu.fv = (~(a ^ v) & (a ^ r) & 0x8000) != 0;
        if (r > 0x9fff) r += 0x6000;
    }
    cpu.fc = r > 0xffff;
    cpu.a = r;
    NZ16(r);
}
static inline void sbc8(uint8_t v) {
    uint8_t a = cpu.a & 0xff;
    v = ~v;
    int r;
    if (!cpu.fd) {
        r = a + v + cpu.fc;
        cpu.fv = (~(a ^ v) & (a ^ r) & 0x80) != 0;
    } else {
        r = (a & 0x0f) + (v & 0x0f) + cpu.fc;
        if (r <= 0x0f) r -= 0x06;
        cpu.fc = r > 0x0f;
        r = (a & 0xf0) + (v & 0xf0) + (cpu.fc << 4) + (r & 0x0f);
        cpu.fv = (~(a ^ v) & (a ^ r) & 0x80) != 0;
        if (r <= 0xff) r -= 0x60;
    }
    cpu.fc = r > 0xff;
    SETA8(r);
    NZ8(r);
}
static inline void sbc16(uint16_t v) {
    uint16_t a = cpu.a;
    v = ~v;
    int r;
    if (!cpu.fd) {
        r = a + v + cpu.fc;
        cpu.fv = (~(a ^ v) & (a ^ r) & 0x8000) != 0;
    } else {
        r = (a & 0x000f) + (v & 0x000f) + cpu.fc;
        if (r <= 0x000f) r -= 0x0006;
        cpu.fc = r > 0x000f;
        r = (a & 0x00f0) + (v & 0x00f0) + (cpu.fc << 4) + (r & 0x000f);
        if (r <= 0x00ff) r -= 0x0060;
        cpu.fc = r > 0x00ff;
        r = (a & 0x0f00) + (v & 0x0f00) + (cpu.fc << 8) + (r & 0x00ff);
        if (r <= 0x0fff) r -= 0x0600;
        cpu.fc = r > 0x0fff;
        r = (a & 0xf000) + (v & 0xf000) + (cpu.fc << 12) + (r & 0x0fff);
        cpu.fv = (~(a ^ v) & (a ^ r) & 0x8000) != 0;
        if (r <= 0xffff) r -= 0x6000;
    }
    cpu.fc = r > 0xffff;
    cpu.a = r;
    NZ16(r);
}

// interrupt entry (native or emulation)
static inline void cpu_interrupt(uint16_t vec_native, uint16_t vec_emu) {
    if (!cpu.e) push8(cpu.pb);
    push16(cpu.pc);
    push8(cpu.e ? (get_p() & ~0x10) : get_p());
    cpu.fi = 1;
    cpu.fd = 0;
    cpu.pb = 0;
    cpu.pc = rd16(cpu.e ? vec_emu : vec_native);
}
