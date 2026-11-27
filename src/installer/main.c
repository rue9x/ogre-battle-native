// ogre-install: validate the user's Ogre Battle (USA) ROM and write the resource pack the game
// runs from. This is the only program that reads the ROM. It does not use SDL.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/fsutil.h"
#include "res/dialogue.h"
#include "res/audio.h"
#include "res/music.h"
#include "res/sfx.h"
#include "res/events.h"
#include "res/gfx.h"
#include "res/stagemap.h"
#include "res/endrules.h"
#include "res/credits.h"
#include "res/image.h"
#include "res/pack.h"
#include "res/rom.h"

static void usage(void) {
    fprintf(stderr,
            "usage: ogre-install [path/to/ogre.sfc] [--dest DIR]\n"
            "  Reads the ROM (default: ogre.sfc in the current directory, then next to this program)\n"
            "  and installs the game data into DIR/data/base (default DIR: this program's directory).\n"
            "  Also creates DIR/user (saves) and DIR/mods.\n");
}

static void finish(int code, int interactive) {
#ifdef _WIN32
    // launched by double-click: keep the console window open so the message can be read
    if (interactive) { fprintf(stderr, "\nPress Enter to close..."); getchar(); }
#else
    (void)interactive;
#endif
    exit(code);
}

int main(int argc, char **argv) {
    const char *rom_arg = NULL, *dest_arg = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--dest") && i + 1 < argc) dest_arg = argv[++i];
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) { usage(); return 0; }
        else if (argv[i][0] != '-' && !rom_arg) rom_arg = argv[i];
        else { fprintf(stderr, "unknown argument: %s\n", argv[i]); usage(); return 1; }
    }
    int interactive = argc == 1;
    char exe_dir[1100] = ".", rom_path[1200], dest[1100], err[512];
    int have_exe = fs_exe_dir(exe_dir, sizeof exe_dir) == 0;

    // Locate the ROM: explicit argument, else ./ogre.sfc, else next to the executable.
    if (rom_arg) snprintf(rom_path, sizeof rom_path, "%s", rom_arg);
    else if (fs_exists("ogre.sfc")) snprintf(rom_path, sizeof rom_path, "ogre.sfc");
    else {
        snprintf(rom_path, sizeof rom_path, "%s/ogre.sfc", exe_dir);
        if (!have_exe || !fs_exists(rom_path)) {
            fprintf(stderr, "error: ogre.sfc not found (looked in the current directory and next to ogre-install).\n"
                            "Pass the path to your Ogre Battle (USA) ROM, or drag the ROM onto ogre-install.\n");
            finish(1, interactive);
        }
    }
    if (dest_arg) snprintf(dest, sizeof dest, "%s", dest_arg);
    else if (have_exe) snprintf(dest, sizeof dest, "%s", exe_dir);
    else { fprintf(stderr, "error: cannot find this program's directory; use --dest DIR\n"); finish(1, interactive); }

    printf("Reading %s\n", rom_path);
    uint8_t *rom;
    size_t rom_size;
    if (rom_load(rom_path, &rom, &rom_size, err, sizeof err) != ROM_OK) {
        fprintf(stderr, "error: %s\n", err);
        finish(1, interactive);
    }
    printf("ROM is Ogre Battle (USA), CRC32 %08X: ok\n", ROM_CRC32);

    // Write the pack to base.tmp and swap it in, so a failed install never leaves a half pack.
    char data[1200], tmp[1300], base[1300], sub[1200];
    snprintf(data, sizeof data, "%s/data", dest);
    snprintf(tmp, sizeof tmp, "%s/base.tmp", data);
    snprintf(base, sizeof base, "%s/base", data);
    fs_rmtree(tmp);
    if (fs_mkdir_p(data) != 0) { fprintf(stderr, "error: cannot create %s\n", data); finish(1, interactive); }
    printf("Writing game data to %s\n", base);
    if (pack_write(tmp, rom, rom_size, err, sizeof err) != 0) {
        fprintf(stderr, "error: %s\n", err);
        fs_rmtree(tmp);
        finish(1, interactive);
    }
    if (dialogue_write_pack(tmp, rom, rom_size, err, sizeof err) != 0 ||
        gfx_write_pack(tmp, rom, rom_size, err, sizeof err) != 0 ||
        stagemap_write_pack(tmp, rom, rom_size, err, sizeof err) != 0 ||
        terrain_write_pack(tmp, rom, rom_size, err, sizeof err) != 0 ||
        audio_write_pack(tmp, rom, rom_size, err, sizeof err) != 0 ||
        music_write_pack(tmp, rom, rom_size, err, sizeof err) != 0 ||
        sfx_write_pack(tmp, rom, rom_size, err, sizeof err) != 0 ||
        events_write_pack(tmp, rom, rom_size, err, sizeof err) != 0 ||
        endrules_write_pack(tmp, err, sizeof err) != 0 ||
        credits_write_pack(tmp, rom, rom_size, err, sizeof err) != 0) {
        fprintf(stderr, "error: %s\n", err);
        fs_rmtree(tmp);
        finish(1, interactive);
    }
    if (fs_replace_dir(tmp, base) != 0) {
        fprintf(stderr, "error: cannot replace %s\n", base);
        fs_rmtree(tmp);
        finish(1, interactive);
    }
    snprintf(sub, sizeof sub, "%s/user", dest);
    int bad = fs_mkdir_p(sub) != 0;
    snprintf(sub, sizeof sub, "%s/mods", dest);
    bad |= fs_mkdir_p(sub) != 0;
    if (bad) { fprintf(stderr, "error: cannot create user/ and mods/ in %s\n", dest); finish(1, interactive); }

    // Verify: the image rebuilt from the installed pack must equal the ROM exactly.
    uint8_t *img;
    size_t img_size;
    if (image_build(base, &img, &img_size, err, sizeof err) != 0) {
        fprintf(stderr, "error: verification failed: %s\n", err);
        finish(1, interactive);
    }
    if (img_size != rom_size || memcmp(img, rom, rom_size) != 0) {
        fprintf(stderr, "error: verification failed: installed data differs from the ROM\n");
        finish(1, interactive);
    }
    free(img);
    free(rom);
    printf("Verified. Install complete. Run the game from %s\n", dest);
    finish(0, interactive);
    return 0;
}
