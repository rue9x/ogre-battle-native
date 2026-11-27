// Tarot card pick ("And finally, please choose a Tarot Card from the deck", new game).
//
// Sixteen face-down cards are fanned out; a hand points at one. Bank 04 runs this step as
// sub-state $CC = 9 (jump table at 04:E9DB), routine 04:F4A6, once per frame:
//  * $07A2 is the pointed-at card (0..15). Right / left ($AC bits 0 / 1) change it by one, and
//    the tail of the routine (04:F530) places the hand at x = $60 + 8 * card.
//  * A ($A9 bit 7) takes the card at 04:F4BD, which starts the draw animation.
//
// The cards overlap in the picture (about 8 pixels of each card show, the last one in full), so
// the pointer's column over the fan gives the card. Hovering sets $07A2 and lets the routine run
// on, so the game moves the hand itself. A left click sets $07A2 and enters the game's own
// "A pressed" code at 04:F4BD. Clicks outside the fan do nothing.
#include "cpu.h"
#include "hooks.h"
#include "../ui/ui.h"
#include "wram.h"

#define DECK_STEP 0xF4A6
#define TAKE_CARD 0xF4BD

#define RAM_DECK_CARD 0x07A2
#define DECK_CARDS 16
// the fan in the picture (the artwork is fixed): left edge of card 0, pixels per card, top and bottom
#define FAN_X 40
#define FAN_STEP 8
#define FAN_Y0 18
#define FAN_Y1 92

static unsigned last_motion;

static int card_at(int x, int y) {
    if (y < FAN_Y0 || y >= FAN_Y1 || x < FAN_X) return -1;
    int c = (x - FAN_X) / FAN_STEP;
    return c >= DECK_CARDS ? DECK_CARDS - 1 : c;
}

static int deck_step(void) {
    int x, y;
    UiClick button;
    if (ui_motion_age() > 1) last_motion = ui_motion_serial();
    if (ui_peek_click(&x, &y, &button)) {
        int card = card_at(x, y);
        ui_take_any_click(NULL);
        if (button != UI_CLICK_LEFT || card < 0) return 0;
        g_wram[RAM_DECK_CARD] = card;
        cpu.fm = 1;
        cpu.pc = TAKE_CARD;
        return 1;
    }
    if (ui_mouse_pos(&x, &y) && ui_motion_serial() != last_motion && ui_motion_age() <= 1) {
        last_motion = ui_motion_serial();
        int card = card_at(x, y);
        if (card >= 0) g_wram[RAM_DECK_CARD] = card;
    }
    return 0;
}

void tarot_deck_install(void) {
    hook_register(HOOK_KEY(0x04, DECK_STEP, 1, 0), deck_step, "tarot: pick a card from the deck");
}
