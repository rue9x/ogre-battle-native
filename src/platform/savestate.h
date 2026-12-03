// Battery RAM (.srm) and save states (.state).
#pragma once
#include <stdint.h>

// Load <user>/ogre.srm into SRAM and its sidecar <user>/ogre.srm.mods into g_modsave (src/res/modsave.h; unless disabled). When disabled,
// sram_save() does nothing. sram_save() writes the sidecar only when a mod keeps state in it (or the file was there).
void sram_init(int disabled);
void sram_save(void);
uint32_t sram_sum(void);   // detects changes so SRAM is only written when it differs
int state_save(const char *path);   // 1 on success
int state_load(const char *path);
// For reverse engineering: the PPU (VRAM, CGRAM, OAM, registers) or, with apu != 0, the APU (ARAM, SPC700
// registers, ports, timers, then the 128 DSP registers) in save-state order.
int hw_dump(const char *path, int apu);
