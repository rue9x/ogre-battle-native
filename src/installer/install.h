// ogre-install core: validate the ROM, write the resource pack, verify a byte-identical rebuild.
// Shared by the command line (main.c) and the window (gui.c). No SDL here.
#pragma once
#include <stddef.h>
#include "res/rom.h"

typedef enum {
    IEV_READING,    // text = ROM path
    IEV_HEADER,     // ROM file has a 512-byte copier header (removed in memory; the file is not touched)
    IEV_ROM_OK,     // ROM passed validation
    IEV_WRITING,    // text = <dest>/data/base
    IEV_STEP,       // text = what is being done now; step of total (step counts from 1)
    IEV_DONE,       // text = dest
} InstallEvent;

typedef void (*InstallEventFn)(void *ud, InstallEvent ev, const char *text, int step, int total);

// Returns 0 on success. On failure returns -1 and fills err; *rom_status (if not NULL) is the ROM
// validation result (ROM_OK when the failure came later). A rejected ROM changes nothing on disk.
int install_run(const char *rom_path, const char *dest, InstallEventFn fn, void *ud,
                char *err, size_t errlen, RomStatus *rom_status);

// 1 when dest already holds a current pack: <dest>/data/base builds the Ogre Battle (USA) image exactly
// (same check as the game's start plus the installer's verification). The ROM is not needed for this.
int install_is_current(const char *dest);
