// Headless test harness: run N frames with scripted input and print/record results.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "hooks.h"
#include "hdfont.h"
#include "platform.h"
#include "res/png.h"
#include "savestate.h"
#include "ui/ui.h"

extern int g_ppu_trace;
extern uint64_t g_stat_recomp, g_stat_interp;
extern FILE *g_cov_file;
void run_frame(void);
int ppu_bgmode(void);

// ------------------------------------------------------------------ input script
typedef struct { uint32_t from, to; uint16_t buttons; } ScriptEnt;
static ScriptEnt script[4096];
static int nscript;
static int ieq(const char *a, const char *b) {
    for (; *a && *b; a++, b++) {
        char x = *a >= 'a' && *a <= 'z' ? *a - 32 : *a, y = *b >= 'a' && *b <= 'z' ? *b - 32 : *b;
        if (x != y) return 0;
    }
    return *a == *b;
}
static uint16_t parse_buttons(const char *s) {
    static const char *names[] = {"R", "L", "X", "A", "RIGHT", "LEFT", "DOWN", "UP", "START", "SELECT", "Y", "B"};
    uint16_t v = 0;
    char buf[256]; snprintf(buf, sizeof buf, "%s", s);
    for (char *t = strtok(buf, ",+ \t\n"); t; t = strtok(NULL, ",+ \t\n"))
        for (int i = 0; i < 12; i++) if (ieq(t, names[i])) v |= 1 << (4 + i);
    return v;
}
void headless_load_script(const char *p) {
    FILE *f = fopen(p, "r");
    if (!f) { fprintf(stderr, "no script %s\n", p); return; }
    char line[512];
    while (fgets(line, sizeof line, f) && nscript < 4096) {
        unsigned a, b; char btn[256];
        if (line[0] == '#') continue;
        if (sscanf(line, "%u %u %255[^\n]", &a, &b, btn) == 3) {
            script[nscript].from = a; script[nscript].to = b; script[nscript].buttons = parse_buttons(btn); nscript++;
        }
    }
    fclose(f);
}
static uint16_t script_buttons(uint32_t frame) {
    uint16_t v = 0;
    for (int i = 0; i < nscript; i++) if (frame >= script[i].from && frame <= script[i].to) v |= script[i].buttons;
    return v;
}

uint32_t state_hash(void) {
    uint32_t h = 2166136261u;
    for (int i = 0; i < 0x20000; i++) h = (h ^ g_wram[i]) * 16777619u;
    for (int i = 0; i < 256 * 224; i++) h = (h ^ g_framebuf[i]) * 16777619u;
    h = (h ^ cpu.a) * 16777619u; h = (h ^ cpu.x) * 16777619u; h = (h ^ cpu.s) * 16777619u;
    return h;
}

static const uint8_t *wav_hdr(uint32_t frames) {
    static uint8_t h[44];
    uint32_t data = frames * 4;
    memcpy(h, "RIFF", 4); uint32_t v = 36 + data; memcpy(h + 4, &v, 4);
    memcpy(h + 8, "WAVEfmt ", 8); v = 16; memcpy(h + 16, &v, 4);
    uint16_t s = 1; memcpy(h + 20, &s, 2); s = 2; memcpy(h + 22, &s, 2);
    v = 32000; memcpy(h + 24, &v, 4); v = 128000; memcpy(h + 28, &v, 4);
    s = 4; memcpy(h + 32, &s, 2); s = 16; memcpy(h + 34, &s, 2);
    memcpy(h + 36, "data", 4); memcpy(h + 40, &data, 4);
    return h;
}

static void bg_dump(void) {
    void ppu_bg_scroll(int n, int *h, int *v);
    int ppu_line_state(int line, int *mode, int layer, int *hofs, int *vofs);
    for (int line = 1; line <= 224; line += 1) {
        int m, h[4], v[4];
        for (int n = 0; n < 4; n++) ppu_line_state(line, &m, n, &h[n], &v[n]);
        printf("line %3d mode %d  bg1 %4d,%4d  bg2 %4d,%4d  bg3 %4d,%4d\n", line, m, h[0], v[0], h[1], v[1], h[2], v[2]);
    }
}

static void oam_dump(void) {
    extern uint8_t *ppu_oam(void);
    int ppu_sprite_info(int i, int *px, int *py, int *pw, int *ph, uint32_t *hash);
    uint8_t *o = ppu_oam();
    for (int i = 0; i < 128; i++) {
        int hi = (o[0x200 + (i >> 2)] >> ((i & 3) * 2)) & 3;
        int x = o[i * 4] | ((hi & 1) << 8), y = o[i * 4 + 1];
        if (x >= 256) x -= 512;
        if (y >= 224 && y < 240) continue;
        if (x <= -64 || x >= 256) continue;
        int sx, sy, sw, sh; uint32_t hh;
        ppu_sprite_info(i, &sx, &sy, &sw, &sh, &hh);
        printf("spr %3d x=%4d y=%3d %2dx%-2d tile=%03X attr=%02X hash=%08X\n", i, x, y, sw, sh, o[i * 4 + 2] | ((o[i * 4 + 3] & 1) << 8), o[i * 4 + 3], hh);
    }
}

extern int g_diag;

// --call (tests): at the start of a frame the routine runs as a JSR from the game's main loop; at its RTS the registers and
// the 16 bytes at the direct page are printed to stderr and the interrupted state is restored, so the game goes on as before.
#define CALL_RETURN 0xFFF0
static uint8_t saved_cpu[sizeof cpu];
static int call_return(void) {
    fprintf(stderr, "call-ret A=%04X X=%04X Y=%04X C=%d Z=%d dp:", cpu.a, cpu.x, cpu.y, cpu.fc, cpu.fz);
    for (int k = 0; k < 16; k++) fprintf(stderr, " %02X", g_wram[(cpu.d + k) & 0x1ffff]);
    fprintf(stderr, " mem:");   // 32 bytes at A:X (a routine that returns a pointer, e.g. 05:9E85 for a dialogue string)
    for (int k = 0; k < 32; k++) fprintf(stderr, " %02X", rd8(((cpu.a & 0xff) << 16) | ((cpu.x + k) & 0xffff)));
    fprintf(stderr, "\n");
    memcpy(&cpu, saved_cpu, sizeof cpu);
    return 1;
}
static void call_start(const Options *o, int k) {
    memcpy(saved_cpu, &cpu, sizeof cpu);
    cpu.e = 0; cpu.fm = 1; cpu.fx = 0;
    cpu.pb = o->calls[k].bank; cpu.db = o->calls[k].bank; cpu.pc = o->calls[k].addr;
    cpu.a = o->calls[k].a; cpu.x = o->calls[k].x; cpu.y = o->calls[k].y;
    g_wram[cpu.s] = (CALL_RETURN - 1) >> 8; cpu.s--;
    g_wram[cpu.s] = (CALL_RETURN - 1) & 0xff; cpu.s--;
}

int headless_run(const Options *o) {
    for (int k = 0; k < o->ncalls; k++)    // the RTS returns into the bank of the routine
        for (int m = 0; m < 2; m++) for (int x = 0; x < 2; x++) hook_register(HOOK_KEY(o->calls[k].bank, CALL_RETURN, m, x), call_return, "call_return");
    if (o->wav) fwrite(wav_hdr(0), 1, 44, o->wav);
    int dismiss_t = 0;
    uint32_t wav_n = 0;
    uint32_t last_sram = sram_sum();
    for (int f = 0; f < o->frames; f++) {
        for (int c = 0; c < o->nclicks; c++)
            if (o->clicks[c].f == f) {
                ui_mouse_move(o->clicks[c].x, o->clicks[c].y);
                if (o->clicks[c].r == 3 || o->clicks[c].r == 4) ui_mouse_wheel(o->clicks[c].r == 3 ? 1 : -1);
                else if (o->clicks[c].r != 2)
                    ui_mouse_click(o->clicks[c].x, o->clicks[c].y,
                                   o->clicks[c].r == 1 ? UI_CLICK_RIGHT : o->clicks[c].r == 5 ? UI_CLICK_MIDDLE : UI_CLICK_LEFT);
            }
        g_joy[0] = script_buttons(f);
        for (int k = 0; k < o->npokes; k++)
            if (o->pokes[k].f == f || (o->pokes[k].hold && f > o->pokes[k].f && f <= o->pokes[k].last)) { g_wram[o->pokes[k].a] = o->pokes[k].v & 0xff; g_wram[o->pokes[k].a + 1] = o->pokes[k].v >> 8; }
        for (int k = 0; k < o->ncalls; k++) if (o->calls[k].f == f) call_start(o, k);
        if (o->auto_dismiss) {
            // press A while a text box (solid white border line) is on screen
            int box = 0;
            for (int y = 0; y < 224 && !box; y++) {
                int n = 0;
                for (int x = 20; x < 236; x++) n += (g_framebuf[y * 256 + x] & 0xffffff) == 0xffffff;
                box = n >= 200;
            }
            if (box && ++dismiss_t % 40 < 3) g_joy[0] |= 0x0080;
            if (!box) dismiss_t = 0;
        }
        g_ppu_trace = (f == o->trace_frame);
        run_frame();
        int16_t tmp[4096];
        int got;
        while ((got = apu_take_samples(tmp, 2048)) > 0)
            if (o->wav) { fwrite(tmp, 4, got, o->wav); wav_n += got; }
        for (int s = 0; s < o->nshots; s++)
            if (o->shots[s].f == (uint32_t)f) {
                if (o->hd_font) {   // same picture at the output scale, HD glyphs over the game's text
                    int sc = o->scale < 1 ? 1 : o->scale > 8 ? 8 : o->scale;
                    uint32_t *hd = malloc((size_t)256 * 224 * sc * sc * 4);
                    if (hd) { hdfont_render(g_framebuf, sc, hd); write_png(o->shots[s].p, hd, 256 * sc, 224 * sc); free(hd); }
                } else write_png(o->shots[s].p, g_framebuf, 256, 224);
            }
        if (f == o->oam_frame) { oam_dump(); bg_dump(); }
        for (int s = 0; s < o->nss; s++)
            if (o->sstates[s].f == (uint32_t)f) state_save(o->sstates[s].p);
        for (int s = 0; s < o->nhw; s++)
            if (o->hwdumps[s].f == (uint32_t)f) hw_dump(o->hwdumps[s].p, o->hwdumps[s].apu);
        ui_end_frame();
        if (o->do_hash) printf("%d %08X pc=%02X:%04X mode=%d\n", f, state_hash(), cpu.pb, cpu.pc, ppu_bgmode());
    }
    if (g_diag) {
        extern void diag_report(void);
        diag_report();
        if (cpu.stp) fprintf(stderr, "diag: cpu stopped (STP) at %02X:%04X\n", cpu.pb, cpu.pc);
    }
    fprintf(stderr, "blocks: recompiled %llu, interpreted %llu\n", (unsigned long long)g_stat_recomp,
            (unsigned long long)g_stat_interp);
    if (sram_sum() != last_sram) sram_save();
    if (o->dump_wram) { FILE *d = fopen(o->dump_wram, "wb"); if (d) { fwrite(g_wram, 1, sizeof g_wram, d); fclose(d); } }
    if (o->wav) { fseek(o->wav, 0, SEEK_SET); fwrite(wav_hdr(wav_n), 1, 44, o->wav); fclose(o->wav); }
    return 0;
}
