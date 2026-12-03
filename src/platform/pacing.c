#include "pacing.h"

void pace_mouse_button(Pacing *p, int button, int down) {
    if (button == PACE_BTN_BACK) p->mouse_fast = down != 0;
    else if (button == PACE_BTN_FORWARD && down) pace_toggle_pause(p);
}

void pace_toggle_pause(Pacing *p) { p->paused ^= 1; }

int pace_fast(const Pacing *p, int other_fast) { return !p->paused && (other_fast || p->mouse_fast); }

int pace_runs_frame(const Pacing *p) { return !p->paused; }
