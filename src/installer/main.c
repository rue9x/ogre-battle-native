// ogre-install: validate the user's Ogre Battle (USA) ROM and write the resource pack the game
// runs from. This is the only program that reads the ROM. With no arguments and a display it opens
// a window (gui.c); otherwise it is a command-line program.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/fsutil.h"
#include "res/rom.h"
#include "installer/install.h"
#include "installer/gui.h"

static void usage(void) {
    fprintf(stderr,
            "usage: ogre-install [path/to/ogre.sfc] [--dest DIR]\n"
            "  Reads the ROM (default: ogre.sfc in the current directory, then next to this program)\n"
            "  and installs the game data into DIR/data/base (default DIR: this program's directory).\n"
            "  Also creates DIR/user (saves) and DIR/mods.\n"
            "  With no arguments (and a display) a window opens: drop the ROM onto it.\n"
            "  --no-gui            never open the window; use the console\n");
}

// Console progress lines (the command-line output; the window ignores these and draws its own).
static void cli_event(void *ud, InstallEvent ev, const char *text, int step, int total) {
    (void)ud; (void)step; (void)total;
    if (ev == IEV_READING) printf("Reading %s\n", text);
    else if (ev == IEV_ROM_OK) printf("ROM is Ogre Battle (USA), CRC32 %08X: ok\n", ROM_CRC32);
    else if (ev == IEV_WRITING) printf("Writing game data to %s\n", text);
    else if (ev == IEV_DONE) printf("Verified. Install complete. Run the game from %s\n", text);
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
    int no_gui = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--dest") && i + 1 < argc) dest_arg = argv[++i];
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) { usage(); return 0; }
        else if (!strcmp(argv[i], "--no-gui")) no_gui = 1;
        else if (argv[i][0] != '-' && !rom_arg) rom_arg = argv[i];
        else { fprintf(stderr, "unknown argument: %s\n", argv[i]); usage(); return 1; }
    }
    // No arguments: open the window if there is a display. Without one, fall through to the console.
    if (argc == 1 && gui_run() != GUI_NO_DISPLAY) return 0;
    int interactive = argc == 1 || (no_gui && argc == 2);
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

    char err2[512];
    if (install_run(rom_path, dest, cli_event, NULL, err2, sizeof err2, NULL) != 0) {
        fprintf(stderr, "error: %s\n", err2);
        finish(1, interactive);
    }
    finish(0, interactive);
    return 0;
}
