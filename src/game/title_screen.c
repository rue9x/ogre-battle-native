// Title screen (bank 05): "New Game" / "Continue".
//
// Per frame the title runs 05:B1F8 .. 05:B2C3. Direct-page byte $18 is the selection (0 New Game,
// 1 Continue), $19 says whether Continue is available, and $1E counts down the card animation
// that plays when the selection changes. Left/Right/Select toggle the selection (05:B20D) once
// the card is at rest; A/Start confirm it (05:B296, with X = selection).
//
// The two words are part of the title artwork, so their clickable areas are given here.
//
// Before the title the game shows the copyright text (bank 07) and the intro / logo scenes (bank 05).
// They end on any newly pressed button ($A9 != 0): the copyright wait loop jumps to its "skipped" exit at
// 07:8172, the scenes wait in 05:B177 once per frame and jump to 05:AD4F (the title setup). A left or
// right click takes those same exits.
#include "cpu.h"
#include "hooks.h"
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

#define COPYRIGHT_POLL 0x8166 // bank 07: LDX $A9 / BNE skip (copyright text, 240 frames)
#define COPYRIGHT_SKIP 0x8172 // bank 07: the exit the button takes (carry set)
#define INTRO_POLL 0xB17F     // bank 05: LDY $A9 / BEQ, only run while the scene may be skipped ($1F02 != $FFFF)
#define INTRO_SKIP 0xAD4F     // bank 05: the exit the button takes (restores the stack, sets up the title)

#define SPLASH_HOLD 0x96EB    // bank 10: "Presented by" hold loop, DEY / BNE once per frame, Y = 300 at the start

#define STORY_POLL 0xE0E9     // bank 07: story scroll (idle on the title): SEP #$20, LDA $A7 / AND #$F0 / BNE exit
#define STORY_EXIT 0xE169     // bank 07: the story routine's "skipped" exit (SEC, RTL), taken when A X L R B Y Select Start is held

// The screens before the title (copyright, logo, castle, story scenes) all end on a pressed button. A held button
// ends them all one after another; a click is a single frame, so it is remembered until the title menu is back.
static int skipping;

static int wanted = -1;      // selection the mouse asked for
static int confirm_pending;  // confirm once `wanted` is selected and the card is at rest

static uint8_t dp(int off) { return g_wram[(cpu.d + off) & 0xffff]; }

static void publish_targets(void) {
    ui_begin_targets("title screen");
    for (int k = 0; k < 2; k++)
        if (k == NEW_GAME || dp(DP_CONTINUE_OK)) ui_add_target(WORDS[k].x, WORDS[k].y, WORDS[k].w, WORDS[k].h, k);
}

static int title_toggle_check(void) {
    skipping = 0;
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

static int splash_poll(void) {
    UiClick button;
    ui_begin_targets("splash text");
    if (!ui_take_any_click(&button)) return 0;
    cpu.y = 1; // the 300 frame hold counts Y down to 0; the next DEY ends it (fade-out follows)
    return 0;
}

static int story_poll(void) {
    UiClick button;
    ui_begin_targets("story scroll");
    if (ui_take_any_click(&button)) skipping = 1;
    if (!skipping) return 0;
    cpu.fm = 1; // the skipped SEP #$20
    cpu.pc = STORY_EXIT;
    return 1;
}

static int copyright_poll(void) {
    UiClick button;
    ui_begin_targets("copyright text");
    if (ui_take_any_click(&button)) skipping = 1;
    if (!skipping) return 0;
    cpu.x = 1; // what LDX $A9 leaves for a pressed button
    cpu.pc = COPYRIGHT_SKIP;
    return 1;
}

static int intro_poll(void) {
    UiClick button;
    ui_begin_targets("intro scene");
    if (ui_take_any_click(&button)) skipping = 1;
    if (!skipping) return 0;
    cpu.pc = INTRO_SKIP;
    return 1;
}

void title_screen_install(void) {
    hook_register(HOOK_KEY(0x10, SPLASH_HOLD, 1, 0), splash_poll, "intro: publisher text, click ends the hold");
    hook_register(HOOK_KEY(0x07, STORY_POLL, 1, 0), story_poll, "attract: story scroll, click skips");
    hook_register(HOOK_KEY(0x07, STORY_POLL, 0, 0), story_poll, "attract: story scroll, click skips");
    hook_register(HOOK_KEY(0x07, COPYRIGHT_POLL, 1, 0), copyright_poll, "intro: copyright text, click skips");
    hook_register(HOOK_KEY(0x05, INTRO_POLL, 1, 0), intro_poll, "intro: logo scenes, click skips");
    hook_register(HOOK_KEY(0x05, TOGGLE_CHECK, 1, 0), title_toggle_check, "title: New Game / Continue");
    hook_register(HOOK_KEY(0x05, CONFIRM_CHECK, 1, 0), title_confirm_check, "title: confirm");
}
