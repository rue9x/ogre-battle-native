// Battle command bar (bank 03).
//
// During a battle, A opens a bar of up to five command icons (use a tarot card, change the
// attack plan, retreat, animation on/off, and BEFRIEND against neutral monsters). The game's
// per-frame routine at 03:CB02 works out which slots are available, moves the selection ($07A2) left/right, and confirms with A (03:CB90) or closes the
// bar with B (03:CB74). Here every available icon becomes a clickable object; hovering selects
// it through the game's own "selection changed" code (03:CB4E: moves the hand, plays the sound),
// clicking selects and confirms it, right click closes the bar.
//
// Opening: during the fight the wait state at 03:86F4 turns a new A press ($A9 bit 7) into the
// request "open the bar" -- $0420 = 2 and sound $66 in $D6, when $0420 is 0 -- then counts the
// wait timer ($07A2) down at 03:8706. The bar's own state (03:CA03) builds the icons once it sees
// $0420. A second fight state, 03:8828, makes the same test and goes on at 03:883A (stage 2
// fights run it). A right click with no bar open writes that same request and continues there.
#include "cpu.h"
#include "hooks.h"
#include "../ui/ui.h"
#include "wram.h"

#define CMD_POLL 0xCB02      // per-frame routine (A 8-bit, X/Y 16-bit)
#define CMD_SELECTED 0xCB4E  // "the selection is now X": updates hand position, sound
#define CMD_CONFIRM 0xCB90  // expects X = selected slot (it advances the battle mode by X+1)
#define CMD_CLOSE 0xCB74
#define FIGHT_WAIT 0x86F4        // fight wait state: reads the A press
#define FIGHT_WAIT_TICK 0x8706   // where it goes on after the A test
#define FIGHT_STEP 0x8828        // second fight state with the same A test
#define FIGHT_STEP_TICK 0x883A   // where that one goes on
#define CMD_REQUEST 0x0420       // 0 = no bar; the A press sets 2 (the bar's state sees it)
#define CMD_OPEN_SOUND_DP 0xD6   // the A press also stores the sound id $66 here
#define CMD_OLD_SEL_DP 0x10  // CMD_SELECTED compares against this to decide on the sound

// Same computation as 03:CB09..03:CB1D. Slots 2 and 3 are always available; slots 0, 1 and 4
// depend on bits of $7E:F932 (shifted out one at a time into the slot flags).
static void available_slots(int ok[BATTLE_CMD_SLOTS]) {
    uint8_t bits = g_wram[RAM_BATTLE_CMD_AVAIL];
    ok[0] = (bits >> 4) & 1;
    ok[1] = (bits >> 3) & 1;
    ok[2] = 1;
    ok[3] = 1;
    ok[4] = bits & 1;
}

static int pending_confirm = -1;

static void select_slot(int k) {
    g_wram[cpu.d + CMD_OLD_SEL_DP] = g_wram[RAM_BATTLE_CMD_SEL];
    cpu.x = k;
    cpu.pc = CMD_SELECTED;
}

static void confirm(int k) {
    cpu.x = k;
    cpu.pc = CMD_CONFIRM;
}

static int battle_menu_poll(void) {
    int ok[BATTLE_CMD_SLOTS];
    available_slots(ok);
    int sel = g_wram[RAM_BATTLE_CMD_SEL], x0 = g_wram[RAM_BATTLE_CMD_X0];

    if (pending_confirm >= 0) {
        int k = pending_confirm;
        pending_confirm = -1;
        if (k == sel) { confirm(sel); return 1; }
    }

    ui_begin_targets("battle commands");
    for (int k = 0; k < BATTLE_CMD_SLOTS; k++)
        if (ok[k]) ui_add_target(x0 + 16 * k, BATTLE_CMD_Y, 16, 16, k);

    UiClick button = UI_CLICK_NONE;
    int clicked = ui_take_click(&button);
    if (clicked != -2 && button == UI_CLICK_RIGHT) { cpu.pc = CMD_CLOSE; return 1; }
    if (clicked >= 0) {
        if (clicked == sel) { confirm(sel); return 1; }
        pending_confirm = clicked;
        select_slot(clicked);
        return 1;
    }
    int hover = ui_hover_moved();
    if (hover >= 0 && hover != sel) { select_slot(hover); return 1; }
    return 0; // keyboard / pad as usual
}

// A right click while the bar is closed is the same request as the A press at 03:86F4.
static int battle_open_request(uint16_t next) {
    UiClick button = UI_CLICK_NONE;
    if (ui_peek_click(0, 0, &button) && button == UI_CLICK_RIGHT && g_wram[CMD_REQUEST] == 0) {
        ui_take_any_click(&button);
        g_wram[CMD_REQUEST] = 2;
        g_wram[cpu.d + CMD_OPEN_SOUND_DP] = 0x66;
        cpu.pc = next;
        return 1;
    }
    return 0;
}

static int battle_open_in_wait(void) { return battle_open_request(FIGHT_WAIT_TICK); }
static int battle_open_in_step(void) { return battle_open_request(FIGHT_STEP_TICK); }

void battle_menu_install(void) {
    hook_register(HOOK_KEY(0x03, FIGHT_WAIT, 1, 0), battle_open_in_wait, "battle command bar open");
    hook_register(HOOK_KEY(0x03, FIGHT_STEP, 1, 0), battle_open_in_step, "battle command bar open (step)");
    hook_register(HOOK_KEY(0x03, CMD_POLL, 1, 0), battle_menu_poll, "battle command bar");
}
