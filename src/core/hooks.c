#include <stdio.h>
#include "hooks.h"

#define MAX_HOOKS 256

typedef struct {
    uint32_t key;
    HookFn fn;
    const char *name;
} Hook;

static Hook hooks[MAX_HOOKS];
static int n_hooks;
// quick reject: one bit per low 16 address bits, so the dispatcher's common path stays cheap
static uint8_t maybe_hooked[0x10000 / 8];

void hook_register(uint32_t key, HookFn fn, const char *name) {
    if (n_hooks == MAX_HOOKS) {
        fprintf(stderr, "hooks: table full, cannot register %s\n", name);
        return;
    }
    hooks[n_hooks++] = (Hook){key, fn, name};
    uint16_t pc = key & 0xffff;
    maybe_hooked[pc >> 3] |= 1 << (pc & 7);
}

HookFn hook_find(uint32_t key) {
    uint16_t pc = key & 0xffff;
    if (!(maybe_hooked[pc >> 3] & (1 << (pc & 7)))) return NULL;
    for (int i = 0; i < n_hooks; i++)
        if (hooks[i].key == key) return hooks[i].fn;
    return NULL;
}

void text_engine_install(void);
void world_map_install(void);
void scroll_map_install(void);
void tarot_deck_install(void);
void widget_menu_install(void);
void prompts_install(void);
void battle_menu_install(void);
void title_screen_install(void);
void save_slots_install(void);
void icon_rows_install(void);
void name_entry_install(void);
void options_screen_install(void);
void unit_picker_install(void);
void music_mode_install(void);
void final_screen_install(void);

void hooks_install_all(void) {
    text_engine_install();
    world_map_install();
    scroll_map_install();
    tarot_deck_install();
    widget_menu_install();
    prompts_install();
    battle_menu_install();
    title_screen_install();
    save_slots_install();
    icon_rows_install();
    name_entry_install();
    options_screen_install();
    unit_picker_install();
    music_mode_install();
    final_screen_install();
}
