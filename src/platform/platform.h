// Shared declarations for the SDL2 frontend and headless harness.
#pragma once
#include <stdint.h>
#include <stdio.h>

// Command-line options (see usage() in main.c). Headless-only fields are used by headless.c.
typedef struct {
    int headless, frames, do_hash, scale, no_sram, no_mods, auto_dismiss;
    int hd_font;   // draw game text with the HD font (--hd-font, <user>/ogre.ini); -1 = not set on the command line
    int trace_frame, oam_frame;
    FILE *wav;
    const char *dump_wram, *load_state;
    struct { int f; unsigned a; int v; int hold, last; } pokes[64];   // hold: written every frame from f to last (inclusive)
    int npokes;
    struct { int f; unsigned bank, addr, a, x, y; } calls[8];   // --call: run a routine at the start of frame f
    int ncalls;
    struct { int f, x, y, r; } clicks[4096];   // r: 0 left click, 1 right click, 2 move only
    int nclicks;
    struct { uint32_t f; const char *p; } shots[64], sstates[16];
    struct { uint32_t f; const char *p; int apu; } hwdumps[16];
    int nshots, nss, nhw;
} Options;

int frontend_run(const Options *o);   // window + audio + input loop
int headless_run(const Options *o);   // N frames with no window, for tests
void headless_load_script(const char *path);   // add a joypad script (--script)
uint32_t state_hash(void);                      // FNV hash of WRAM + framebuffer + CPU regs

// osd.c
void osd_show(const char *text);
void osd_clear(void);
void osd_draw(uint32_t *px);

