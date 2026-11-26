// Title screen (bank 05): "New Game" / "Continue".
//
// Per frame the title runs 05:B1F8 .. 05:B2C3. Direct-page byte $18 is the selection (0 New Game,
// 1 Continue), $19 says whether Continue is available, and $1E counts down the card animation
// that plays when the selection changes. Left/Right/Select toggle the selection (05:B20D) once
// the card is at rest; A/Start confirm it (05:B296, with X = selection).
//
// The two words are part of the title artwork, so their clickable areas are given here.
#include "../cpu.h"
#include "../hooks.h"
#include "../ui/ui.h"

#define TOGGLE_CHECK 0xB1FF  // block that decides whether a selection change may start
#define TOGGLE 0xB20D        // flip the selection, play the sound, start the card animation
#define CONFIRM_CHECK 0xB289 // block that checks A/Start
#define CONFIRM 0xB296       // confirm the selection in X

#define DP_SELECTION 0x18
#define DP_CONTINUE_OK 0x19
#define DP_IDLE_TIMER 0x1C   // counts frames without input (starts the demo)
#define DP_CARD_ANIM 0x1E

enum { NEW_GAME = 0, CONTINUE = 1 };
static const UiTarget WORDS[2] = {
    {60, 118, 52, 18, NEW_GAME},  // "New Game"
    {142, 118, 56, 18, CONTINUE}, // "Continue"
};

static int wanted = -1;      // selection the mouse asked for
static int confirm_pending;  // confirm once `wanted` is selected and the card is at rest

static uint8_t dp(int off) { return g_wram[(cpu.d + off) & 0xffff]; }

static void publish_targets(void) {
    ui_begin_targets("title screen");
    for (int k = 0; k < 2; k++)
        if (k == NEW_GAME || dp(DP_CONTINUE_OK)) ui_add_target(WORDS[k].x, WORDS[k].y, WORDS[k].w, WORDS[k].h, k);
}

static int title_toggle_check(void) {
    publish_targets();
    UiClick button = UI_CLICK_NONE;
    int clicked = ui_take_click(&button);
    if (clicked >= 0) { wanted = clicked; confirm_pending = 1; }
    int hover = ui_hover_moved();
    if (hover >= 0) wanted = hover;
    if (wanted >= 0 && wanted == dp(DP_SELECTION) && !confirm_pending) wanted = -1;
    if (wanted >= 0 && wanted != dp(DP_SELECTION) && dp(DP_CARD_ANIM) == 0 && dp(DP_CONTINUE_OK)) {
        cpu.pc = TOGGLE;
        return 1;
    }
    return 0;
}

static int title_confirm_check(void) {
    if (!confirm_pending || wanted != dp(DP_SELECTION) || dp(DP_CARD_ANIM) != 0) return 0;
    confirm_pending = 0;
    wanted = -1;
    g_wram[(cpu.d + DP_IDLE_TIMER) & 0xffff]++; // what the skipped instruction would have done
    cpu.x = dp(DP_SELECTION);
    cpu.fm = 0; // the confirm code runs with 16-bit A
    cpu.pc = CONFIRM;
    return 1;
}

void title_screen_install(void) {
    hook_register(HOOK_KEY(0x05, TOGGLE_CHECK, 1, 0), title_toggle_check, "title: New Game / Continue");
    hook_register(HOOK_KEY(0x05, CONFIRM_CHECK, 1, 0), title_confirm_check, "title: confirm");
}
