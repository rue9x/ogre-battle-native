#include <string.h>
#include "ui.h"

#define MAX_TARGETS 64

static UiTarget targets[MAX_TARGETS];
static int n_targets;
static const char *targets_owner;

static int mouse_x = -1, mouse_y = -1;
static int click_pending;
static int click_x, click_y;
static UiClick click_button;
// Unclaimed clicks expire after this many further frames. The slowest input loop, the unit picker (02:AEE1),
// reads once every 5 frames, so a shorter life drops clicks there.
#define CLICK_LIFETIME 4
static int click_age; // frames since the click
// Unclaimed wheel steps expire too, but later than clicks: a screen may be busy redrawing for
// several frames after each step (the number prompt reprints its text), and a quick flick of the
// wheel should still land.
#define WHEEL_LIFETIME 15
static int wheel_steps, wheel_age;
static int mouse_moved;
static unsigned motion_serial;
static int motion_age = 1 << 30;

void ui_mouse_move(int x, int y) {
    if (x != mouse_x || y != mouse_y) { mouse_moved = 1; motion_serial++; motion_age = 0; }
    mouse_x = x;
    mouse_y = y;
}

void ui_mouse_click(int x, int y, UiClick button) {
    click_pending = 1;
    click_x = x;
    click_y = y;
    click_button = button;
    click_age = 0;
}

void ui_mouse_wheel(int steps) {
    wheel_steps += steps;
    wheel_age = 0;
}

void ui_end_frame(void) {
    if (motion_age < (1 << 30)) motion_age++;
    if (click_pending && ++click_age > CLICK_LIFETIME) click_pending = 0;
    if (wheel_steps && ++wheel_age > WHEEL_LIFETIME) wheel_steps = 0;
}

void ui_begin_targets(const char *owner) {
    n_targets = 0;
    targets_owner = owner;
}

void ui_add_target(int x, int y, int w, int h, int id) {
    if (n_targets < MAX_TARGETS) targets[n_targets++] = (UiTarget){x, y, w, h, id};
}

static int target_at(int x, int y) {
    for (int i = 0; i < n_targets; i++) {
        UiTarget *t = &targets[i];
        if (x >= t->x && x < t->x + t->w && y >= t->y && y < t->y + t->h) return i;
    }
    return -1;
}

int ui_hovered_target(void) {
    int i = target_at(mouse_x, mouse_y);
    return i < 0 ? -1 : targets[i].id;
}

int ui_hover_moved(void) {
    if (!mouse_moved) return -1;
    mouse_moved = 0;
    return ui_hovered_target();
}

int ui_take_click(UiClick *button) {
    if (!click_pending) return -2;
    click_pending = 0;
    if (button) *button = click_button;
    if (click_button == UI_CLICK_RIGHT) return -1;
    int i = target_at(click_x, click_y);
    return i < 0 ? -1 : targets[i].id;
}

int ui_take_wheel(void) {
    int s = wheel_steps;
    wheel_steps = 0;
    return s;
}

int ui_take_any_click(UiClick *button) {
    if (!click_pending) return 0;
    click_pending = 0;
    if (button) *button = click_button;
    return 1;
}

void ui_draw_overlay(uint32_t *px) {
    int i = target_at(mouse_x, mouse_y);
    if (i < 0) {
        n_targets = 0; // targets are republished every frame by whoever is waiting for input
        return;
    }
    UiTarget *t = &targets[i];
    // soft brighten + thin outline over the hovered option
    for (int y = t->y; y < t->y + t->h; y++)
        for (int x = t->x; x < t->x + t->w; x++) {
            if (x < 0 || x > 255 || y < 0 || y > 223) continue;
            uint32_t c = px[y * 256 + x];
            int edge = y == t->y || y == t->y + t->h - 1 || x == t->x || x == t->x + t->w - 1;
            if (edge) { px[y * 256 + x] = 0xffffe080u; continue; }
            uint32_t r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
            r += (255 - r) / 5; g += (255 - g) / 5; b += (255 - b) / 5;
            px[y * 256 + x] = 0xff000000u | (r << 16) | (g << 8) | b;
        }
    n_targets = 0;
}

int ui_peek_click(int *x, int *y, UiClick *button) {
    if (!click_pending) return 0;
    if (x) *x = click_x;
    if (y) *y = click_y;
    if (button) *button = click_button;
    return 1;
}

int ui_mouse_pos(int *x, int *y) {
    *x = mouse_x;
    *y = mouse_y;
    return mouse_x >= 0 && mouse_x < 256 && mouse_y >= 0 && mouse_y < 224;
}

unsigned ui_motion_serial(void) { return motion_serial; }
int ui_motion_age(void) { return motion_age; }
