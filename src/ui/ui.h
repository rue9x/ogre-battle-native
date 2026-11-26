// Native mouse UI layer.
//
// Game modules publish the things the player can click this frame as UiTargets (a screen
// rectangle plus an id). The frontend feeds in mouse movement and clicks. Each frame the game
// modules ask "was one of my targets clicked?" and act on it by calling into the game's own
// logic. Hovered targets get a highlight drawn over the picture.
#pragma once
#include <stdint.h>

typedef struct {
    int x, y, w, h; // SNES screen pixels (256x224)
    int id;         // meaning is up to the publishing module
} UiTarget;

// Middle click asks for an option's info page where the game has one (the Select button);
// screens without one treat it like a left click.
typedef enum { UI_CLICK_NONE, UI_CLICK_LEFT, UI_CLICK_RIGHT, UI_CLICK_MIDDLE } UiClick;

// --- frontend side
void ui_mouse_move(int x, int y);
void ui_mouse_click(int x, int y, UiClick button);
void ui_mouse_wheel(int steps);     // wheel steps, positive = up / away from the user; accumulates
void ui_end_frame(void);            // drops clicks and wheel steps nobody wanted
void ui_draw_overlay(uint32_t *px); // hover highlight on a 256x224 ARGB copy of the frame

// --- game-module side
void ui_begin_targets(const char *owner);
void ui_add_target(int x, int y, int w, int h, int id);
int ui_hovered_target(void);              // id under the mouse, or -1
int ui_hover_moved(void);                 // like ui_hovered_target, but only right after the mouse
                                          // moved (so a resting pointer never fights the keyboard)
int ui_take_click(UiClick *button);       // returns target id that was clicked, -1 if the click
                                          // missed every target, -2 if there was no click
int ui_take_any_click(UiClick *button);   // consume a click anywhere (e.g. "click to continue")
int ui_take_wheel(void);                  // wheel steps since the last take (positive = up), 0 if none
int ui_peek_click(int *x, int *y, UiClick *button); // is a click pending? (does not consume)
int ui_mouse_pos(int *x, int *y);         // 0 if the pointer is outside the game picture
unsigned ui_motion_serial(void);          // increases every time the pointer actually moves
int ui_motion_age(void);                  // frames since the pointer last moved
