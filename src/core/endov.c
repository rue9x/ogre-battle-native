// Ending selection rules (OGRE-60): replaces the selector 05:B932 (docs/CAMPAIGN.md 4.2) by a walk over the mod's
// ordered rules (src/res/endrules.h). The routine is called with A/X/Y free and returns the ending number in A
// (8-bit) with a plain RTS, so the hook computes the number and returns from the subroutine.
//
// Only registered when a mod supplies [endings]: without one the original code runs and nothing changes. The default
// rules give the same answer as the original (tests/run_ending_check.py, also run with the default rules as a mod).
#include <stdio.h>
#include "cpu.h"
#include "res/endrules.h"
#include "hooks.h"

static int hook_select(void) {
    int n = endrules_select(&g_endrules, g_wram);
    SETA8(n);
    NZ8(n);
    cpu.pc = pull16() + 1;   // RTS
    return 1;
}

void endov_install(void) {
    if (!g_endrules.custom) return;
    // the block key carries the M and X flags at entry; the caller (05:B8D9) runs with M = 1 and X = 0 or 1
    for (int x = 0; x < 2; x++) hook_register(HOOK_KEY(5, 0xB932, 1, x), hook_select, "ending_select");
}
