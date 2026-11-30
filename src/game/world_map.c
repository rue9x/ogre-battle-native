// World map: the cursor follows the mouse, and clicks are answered as map commands.
//
//  * 00:B1E0 "move map cursor": once per frame the game moves its cursor by the held d-pad
//    directions (with acceleration) at $14DE/$14E0. When the mouse moves, the cursor is placed
//    under the pointer instead. Everything that depends on the cursor (unit under the cursor,
//    edge scrolling, map coordinates) is then computed by the game as usual.
//
//    With the pointer resting at an edge of the picture the cursor is pushed toward that edge,
//    which makes the game scroll the map (edge scrolling).
//
//  * 00:AF87 "read map command": the game asks which command the player gave this frame:
//    0 none, 1 confirm (A), 2 cancel (B), 3 menu (X), 4 Start, 5 Select. A left click answers
//    "confirm at the clicked spot", a right click answers "cancel". While the player is just
//    browsing the map, B does nothing (its handler, via 00:ACEB, only runs in a debug build:
//    ROM byte 00:FFF0), so there a right click answers "menu" and opens the map menu like X.
#include "cpu.h"
#include "hooks.h"
#include "../ui/ui.h"
#include "wram.h"

#define MOVE_CURSOR 0xB1E0
#define EDGE_SCROLL 0xB590       // "cursor at an edge + direction held -> scroll the camera"
#define EDGE_SCROLL_APPLY 0xB5EC // scrolls by (X, Y) and marks the map busy (16-bit A, X, Y)
#define RAM_MAPCUR_EDGE 0x14E7   // bit0: cursor hit the left/right limit, bit1: top/bottom
#define READ_COMMAND 0xAF87

enum { CMD_NONE = 0, CMD_CONFIRM = 1, CMD_CANCEL = 2, CMD_MENU = 3 };

// 00:AF87 is reached through 00:AF03, which the map modes call; the browse loop calls it from
// 00:AC8E, so the second return address on the stack tells that mode apart.
#define BROWSE_RETURN 0xAC90 // 00:AC8E + 2, as JSR pushes it

static int browsing_map(void) {
    uint16_t s = cpu.s; // stack: [s+1..2] return into 00:AF03, [s+3..4] return into its caller
    return (g_wram[(uint16_t)(s + 3)] | g_wram[(uint16_t)(s + 4)] << 8) == BROWSE_RETURN;
}

static unsigned last_motion; // pointer motion already applied to the cursor

// A click is taken by the cursor routine (which runs every frame) and answered the next time the
// game asks for a command (it asks every few frames), once it has had a moment to register what
// is under the cursor.
static int pending_command;      // CMD_NONE if no click is waiting
static uint32_t pending_since;   // frame the click arrived
#define SETTLE_FRAMES 4

// leave a 65816 subroutine as RTS would, with an 8-bit result in A
static void return_from_subroutine(int has_result, uint8_t result) {
    if (has_result) {
        cpu.a = (cpu.a & 0xff00) | result;
        cpu.fz = result == 0;
        cpu.fn = result >> 7;
    }
    cpu.pc = pull16() + 1;
}

// cursor limits enforced by 00:B282; pushing past them scrolls the camera that way
#define CURSOR_MIN_X 8
#define CURSOR_MAX_X 0xE7
#define CURSOR_MIN_Y 8
#define CURSOR_MAX_Y 0xC7

static void place_cursor(int x, int y) {
    g_wram[RAM_MAPCUR_X] = x & 0xff;
    g_wram[RAM_MAPCUR_X + 1] = (x >> 8) & 0xff;
    g_wram[RAM_MAPCUR_Y] = y & 0xff;
    g_wram[RAM_MAPCUR_Y + 1] = (y >> 8) & 0xff;
    g_wram[RAM_MAPCUR_SPEED] = 0;
    g_wram[RAM_MAPCUR_LASTDX] = 0;
    g_wram[RAM_MAPCUR_LASTDY] = 0;
}

// Edge scrolling happens while the pointer rests in a thin strip along the border of the picture.
#define SCROLL_STRIP 6
static int scroll_dir_x(int x) { return x < SCROLL_STRIP ? -1 : x >= 256 - SCROLL_STRIP ? 1 : 0; }
static int scroll_dir_y(int y) { return y < SCROLL_STRIP ? -1 : y >= 224 - SCROLL_STRIP ? 1 : 0; }

// Pointer in the scroll strip: put the cursor just past its limit, so the game's clamp
// (00:B282) flags the edge in $14E7 and map_edge_scroll() scrolls.
static int edge_scroll(int x, int y) {
    int sx = scroll_dir_x(x), sy = scroll_dir_y(y);
    int cx = sx < 0 ? CURSOR_MIN_X - 1 : sx > 0 ? CURSOR_MAX_X + 1 : -1;
    int cy = sy < 0 ? CURSOR_MIN_Y - 1 : sy > 0 ? CURSOR_MAX_Y + 1 : -1;
    if (cx < 0 && cy < 0) return 0;
    place_cursor(cx >= 0 ? cx : x, cy >= 0 ? cy : y);
    return 1;
}

static int map_move_cursor(void) {
    ui_begin_targets("map cursor");
    if (ui_motion_age() > 1) last_motion = ui_motion_serial(); // motion while another screen was up
    int x, y, moved = 0;
    UiClick button;
    if (ui_peek_click(&x, &y, &button)) {
        ui_take_any_click(NULL);
        pending_command = button == UI_CLICK_RIGHT ? CMD_CANCEL : CMD_CONFIRM;
        pending_since = g_frame_count;
        if (button != UI_CLICK_RIGHT) { place_cursor(x, y); moved = 1; }
        last_motion = ui_motion_serial();
    } else if (ui_motion_serial() != last_motion && ui_motion_age() <= 1 && ui_mouse_pos(&x, &y)) {
        last_motion = ui_motion_serial();
        place_cursor(x, y);
        moved = 1;
    }
    if (!moved && ui_mouse_pos(&x, &y) && ui_motion_age() < 60 * 30 && edge_scroll(x, y)) moved = 1;
    if (!moved) return 0; // no mouse activity: the d-pad moves the cursor as usual
    return_from_subroutine(0, 0);
    return 1;
}

static int map_read_command(void) {
    if (pending_command == CMD_NONE || g_wram[RAM_MAP_BUSY]) return 0; // keyboard / pad as usual
    if (g_frame_count - pending_since < SETTLE_FRAMES) {
        return_from_subroutine(1, CMD_NONE);
        return 1;
    }
    int cmd = pending_command;
    pending_command = CMD_NONE;
    if (cmd == CMD_CANCEL && browsing_map()) cmd = CMD_MENU;
    return_from_subroutine(1, cmd);
    return 1;
}

// Same decision as 00:B590..00:B5EA, with "direction held" coming from the pointer resting in
// the margin of the picture instead of the d-pad.
static int map_edge_scroll(void) {
    int x, y;
    if (g_wram[RAM_MAP_BUSY] || !ui_mouse_pos(&x, &y) || ui_motion_age() >= 60 * 30) return 0;
    int edge = g_wram[RAM_MAPCUR_EDGE];
    int dx = 0, dy = 0;
    if (edge & 1) dx = 6 * scroll_dir_x(x);
    if (edge & 2) dy = 6 * scroll_dir_y(y);
    if (!dx && !dy) return 0; // not pushing against an edge with the mouse: original code
    cpu.x = dx & 0xffff;
    cpu.y = dy & 0xffff;
    cpu.fm = 0;
    cpu.pc = EDGE_SCROLL_APPLY;
    return 1;
}

void world_map_install(void) {
    hook_register(HOOK_KEY(0x00, EDGE_SCROLL, 1, 0), map_edge_scroll, "map edge scrolling");
    hook_register(HOOK_KEY(0x00, MOVE_CURSOR, 1, 0), map_move_cursor, "map cursor follows mouse");
    hook_register(HOOK_KEY(0x00, READ_COMMAND, 1, 0), map_read_command, "map command from click");
}
