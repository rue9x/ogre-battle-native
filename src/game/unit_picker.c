// Unit picker (bank 02): after a command such as VIEW STATUS on the Edit Units screen, the game
// asks which unit to act on. The units' panels are entries in the widget table (see wram.h)
// with kind $F0, and the loop at 02:AEE1 moves the focus with the d-pad (02:AFD3 and friends),
// confirms with A (02:AF79) and backs out with B (02:AF67).
//
// Here each panel becomes a clickable area:
//   * hovering a panel focuses it the way a d-pad move does (store the focus, re-enter the loop);
//   * clicking a panel focuses and confirms it;
//   * right click backs out.
#include "cpu.h"
#include "hooks.h"
#include "../ui/ui.h"
#include "wram.h"

#define PICK_LOOP 0xAEE1     // loop top: redraws the cursor for the focused widget
#define PICK_INPUT 0xAF09    // block that reads the pad (A 8-bit, X/Y 16-bit)
#define PICK_CONFIRM 0xAF79  // A pressed: act on the focused widget
#define PICK_CANCEL 0xAF67   // B pressed: back out
#define KIND_PANEL 0xF0      // panel widgets are kinds $F0 and up (the ADD CHARACTER picker numbers the
                             // panels of the 2nd and 3rd columns $FF and $F1)

// Height of a stock page panel: 14 pixels of frame and 16 per row of two characters (a full page
// of 11 rows reaches the bottom of the screen). Pages are numbered by the panel's item, $F0 + n.
static int stock_page_height(int page) {
    int n = 0;
    while (n < 0x100 && ram8(RAM_STOCK + n) != 0xff) n++;
    int count = n - page * STOCK_PAGE_SIZE;
    if (count > STOCK_PAGE_SIZE) count = STOCK_PAGE_SIZE;
    if (count < 1) count = 1;
    return 14 + 16 * ((count + 1) / 2);
}

// The widget position is the cursor spot near a panel's top-left corner; the panel itself is
// 78 pixels wide and 62 high around it (a stock page: as high as its rows). Other widgets are icon-sized.
static void widget_rect(int i, int *x, int *y, int *w, int *h) {
    int wx = ram8(RAM_WIDGET_X + i), wy = ram8(RAM_WIDGET_Y + i);
    if (ram8(RAM_WIDGET_KIND + i) >= KIND_PANEL) {
        int item = ram8(RAM_PANEL_ITEM + ram8(RAM_PANEL_BASE) + i);
        *x = wx - 13; *y = wy - 4; *w = 78;
        *h = item >= 0xf0 && item < 0xfd ? stock_page_height(item - 0xf0) : 62;
    } else {
        *x = wx; *y = wy + 2; *w = 16; *h = 16;
    }
}

static int confirm_after_focus = -1;

static int unit_picker_poll(void) {
    int first = ram16(RAM_WIDGET_FIRST), end = ram16(RAM_WIDGET_END);
    int focus = ram16(RAM_WIDGET_FOCUS);
    if (end > WIDGET_SLOTS) end = WIDGET_SLOTS;

    if (confirm_after_focus >= 0) {
        int i = confirm_after_focus;
        confirm_after_focus = -1;
        if (i == focus) { cpu.pc = PICK_CONFIRM; return 1; }
    }

    ui_begin_targets("unit picker");
    for (int i = first; i < end; i++) {
        if (ram8(RAM_WIDGET_Y + i) == 0xff || ram8(RAM_WIDGET_X + i) == 0xff) continue;
        int x, y, w, h;
        widget_rect(i, &x, &y, &w, &h);
        ui_add_target(x, y, w, h, i);
    }

    UiClick button = UI_CLICK_NONE;
    int clicked = ui_take_click(&button);
    if (clicked != -2 && button == UI_CLICK_RIGHT) { cpu.pc = PICK_CANCEL; return 1; }
    if (clicked >= 0) {
        if (clicked == focus) { cpu.pc = PICK_CONFIRM; return 1; }
        confirm_after_focus = clicked;   // show the move first, confirm on the next pass
    }
    int target = clicked >= 0 ? clicked : ui_hover_moved();
    if (target >= 0 && target != focus) {
        g_wram[RAM_WIDGET_FOCUS] = target & 0xff;
        g_wram[RAM_WIDGET_FOCUS + 1] = target >> 8;
        cpu.pc = PICK_LOOP;
        return 1;
    }
    return 0; // keyboard / pad as usual
}

void unit_picker_install(void) {
    hook_register(HOOK_KEY(0x02, PICK_INPUT, 1, 0), unit_picker_poll, "unit picker (edit units)");
}
