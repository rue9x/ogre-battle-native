// Widget menus (bank 02): the icon bars and windows the map screens use for unit commands,
// deployment and so on.
//
// The game keeps the menu's widgets in a table (position + kind per slot, see wram.h) and runs
// one input routine per frame (02:ED39) that moves the focus with the d-pad and acts on the
// focused widget with A. Here every widget becomes a clickable object:
//   * hovering a widget focuses it through the game's own focus-change routine (02:F172:
//     moves the hand, updates the caption, plays the sound);
//   * clicking a widget focuses it and then runs the game's confirm routine (02:ED8A);
//   * right click runs the game's back/cancel routine (02:ED7E).
// An enemy unit's window mirrors each member's place: the widget is on the HP gauge and the picture
// is right of it (a boss shows the picture only). The target there covers both.
#include "cpu.h"
#include "hooks.h"
#include "../ui/ui.h"
#include "wram.h"

#define MENU_POLL 0xED39       // per-frame input routine (A 8-bit, X/Y 16-bit)
#define MENU_SET_FOCUS 0xF172  // "focus moved to widget X": redraw the hand and caption
#define MENU_CONFIRM 0xED8A    // act on the focused widget
#define MENU_CANCEL 0xED7E     // leave the menu
#define WIDGET_SIZE 16
#define UNIT_WINDOW_RETURN 0xC9E0 // 02:C9DE + 2: the unit window's loop, as JSR pushes it

static int confirm_after_focus = -1; // widget to confirm once a click's focus change is drawn

static void focus_widget(int i) {
    cpu.x = i;
    g_wram[RAM_WIDGET_FOCUS] = i & 0xff;
    g_wram[RAM_WIDGET_FOCUS + 1] = i >> 8;
    cpu.pc = MENU_SET_FOCUS;
}

// $0473 stays set after the window closes, so the caller of the menu loop is checked too.
static int enemy_unit_window(void) {
    uint16_t s = cpu.s;
    int caller = g_wram[(uint16_t)(s + 1)] | g_wram[(uint16_t)(s + 2)] << 8;
    return caller == UNIT_WINDOW_RETURN && ram8(RAM_UNIT_WINDOW_ENEMY);
}

static int widget_menu_poll(void) {
    int first = ram16(RAM_WIDGET_FIRST), end = ram16(RAM_WIDGET_END);
    int focus = ram16(RAM_WIDGET_FOCUS);
    if (end > WIDGET_SLOTS) end = WIDGET_SLOTS;

    if (confirm_after_focus >= 0) {
        int i = confirm_after_focus;
        confirm_after_focus = -1;
        if (i == focus) { cpu.pc = MENU_CONFIRM; return 1; }
    }

    ui_begin_targets("widget menu");
    int width = enemy_unit_window() ? 2 * WIDGET_SIZE : WIDGET_SIZE;
    for (int i = first; i < end; i++) {
        if (ram8(RAM_WIDGET_Y + i) == 0xff) continue; // empty slot (the game's own test, 02:EF2C)
        int x = ram8(RAM_WIDGET_X + i), y = ram8(RAM_WIDGET_Y + i);
        // Widgets are icon-sized, but some grids (the formation grid) space them closer than
        // that: shrink the target to the gap to the next widget so targets never overlap.
        int w = width, h = WIDGET_SIZE;
        for (int k = first; k < end; k++) {
            if (k == i || ram8(RAM_WIDGET_Y + k) == 0xff) continue;
            int dx = ram8(RAM_WIDGET_X + k) - x, dy = ram8(RAM_WIDGET_Y + k) - y;
            if (dx == 0 && dy > 0 && dy < h) h = dy;
            if (dy == 0 && dx > 0 && dx < w) w = dx;
        }
        ui_add_target(x, y + 2, w, h, i);
    }

    UiClick button = UI_CLICK_NONE;
    int clicked = ui_take_click(&button);
    if (clicked != -2 && button == UI_CLICK_RIGHT) { cpu.pc = MENU_CANCEL; return 1; }
    if (clicked >= 0) {
        if (clicked == focus) { cpu.pc = MENU_CONFIRM; return 1; }
        confirm_after_focus = clicked;
        focus_widget(clicked);
        return 1;
    }
    int hover = ui_hover_moved();
    if (hover >= 0 && hover != focus) {
        focus_widget(hover);
        return 1;
    }
    return 0; // keyboard / pad as usual
}

void widget_menu_install(void) {
    hook_register(HOOK_KEY(0x02, MENU_POLL, 1, 0), widget_menu_poll, "widget menu (icon bars)");
}
