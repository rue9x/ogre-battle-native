// ogre-install window. Opens when ogre-install starts with no arguments and a display exists.
// The player drops ogre.sfc onto the window; the ROM is validated, the game data written and
// verified (same code as the command line: install.c), and a Play button starts the game.
// SDL2 has no file dialog (that arrived in SDL3), so dropping is the only way to pick the file.
//
// Test hooks (environment, for headless checks; not for players):
//   OGRE_INSTALL_DROP=path   handle path as if it had been dropped, after the first frame
//   OGRE_INSTALL_SHOT=prefix write <prefix>-idle|busy|done|error.png of the window
//   OGRE_INSTALL_DEST=dir    install into dir instead of the program's directory
//   OGRE_INSTALL_PLAY=1      after a successful install, click Play
// With OGRE_INSTALL_DROP set the window closes by itself once the result is shown (or Play ran).
#include "installer/gui.h"
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif
#include "installer/install.h"
#include "res/fsutil.h"
#include "res/png.h"

#define W 640
#define H 360

// ---- 5x7 bitmap font, ASCII 32..126, one byte per row (low 5 bits, MSB = left) ----
static const uint8_t FONT[95][7] = {
    {0,0,0,0,0,0,0},                                   /* space */
    {0x04,0x04,0x04,0x04,0x04,0x00,0x04},              /* ! */
    {0x0A,0x0A,0,0,0,0,0},                             /* " */
    {0x0A,0x0A,0x1F,0x0A,0x1F,0x0A,0x0A},              /* # */
    {0x04,0x0F,0x14,0x0E,0x05,0x1E,0x04},              /* $ */
    {0x18,0x19,0x02,0x04,0x08,0x13,0x03},              /* % */
    {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D},              /* & */
    {0x0C,0x04,0x08,0,0,0,0},                          /* ' */
    {0x02,0x04,0x08,0x08,0x08,0x04,0x02},              /* ( */
    {0x08,0x04,0x02,0x02,0x02,0x04,0x08},              /* ) */
    {0x00,0x04,0x15,0x0E,0x15,0x04,0x00},              /* * */
    {0x00,0x04,0x04,0x1F,0x04,0x04,0x00},              /* + */
    {0,0,0,0,0x0C,0x04,0x08},                          /* , */
    {0,0,0,0x1F,0,0,0},                                /* - */
    {0,0,0,0,0,0x0C,0x0C},                             /* . */
    {0x01,0x01,0x02,0x04,0x08,0x10,0x10},              /* / */
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E},              /* 0 */
    {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},              /* 1 */
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F},              /* 2 */
    {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},              /* 3 */
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02},              /* 4 */
    {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},              /* 5 */
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E},              /* 6 */
    {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},              /* 7 */
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E},              /* 8 */
    {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},              /* 9 */
    {0,0x0C,0x0C,0,0x0C,0x0C,0},                       /* : */
    {0,0x0C,0x0C,0,0x0C,0x04,0x08},                    /* ; */
    {0x01,0x02,0x04,0x08,0x04,0x02,0x01},              /* < */
    {0,0,0x1F,0,0x1F,0,0},                             /* = */
    {0x10,0x08,0x04,0x02,0x04,0x08,0x10},              /* > */
    {0x0E,0x11,0x01,0x02,0x04,0,0x04},                 /* ? */
    {0x0E,0x11,0x17,0x15,0x17,0x10,0x0E},              /* @ */
    {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11},              /* A */
    {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E},              /* B */
    {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E},              /* C */
    {0x1E,0x11,0x11,0x11,0x11,0x11,0x1E},              /* D */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F},              /* E */
    {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10},              /* F */
    {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F},              /* G */
    {0x11,0x11,0x11,0x1F,0x11,0x11,0x11},              /* H */
    {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E},              /* I */
    {0x07,0x02,0x02,0x02,0x02,0x12,0x0C},              /* J */
    {0x11,0x12,0x14,0x18,0x14,0x12,0x11},              /* K */
    {0x10,0x10,0x10,0x10,0x10,0x10,0x1F},              /* L */
    {0x11,0x1B,0x15,0x15,0x11,0x11,0x11},              /* M */
    {0x11,0x11,0x19,0x15,0x13,0x11,0x11},              /* N */
    {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E},              /* O */
    {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10},              /* P */
    {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D},              /* Q */
    {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11},              /* R */
    {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E},              /* S */
    {0x1F,0x04,0x04,0x04,0x04,0x04,0x04},              /* T */
    {0x11,0x11,0x11,0x11,0x11,0x11,0x0E},              /* U */
    {0x11,0x11,0x11,0x11,0x11,0x0A,0x04},              /* V */
    {0x11,0x11,0x11,0x15,0x15,0x15,0x0A},              /* W */
    {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11},              /* X */
    {0x11,0x11,0x0A,0x04,0x04,0x04,0x04},              /* Y */
    {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F},              /* Z */
    {0x0E,0x08,0x08,0x08,0x08,0x08,0x0E},              /* [ */
    {0x10,0x10,0x08,0x04,0x02,0x01,0x01},              /* \ */
    {0x0E,0x02,0x02,0x02,0x02,0x02,0x0E},              /* ] */
    {0x04,0x0A,0x11,0,0,0,0},                          /* ^ */
    {0,0,0,0,0,0,0x1F},                                /* _ */
    {0x08,0x04,0x02,0,0,0,0},                          /* ` */
    {0x00,0x00,0x0E,0x01,0x0F,0x11,0x0F},              /* a */
    {0x10,0x10,0x16,0x19,0x11,0x11,0x1E},              /* b */
    {0x00,0x00,0x0E,0x10,0x10,0x11,0x0E},              /* c */
    {0x01,0x01,0x0D,0x13,0x11,0x11,0x0F},              /* d */
    {0x00,0x00,0x0E,0x11,0x1F,0x10,0x0E},              /* e */
    {0x06,0x09,0x08,0x1C,0x08,0x08,0x08},              /* f */
    {0x00,0x0F,0x11,0x11,0x0F,0x01,0x0E},              /* g */
    {0x10,0x10,0x16,0x19,0x11,0x11,0x11},              /* h */
    {0x04,0x00,0x0C,0x04,0x04,0x04,0x0E},              /* i */
    {0x02,0x00,0x06,0x02,0x02,0x12,0x0C},              /* j */
    {0x10,0x10,0x12,0x14,0x18,0x14,0x12},              /* k */
    {0x0C,0x04,0x04,0x04,0x04,0x04,0x0E},              /* l */
    {0x00,0x00,0x1A,0x15,0x15,0x15,0x15},              /* m */
    {0x00,0x00,0x16,0x19,0x11,0x11,0x11},              /* n */
    {0x00,0x00,0x0E,0x11,0x11,0x11,0x0E},              /* o */
    {0x00,0x00,0x1E,0x11,0x1E,0x10,0x10},              /* p */
    {0x00,0x00,0x0D,0x13,0x0F,0x01,0x01},              /* q */
    {0x00,0x00,0x16,0x19,0x10,0x10,0x10},              /* r */
    {0x00,0x00,0x0E,0x10,0x0E,0x01,0x1E},              /* s */
    {0x08,0x08,0x1C,0x08,0x08,0x09,0x06},              /* t */
    {0x00,0x00,0x11,0x11,0x11,0x13,0x0D},              /* u */
    {0x00,0x00,0x11,0x11,0x11,0x0A,0x04},              /* v */
    {0x00,0x00,0x11,0x11,0x15,0x15,0x0A},              /* w */
    {0x00,0x00,0x11,0x0A,0x04,0x0A,0x11},              /* x */
    {0x00,0x11,0x11,0x11,0x0F,0x01,0x0E},              /* y */
    {0x00,0x00,0x1F,0x02,0x04,0x08,0x1F},              /* z */
    {0x02,0x04,0x04,0x08,0x04,0x04,0x02},              /* { */
    {0x04,0x04,0x04,0x04,0x04,0x04,0x04},              /* | */
    {0x08,0x04,0x04,0x02,0x04,0x04,0x08},              /* } */
    {0,0,0x08,0x15,0x02,0,0},                          /* ~ */
};

// Descenders (g j p q y) are 9 rows tall: body on rows 2..6 like the other lowercase letters, tail below.
static const char DESC_CHARS[] = "gjpqy";
static const uint8_t DESC[5][9] = {
    {0,0,0x0F,0x11,0x11,0x11,0x0F,0x01,0x0E},          /* g */
    {0x02,0,0x06,0x02,0x02,0x02,0x02,0x12,0x0C},       /* j */
    {0,0,0x1E,0x11,0x11,0x11,0x1E,0x10,0x10},          /* p */
    {0,0,0x0F,0x11,0x11,0x11,0x0F,0x01,0x01},          /* q */
    {0,0,0x11,0x11,0x11,0x11,0x0F,0x01,0x0E},          /* y */
};

typedef enum { ST_IDLE, ST_BUSY, ST_DONE, ST_ERROR } GuiState;

typedef struct {
    SDL_Window *win;
    SDL_Surface *surf;
    GuiState state;
    char dest[1100];
    char file[300];       // base name of the dropped file
    char note[160];       // extra line, e.g. copier header
    char head[160];       // result headline
    char body[700];       // result explanation
    char label[80];       // current install step
    int step, total;
    int quit;
    const char *shot;     // OGRE_INSTALL_SHOT prefix or NULL
    int auto_exit;        // OGRE_INSTALL_DROP set
    int play_hint;        // OGRE_INSTALL_PLAY
    uint32_t c_bg, c_panel, c_text, c_dim, c_accent, c_good, c_bad, c_btn;
} Gui;

static const SDL_Rect PLAY_BTN = {170, 270, 140, 44};
static const SDL_Rect QUIT_BTN = {330, 270, 140, 44};
static const SDL_Rect DROP_BOX = {40, 90, 560, 140};

static void rect(Gui *g, int x, int y, int w, int h, uint32_t c) {
    SDL_Rect r = {x, y, w, h};
    SDL_FillRect(g->surf, &r, c);
}

static int text_w(const char *s, int scale) { return (int)strlen(s) * 6 * scale; }

static void text(Gui *g, int x, int y, int scale, uint32_t c, const char *s) {
    for (; *s; s++, x += 6 * scale) {
        unsigned ch = (unsigned char)*s;
        if (ch < 32 || ch > 126) ch = '?';
        const char *d = strchr(DESC_CHARS, (int)ch);
        const uint8_t *gl = d ? DESC[d - DESC_CHARS] : FONT[ch - 32];
        for (int row = 0; row < (d ? 9 : 7); row++)
            for (int col = 0; col < 5; col++)
                if (gl[row] & (0x10 >> col)) rect(g, x + col * scale, y + row * scale, scale, scale, c);
    }
}

// Word-wrapped text; long words are broken. Returns the y below the last line.
static int wrap(Gui *g, int x, int y, int maxw, int scale, uint32_t c, const char *s) {
    int per = maxw / (6 * scale);
    if (per < 4) per = 4;
    int lh = 10 * scale;
    char line[256];
    while (*s) {
        while (*s == ' ') s++;
        int n = 0, last_space = -1;
        while (s[n] && n < per && n < (int)sizeof line - 1) {
            if (s[n] == ' ') last_space = n;
            n++;
        }
        if (s[n] && last_space > 0 && n == per) n = last_space;
        memcpy(line, s, n);
        line[n] = 0;
        text(g, x, y, scale, c, line);
        y += lh;
        s += n;
    }
    return y;
}

static void centered(Gui *g, int y, int scale, uint32_t c, const char *s) {
    text(g, (W - text_w(s, scale)) / 2, y, scale, c, s);
}

static void button(Gui *g, SDL_Rect r, const char *label) {
    rect(g, r.x, r.y, r.w, r.h, g->c_btn);
    rect(g, r.x, r.y, r.w, 2, g->c_accent);
    text(g, r.x + (r.w - text_w(label, 2)) / 2, r.y + (r.h - 14) / 2, 2, g->c_text, label);
}

static void dashed_box(Gui *g, SDL_Rect r, uint32_t c) {
    for (int x = r.x; x < r.x + r.w; x += 12) {
        int w = x + 6 > r.x + r.w ? r.x + r.w - x : 6;
        rect(g, x, r.y, w, 2, c);
        rect(g, x, r.y + r.h - 2, w, 2, c);
    }
    for (int y = r.y; y < r.y + r.h; y += 12) {
        int h = y + 6 > r.y + r.h ? r.y + r.h - y : 6;
        rect(g, r.x, y, 2, h, c);
        rect(g, r.x + r.w - 2, y, 2, h, c);
    }
}

static void draw(Gui *g) {
    rect(g, 0, 0, W, H, g->c_bg);
    rect(g, 0, 0, W, 60, g->c_panel);
    text(g, 24, 14, 3, g->c_text, "Ogre Battle installer");
    text(g, 24, 42, 1, g->c_dim, "Ogre Battle: The March of the Black Queen (USA)");
    if (g->state == ST_IDLE || g->state == ST_ERROR) {
        dashed_box(g, DROP_BOX, g->state == ST_ERROR ? g->c_bad : g->c_accent);
        if (g->state == ST_IDLE) {
            centered(g, 112, 2, g->c_text, "Drop ogre.sfc here");
            centered(g, 146, 1, g->c_dim, "Drag your Ogre Battle (USA) ROM file onto this window.");
            centered(g, 162, 1, g->c_dim, "A 512-byte copier header is fine. The ROM file is never changed.");
            centered(g, 178, 1, g->c_dim, "Nothing leaves your computer.");
        } else {
            text(g, 56, 104, 2, g->c_bad, g->head);
            int y = wrap(g, 56, 134, 530, 1, g->c_text, g->body);
            if (g->file[0]) {
                char l[360];
                snprintf(l, sizeof l, "File: %s", g->file);
                wrap(g, 56, y + 6, 530, 1, g->c_dim, l);
            }
            centered(g, 208, 1, g->c_accent, "Drop another file to try again.");
        }
        char l[1200];
        snprintf(l, sizeof l, "Installs into: %s", g->dest);
        wrap(g, 40, 252, 560, 1, g->c_dim, l);
        text(g, 40, 330, 1, g->c_dim, "Close this window to quit. Command line: ogre-install path/to/ogre.sfc");
    } else if (g->state == ST_BUSY) {
        centered(g, 100, 2, g->c_text, "Installing...");
        if (g->file[0]) centered(g, 134, 1, g->c_dim, g->file);
        if (g->note[0]) centered(g, 150, 1, g->c_dim, g->note);
        rect(g, 60, 190, 520, 28, g->c_panel);
        int total = g->total ? g->total : 1;
        int done = (g->step > 0 ? g->step - 1 : 0) * 516 / total;
        rect(g, 62, 192, done, 24, g->c_accent);
        centered(g, 232, 1, g->c_text, g->label);
        centered(g, 330, 1, g->c_dim, "Please wait. This takes a few seconds.");
    } else {
        centered(g, 96, 3, g->c_good, "Installed");
        centered(g, 140, 1, g->c_text, "The game data was written and checked against your ROM.");
        if (g->note[0]) centered(g, 156, 1, g->c_dim, g->note);
        char l[1200];
        snprintf(l, sizeof l, "Game data: %s/data/base", g->dest);
        wrap(g, 40, 190, 560, 1, g->c_dim, l);
        text(g, 40, 220, 1, g->c_dim, "Your ROM is not needed any more.");
        button(g, PLAY_BTN, "Play");
        button(g, QUIT_BTN, "Quit");
    }
    SDL_UpdateWindowSurface(g->win);
}

static void shot(Gui *g, const char *name) {
    if (!g->shot) return;
    SDL_Surface *c = SDL_ConvertSurfaceFormat(g->surf, SDL_PIXELFORMAT_RGB888, 0);
    if (!c) return;
    uint32_t *px = malloc((size_t)W * H * 4);
    if (px) {
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++)
                px[y * W + x] = ((uint32_t *)((uint8_t *)c->pixels + y * c->pitch))[x] & 0xFFFFFF;
        char path[1100];
        snprintf(path, sizeof path, "%s-%s.png", g->shot, name);
        write_png(path, px, W, H);
        free(px);
    }
    SDL_FreeSurface(c);
}

static const char *base_name(const char *p) {
    const char *b = p;
    for (; *p; p++) if (*p == '/' || *p == '\\') b = p + 1;
    return b;
}

static void on_event(void *ud, InstallEvent ev, const char *txt, int step, int total) {
    Gui *g = ud;
    if (ev == IEV_HEADER) snprintf(g->note, sizeof g->note, "This ROM has a copier header. It was skipped.");
    else if (ev == IEV_STEP) {
        g->step = step;
        g->total = total;
        snprintf(g->label, sizeof g->label, "%s (%d of %d)", txt, step, total);
        draw(g);
        if (step == 6) shot(g, "busy");
        SDL_Event e;   // stay responsive; clicks and quit are handled after the install
        while (SDL_PollEvent(&e))
            if (e.type == SDL_QUIT) g->quit = 1;
    }
}

static void fail(Gui *g, const char *head, const char *body) {
    g->state = ST_ERROR;
    snprintf(g->head, sizeof g->head, "%s", head);
    snprintf(g->body, sizeof g->body, "%s", body);
}

static void handle_drop(Gui *g, const char *path) {
    snprintf(g->file, sizeof g->file, "%s", base_name(path));
    g->note[0] = 0;
    g->step = 0;
    g->total = 13;
    if (fs_is_dir(path)) {
        fail(g, "That is a folder.", "Drop the ROM file itself (ogre.sfc), not a folder. Nothing was installed.");
        return;
    }
    g->state = ST_BUSY;
    snprintf(g->label, sizeof g->label, "Checking the ROM");
    draw(g);
    char err[512];
    RomStatus st;
    if (install_run(path, g->dest, on_event, g, err, sizeof err, &st) == 0) {
        g->state = ST_DONE;
        return;
    }
    switch (st) {
    case ROM_OK:
        char b[600];
        snprintf(b, sizeof b, "%s.", err);
        fail(g, "The install failed.", b);
        break;
    case ROM_ERR_OPEN:
    case ROM_ERR_READ:
        fail(g, "Cannot read that file.", "The file could not be opened or read. Check that it exists and that you may read it. Nothing was installed.");
        break;
    case ROM_ERR_SIZE:
        fail(g, "Wrong file.", "This is not an Ogre Battle (USA) ROM: the file size is wrong. Nothing was installed.");
        break;
    case ROM_ERR_TITLE:
        fail(g, "Wrong game.", "This file is not Ogre Battle (USA): the game name inside it is different. Nothing was installed.");
        break;
    case ROM_ERR_CRC:
        fail(g, "Wrong version or region.", "This looks like Ogre Battle, but it is another version or region, or the ROM was changed or damaged. Only the USA ROM works (CRC32 ACFDB7B8). Nothing was installed.");
        break;
    default:
        fail(g, "The install failed.", err);
        break;
    }
}

static int in_rect(SDL_Rect r, int x, int y) { return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h; }

// Start the game from this program's directory. Returns 0 if it was started.
static int launch_game(Gui *g) {
    char exe_dir[1100], game[1200];
    if (fs_exe_dir(exe_dir, sizeof exe_dir) != 0) snprintf(exe_dir, sizeof exe_dir, ".");
#ifdef _WIN32
    snprintf(game, sizeof game, "%s/ogre.exe", exe_dir);
#else
    snprintf(game, sizeof game, "%s/ogre", exe_dir);
#endif
    if (!fs_exists(game)) {
        char b[600];
        snprintf(b, sizeof b, "Cannot find the game program next to the installer: %.400s", game);
        fail(g, "Cannot start the game.", b);
        return -1;
    }
#ifdef _WIN32
    const char *av[] = {game, "--data", g->dest, NULL};
    if (_spawnv(_P_NOWAIT, game, av) < 0) {
#else
    pid_t pid = fork();
    if (pid == 0) {
        char *av[] = {game, (char *)"--data", g->dest, NULL};
        execv(game, av);
        _exit(127);
    }
    if (pid < 0) {
#endif
        fail(g, "Cannot start the game.", "The game program could not be started. Start ogre yourself.");
        return -1;
    }
    return 0;
}

static void click(Gui *g, int x, int y) {
    if (g->state != ST_DONE) return;
    if (in_rect(PLAY_BTN, x, y)) {
        if (launch_game(g) == 0) g->quit = 1;
    } else if (in_rect(QUIT_BTN, x, y)) g->quit = 1;
}

// A file arrived (real drop event, or the test hook): install it and show the result.
static void got_file(Gui *g, const char *path) {
    if (g->state != ST_BUSY) handle_drop(g, path);
    draw(g);
    if (g->state != ST_DONE && g->state != ST_ERROR) return;
    shot(g, g->state == ST_DONE ? "done" : "error");
    if (g->auto_exit) {
        if (g->state == ST_DONE && g->play_hint) click(g, PLAY_BTN.x + 1, PLAY_BTN.y + 1);
        else g->quit = 1;
    }
}

int gui_run(void) {
    if (SDL_Init(SDL_INIT_VIDEO) != 0) return GUI_NO_DISPLAY;
    Gui g;
    memset(&g, 0, sizeof g);
    g.win = SDL_CreateWindow("Ogre Battle installer", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, W, H, 0);
    g.surf = g.win ? SDL_GetWindowSurface(g.win) : NULL;
    if (!g.surf) {
        if (g.win) SDL_DestroyWindow(g.win);
        SDL_Quit();
        return GUI_NO_DISPLAY;
    }
    g.c_bg = SDL_MapRGB(g.surf->format, 0x14, 0x17, 0x22);
    g.c_panel = SDL_MapRGB(g.surf->format, 0x22, 0x28, 0x3C);
    g.c_text = SDL_MapRGB(g.surf->format, 0xEE, 0xF0, 0xF6);
    g.c_dim = SDL_MapRGB(g.surf->format, 0x9A, 0xA3, 0xBC);
    g.c_accent = SDL_MapRGB(g.surf->format, 0x5B, 0x8D, 0xEF);
    g.c_good = SDL_MapRGB(g.surf->format, 0x5F, 0xD0, 0x8A);
    g.c_bad = SDL_MapRGB(g.surf->format, 0xF0, 0x6B, 0x6B);
    g.c_btn = SDL_MapRGB(g.surf->format, 0x2E, 0x3A, 0x5C);

    const char *td = getenv("OGRE_INSTALL_DEST");
    if (td && *td) snprintf(g.dest, sizeof g.dest, "%s", td);
    else if (fs_exe_dir(g.dest, sizeof g.dest) != 0) snprintf(g.dest, sizeof g.dest, ".");
    g.shot = getenv("OGRE_INSTALL_SHOT");
    if (g.shot && !*g.shot) g.shot = NULL;
    const char *drop = getenv("OGRE_INSTALL_DROP");
    if (drop && !*drop) drop = NULL;
    g.auto_exit = drop != NULL;
    const char *pl = getenv("OGRE_INSTALL_PLAY");
    g.play_hint = pl && *pl == '1';

    draw(&g);
    shot(&g, "idle");
    if (drop) got_file(&g, drop);   // stands in for a drop event (SDL cannot be fed one headless)
    while (!g.quit) {
        SDL_Event e;
        if (!SDL_WaitEventTimeout(&e, 100)) continue;
        if (e.type == SDL_QUIT) g.quit = 1;
        else if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE) g.quit = 1;
        else if (e.type == SDL_KEYDOWN && (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER))
            click(&g, PLAY_BTN.x + 1, PLAY_BTN.y + 1);
        else if (e.type == SDL_MOUSEBUTTONDOWN && e.button.button == SDL_BUTTON_LEFT) click(&g, e.button.x, e.button.y);
        else if (e.type == SDL_DROPFILE) {
            if (e.drop.file) {
                got_file(&g, e.drop.file);
                SDL_free(e.drop.file);
            }
        } else if (e.type == SDL_WINDOWEVENT) draw(&g);
    }
    SDL_DestroyWindow(g.win);
    SDL_Quit();
    return 0;
}
