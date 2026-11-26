// Battery RAM (.srm) and save states (.state).
#pragma once
#include <stdint.h>

// Load <user>/ogre.srm into SRAM (unless disabled). When disabled, sram_save() does nothing.
void sram_init(int disabled);
void sram_save(void);
uint32_t sram_sum(void);   // detects changes so SRAM is only written when it differs
int state_save(const char *path);   // 1 on success
int state_load(const char *path);
// PPU registers and memories in save-state order (VRAM, CGRAM, OAM, ...), for reverse engineering.
int ppu_dump(const char *path);
