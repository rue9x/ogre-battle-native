// SRAM persistence and save states.
#include "savestate.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "paths.h"
#include "snes.h"

static char sram_path[1200];
static int sram_disabled;

void sram_init(int disabled) {
    sram_disabled = disabled;
    if (disabled) return;
    snprintf(sram_path, sizeof sram_path, "%s/ogre.srm", paths_user());
    FILE *s = fopen(sram_path, "rb");
    if (s) { if (fread(g_sram, 1, sizeof g_sram, s)) {} fclose(s); }
}
void sram_save(void) {
    if (sram_disabled) return;
    paths_user_file(sram_path, sizeof sram_path, "ogre.srm");
    FILE *s = fopen(sram_path, "wb");
    if (s) { fwrite(g_sram, 1, sizeof g_sram, s); fclose(s); }
}
uint32_t sram_sum(void) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < sizeof g_sram; i++) h = (h ^ g_sram[i]) * 16777619u;
    return h;
}

#define STATE_MAX (1 << 20)
int hw_dump(const char *path, int apu) {
    StateIO s = {malloc(STATE_MAX), 0, STATE_MAX, 1, 0};
    if (apu) apu_state(&s);
    else ppu_state(&s);
    FILE *f = s.err ? NULL : fopen(path, "wb");
    if (f) { fwrite(s.buf, 1, s.pos, f); fclose(f); }
    free(s.buf);
    return f != NULL;
}

int state_save(const char *path) {
    StateIO s = {malloc(STATE_MAX), 8, STATE_MAX, 1, 0};
    memcpy(s.buf, "OGRS0001", 8);
    snes_state(&s); ppu_state(&s); dma_state(&s); apu_state(&s);
    FILE *f = s.err ? NULL : fopen(path, "wb");
    if (f) { fwrite(s.buf, 1, s.pos, f); fclose(f); }
    free(s.buf);
    return f != NULL;
}
int state_load(const char *path) {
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
