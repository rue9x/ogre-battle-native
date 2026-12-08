// Simple prompts: places where the game shows something and waits for "OK" (A) or "back" (B).
// A left click anywhere answers OK, a right click answers back, by jumping to the code the
// game itself runs after reading that button.
#include "cpu.h"
#include "hooks.h"
#include "../ui/ui.h"

typedef struct {
    uint8_t bank;
    uint16_t poll;    // block at the top of the per-frame wait loop (A 8-bit, X/Y 16-bit)
    uint16_t ok;      // where the loop goes when OK is pressed
    uint16_t back;    // where it goes on back/cancel (same as ok if the prompt has no "back")
    const char *what;
    uint16_t result;  // optional WRAM byte the prompt leaves its answer in (0 = none)
    uint8_t ok_value, back_value;
} Prompt;

static const Prompt PROMPTS[] = {
    {0x00, 0xDBB5, 0xDBED, 0xDBED, "text window: next page / close"},
    {0x02, 0x8518, 0x852A, 0x8532, "map: terrain info box"},
    // 00:DE4B stores $126D = $FF when B closed it (from $AA bit 7, the new-press word), 0 for A: the caller cancels on $FF
    // (ADD CHARACTER's "Please choose the character" goes back to the icon bar); jump past that to $DE55 with the answer set
    {0x00, 0xDE13, 0xDE55, 0xDE55, "message window: close", 0x126D, 0x00, 0xFF},
    {0x04, 0xE97C, 0xE984, 0xE984, "new game: Warren's speech, next page"},
    // town / temple info plaque (name, population...) from the unit / town choice box: waits for A or B
    {0x05, 0xCE48, 0xCE59, 0xCE59, "town info plaque: close"},
    // unit info page (status window of the army screen): A = next unit (answer $FF), B = close
    {0x02, 0xEC3E, 0xEC62, 0xEC5C, "unit info window: next unit / close"},
    // status card of an enemy unit's member (stage map): its own wait loop, A and B both close it
    {0x02, 0xEC6C, 0xEC80, 0xEC7A, "enemy status card: close"},
    // generic "wait for a button" in the text engine (mask in $126B); answer in $126D
    {0x00, 0xE73C, 0xE751, 0xE751, "text window: wait for OK / back", 0x126D, 0x00, 0xFF},
    // battle: the tarot card picked from the command bar is shown: A ($A9) uses it, B ($AA) goes back to the list
    {0x03, 0xCE51, 0xCE6E, 0xCE55, "battle tarot card: use / back"},
};

static int prompt_poll(const Prompt *p) {
    UiClick button;
    ui_begin_targets(p->what);
    if (!ui_take_any_click(&button)) return 0; // no click: keyboard / pad as usual
    int back = button == UI_CLICK_RIGHT;
    if (p->result) g_wram[p->result] = back ? p->back_value : p->ok_value;
    cpu.pc = back ? p->back : p->ok;
    return 1;
}

// one tiny trampoline per table entry (hooks are plain function pointers)
#define PROMPT_HOOK(n) static int prompt_hook_##n(void) { return prompt_poll(&PROMPTS[n]); }
PROMPT_HOOK(0)
PROMPT_HOOK(1)
PROMPT_HOOK(2)
PROMPT_HOOK(3)
PROMPT_HOOK(4)
PROMPT_HOOK(5)
PROMPT_HOOK(6)
PROMPT_HOOK(7)
PROMPT_HOOK(8)
static int (*const PROMPT_HOOKS[])(void) = {prompt_hook_0, prompt_hook_1, prompt_hook_2, prompt_hook_3, prompt_hook_4, prompt_hook_5, prompt_hook_6, prompt_hook_7,
                                          prompt_hook_8};

void prompts_install(void) {
    for (unsigned i = 0; i < sizeof PROMPTS / sizeof PROMPTS[0]; i++)
        hook_register(HOOK_KEY(PROMPTS[i].bank, PROMPTS[i].poll, 1, 0), PROMPT_HOOKS[i], PROMPTS[i].what);
}
