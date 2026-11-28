// Music Mode (bank 04): the hidden sound test.
//
// How to reach it: type the name MUSIC/ON in the new-game name entry (see docs/UI.md). The name check
// at 04:EDD3 compares the typed name with the strings at 04:EF53 ("MUSIC/ON") and 04:EF5C, and moves the
// new-game screen machine ($CB) on to its Music Mode state (04:E755, sub-state table 04:E762).
//
// 04:E8D9 runs every frame: $07A2 is the song line (0..23, table 01:E629, text "01 OVERTURE"). B (04:E8F3)
// plays the song, A (04:E913) stops the music, up (04:E91E) and down (04:E931) change the line and redraw it.
// The game has no exit: the console is reset.
//
// Mouse: left click on the song box plays the song, the wheel steps the line (up = previous), right click
// stops the music. Each is a jump into the game's own code above. The box is screen art, so its position is
// fixed here.
#include "cpu.h"
#include "hooks.h"
#include "../ui/ui.h"

#define POLL 0xE8D9
#define PLAY 0xE8F3
#define STOP 0xE913
#define PREVIOUS 0xE91E
#define NEXT 0xE931

#define BOX_X 18
#define BOX_Y 76
#define BOX_W 220
#define BOX_H 34

static int wheel_steps; // wheel steps not yet applied (one is applied per frame)

static int music_poll(void) {
    ui_begin_targets("music mode");
    ui_add_target(BOX_X, BOX_Y, BOX_W, BOX_H, 0);

    wheel_steps += ui_take_wheel();
    UiClick button = UI_CLICK_NONE;
    int clicked = ui_take_click(&button);
    int target = 0;
    if (clicked != -2 && button == UI_CLICK_RIGHT) target = STOP;
    else if (clicked == 0) target = PLAY;
    else if (wheel_steps) {
        target = wheel_steps > 0 ? PREVIOUS : NEXT;
        wheel_steps += wheel_steps > 0 ? -1 : 1;
    }
    if (!target) return 0; // no mouse input: the original code runs (pad)
    cpu.fm = 1;            // the game's code at these addresses runs with 8-bit A
    cpu.pc = target;
    return 1;
}

void music_mode_install(void) {
    hook_register(HOOK_KEY(0x04, POLL, 1, 0), music_poll, "music mode");
}
