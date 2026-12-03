// SRAM persistence and save states.
#include "savestate.h"
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "paths.h"
#include "res/modsave.h"
#include "snes.h"

static char sram_path[1200];
static int sram_disabled;
static int mods_locked;          // the sidecar has a version this build does not know: leave the file alone
static int mods_file;            // the sidecar exists (so an emptied one is still written)

void sram_init(int disabled) {
    sram_disabled = disabled;
    if (disabled) return;
    snprintf(sram_path, sizeof sram_path, "%s/ogre.srm", paths_user());
    FILE *s = fopen(sram_path, "rb");
    if (s) { if (fread(g_sram, 1, sizeof g_sram, s)) {} fclose(s); }
    // the sidecar of the mods (OGRE-129): <user>/ogre.srm.mods, read when it exists
    modsave_reset();
    char path[1210];
    snprintf(path, sizeof path, "%s.mods", sram_path);
    s = fopen(path, "rb");
    if (!s) return;
    static char text[16384];
    size_t n = fread(text, 1, sizeof text - 1, s);
    fclose(s);
    text[n] = 0;
    mods_file = 1;
    if (!modsave_parse(text)) { mods_locked = 1; fprintf(stderr, "warning: %s is not a sidecar this build reads; it is left alone\n", path); }
}
void sram_save(void) {
    if (sram_disabled) return;
    paths_user_file(sram_path, sizeof sram_path, "ogre.srm");
    FILE *s = fopen(sram_path, "wb");
    if (s) { fwrite(g_sram, 1, sizeof g_sram, s); fclose(s); }
    // the sidecar: only when some mod keeps state (or the file was there), and never over a file of an unknown version
    if (mods_locked) return;
    static char text[16384];
    size_t n = modsave_format(text, sizeof text);
    bool any = false;
    for (int i = 0; i < MODSAVE_SLOTS; i++) any = any || modsave_slot_used(i);
    if (!n || (!any && !mods_file)) return;
    char path[1210];
    snprintf(path, sizeof path, "%s.mods", sram_path);
    FILE *m = fopen(path, "wb");
    if (m) { fwrite(text, 1, n, m); fclose(m); mods_file = 1; }
}
uint32_t sram_sum(void) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < sizeof g_sram; i++) h = (h ^ g_sram[i]) * 16777619u;
    return (h ^ modsave_hash()) * 16777619u;   // the sidecar counts: a save with no change in the slot bytes still writes it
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
