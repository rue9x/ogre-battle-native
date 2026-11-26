// Battle command bar (bank 03).
//
// During a battle, A opens a bar of up to five command icons (use a tarot card, change the
// attack plan, retreat, ...). The game's per-frame routine at 03:CB02 works out which slots are
// available, moves the selection ($07A2) left/right, and confirms with A (03:CB90) or closes the
// bar with B (03:CB74). Here every available icon becomes a clickable object; hovering selects
// it through the game's own "selection changed" code (03:CB4E: moves the hand, plays the sound),
// clicking selects and confirms it, right click closes the bar.
#include "../cpu.h"
#include "../hooks.h"
#include "../ui/ui.h"
#include "wram.h"

#define CMD_POLL 0xCB02      // per-frame routine (A 8-bit, X/Y 16-bit)
#define CMD_SELECTED 0xCB4E  // "the selection is now X": updates hand position, sound
#define CMD_CONFIRM 0xCB90  // expects X = selected slot (it advances the battle mode by X+1)
#define CMD_CLOSE 0xCB74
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

void battle_menu_install(void) {
    hook_register(HOOK_KEY(0x03, CMD_POLL, 1, 0), battle_menu_poll, "battle command bar");
}
