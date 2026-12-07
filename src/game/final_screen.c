// Last screen (bank 05): "Chaos Frame / Conquest", the Tarot card after the credits.
//
// 05:A4AB..A4B0 is the screen's whole main loop: LDA #$01 / JSR $A898 (wait one frame) / BRA $A4AB.
// It never ends and no button leaves it; only the console reset does.
//
// Mouse: a left click asks for the same soft reset a console reset gives (CPU, PPU, APU restart at the
// reset vector; the save file is kept), so the boot screens and the title follow. The loop block is
// entered once per frame, so the click is taken there.
#include "cpu.h"
#include "hooks.h"
#include "snes.h"
#include "../ui/ui.h"

#define FINAL_LOOP 0xA4AB

static int final_poll(void) {
    UiClick button;
    ui_begin_targets("last screen");
    if (ui_take_any_click(&button) && button == UI_CLICK_LEFT) request_soft_reset();
    return 0;
}

void final_screen_install(void) {
    hook_register(HOOK_KEY(0x05, FINAL_LOOP, 1, 0), final_poll, "last screen: left click resets");
}
