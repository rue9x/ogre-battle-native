// World-map scroll ("The Zeteginea Age"): pick the next stage.
//
// The parchment map is run by bank 04. Its per-frame handler starts at 04:ABEF with 8-bit A and
// 16-bit X/Y. It reads the pad bytes: X ($A9 bit 6) opens the menu, A ($A9 bit 7) starts the
// stage under the cursor, and the d-pad moves the hand cursor. The cursor is object 0
// ($0441 = x, $04A1 = y, screen pixels, clamped by 04:AD27 to x 50..204, y 32..184). Each frame
// 04:B504 compares it with the 31 location objects (3..33): when it rests within 6 pixels, it
// stores the location's label frame in $0412 (0 = not on a location). 04:AC0A reads $0412 and
// starts that stage (stage = $0412 - 11).
//
// Mouse: pointer motion places the hand cursor under the pointer (the hot spot is 2 pixels left
// of and 4 above the object position, as for the game's own hit test). A left click does the
// same, lets the game run one frame (so 04:B504 refreshes $0412), and then enters the game's
// own "A pressed" code at 04:AC05; a click that is not on a location does nothing. A right click
// opens the scroll menu at 04:ABF5, like X. When the pointer is left or right of the cursor
// range, the game's own scroll request ($A7 bit 5 / 4, set by 04:ACBF / 04:ACD6 when the cursor
// hits the edge) is raised, which scrolls the map.
#include "cpu.h"
#include "hooks.h"
#include "../ui/ui.h"
#include "wram.h"

#define SCROLL_FRAME 0xABEF
#define CONFIRM_ENTRY 0xAC05 // "A pressed": checks $07B5, reads $0412, starts the stage
#define MENU_ENTRY 0xABF5    // "X pressed": opens the scroll menu

#define RAM_SCROLL_CUR_X 0x0441
#define RAM_SCROLL_CUR_Y 0x04A1
#define RAM_SCROLL_LABEL 0x0412   // label frame of the location under the cursor, 0 = none
#define RAM_SCROLL_REQUEST 0x00A7 // scroll request bits: 0x20 left, 0x10 right
#define HOTSPOT_DX 2
#define HOTSPOT_DY 4
#define LIMIT_MIN_X 0x32
#define LIMIT_MAX_X 0xCC
#define LIMIT_MIN_Y 0x20
#define LIMIT_MAX_Y 0xB8
#define CLICK_WAIT_FRAMES 10

enum { CLICK_NONE, CLICK_CONFIRM, CLICK_MENU };
static int pending;
static uint32_t pending_since;
static unsigned last_motion;

static int clamp(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void place_hand(int x, int y) {
    g_wram[RAM_SCROLL_CUR_X] = clamp(x + HOTSPOT_DX, LIMIT_MIN_X, LIMIT_MAX_X);
    g_wram[RAM_SCROLL_CUR_Y] = clamp(y + HOTSPOT_DY, LIMIT_MIN_Y, LIMIT_MAX_Y);
}

// pointer left or right of the cursor range: ask the game to scroll that way
static void request_scroll(int x) {
    if (x + HOTSPOT_DX < LIMIT_MIN_X) g_wram[RAM_SCROLL_REQUEST] |= 0x20;
    else if (x + HOTSPOT_DX > LIMIT_MAX_X) g_wram[RAM_SCROLL_REQUEST] |= 0x10;
}

static int scroll_frame(void) {
    int x, y;
    UiClick button;
    if (ui_motion_age() > 1) last_motion = ui_motion_serial(); // motion while another screen was up
    if (ui_peek_click(&x, &y, &button)) {
        ui_take_any_click(NULL);
        place_hand(x, y);
        pending = button == UI_CLICK_RIGHT ? CLICK_MENU : CLICK_CONFIRM;
        pending_since = g_frame_count;
        last_motion = ui_motion_serial();
        return 0; // let the game run a frame: it refreshes $0412 for the new cursor position
    }
    if (pending == CLICK_MENU) {
        pending = CLICK_NONE;
        cpu.fm = 1;
        cpu.pc = MENU_ENTRY;
        return 1;
    }
    if (pending == CLICK_CONFIRM) {
        if (g_frame_count - pending_since < 2) return 0; // $0412 not refreshed yet
        pending = CLICK_NONE;
        if (g_wram[RAM_SCROLL_LABEL] == 0) return 0; // not on a location: nothing happens
        cpu.fm = 1;
        cpu.pc = CONFIRM_ENTRY;
        return 1;
    }
    if (!ui_mouse_pos(&x, &y)) return 0; // no mouse: pad as usual
    if (ui_motion_serial() != last_motion && ui_motion_age() <= 1) {
        last_motion = ui_motion_serial();
        place_hand(x, y);
        request_scroll(x);
    } else if (ui_motion_age() < 60 * 30) {
        request_scroll(x); // resting at the border keeps scrolling
    }
    return 0;
}

void scroll_map_install(void) {
    hook_register(HOOK_KEY(0x04, SCROLL_FRAME, 1, 0), scroll_frame, "world-map scroll: stage pick");
}
