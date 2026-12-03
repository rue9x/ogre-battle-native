// Fast-forward and pause from the mouse side buttons: a frame loop driven by the pacing state.
#include "check.h"
#include "../src/platform/pacing.h"

int main(void) {
    Pacing p = {0};
    unsigned frames = 0;
    CHECK(!pace_fast(&p, 0));
    CHECK(pace_fast(&p, 1));                       // Tab / pad stick still work

    pace_mouse_button(&p, PACE_BTN_BACK, 1);       // hold back button: fast
    CHECK(pace_fast(&p, 0));
    pace_mouse_button(&p, PACE_BTN_BACK, 0);       // release: normal
    CHECK(!pace_fast(&p, 0));

    pace_mouse_button(&p, PACE_BTN_FORWARD, 0);    // release alone changes nothing
    CHECK(pace_runs_frame(&p));

    for (int i = 0; i < 5; i++) if (pace_runs_frame(&p)) frames++;
    CHECK(frames == 5);
    pace_mouse_button(&p, PACE_BTN_FORWARD, 1);    // press: pause, frame counter stops
    CHECK(p.paused);
    for (int i = 0; i < 5; i++) if (pace_runs_frame(&p)) frames++;
    CHECK(frames == 5);
    CHECK(!pace_fast(&p, 1));
    pace_mouse_button(&p, PACE_BTN_FORWARD, 0);
    CHECK(p.paused);                               // release does not resume
    pace_mouse_button(&p, PACE_BTN_FORWARD, 1);    // second press: resume
    for (int i = 0; i < 5; i++) if (pace_runs_frame(&p)) frames++;
    CHECK(frames == 10);

    pace_toggle_pause(&p);                         // keyboard P path
    CHECK(!pace_runs_frame(&p));
    pace_mouse_button(&p, 1, 1);                   // other buttons ignored
    CHECK(p.paused && !p.mouse_fast);
    return g_failures != 0;
}
