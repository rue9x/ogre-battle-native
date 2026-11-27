// Name entry (bank 04): a 10x5 grid of characters with END in the corner.
//
// 04:EA8F runs every frame: $0440 is the cursor column (0..9), $04A0 the row (0..4). Moving
// the cursor ends in 04:EBA5, which redraws it; A (04:EA95) types the character under the
// cursor or, on END, finishes; B (04:EAA8) deletes the last character.
// The grid is part of the screen layout: 16-pixel cells with an extra gap after column 4.
#include "cpu.h"
#include "hooks.h"
#include "../ui/ui.h"

#define POLL 0xEA8F
#define TYPE_CHAR 0xEA95
#define DELETE_CHAR 0xEAA8
#define REDRAW_CURSOR 0xEBA5
#define RAM_COL 0x0440
#define RAM_ROW 0x04A0
#define COLS 10
#define ROWS 5

static int cell_x(int c) { return 44 + 16 * c + (c >= 5 ? 8 : 0); }
static int cell_y(int r) { return 68 + 16 * r; }

static int pending_type = -1; // cell (r*COLS+c) to type once the cursor has been moved there

static void move_cursor(int cell) {
    g_wram[RAM_COL] = cell % COLS;
    g_wram[RAM_ROW] = cell / COLS;
    cpu.pc = REDRAW_CURSOR;
}

static int name_entry_poll(void) {
    int cur = g_wram[RAM_ROW] * COLS + g_wram[RAM_COL];
    if (pending_type >= 0) {
        int k = pending_type;
        pending_type = -1;
        if (k == cur) { cpu.pc = TYPE_CHAR; return 1; }
    }
    ui_begin_targets("name entry");
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) ui_add_target(cell_x(c), cell_y(r), 16, 16, r * COLS + c);

    UiClick button = UI_CLICK_NONE;
    int clicked = ui_take_click(&button);
    if (clicked != -2 && button == UI_CLICK_RIGHT) { cpu.pc = DELETE_CHAR; return 1; }
    if (clicked >= 0) {
        // END is drawn over the last two cells of the bottom row, but the game's cursor sits on the first
        if (clicked == (ROWS - 1) * COLS + COLS - 1) clicked--;
        if (clicked == cur) { cpu.pc = TYPE_CHAR; return 1; }
        pending_type = clicked;
        move_cursor(clicked);
        return 1;
    }
    int hover = ui_hover_moved();
    if (hover >= 0 && hover != cur) { move_cursor(hover); return 1; }
    return 0;
}

void name_entry_install(void) {
    hook_register(HOOK_KEY(0x04, POLL, 1, 0), name_entry_poll, "name entry grid");
}
