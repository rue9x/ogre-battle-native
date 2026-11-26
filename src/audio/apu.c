// Audio subsystem: SPC700 CPU, timers and S-DSP (BRR voices, ADSR/GAIN, noise, echo/FIR).
#include <string.h>
#include <math.h>
#include "snes.h"

static const uint8_t ipl_rom[64] = {
    0xCD, 0xEF, 0xBD, 0xE8, 0x00, 0xC6, 0x1D, 0xD0, 0xFC, 0x8F, 0xAA, 0xF4, 0x8F, 0xBB, 0xF5, 0x78,
    0xCC, 0xF4, 0xD0, 0xFB, 0x2F, 0x19, 0xEB, 0xF4, 0xD0, 0xFC, 0x7E, 0xF4, 0xD0, 0x0B, 0xE4, 0xF5,
    0xCB, 0xF4, 0xD7, 0x00, 0xFC, 0xD0, 0xF3, 0xAB, 0x01, 0x10, 0xEF, 0x7E, 0xF4, 0x10, 0xEB, 0xBA,
    0xF6, 0xDA, 0x00, 0xBA, 0xF4, 0xC4, 0xF4, 0xDD, 0x5D, 0xD0, 0xDB, 0x1F, 0x00, 0x00, 0xC0, 0xFF};

static const uint8_t cyc_tbl[256] = {
    2,8,4,5,3,4,3,6,2,6,5,4,5,4,6,8, 2,8,4,5,4,5,5,6,5,5,6,5,2,2,4,6,
    2,8,4,5,3,4,3,6,2,6,5,4,5,4,5,4, 2,8,4,5,4,5,5,6,5,5,6,5,2,2,3,8,
    2,8,4,5,3,4,3,6,2,6,4,4,5,4,6,6, 2,8,4,5,4,5,5,6,5,5,4,5,2,2,4,3,
    2,8,4,5,3,4,3,6,2,6,4,4,5,4,5,5, 2,8,4,5,4,5,5,6,5,5,5,5,2,2,3,6,
    2,8,4,5,3,4,3,6,2,6,5,4,5,2,4,5, 2,8,4,5,4,5,5,6,5,5,5,5,2,2,12,5,
    3,8,4,5,3,4,3,6,2,6,4,4,5,2,4,4, 2,8,4,5,4,5,5,6,5,5,5,5,2,2,3,4,
    3,8,4,5,4,5,4,7,2,5,6,4,5,2,4,9, 2,8,4,5,5,6,6,7,4,5,5,5,2,2,6,3,
    2,8,4,5,3,4,3,6,2,4,5,3,4,3,4,1, 2,8,4,5,4,5,5,6,3,4,5,4,2,2,4,1};

static uint8_t aram[0x10000];
static uint8_t A, X, Y, SP;
static uint16_t PC;
static uint8_t fN, fV, fP, fB, fH, fI, fZ, fC;
static uint8_t port_in[4], port_out[4];
static uint8_t control, dspaddr;
static uint8_t tgt[3], tstage[3], tcnt[3];
static int tacc01, tacc2;
static int halted;
static uint64_t spc_cyc;
static int dsp_acc;
static int extra;

// ------------------------------------------------------------------ DSP
static uint8_t dsp[128];
typedef struct {
    int16_t prev[3];
    int16_t dec[16];
    uint16_t brr_addr;
    uint32_t counter; // 4.12 fixed: sample index (0..15) in bits 12-15
    int env, hidden_env, env_mode;
    int kon_delay;
    int out;
    int active;
} Voice;
enum { ENV_RELEASE, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN };
static Voice vc[8];
static int16_t gauss[512];
static int env_counter;
static int noise_lfsr = 0x4000;
static int16_t echo_hist[2][8];
static int echo_hpos;
static uint32_t echo_pos;
static uint8_t endx, kon_pending;

#define SAMPLE_BUF 16384
static int16_t sbuf[SAMPLE_BUF * 2];
int g_apu_mute;
static int sb_w, sb_r;

static const uint16_t rate_tbl[32] = {0, 2048, 1536, 1280, 1024, 768, 640, 512, 384, 320, 256, 192, 160, 128, 96, 80,
                                      64, 48, 40, 32, 24, 20, 16, 12, 10, 8, 6, 5, 4, 3, 2, 1};
static const uint16_t rate_off[32] = {0, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536,
                                      0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0, 1040, 536, 0};

static int counter_fires(int rate) {
    if (!rate) return 0;
    return ((env_counter + rate_off[rate]) % rate_tbl[rate]) == 0;
}

static void gauss_init(void) {
    double sig = 0.631;
    for (int i = 0; i < 512; i++) {
        double d = (512 - i) / 256.0;
        double k = 1305.0 * exp(-(d * d) / (2 * sig * sig));
        if (i < 16) k *= i / 16.0;
        gauss[i] = (int16_t)(k + 0.5);
    }
}

static inline int clamp16(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : v; }

static void brr_decode(Voice *v) {
    uint8_t hdr = aram[v->brr_addr];
    int shift = hdr >> 4, filter = (hdr >> 2) & 3;
    int p1 = v->dec[15], p2 = v->dec[14];
    v->prev[0] = v->dec[13]; v->prev[1] = v->dec[14]; v->prev[2] = v->dec[15];
    for (int i = 0; i < 16; i++) {
        uint8_t byte = aram[(uint16_t)(v->brr_addr + 1 + (i >> 1))];
        int nyb = (i & 1) ? (byte & 0xf) : (byte >> 4);
        int s = (int)((int8_t)(nyb << 4)) >> 4;
        s = (s << shift) >> 1;
        if (shift >= 13) s = s < 0 ? -2048 : 0;
        int q2 = p2 >> 1;
        if (filter >= 2) {
            s += p1;
            s -= q2;
            if (filter == 2) { s += q2 >> 4; s += (p1 * -3) >> 6; }
            else { s += (p1 * -13) >> 7; s += (q2 * 3) >> 4; }
        } else if (filter == 1) {
            s += p1 >> 1;
            s += (-p1) >> 5;
        }
        s = clamp16(s);
        s = (int16_t)(s * 2);
        v->dec[i] = s;
        p2 = p1;
        p1 = s;
    }
}

static int dir_addr(int srcn, int loop) {
    uint16_t a = (uint16_t)(dsp[0x5d] * 0x100 + srcn * 4 + (loop ? 2 : 0));
    return aram[a] | (aram[(uint16_t)(a + 1)] << 8);
}

static void voice_keyon(int i) {
    Voice *v = &vc[i];
    memset(v->dec, 0, sizeof v->dec);
    memset(v->prev, 0, sizeof v->prev);
    v->brr_addr = dir_addr(dsp[i * 16 + 4], 0);
    v->counter = 0;
    v->env = 0;
    v->hidden_env = 0;
    v->env_mode = ENV_ATTACK;
    v->kon_delay = 5;
    v->active = 1;
    endx &= ~(1 << i);
    brr_decode(v);
}

static void run_envelope(int i) {
    Voice *v = &vc[i];
    uint8_t *r = &dsp[i * 16];
    int env = v->env;
    if (v->env_mode == ENV_RELEASE) {
        env -= 8;
        if (env < 0) env = 0;
        v->env = env;
        return;
    }
    int rate;
    int env_data = r[6];
    if (r[5] & 0x80) {
        if (v->env_mode >= ENV_DECAY) {
            env--;
            env -= env >> 8;
            rate = env_data & 0x1f;
            if (v->env_mode == ENV_DECAY) rate = ((r[5] >> 3) & 0x0e) + 0x10;
        } else {
            rate = (r[5] & 0x0f) * 2 + 1;
            env += rate < 31 ? 0x20 : 0x400;
        }
    } else {
        env_data = r[7];
        int mode = env_data >> 5;
        if (mode < 4) {
            env = env_data * 0x10;
            rate = 31;
        } else {
            rate = env_data & 0x1f;
            if (mode == 4) env -= 0x20;
            else if (mode < 6) { env--; env -= env >> 8; }
            else {
                env += 0x20;
                if (mode > 6 && (unsigned)v->hidden_env >= 0x600) env += 0x8 - 0x20;
            }
        }
    }
    if ((env >> 8) == (env_data >> 5) && v->env_mode == ENV_DECAY) v->env_mode = ENV_SUSTAIN;
    v->hidden_env = env;
    if ((unsigned)env > 0x7ff) {
        env = env < 0 ? 0 : 0x7ff;
        if (v->env_mode == ENV_ATTACK) v->env_mode = ENV_DECAY;
    }
    if (counter_fires(rate)) v->env = env;
}

static inline int16_t vsample(Voice *v, int j) { return j < 0 ? v->prev[j + 3] : v->dec[j]; }

static void dsp_sample(void) {
    env_counter = (env_counter == 0 ? 0x7800 : env_counter) - 1;
    if (counter_fires(dsp[0x6c] & 0x1f)) {
        int fb = (noise_lfsr << 13) ^ (noise_lfsr << 14);
        noise_lfsr = (fb & 0x4000) ^ (noise_lfsr >> 1);
    }
    if (kon_pending) {
        for (int i = 0; i < 8; i++)
            if (kon_pending & (1 << i)) voice_keyon(i);
        kon_pending = 0;
    }
    int flg = dsp[0x6c];
    int sumL = 0, sumR = 0, ecL = 0, ecR = 0;
    int prev_out = 0;
    for (int i = 0; i < 8; i++) {
        Voice *v = &vc[i];
        uint8_t *r = &dsp[i * 16];
        if (dsp[0x5c] & (1 << i)) v->env_mode = ENV_RELEASE;
        if (flg & 0x80) { v->env_mode = ENV_RELEASE; v->env = 0; }
        if (!v->active) { r[8] = 0; r[9] = 0; prev_out = 0; v->out = 0; continue; }
        if (v->kon_delay > 0) {
            v->kon_delay--;
            r[8] = 0; r[9] = 0; v->out = 0; prev_out = 0;
            continue;
        }
        int pitch = ((r[3] & 0x3f) << 8) | r[2];
        if (i > 0 && (dsp[0x2d] & (1 << i))) pitch += ((prev_out >> 5) * pitch) >> 10;
        if (pitch < 0) pitch = 0;
        if (pitch > 0x3fff) pitch = 0x3fff;
        int idx = (v->counter >> 12) & 0xf;
        int f = (v->counter >> 4) & 0xff;
        int s;
        if (dsp[0x3d] & (1 << i)) {
            s = (int16_t)(noise_lfsr * 2);
        } else {
            int o = (gauss[255 - f] * vsample(v, idx - 3)) >> 11;
            o += (gauss[511 - f] * vsample(v, idx - 2)) >> 11;
            o += (gauss[256 + f] * vsample(v, idx - 1)) >> 11;
            o = (int16_t)o;
            o += (gauss[f] * vsample(v, idx)) >> 11;
            s = clamp16(o) & ~1;
        }
        run_envelope(i);
        int out = ((s * v->env) >> 11) & ~1;
        v->out = out;
        prev_out = out;
        r[8] = v->env >> 4;
        r[9] = out >> 8;
        int l = (out * (int8_t)r[0]) >> 7;
        int rr = (out * (int8_t)r[1]) >> 7;
        sumL += l; sumR += rr;
        if (dsp[0x4d] & (1 << i)) { ecL += l; ecR += rr; }
        // advance pitch counter
        v->counter += pitch;
        while (v->counter >= 0x10000) {
            v->counter -= 0x10000;
            uint8_t hdr = aram[v->brr_addr];
            if (hdr & 1) {
                endx |= 1 << i;
                if (hdr & 2) v->brr_addr = dir_addr(r[4], 1);
                else { v->env_mode = ENV_RELEASE; v->env = 0; v->active = 0; }
            } else v->brr_addr += 9;
            if (v->active) brr_decode(v);
        }
    }
    // echo
    uint16_t esa = dsp[0x6d] << 8;
    uint32_t elen = (dsp[0x7d] & 0xf) * 0x800;
    if (!elen) elen = 4;
    uint16_t ea = (uint16_t)(esa + echo_pos);
    int16_t inL = (int16_t)(aram[ea] | (aram[(uint16_t)(ea + 1)] << 8));
    int16_t inR = (int16_t)(aram[(uint16_t)(ea + 2)] | (aram[(uint16_t)(ea + 3)] << 8));
    echo_hpos = (echo_hpos + 1) & 7;
    echo_hist[0][echo_hpos] = inL >> 1;
    echo_hist[1][echo_hpos] = inR >> 1;
    int fl = 0, fr = 0;
    for (int k = 0; k < 8; k++) {
        int8_t c = (int8_t)dsp[k * 16 + 0x0f];
        fl += (echo_hist[0][(echo_hpos + k + 1) & 7] * c) >> 6;
        fr += (echo_hist[1][(echo_hpos + k + 1) & 7] * c) >> 6;
    }
    fl = clamp16(fl) & ~1;
    fr = clamp16(fr) & ~1;
    int oL = clamp16(((clamp16(sumL) * (int8_t)dsp[0x0c]) >> 7) + ((fl * (int8_t)dsp[0x2c]) >> 7));
    int oR = clamp16(((clamp16(sumR) * (int8_t)dsp[0x1c]) >> 7) + ((fr * (int8_t)dsp[0x3c]) >> 7));
    if (!(flg & 0x20)) {
        int wl = clamp16(clamp16(ecL) + ((fl * (int8_t)dsp[0x0d]) >> 7)) & ~1;
        int wr = clamp16(clamp16(ecR) + ((fr * (int8_t)dsp[0x0d]) >> 7)) & ~1;
        aram[ea] = wl & 0xff; aram[(uint16_t)(ea + 1)] = (wl >> 8) & 0xff;
        aram[(uint16_t)(ea + 2)] = wr & 0xff; aram[(uint16_t)(ea + 3)] = (wr >> 8) & 0xff;
    }
    echo_pos += 4;
    if (echo_pos >= elen) echo_pos = 0;
    if (flg & 0x40) oL = oR = 0;
    if (g_apu_mute) return;
    int nw = (sb_w + 1) % SAMPLE_BUF;
    if (nw != sb_r) {
        sbuf[sb_w * 2] = (int16_t)oL;
        sbuf[sb_w * 2 + 1] = (int16_t)oR;
        sb_w = nw;
    }
}

int apu_take_samples(int16_t *out, int max_frames) {
    int n = 0;
    while (n < max_frames && sb_r != sb_w) {
        out[n * 2] = sbuf[sb_r * 2];
        out[n * 2 + 1] = sbuf[sb_r * 2 + 1];
        sb_r = (sb_r + 1) % SAMPLE_BUF;
        n++;
    }
    return n;
}

static uint8_t dsp_read(uint8_t a) {
    a &= 0x7f;
    if (a == 0x7c) return endx;
    return dsp[a];
}
static void dsp_write(uint8_t a, uint8_t v) {
    if (a >= 0x80) return;
    dsp[a] = v;
    if (a == 0x4c) kon_pending |= v;
    if (a == 0x7c) endx = 0;
}

// ------------------------------------------------------------------ SPC700 bus
static void timer_tick(int t) {
    if (!(control & (1 << t))) return;
    tstage[t]++;
    if (tstage[t] == tgt[t]) { tstage[t] = 0; tcnt[t] = (tcnt[t] + 1) & 0xf; }
}

static uint8_t rd(uint16_t a) {
    extra++;
    if (a >= 0xf0 && a <= 0xff) {
        switch (a) {
        case 0xf2: return dspaddr;
        case 0xf3: return dsp_read(dspaddr);
        case 0xf4: case 0xf5: case 0xf6: case 0xf7: return port_in[a - 0xf4];
        case 0xfd: case 0xfe: case 0xff: { uint8_t v = tcnt[a - 0xfd]; tcnt[a - 0xfd] = 0; return v; }
        case 0xf0: case 0xf1: case 0xfa: case 0xfb: case 0xfc: return 0;
        default: return aram[a];
        }
    }
    if (a >= 0xffc0 && (control & 0x80)) return ipl_rom[a - 0xffc0];
    return aram[a];
}
static void wr(uint16_t a, uint8_t v) {
    extra++;
    if (a >= 0xf0 && a <= 0xff) {
        switch (a) {
        case 0xf1:
            for (int t = 0; t < 3; t++)
                if (!(control & (1 << t)) && (v & (1 << t))) { tstage[t] = 0; tcnt[t] = 0; }
            if (v & 0x10) { port_in[0] = port_in[1] = 0; }
            if (v & 0x20) { port_in[2] = port_in[3] = 0; }
            control = v;
            return;
        case 0xf2: dspaddr = v; return;
        case 0xf3: dsp_write(dspaddr, v); return;
        case 0xf4: case 0xf5: case 0xf6: case 0xf7: port_out[a - 0xf4] = v; return;
        case 0xfa: case 0xfb: case 0xfc: tgt[a - 0xfa] = v; return;
        case 0xfd: case 0xfe: case 0xff: return;
        }
    }
    aram[a] = v;
}

#define IMM() rd(PC++)
#define DPA(o) ((uint16_t)((fP << 8) | (uint8_t)(o)))
static inline uint16_t abs16(void) { uint16_t l = IMM(); return l | (IMM() << 8); }
static inline void setnz(uint8_t v) { fN = v >> 7; fZ = v == 0; }
static inline void push(uint8_t v) { wr(0x100 | SP--, v); }
static inline uint8_t pop(void) { return rd(0x100 | ++SP); }
static inline uint8_t getpsw(void) { return fN << 7 | fV << 6 | fP << 5 | fB << 4 | fH << 3 | fI << 2 | fZ << 1 | fC; }
static inline void setpsw(uint8_t v) {
    fN = v >> 7 & 1; fV = v >> 6 & 1; fP = v >> 5 & 1; fB = v >> 4 & 1;
    fH = v >> 3 & 1; fI = v >> 2 & 1; fZ = v >> 1 & 1; fC = v & 1;
}
static inline uint8_t op_adc(uint8_t a, uint8_t b) {
    int r = a + b + fC;
    fV = (~(a ^ b) & (a ^ r) & 0x80) != 0;
    fH = ((a & 0xf) + (b & 0xf) + fC) > 0xf;
    fC = r > 0xff;
    setnz(r);
    return r;
}
static inline uint8_t op_sbc(uint8_t a, uint8_t b) { return op_adc(a, ~b); }
static inline void op_cmp(uint8_t a, uint8_t b) { int r = a - b; fC = a >= b; setnz(r); }
static inline uint16_t rdw_dp(uint8_t d) { uint16_t l = rd(DPA(d)); return l | (rd(DPA(d + 1)) << 8); }
static inline uint16_t rdw(uint16_t a) { uint16_t l = rd(a); return l | (rd((uint16_t)(a + 1)) << 8); }

static void branch(int cond, int8_t r, int *c) { if (cond) { PC += r; *c += 2; } }

static int spc_step(void) {
    if (halted) return 2;
    uint8_t op = IMM();
    int c = cyc_tbl[op];
    uint8_t t, d, s;
    uint16_t a, w;
    int8_t r;
    // ALU group: low nibble 4..9, high nibble even rows 0..A (OR,AND,EOR,CMP,ADC,SBC)
    switch (op) {
    // ---- branches / flags
    case 0x00: break;
    case 0x10: r = IMM(); branch(!fN, r, &c); break;
    case 0x30: r = IMM(); branch(fN, r, &c); break;
    case 0x50: r = IMM(); branch(!fV, r, &c); break;
    case 0x70: r = IMM(); branch(fV, r, &c); break;
    case 0x90: r = IMM(); branch(!fC, r, &c); break;
    case 0xB0: r = IMM(); branch(fC, r, &c); break;
    case 0xD0: r = IMM(); branch(!fZ, r, &c); break;
    case 0xF0: r = IMM(); branch(fZ, r, &c); break;
    case 0x2F: r = IMM(); PC += r; break;
    case 0x20: fP = 0; break;
    case 0x40: fP = 1; break;
    case 0x60: fC = 0; break;
    case 0x80: fC = 1; break;
    case 0xA0: fI = 1; break;
    case 0xC0: fI = 0; break;
    case 0xE0: fV = 0; fH = 0; break;
    case 0xED: fC ^= 1; break;
    // ---- TCALL
    case 0x01: case 0x11: case 0x21: case 0x31: case 0x41: case 0x51: case 0x61: case 0x71:
    case 0x81: case 0x91: case 0xA1: case 0xB1: case 0xC1: case 0xD1: case 0xE1: case 0xF1:
        push(PC >> 8); push(PC & 0xff);
        PC = rdw(0xffde - 2 * (op >> 4));
        break;
    // ---- SET1 / CLR1
    case 0x02: case 0x22: case 0x42: case 0x62: case 0x82: case 0xA2: case 0xC2: case 0xE2:
        d = IMM(); t = rd(DPA(d)); wr(DPA(d), t | (1 << (op >> 5))); break;
    case 0x12: case 0x32: case 0x52: case 0x72: case 0x92: case 0xB2: case 0xD2: case 0xF2:
        d = IMM(); t = rd(DPA(d)); wr(DPA(d), t & ~(1 << (op >> 5))); break;
    // ---- BBS / BBC
    case 0x03: case 0x23: case 0x43: case 0x63: case 0x83: case 0xA3: case 0xC3: case 0xE3:
        d = IMM(); r = IMM(); t = rd(DPA(d)); branch((t >> (op >> 5)) & 1, r, &c); break;
    case 0x13: case 0x33: case 0x53: case 0x73: case 0x93: case 0xB3: case 0xD3: case 0xF3:
        d = IMM(); r = IMM(); t = rd(DPA(d)); branch(!((t >> (op >> 5)) & 1), r, &c); break;
    // ---- ALU A,<mode>
    case 0x04: case 0x14: case 0x05: case 0x15: case 0x06: case 0x16: case 0x07: case 0x17: case 0x08:
    case 0x24: case 0x34: case 0x25: case 0x35: case 0x26: case 0x36: case 0x27: case 0x37: case 0x28:
    case 0x44: case 0x54: case 0x45: case 0x55: case 0x46: case 0x56: case 0x47: case 0x57: case 0x48:
    case 0x64: case 0x74: case 0x65: case 0x75: case 0x66: case 0x76: case 0x67: case 0x77: case 0x68:
    case 0x84: case 0x94: case 0x85: case 0x95: case 0x86: case 0x96: case 0x87: case 0x97: case 0x88:
    case 0xA4: case 0xB4: case 0xA5: case 0xB5: case 0xA6: case 0xB6: case 0xA7: case 0xB7: case 0xA8: {
        switch (op & 0x1f) {
        case 0x04: t = rd(DPA(IMM())); break;
        case 0x14: t = rd(DPA(IMM() + X)); break;
        case 0x05: t = rd(abs16()); break;
        case 0x15: t = rd((uint16_t)(abs16() + X)); break;
        case 0x06: t = rd(DPA(X)); break;
        case 0x16: t = rd((uint16_t)(abs16() + Y)); break;
        case 0x07: d = IMM(); t = rd(rdw_dp(d + X)); break;
        case 0x17: d = IMM(); t = rd((uint16_t)(rdw_dp(d) + Y)); break;
        default: t = IMM(); break;
        }
        switch (op >> 5) {
        case 0: A |= t; setnz(A); break;
        case 1: A &= t; setnz(A); break;
        case 2: A ^= t; setnz(A); break;
        case 3: op_cmp(A, t); break;
        case 4: A = op_adc(A, t); break;
        case 5: A = op_sbc(A, t); break;
        }
        break;
    }
    // ---- MOV A <- / -> memory
    case 0xE4: A = rd(DPA(IMM())); setnz(A); break;
    case 0xF4: A = rd(DPA(IMM() + X)); setnz(A); break;
    case 0xE5: A = rd(abs16()); setnz(A); break;
    case 0xF5: A = rd((uint16_t)(abs16() + X)); setnz(A); break;
    case 0xE6: A = rd(DPA(X)); setnz(A); break;
    case 0xF6: A = rd((uint16_t)(abs16() + Y)); setnz(A); break;
    case 0xE7: d = IMM(); A = rd(rdw_dp(d + X)); setnz(A); break;
    case 0xF7: d = IMM(); A = rd((uint16_t)(rdw_dp(d) + Y)); setnz(A); break;
    case 0xE8: A = IMM(); setnz(A); break;
    case 0xC4: d = IMM(); wr(DPA(d), A); break;
    case 0xD4: d = IMM(); wr(DPA(d + X), A); break;
    case 0xC5: wr(abs16(), A); break;
    case 0xD5: wr((uint16_t)(abs16() + X), A); break;
    case 0xC6: wr(DPA(X), A); break;
    case 0xD6: wr((uint16_t)(abs16() + Y), A); break;
    case 0xC7: d = IMM(); wr(rdw_dp(d + X), A); break;
    case 0xD7: d = IMM(); wr((uint16_t)(rdw_dp(d) + Y), A); break;
    case 0xAF: wr(DPA(X), A); X++; break;
    case 0xBF: A = rd(DPA(X)); X++; setnz(A); break;
    // ---- dp,#imm and dp,dp ALU ops
    case 0x18: case 0x38: case 0x58: case 0x78: case 0x98: case 0xB8:
    case 0x09: case 0x29: case 0x49: case 0x69: case 0x89: case 0xA9: {
        uint8_t src;
        if ((op & 0xf) == 8) { src = IMM(); d = IMM(); }
        else { s = IMM(); src = rd(DPA(s)); d = IMM(); }
        t = rd(DPA(d));
        switch (op >> 5) {
        case 0: t |= src; setnz(t); break;
        case 1: t &= src; setnz(t); break;
        case 2: t ^= src; setnz(t); break;
        case 3: op_cmp(t, src); break;
        case 4: t = op_adc(t, src); break;
        case 5: t = op_sbc(t, src); break;
        }
        if ((op >> 5) != 3) wr(DPA(d), t);
        break;
    }
    case 0x19: case 0x39: case 0x59: case 0x79: case 0x99: case 0xB9: {
        uint8_t src = rd(DPA(Y));
        t = rd(DPA(X));
        switch (op >> 5) {
        case 0: t |= src; setnz(t); break;
        case 1: t &= src; setnz(t); break;
        case 2: t ^= src; setnz(t); break;
        case 3: op_cmp(t, src); break;
        case 4: t = op_adc(t, src); break;
        case 5: t = op_sbc(t, src); break;
        }
        if ((op >> 5) != 3) wr(DPA(X), t);
        break;
    }
    // ---- compares with X / Y
    case 0xC8: op_cmp(X, IMM()); break;
    case 0xAD: op_cmp(Y, IMM()); break;
    case 0x1E: op_cmp(X, rd(abs16())); break;
    case 0x3E: op_cmp(X, rd(DPA(IMM()))); break;
    case 0x5E: op_cmp(Y, rd(abs16())); break;
    case 0x7E: op_cmp(Y, rd(DPA(IMM()))); break;
    // ---- MOV X/Y
    case 0xCD: X = IMM(); setnz(X); break;
    case 0x8D: Y = IMM(); setnz(Y); break;
    case 0xF8: X = rd(DPA(IMM())); setnz(X); break;
    case 0xF9: X = rd(DPA(IMM() + Y)); setnz(X); break;
    case 0xE9: X = rd(abs16()); setnz(X); break;
    case 0xEB: Y = rd(DPA(IMM())); setnz(Y); break;
    case 0xFB: Y = rd(DPA(IMM() + X)); setnz(Y); break;
    case 0xEC: Y = rd(abs16()); setnz(Y); break;
    case 0xD8: d = IMM(); wr(DPA(d), X); break;
    case 0xD9: d = IMM(); wr(DPA(d + Y), X); break;
    case 0xC9: wr(abs16(), X); break;
    case 0xCB: d = IMM(); wr(DPA(d), Y); break;
    case 0xDB: d = IMM(); wr(DPA(d + X), Y); break;
    case 0xCC: wr(abs16(), Y); break;
    case 0x5D: X = A; setnz(X); break;
    case 0x7D: A = X; setnz(A); break;
    case 0xDD: A = Y; setnz(A); break;
    case 0xFD: Y = A; setnz(Y); break;
    case 0x9D: X = SP; setnz(X); break;
    case 0xBD: SP = X; break;
    case 0x8F: s = IMM(); d = IMM(); wr(DPA(d), s); break;
    case 0xFA: s = IMM(); t = rd(DPA(s)); d = IMM(); wr(DPA(d), t); break;
    // ---- shifts / inc / dec
    case 0x0B: case 0x1B: case 0x0C: case 0x2B: case 0x3B: case 0x2C: case 0x4B: case 0x5B: case 0x4C:
    case 0x6B: case 0x7B: case 0x6C: case 0x8B: case 0x9B: case 0x8C: case 0xAB: case 0xBB: case 0xAC: {
        if ((op & 0x1f) == 0x0B) a = DPA(IMM());
        else if ((op & 0x1f) == 0x1B) a = DPA(IMM() + X);
        else a = abs16();
        t = rd(a);
        switch (op >> 5) {
        case 0: fC = t >> 7; t <<= 1; break;
        case 1: { int nc = t >> 7; t = (t << 1) | fC; fC = nc; break; }
        case 2: fC = t & 1; t >>= 1; break;
        case 3: { int nc = t & 1; t = (t >> 1) | (fC << 7); fC = nc; break; }
        case 4: t--; break;
        case 5: t++; break;
        }
        setnz(t);
        wr(a, t);
        break;
    }
    case 0x1C: fC = A >> 7; A <<= 1; setnz(A); break;
    case 0x3C: { int nc = A >> 7; A = (A << 1) | fC; fC = nc; setnz(A); break; }
    case 0x5C: fC = A & 1; A >>= 1; setnz(A); break;
    case 0x7C: { int nc = A & 1; A = (A >> 1) | (fC << 7); fC = nc; setnz(A); break; }
    case 0x9C: A--; setnz(A); break;
    case 0xBC: A++; setnz(A); break;
    case 0x1D: X--; setnz(X); break;
    case 0x3D: X++; setnz(X); break;
    case 0xDC: Y--; setnz(Y); break;
    case 0xFC: Y++; setnz(Y); break;
    // ---- 16-bit
    case 0x1A: case 0x3A: d = IMM(); w = rdw_dp(d); w += (op == 0x3A) ? 1 : -1;
        wr(DPA(d), w & 0xff); wr(DPA(d + 1), w >> 8); fN = w >> 15; fZ = w == 0; break;
    case 0x5A: { d = IMM(); w = rdw_dp(d); uint16_t ya = (Y << 8) | A; int rr = ya - w; fC = ya >= w;
        fN = (rr >> 15) & 1; fZ = (uint16_t)rr == 0; break; }
    case 0x7A: { d = IMM(); w = rdw_dp(d); uint16_t ya = (Y << 8) | A; int rr = ya + w;
        fC = rr > 0xffff; fH = ((ya & 0xfff) + (w & 0xfff)) > 0xfff;
        fV = (~(ya ^ w) & (ya ^ rr) & 0x8000) != 0;
        A = rr & 0xff; Y = (rr >> 8) & 0xff; fN = (rr >> 15) & 1; fZ = (uint16_t)rr == 0; break; }
    case 0x9A: { d = IMM(); w = rdw_dp(d); uint16_t ya = (Y << 8) | A; int rr = ya - w;
        fC = ya >= w; fH = (ya & 0xfff) >= (w & 0xfff);
        fV = ((ya ^ w) & (ya ^ rr) & 0x8000) != 0;
        A = rr & 0xff; Y = (rr >> 8) & 0xff; fN = (rr >> 15) & 1; fZ = (uint16_t)rr == 0; break; }
    case 0xBA: d = IMM(); w = rdw_dp(d); A = w & 0xff; Y = w >> 8; fN = w >> 15; fZ = w == 0; break;
    case 0xDA: d = IMM(); wr(DPA(d), A); wr(DPA(d + 1), Y); break;
    case 0xCF: w = Y * A; A = w & 0xff; Y = w >> 8; setnz(Y); break;
    case 0x9E: {
        uint16_t ya = (Y << 8) | A;
        fV = Y >= X; fH = (Y & 15) >= (X & 15);
        if (Y < (X << 1)) { A = ya / X; Y = ya % X; }
        else { A = 255 - (ya - (X << 9)) / (256 - X); Y = X + (ya - (X << 9)) % (256 - X); }
        setnz(A);
        break;
    }
    case 0xDF: if (fC || A > 0x99) { A += 0x60; fC = 1; } if (fH || (A & 15) > 9) A += 6; setnz(A); break;
    case 0xBE: if (!fC || A > 0x99) { A -= 0x60; fC = 0; } if (!fH || (A & 15) > 9) A -= 6; setnz(A); break;
    case 0x9F: A = (A >> 4) | (A << 4); setnz(A); break;
    // ---- bit ops on m.b
    case 0x0A: case 0x2A: case 0x4A: case 0x6A: case 0x8A: case 0xAA: case 0xCA: case 0xEA: {
        w = abs16(); a = w & 0x1fff; int b = w >> 13; t = rd(a); int bit = (t >> b) & 1;
        switch (op) {
        case 0x0A: fC |= bit; break;
        case 0x2A: fC |= !bit; break;
        case 0x4A: fC &= bit; break;
        case 0x6A: fC &= !bit; break;
        case 0x8A: fC ^= bit; break;
        case 0xAA: fC = bit; break;
        case 0xCA: t = (t & ~(1 << b)) | (fC << b); wr(a, t); break;
        case 0xEA: t ^= 1 << b; wr(a, t); break;
        }
        break;
    }
    case 0x0E: a = abs16(); t = rd(a); setnz(A - t); wr(a, t | A); break;
    case 0x4E: a = abs16(); t = rd(a); setnz(A - t); wr(a, t & ~A); break;
    // ---- stack
    case 0x0D: push(getpsw()); break;
    case 0x2D: push(A); break;
    case 0x4D: push(X); break;
    case 0x6D: push(Y); break;
    case 0x8E: setpsw(pop()); break;
    case 0xAE: A = pop(); break;
    case 0xCE: X = pop(); break;
    case 0xEE: Y = pop(); break;
    // ---- control flow
    case 0x2E: d = IMM(); r = IMM(); branch(A != rd(DPA(d)), r, &c); break;
    case 0xDE: d = IMM(); r = IMM(); branch(A != rd(DPA(d + X)), r, &c); break;
    case 0x6E: d = IMM(); r = IMM(); t = rd(DPA(d)) - 1; wr(DPA(d), t); branch(t != 0, r, &c); break;
    case 0xFE: r = IMM(); Y--; branch(Y != 0, r, &c); break;
    case 0x5F: PC = abs16(); break;
    case 0x1F: a = abs16(); PC = rdw((uint16_t)(a + X)); break;
    case 0x3F: a = abs16(); push(PC >> 8); push(PC & 0xff); PC = a; break;
    case 0x4F: d = IMM(); push(PC >> 8); push(PC & 0xff); PC = 0xff00 | d; break;
    case 0x6F: { uint16_t l = pop(); PC = l | (pop() << 8); break; }
    case 0x7F: { setpsw(pop()); uint16_t l = pop(); PC = l | (pop() << 8); break; }
    case 0x0F: push(PC >> 8); push(PC & 0xff); push(getpsw()); fB = 1; fI = 0; PC = rdw(0xffde); break;
    case 0xEF: case 0xFF: halted = 1; break;
    default: break;
    }
    return c;
}

void apu_reset(void) {
    memset(aram, 0, sizeof aram);
    memset(dsp, 0, sizeof dsp);
    memset(vc, 0, sizeof vc);
    gauss_init();
    control = 0x80;
    A = X = Y = 0;
    SP = 0xef;
    setpsw(0x02);
    PC = ipl_rom[62] | (ipl_rom[63] << 8);
    spc_cyc = 0;
    dsp[0x6c] = 0xe0;
    for (int i = 0; i < 4; i++) port_in[i] = port_out[i] = 0;
    halted = 0;
}

void apu_sync(void) {
    uint64_t target = (g_cyc * 1024000ull) / 21477272ull;
    while (spc_cyc < target) {
        extra = 0;
        int c = spc_step();
        spc_cyc += c;
        tacc01 += c;
        tacc2 += c;
        while (tacc2 >= 16) { tacc2 -= 16; timer_tick(2); }
        while (tacc01 >= 128) { tacc01 -= 128; timer_tick(0); timer_tick(1); }
        dsp_acc += c;
        while (dsp_acc >= 32) { dsp_acc -= 32; dsp_sample(); }
    }
}

uint8_t apu_read_port(int p) { apu_sync(); return port_out[p]; }
void apu_write_port(int p, uint8_t v) { apu_sync(); port_in[p] = v; }

// state hashing for determinism checks
uint32_t apu_hash(void) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < 0x10000; i++) h = (h ^ aram[i]) * 16777619u;
    return h;
}

void apu_state(StateIO *s) {
    SIO(s, aram); SIO(s, A); SIO(s, X); SIO(s, Y); SIO(s, SP); SIO(s, PC);
    SIO(s, fN); SIO(s, fV); SIO(s, fP); SIO(s, fB); SIO(s, fH); SIO(s, fI); SIO(s, fZ); SIO(s, fC);
    SIO(s, port_in); SIO(s, port_out); SIO(s, control); SIO(s, dspaddr); SIO(s, tgt); SIO(s, tstage); SIO(s, tcnt);
    SIO(s, tacc01); SIO(s, tacc2); SIO(s, halted); SIO(s, spc_cyc); SIO(s, dsp_acc);
    SIO(s, dsp); SIO(s, vc); SIO(s, env_counter); SIO(s, noise_lfsr); SIO(s, echo_hist); SIO(s, echo_hpos);
    SIO(s, echo_pos); SIO(s, endx); SIO(s, kon_pending);
}
