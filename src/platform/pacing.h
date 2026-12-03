// Frontend pacing state: fast-forward and pause. No SDL, so tests can drive it.
#pragma once

// Mouse side buttons use SDL's numbering (SDL_BUTTON_X1 = 4, SDL_BUTTON_X2 = 5).
enum { PACE_BTN_BACK = 4, PACE_BTN_FORWARD = 5 };

typedef struct {
    int mouse_fast;   // back side button held
    int paused;
} Pacing;

// A mouse button changed. Back button held = fast-forward; forward button press = pause toggle.
void pace_mouse_button(Pacing *p, int button, int down);
void pace_toggle_pause(Pacing *p);
// 1 if emulation should run fast: any other source (key, pad) or the back button. Never while paused.
int pace_fast(const Pacing *p, int other_fast);
// 1 if this loop turn runs a game frame, 0 while paused.
int pace_runs_frame(const Pacing *p);
