// Icon rows: small menus that show a row of icons with one highlighted, e.g. the three-icon
// menu on the Zeteginea stage map (EDIT UNITS / OPTIONS / SAVE), its SAVE submenu and the
// save-slot column.
//
// They all follow one pattern: a per-frame routine reads the pad, a WRAM byte holds the
// highlighted icon, left/right change it and jump to a redraw routine, A jumps to a confirm
// routine and B to a back routine. Each table entry names those places; every icon becomes a
// clickable object (hover highlights through the redraw routine, click confirms, right click
// goes back). Icon positions come from the screen artwork.
#include "../cpu.h"
#include "../hooks.h"
#include "../ui/ui.h"

typedef struct {
    const char *what;
    uint8_t bank;
    uint16_t poll;      // per-frame routine entry (16-bit A; the original switches to 8-bit)
    uint16_t confirm, back, redraw;
    uint16_t sel_ram;   // WRAM byte: highlighted icon
    uint8_t count;
    uint8_t x0, y0, pitch; // option k is at (x0 + k*pitch, y0), or (x0, y0 + k*pitch) if vertical
    uint8_t vertical, w, h;
} IconRow;

static const IconRow ROWS[] = {
    {"stage map: edit units / options / save", 0x04, 0xAD5A, 0xAD77, 0xAD60, 0xAE03, 0x07A2, 3, 104, 95, 16, 0, 16, 17},
    {"stage map: save submenu", 0x04, 0xB169, 0xB185, 0xB16F, 0xB1B8, 0x07A2, 2, 112, 95, 16, 0, 16, 17},
    {"stage map: save slot", 0x04, 0xB30B, 0xB33D, 0xB311, 0xB3DF, 0x00CC, 3, 104, 97, 16, 1, 48, 15},
};
#define N_ROWS (int)(sizeof ROWS / sizeof ROWS[0])

static int pending_confirm[N_ROWS];

static void go(uint16_t where) {
    cpu.fm = 1;
    cpu.pc = where;
}

static int icon_row_poll(int r) {
    const IconRow *row = &ROWS[r];
    int cur = g_wram[row->sel_ram];
    if (pending_confirm[r] > 0) {
        int k = pending_confirm[r] - 1;
        pending_confirm[r] = 0;
        if (k == cur) { go(row->confirm); return 1; }
    }
    ui_begin_targets(row->what);
    for (int k = 0; k < row->count; k++) {
        int x = row->x0 + (row->vertical ? 0 : row->pitch * k), y = row->y0 + (row->vertical ? row->pitch * k : 0);
        ui_add_target(x, y, row->w, row->h, k);
    }

    UiClick button = UI_CLICK_NONE;
    int clicked = ui_take_click(&button);
    if (clicked != -2 && button == UI_CLICK_RIGHT) { go(row->back); return 1; }
    if (clicked >= 0) {
        if (clicked == cur) { go(row->confirm); return 1; }
        pending_confirm[r] = clicked + 1;
        g_wram[row->sel_ram] = clicked;
        go(row->redraw);
        return 1;
    }
    int hover = ui_hover_moved();
    if (hover >= 0 && hover != cur) {
        g_wram[row->sel_ram] = hover;
        go(row->redraw);
        return 1;
    }
    return 0; // keyboard / pad as usual
}

#define ROW_HOOK(n) static int row_hook_##n(void) { return icon_row_poll(n); }
ROW_HOOK(0)
ROW_HOOK(1)
ROW_HOOK(2)
static int (*const ROW_HOOKS[N_ROWS])(void) = {row_hook_0, row_hook_1, row_hook_2};

void icon_rows_install(void) {
    for (int r = 0; r < N_ROWS; r++)
        hook_register(HOOK_KEY(ROWS[r].bank, ROWS[r].poll, 0, 0), ROW_HOOKS[r], ROWS[r].what);
}
