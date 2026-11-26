// Ogre Battle native: frontend (SDL2) + headless test harness.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "cpu.h"
#include "ui/ui.h"

extern int g_use_recomp;
extern FILE *g_cov_file;
extern uint64_t g_stat_recomp, g_stat_interp;
void run_frame(void);
void cpu_reset(void);
uint32_t apu_hash(void);

static char sram_path[1024];
static int no_sram;

// ------------------------------------------------------------------ ROM / SRAM
static int load_rom(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "cannot open ROM %s\n", path); return 0; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    long skip = (n % 0x8000) == 512 ? 512 : 0; // copier header
    n -= skip;
    g_rom = malloc(n);
    fseek(f, skip, SEEK_SET);
    if (fread(g_rom, 1, n, f) != (size_t)n) { fclose(f); return 0; }
    fclose(f);
    g_rom_size = n;
    if (memcmp(g_rom + 0x7fc0, "Ogre Battle USA", 15) != 0)
        fprintf(stderr, "warning: ROM title does not match 'Ogre Battle USA'; the recompiled code expects that ROM\n");
    snprintf(sram_path, sizeof sram_path, "%s", path);
    char *dot = strrchr(sram_path, '.');
    if (dot) strcpy(dot, ".srm"); else strcat(sram_path, ".srm");
    FILE *s = no_sram ? NULL : fopen(sram_path, "rb");
    if (s) { if (fread(g_sram, 1, sizeof g_sram, s)) {} fclose(s); }
    return 1;
}
static void save_sram(void) {
    if (no_sram) return;
    FILE *s = fopen(sram_path, "wb");
    if (s) { fwrite(g_sram, 1, sizeof g_sram, s); fclose(s); }
}
static uint32_t sram_sum(void) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < sizeof g_sram; i++) h = (h ^ g_sram[i]) * 16777619u;
    return h;
}

// ------------------------------------------------------------------ PNG writer (stored deflate)
static uint32_t crc_tab[256];
static uint32_t crc32_upd(uint32_t c, const uint8_t *p, size_t n) {
    if (!crc_tab[1]) for (uint32_t i = 0; i < 256; i++) { uint32_t k = i; for (int j = 0; j < 8; j++) k = k & 1 ? 0xedb88320u ^ (k >> 1) : k >> 1; crc_tab[i] = k; }
    c ^= 0xffffffffu;
    while (n--) c = crc_tab[(c ^ *p++) & 0xff] ^ (c >> 8);
    return c ^ 0xffffffffu;
}
static void be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void png_chunk(FILE *f, const char *type, const uint8_t *d, uint32_t n) {
    uint8_t h[8]; be32(h, n); memcpy(h + 4, type, 4);
    fwrite(h, 1, 8, f);
    if (n) fwrite(d, 1, n, f);
    uint32_t c = crc32_upd(0, (const uint8_t *)type, 4);
    // continue crc over data
    c = crc32_upd(c, d, n);
    uint8_t t[4]; be32(t, c); fwrite(t, 1, 4, f);
}
static void write_png(const char *path, const uint32_t *px, int w, int h) {
    size_t raw_n = (size_t)(w * 3 + 1) * h;
    uint8_t *raw = malloc(raw_n);
    for (int y = 0; y < h; y++) {
        uint8_t *r = raw + (size_t)y * (w * 3 + 1);
        r[0] = 0;
        for (int x = 0; x < w; x++) { uint32_t c = px[y * w + x]; r[1 + x * 3] = c >> 16; r[2 + x * 3] = c >> 8; r[3 + x * 3] = c; }
    }
    size_t nblk = (raw_n + 65534) / 65535;
    size_t zn = 2 + raw_n + nblk * 5 + 4;
    uint8_t *z = malloc(zn), *q = z;
    *q++ = 0x78; *q++ = 0x01;
    uint32_t a = 1, b = 0;
    for (size_t i = 0; i < raw_n; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    for (size_t off = 0; off < raw_n; off += 65535) {
        size_t len = raw_n - off < 65535 ? raw_n - off : 65535;
        *q++ = off + len >= raw_n;
        *q++ = len & 0xff; *q++ = len >> 8; *q++ = ~len & 0xff; *q++ = (~len >> 8) & 0xff;
        memcpy(q, raw + off, len); q += len;
    }
    be32(q, (b << 16) | a); q += 4;
    FILE *f = fopen(path, "wb");
    if (!f) { free(raw); free(z); return; }
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    uint8_t ih[13]; be32(ih, w); be32(ih + 4, h); ih[8] = 8; ih[9] = 2; ih[10] = ih[11] = ih[12] = 0;
    png_chunk(f, "IHDR", ih, 13);
    png_chunk(f, "IDAT", z, (uint32_t)(q - z));
    png_chunk(f, "IEND", NULL, 0);
    fclose(f);
    free(raw); free(z);
}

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
static void load_script(const char *p) {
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

static uint32_t state_hash(void) {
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

#define STATE_MAX (1 << 20)
static int state_save(const char *path) {
    StateIO s = {malloc(STATE_MAX), 8, STATE_MAX, 1, 0};
    memcpy(s.buf, "OGRS0001", 8);
    snes_state(&s); ppu_state(&s); dma_state(&s); apu_state(&s);
    FILE *f = s.err ? NULL : fopen(path, "wb");
    if (f) { fwrite(s.buf, 1, s.pos, f); fclose(f); }
    free(s.buf);
    return f != NULL;
}
static int state_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    StateIO s = {malloc(STATE_MAX), 8, 0, 0, 0};
    s.cap = fread(s.buf, 1, STATE_MAX, f);
    fclose(f);
    if (s.cap < 8 || memcmp(s.buf, "OGRS0001", 8)) { free(s.buf); return 0; }
    snes_state(&s); ppu_state(&s); dma_state(&s); apu_state(&s);
    free(s.buf);
    return !s.err;
}

static void pad_open(SDL_GameController **pads, int index) {
    if (!SDL_IsGameController(index)) return;
    SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(index);
    for (int i = 0; i < 4; i++)
        if (pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])) == id) return;
    for (int i = 0; i < 4; i++)
        if (!pads[i]) {
            pads[i] = SDL_GameControllerOpen(index);
            if (pads[i]) fprintf(stderr, "controller: %s\n", SDL_GameControllerName(pads[i]));
            return;
        }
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

void osd_show(const char *text);
void osd_draw(uint32_t *px);

static void power_on(void) {
    mem_init();
    ppu_reset();
    apu_reset();
    timing_reset();
    cpu_reset();
}

static void usage(void) {
    fprintf(stderr,
            "usage: ogre [options] [ogre.sfc]\n"
            "  --interp            run everything through the interpreter (no recompiled code)\n"
            "  --headless N        run N frames without a window\n"
            "  --script FILE       scripted joypad input: 'from to BUTTON,BUTTON' per line\n"
            "  --shot F:FILE.png   save a screenshot at frame F (repeatable)\n"
            "  --hash              print per-frame state hash (headless)\n"
            "  --cov FILE          append interpreter-fallback block keys to FILE\n"
            "  --scale N           window scale (default 3)\n");
}

int main(int argc, char **argv) {
    const char *rom = "ogre.sfc";
    int headless = 0, frames = 0, do_hash = 0, scale = 3;
    FILE *wav = NULL;
    const char *dump_wram = NULL;
    int trace_frame = -1;
    int oam_frame = -1;
    int auto_dismiss = 0, dismiss_t = 0;
    struct { int f; unsigned a; int v; } pokes[16];
    int npokes = 0;
    struct { int f, x, y, r; } clicks[4096];
    int nclicks = 0;
    const char *load_state_path = NULL;
    struct { uint32_t f; const char *p; } sstates[16];
    int nss = 0;
    uint32_t wav_n = 0;
    struct { uint32_t f; const char *p; } shots[64];
    int nshots = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--interp")) g_use_recomp = 0;
        else if (!strcmp(argv[i], "--headless") && i + 1 < argc) { headless = 1; frames = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--script") && i + 1 < argc) load_script(argv[++i]);
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc && nshots < 64) {
            char *s = argv[++i]; char *c = strchr(s, ':');
            if (c) { *c = 0; shots[nshots].f = atoi(s); shots[nshots].p = c + 1; nshots++; }
        } else if (!strcmp(argv[i], "--hash")) do_hash = 1;
        else if (!strcmp(argv[i], "--no-sram")) no_sram = 1;
        else if (!strcmp(argv[i], "--poke16") && i + 1 < argc && npokes < 16) {
            // F:ADDR=VALUE (hex address, decimal value): debug write to WRAM at frame F
            sscanf(argv[++i], "%d:%x=%d", &pokes[npokes].f, &pokes[npokes].a, &pokes[npokes].v); npokes++;
        }
        else if (!strcmp(argv[i], "--auto-dismiss")) auto_dismiss = 1;
#ifdef OGRE_WATCH
        else if (!strcmp(argv[i], "--watch") && i + 1 < argc) { extern uint32_t g_watch_lo, g_watch_hi; sscanf(argv[++i], "%x-%x", &g_watch_lo, &g_watch_hi); }
#endif
        else if (!strcmp(argv[i], "--joy-trace")) { extern int g_joy_trace; g_joy_trace = 1; }
        else if (!strcmp(argv[i], "--click") && i + 1 < argc && nclicks < 4096) {
            // F:x,y[,r]
            int f, x, y; char r = 0;
            if (sscanf(argv[++i], "%d:%d,%d,%c", &f, &x, &y, &r) >= 3) {
                clicks[nclicks].f = f; clicks[nclicks].x = x; clicks[nclicks].y = y; clicks[nclicks].r = r == 'r' ? 1 : r == 'h' ? 2 : 0; nclicks++;
            }
        }
        else if (!strcmp(argv[i], "--oam-dump") && i + 1 < argc) oam_frame = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--load-state") && i + 1 < argc) load_state_path = argv[++i];
        else if (!strcmp(argv[i], "--save-state") && i + 1 < argc && nss < 16) {
            char *a = argv[++i]; char *c = strchr(a, ':');
            if (c) { *c = 0; sstates[nss].f = atoi(a); sstates[nss].p = c + 1; nss++; }
        }
        else if (!strcmp(argv[i], "--ppu-trace") && i + 1 < argc) trace_frame = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--dump-wram") && i + 1 < argc) dump_wram = argv[++i];
        else if (!strcmp(argv[i], "--log-interp")) { extern int g_interp_log; g_interp_log = 1; }
        else if (!strcmp(argv[i], "--cov") && i + 1 < argc) g_cov_file = fopen(argv[++i], "a");
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) { wav = fopen(argv[++i], "wb"); if (wav) fwrite(wav_hdr(0), 1, 44, wav); }
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) { usage(); return 0; }
        else rom = argv[i];
    }
    int ok = load_rom(rom);
    if (!ok && !strchr(rom, '/') && !strchr(rom, '\\')) {
        // try next to the executable (double-click launch)
        char *base = SDL_GetBasePath();
        if (base) {
            char p[2048];
            snprintf(p, sizeof p, "%s%s", base, rom);
            SDL_free(base);
            ok = load_rom(p);
        }
    }
    if (!ok) {
        usage();
        if (!headless)
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Ogre Battle",
                                     "Could not find the ROM 'ogre.sfc'.\nPlace your Ogre Battle (USA) ROM next to the executable "
                                     "or pass its path on the command line.", NULL);
        return 1;
    }
    recomp_init();
    power_on();
    if (load_state_path && !state_load(load_state_path)) { fprintf(stderr, "failed to load state %s\n", load_state_path); return 1; }
    uint32_t last_sram = sram_sum();
    char state_path[1100];
    snprintf(state_path, sizeof state_path, "%s", sram_path);
    { char *d = strrchr(state_path, '.'); if (d) strcpy(d, ".state"); }

    if (headless) {
        for (int f = 0; f < frames; f++) {
            for (int c = 0; c < nclicks; c++)
                if (clicks[c].f == f) {
                    ui_mouse_move(clicks[c].x, clicks[c].y);
                    if (clicks[c].r != 2) ui_mouse_click(clicks[c].x, clicks[c].y, clicks[c].r ? UI_CLICK_RIGHT : UI_CLICK_LEFT);
                }
            g_joy[0] = script_buttons(f);
            for (int k = 0; k < npokes; k++)
                if (pokes[k].f == f) { g_wram[pokes[k].a] = pokes[k].v & 0xff; g_wram[pokes[k].a + 1] = pokes[k].v >> 8; }
            if (auto_dismiss) {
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
            { extern int g_ppu_trace; g_ppu_trace = (f == trace_frame); }
            run_frame();
            int16_t tmp[4096];
            int got;
            while ((got = apu_take_samples(tmp, 2048)) > 0)
                if (wav) { fwrite(tmp, 4, got, wav); wav_n += got; }
            for (int s = 0; s < nshots; s++)
                if (shots[s].f == (uint32_t)f) write_png(shots[s].p, g_framebuf, 256, 224);
            if (f == oam_frame) { oam_dump(); bg_dump(); }
            for (int s = 0; s < nss; s++)
                if (sstates[s].f == (uint32_t)f) state_save(sstates[s].p);
            ui_end_frame();
            if (do_hash) { int ppu_bgmode(void); printf("%d %08X pc=%02X:%04X mode=%d\n", f, state_hash(), cpu.pb, cpu.pc, ppu_bgmode()); }
        }
        fprintf(stderr, "blocks: recompiled %llu, interpreted %llu\n", (unsigned long long)g_stat_recomp,
                (unsigned long long)g_stat_interp);
        if (sram_sum() != last_sram) save_sram();
        if (g_cov_file) fclose(g_cov_file);
        if (dump_wram) { FILE *d = fopen(dump_wram, "wb"); if (d) { fwrite(g_wram, 1, sizeof g_wram, d); fclose(d); } }
        if (wav) { fseek(wav, 0, SEEK_SET); fwrite(wav_hdr(wav_n), 1, 44, wav); fclose(wav); }
        return 0;
    }

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_Window *win = SDL_CreateWindow("Ogre Battle: The March of the Black Queen", SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, 256 * scale, 224 * scale,
                                       SDL_WINDOW_RESIZABLE);
    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    SDL_RenderSetLogicalSize(ren, 256, 224);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, 256, 224);
    SDL_AudioSpec want = {0}, have;
    want.freq = 32000; want.format = AUDIO_S16SYS; want.channels = 2; want.samples = 512;
    SDL_AudioDeviceID adev = SDL_OpenAudioDevice(NULL, 0, &want, &have, 0);
    if (adev) SDL_PauseAudioDevice(adev, 0);
    // Map buttons by physical position (SNES B = bottom face button, A = right, ...),
    // so Nintendo-style pads don't get A/B swapped.
    SDL_SetHint("SDL_GAMECONTROLLER_USE_BUTTON_LABELS", "0");
    {
        // optional community mappings for unusual pads
        char p[2048];
        char *base = SDL_GetBasePath();
        snprintf(p, sizeof p, "%sgamecontrollerdb.txt", base ? base : "");
        if (base) SDL_free(base);
        if (SDL_GameControllerAddMappingsFromFile(p) < 0) SDL_GameControllerAddMappingsFromFile("gamecontrollerdb.txt");
    }
    SDL_GameController *pads[4] = {0};
    for (int i = 0; i < SDL_NumJoysticks(); i++) pad_open(pads, i);
    int prev_hot = 0;

    uint64_t freq = SDL_GetPerformanceFrequency();
    double frame_t = (double)freq / 60.0988;
    double next = (double)SDL_GetPerformanceCounter();
    int running = 1, fast = 0, fullscreen = 0;
    uint32_t frame = 0;
    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) running = 0;
            else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) running = 0;
            else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F11) {
                fullscreen ^= 1;
                SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
            } else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_F12) {
                char p[64]; snprintf(p, sizeof p, "ogre_shot_%06u.png", frame);
                write_png(p, g_framebuf, 256, 224);
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat &&
                       (ev.key.keysym.sym == SDLK_F5 ||
                        (ev.key.keysym.sym == SDLK_s && (ev.key.keysym.mod & KMOD_CTRL)))) {
                osd_show(state_save(state_path) ? "STATE SAVED" : "STATE SAVE FAILED");
                fprintf(stderr, "save state -> %s\n", state_path);
            } else if (ev.type == SDL_KEYDOWN && !ev.key.repeat &&
                       (ev.key.keysym.sym == SDLK_F7 ||
                        (ev.key.keysym.sym == SDLK_l && (ev.key.keysym.mod & KMOD_CTRL)))) {
                osd_show(state_load(state_path) ? "STATE LOADED" : "NO STATE TO LOAD");
            } else if (ev.type == SDL_MOUSEMOTION) {
                // logical-size rendering gives us SNES screen coordinates directly
                ui_mouse_move(ev.motion.x, ev.motion.y);
            } else if (ev.type == SDL_MOUSEBUTTONDOWN &&
                       (ev.button.button == SDL_BUTTON_LEFT || ev.button.button == SDL_BUTTON_RIGHT)) {
                ui_mouse_move(ev.button.x, ev.button.y);
                ui_mouse_click(ev.button.x, ev.button.y,
                               ev.button.button == SDL_BUTTON_RIGHT ? UI_CLICK_RIGHT : UI_CLICK_LEFT);
            } else if (ev.type == SDL_CONTROLLERDEVICEADDED) {
                pad_open(pads, ev.cdevice.which);
            } else if (ev.type == SDL_CONTROLLERDEVICEREMOVED) {
                for (int i = 0; i < 4; i++)
                    if (pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pads[i])) == ev.cdevice.which) {
                        SDL_GameControllerClose(pads[i]);
                        pads[i] = NULL;
                    }
            }
        }
        const uint8_t *k = SDL_GetKeyboardState(NULL);
        fast = k[SDL_SCANCODE_TAB];
        uint16_t j = 0;
        if (k[SDL_SCANCODE_Z]) j |= 0x8000;      // B
        if (k[SDL_SCANCODE_A]) j |= 0x4000;      // Y
        if (k[SDL_SCANCODE_RSHIFT] || k[SDL_SCANCODE_BACKSPACE]) j |= 0x2000; // Select
        if (k[SDL_SCANCODE_RETURN]) j |= 0x1000; // Start
        if (k[SDL_SCANCODE_UP]) j |= 0x0800;
        if (k[SDL_SCANCODE_DOWN]) j |= 0x0400;
        if (k[SDL_SCANCODE_LEFT]) j |= 0x0200;
        if (k[SDL_SCANCODE_RIGHT]) j |= 0x0100;
        if (k[SDL_SCANCODE_X]) j |= 0x0080;      // A
        if (k[SDL_SCANCODE_S]) j |= 0x0040;      // X
        if (k[SDL_SCANCODE_Q]) j |= 0x0020;      // L
        if (k[SDL_SCANCODE_W]) j |= 0x0010;      // R
        int hot = 0;
        for (int pi = 0; pi < 4; pi++) {
            SDL_GameController *pad = pads[pi];
            if (!pad) continue;
            struct { SDL_GameControllerButton b; uint16_t m; } map[] = {
                {SDL_CONTROLLER_BUTTON_A, 0x8000}, {SDL_CONTROLLER_BUTTON_X, 0x4000},
                {SDL_CONTROLLER_BUTTON_BACK, 0x2000}, {SDL_CONTROLLER_BUTTON_START, 0x1000},
                {SDL_CONTROLLER_BUTTON_DPAD_UP, 0x0800}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0x0400},
                {SDL_CONTROLLER_BUTTON_DPAD_LEFT, 0x0200}, {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0x0100},
                {SDL_CONTROLLER_BUTTON_B, 0x0080}, {SDL_CONTROLLER_BUTTON_Y, 0x0040},
                {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 0x0020}, {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, 0x0010}};
            int guide = SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_GUIDE);
            if (guide) {
                // hotkeys: Guide+LB load state, Guide+RB save state, Guide+Start fullscreen
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) hot |= 1;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) hot |= 2;
                if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_START)) hot |= 4;
                continue; // don't pass the combo through to the game
            }
            for (size_t i = 0; i < sizeof map / sizeof map[0]; i++)
                if (SDL_GameControllerGetButton(pad, map[i].b)) j |= map[i].m;
            if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) j |= 0x0020;
            if (SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) j |= 0x0010;
            if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSTICK)) fast = 1;
            int ax = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
            int ay = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
            if (ax < -16000) j |= 0x0200;
            if (ax > 16000) j |= 0x0100;
            if (ay < -16000) j |= 0x0800;
            if (ay > 16000) j |= 0x0400;
        }
        int pressed = hot & ~prev_hot;
        prev_hot = hot;
        if (pressed & 1) osd_show(state_load(state_path) ? "STATE LOADED" : "NO STATE TO LOAD");
        if (pressed & 2) osd_show(state_save(state_path) ? "STATE SAVED" : "STATE SAVE FAILED");
        if (pressed & 4) {
            fullscreen ^= 1;
            SDL_SetWindowFullscreen(win, fullscreen ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
        }
        if ((j & 0x0c00) == 0x0c00) j &= ~0x0c00;
        if ((j & 0x0300) == 0x0300) j &= ~0x0300;
        g_joy[0] = j;
        run_frame();
        ui_end_frame();
        frame++;
        int16_t abuf[4096];
        int n = apu_take_samples(abuf, 2048);
        if (adev && !fast) {
            if (SDL_GetQueuedAudioSize(adev) < 32000 * 4 / 8) SDL_QueueAudio(adev, abuf, n * 4);
        }
        void *pix; int pitch;
        SDL_LockTexture(tex, NULL, &pix, &pitch);
        static uint32_t shown[256 * 224];
        memcpy(shown, g_framebuf, sizeof shown);
        ui_draw_overlay(shown);
        osd_draw(shown);
        for (int y = 0; y < 224; y++) memcpy((uint8_t *)pix + y * pitch, shown + y * 256, 256 * 4);
        SDL_UnlockTexture(tex);
        SDL_RenderClear(ren);
        SDL_RenderCopy(ren, tex, NULL, NULL);
        SDL_RenderPresent(ren);
        if ((frame % 120) == 0) {
            uint32_t s = sram_sum();
            if (s != last_sram) { save_sram(); last_sram = s; }
        }
        if (!fast) {
            next += frame_t;
            double now = (double)SDL_GetPerformanceCounter();
            if (next > now) SDL_Delay((uint32_t)((next - now) * 1000.0 / freq));
            else if (now - next > frame_t * 4) next = now;
        } else next = (double)SDL_GetPerformanceCounter();
    }
    save_sram();
    if (g_cov_file) fclose(g_cov_file);
    SDL_Quit();
    return 0;
}
