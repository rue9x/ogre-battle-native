// Text engine: native mouse handling for choices inside a text window.
//
//  (The "next page" prompt, 00:DBAF, is a simple OK prompt and lives in prompts.c.)
//
//  * Number prompt (00:DCC0 .. 00:DDA5, e.g. "How many would you like to buy?"): a two-digit
//    amount with a cursor under one digit. Hovering a digit puts the cursor on it, the wheel
//    changes the hovered digit by one (tens or ones, as up/down on the pad does; with the pointer
//    elsewhere it changes the digit under the cursor), clicking the
//    number accepts it and right-click cancels. All of it runs through the prompt's own code, so
//    the 1..max clamp and the redraw are the game's.
//
//  * Choice prompt (00:E8C7 .. 00:EA07): the options are a table of (row, column) text cells at
//    $1273; $26 is the option under the cursor. Every option becomes a clickable rectangle on
//    the text window. Hovering moves the game's cursor onto it (through the game's own
//    cursor-move routine, so the marker and sound behave exactly as with the d-pad); clicking
//    confirms it through the game's own confirm path; right-click cancels the same way B does.
//    Where the prompt lets Select through (shop lists: item description), middle-click does that.
#include "cpu.h"
#include "hooks.h"
#include "../ui/ui.h"
#include "wram.h"

// ------------------------------------------------------------------ choice prompt
// Hooked where the prompt checks the joypad each frame (00:E8D9, A 8-bit, X/Y 16-bit).
#define CHOICE_POLL 0xE8D9
#define CHOICE_CONFIRM 0xE8E4 // stores $26 into the result, plays the confirm sound, exits
#define CHOICE_CANCEL 0xE8FF  // same, with the "cancelled" bit set
#define CHOICE_MOVE 0xE985    // moves the cursor by ($22, $23) and redraws the marker
#define CHOICE_SELECT 0xE96A  // same as confirm, with the "select" bits set (info pages)
#define CHOICE_SELECT_EXITS 0x40 // RAM_CHOICE_FLAGS: Select leaves the prompt

typedef struct {
    int row, col;
    int x, y, w, h; // clickable area on screen
} ChoiceOption;

// Screen position of the first on-screen sprite showing tile (9-bit number), from the game's
// shadow OAM. Returns 0 (and leaves *x, *y unchanged) when there is none. The top-left of a
// sprite list window shows tile $100.
#define RAM_SHADOW_OAM 0x0100
static int sprite_with_tile(int tile, int *x, int *y) {
    for (int i = 0; i < 128; i++) {
        uint32_t e = RAM_SHADOW_OAM + 4 * i;
        int sy = ram8(e + 1);
        if (ram8(e + 2) == (tile & 0xff) && (ram8(e + 3) & 1) == (tile >> 8) && sy < 224) {
            *x = ram8(e);
            *y = sy;
            return 1;
        }
    }
    return 0;
}
static void sprite_window_origin(int *x, int *y) { sprite_with_tile(0x100, x, y); }

// Top-left of a grid of 32x32 sprites that shows tiles base, base+4, ... left to right (other
// sprites may show the same tile, e.g. a 16x16 cursor). Returns 0 when there is none.
static int sprite_grid_origin(int base, int *x, int *y) {
    for (int i = 0; i < 128; i++) {
        uint32_t e = RAM_SHADOW_OAM + 4 * i;
        int sx = ram8(e), sy = ram8(e + 1);
        if (ram8(e + 2) != (base & 0xff) || (ram8(e + 3) & 1) != (base >> 8) || sy >= 224) continue;
        for (int k = 0; k < 128; k++) {
            uint32_t f = RAM_SHADOW_OAM + 4 * k;
            if (ram8(f + 2) == ((base + 4) & 0xff) && (ram8(f + 3) & 1) == ((base + 4) >> 8) &&
                ram8(f) == ((sx + 32) & 0xff) && ram8(f + 1) == sy) {
                *x = sx;
                *y = sy;
                return 1;
            }
        }
    }
    return 0;
}

// Where a text cell is on screen. The game draws the choice marker at
// cell = option cell + window origin + margin (00:EA2A); how big a cell is depends on the window:
//  * kind 7, sprite text box: 6x16-pixel cells, offset by the box position ($0445, $0443);
//  * kind 6, sprite list window: 8x8 cells, shown by sprites; the window's top-left sprite
//    (tile $100 in the shadow OAM) gives its screen position;
//  * kind 2, background window: 8-pixel columns, rows of 6.5 pixels (two rows per 13-pixel line).
// Returns 0 for window kinds whose geometry is not known yet (the keyboard still works there).
static int text_cell_rect(int cell_col, int cell_row, int ncols, int *x, int *y, int *w, int *h) {
    int org_col = ram8(RAM_TEXT_ORG_COL), org_row = ram8(RAM_TEXT_ORG_ROW);
    switch (ram8(RAM_TEXT_WINDOW_KIND)) {
    case 6: {
        // The window is drawn into its own block of sprite tiles (from tile $100, 8x8 cells) and
        // shown by a grid of sprites; its top-left sprite gives the window's screen position.
        int in_col = cell_col - org_col, in_row = cell_row - org_row; // cells inside the window
        int ox = 4 * org_col, oy = 8 + 8 * org_row;   // where list windows usually sit
        sprite_window_origin(&ox, &oy);
        *x = ox + 8 * in_col - 2;
        *w = 8 * ncols + 4;
        *y = oy + 8 * in_row - 3;
        *h = 14;
        return 1;
    }
    case 7: {
        int wx = (int16_t)ram16(RAM_TEXTWIN_X), wy = (int16_t)ram16(RAM_TEXTWIN_Y);
        *w = 6 * ncols;
        *h = 16;
        // The box position variables are stale when a screen draws its own box (the name
        // confirmation on the name-entry screen): then the sprite grid is the truth.
        int gx, gy;
        int grid = sprite_grid_origin(0x000, &gx, &gy);
        if (grid && (gy - wy > 24 || wy - gy > 24)) { wx = gx; wy = gy; }
        // A box drawn on a scene with its own text origin row (org_row > 0, e.g. the "pull a card?" question
        // over the zoomed-in town on the stage map) counts its rows from that origin: use the sprite grid.
        if (!(grid && org_row) && wx >= -256 && wx < 256 && wy >= -256 && wy < 256) {
            *x = wx + 6 * cell_col - 2;
            *y = wy + 16 * cell_row - 1;
            return 1;
        }
        // On the world map the box position is not kept there: the box is a grid of 32x32
        // sprites from tile $000; its text lines start 14 pixels into the box, 16 apart.
        int sx, sy;
        if (!sprite_grid_origin(0x000, &sx, &sy)) return 0;
        *x = sx + 6 * cell_col - 2;
        *y = sy + 14 + 16 * (cell_row - org_row) - 1;
        return 1;
    }
    case 2:
        *x = 8 * cell_col - 2;
        *w = 8 * ncols;
        *y = (13 * cell_row - 7) / 2 - 3;
        *h = 13;
        return 1;
    }
    return 0;
}

static int read_choice_options(ChoiceOption *opt, int max) {
    int n = ram8(RAM_CHOICE_COUNT);
    if (n > max) n = max;
    int org_col = ram8(RAM_TEXT_ORG_COL) + ram8(RAM_TEXT_MARGIN_COL);
    int org_row = ram8(RAM_TEXT_ORG_ROW) + ram8(RAM_TEXT_MARGIN_ROW);
    int last_col = ram8(RAM_CHOICE_MAXCOL);
    for (int k = 0; k < n; k++) {
        opt[k].row = ram8(RAM_CHOICE_TABLE + 2 * k);
        opt[k].col = ram8(RAM_CHOICE_TABLE + 2 * k + 1);
    }
    for (int k = 0; k < n; k++) {
        // an option runs from its marker cell to the next option on the same row (or line end)
        int end_col = last_col + 1;
        for (int j = 0; j < n; j++)
            if (opt[j].row == opt[k].row && opt[j].col > opt[k].col && opt[j].col < end_col) end_col = opt[j].col;
        if (!text_cell_rect(opt[k].col + org_col, opt[k].row + org_row, end_col - opt[k].col,
                            &opt[k].x, &opt[k].y, &opt[k].w, &opt[k].h))
            return 0;
    }
    return n;
}

static int text_choice_poll(void) {
    ChoiceOption opt[16];
    int n = read_choice_options(opt, 16);
    ui_begin_targets("text choice");
    for (int k = 0; k < n; k++) ui_add_target(opt[k].x, opt[k].y, opt[k].w, opt[k].h, k);

    UiClick button = UI_CLICK_NONE;
    int clicked = ui_take_click(&button);
    if (button == UI_CLICK_RIGHT && clicked != -2) {
        cpu.pc = CHOICE_CANCEL;
        return 1;
    }
    if (clicked >= 0) {
        ram8_set(RAM_CHOICE_COL, opt[clicked].col);
        ram8_set(RAM_CHOICE_ROW, opt[clicked].row);
        ram8_set(RAM_CHOICE_INDEX, clicked);
        int info = button == UI_CLICK_MIDDLE && (ram8(RAM_CHOICE_FLAGS) & CHOICE_SELECT_EXITS);
        cpu.pc = info ? CHOICE_SELECT : CHOICE_CONFIRM;
        return 1;
    }
    int hover = ui_hover_moved();
    if (hover >= 0 && hover != ram8(RAM_CHOICE_INDEX)) {
        ram8_set(RAM_CHOICE_DCOL, opt[hover].col - ram8(RAM_CHOICE_COL));
        ram8_set(RAM_CHOICE_DROW, opt[hover].row - ram8(RAM_CHOICE_ROW));
        cpu.pc = CHOICE_MOVE;
        return 1;
    }
    return 0; // keyboard / pad input is handled by the original code
}

// ------------------------------------------------------------------ number prompt
// Hooked at the top of the prompt's per-frame loop (00:DD22, A 8-bit, X/Y 16-bit), where
// X = amount + 100 and Y = digit under the cursor (0 = tens, 1 = ones).
#define NUMBER_POLL 0xDD22
#define NUMBER_STEP 0xDD6D // adds RAM_NUMBER_STEP to digit Y, clamps to 1..max, redraws, loops
#define NUMBER_EXIT 0xDD95 // returns the amount (0 when RAM_NUMBER_STEP is nonzero = cancelled)
// The prompt prints the amount at text cell (6, 1) of its window (text script at 00:DDA6).
#define NUMBER_COL 6
#define NUMBER_ROW 1

static int number_prompt_poll(void) {
    if (cpu.d != 0) return 0; // the WRAM names below are direct-page variables
    int col = ram8(RAM_TEXT_ORG_COL) + ram8(RAM_TEXT_MARGIN_COL) + NUMBER_COL;
    int row = ram8(RAM_TEXT_ORG_ROW) + ram8(RAM_TEXT_MARGIN_ROW) + NUMBER_ROW;
    ui_begin_targets("number prompt");
    for (int digit = 0; digit < 2; digit++) {
        int x, y, w, h;
        if (!text_cell_rect(col + digit, row, 1, &x, &y, &w, &h)) return 0;
        ui_add_target(x, y, w, h, digit);
    }

    // what the original loop sets up before it reads the pad
    ram8_set(RAM_NUMBER_VALUE, (uint8_t)(cpu.x - 100));
    ram8_set(RAM_NUMBER_STEP, 0);

    UiClick button = UI_CLICK_NONE;
    int clicked = ui_take_click(&button);
    if (button == UI_CLICK_RIGHT && clicked != -2) {
        ram8_set(RAM_NUMBER_STEP, 1);
        cpu.pc = NUMBER_EXIT;
        return 1;
    }
    if (clicked >= 0) {
        cpu.pc = NUMBER_EXIT;
        return 1;
    }
    int hovered = ui_hovered_target();
    int wheel = ui_take_wheel(); // anywhere on screen: over a digit it steps that digit, else the cursor's
    if (wheel != 0) {
        if (hovered >= 0) cpu.y = hovered;
        if (wheel > 9) wheel = 9; // the step is a signed byte, times 10 for the tens digit
        if (wheel < -9) wheel = -9;
        ram8_set(RAM_NUMBER_STEP, (uint8_t)wheel);
        cpu.pc = NUMBER_STEP;
        return 1;
    }
    int hover = ui_hover_moved();
    if (hover >= 0 && hover != (int)cpu.y) {
        cpu.y = hover; // a zero step only moves the cursor
        cpu.pc = NUMBER_STEP;
        return 1;
    }
    return 0; // keyboard / pad input is handled by the original code
}

void text_engine_install(void) {
    hook_register(HOOK_KEY(0x00, CHOICE_POLL, 1, 0), text_choice_poll, "text choice prompt");
    hook_register(HOOK_KEY(0x00, NUMBER_POLL, 1, 0), number_prompt_poll, "number prompt");
}
