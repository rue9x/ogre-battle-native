// The added songs (OGRE-113, OGRE-132, res/music.h). The loader 0C:8062 (A = upload id; it first compares A with the last id in $D3)
// reads the source of entry A from the tables at 0C:81A3 / 0C:81ED: a bank byte with bit 7 set marks an LZ block, whose
// bank (bit 7 cleared) goes to $49 and address to $00/$01 before it is unpacked to $7F:0000 and uploaded. The table has
// 37 entries and the bytes behind it are other data, so the hook serves entries 37..40 here: it writes the pointer of an added
// song's LZ block (the expansion area) as if the table had it and goes on behind the table reads (0C:8096). Ids
// below 37 and added ids no mod declares take the original code unchanged. 0C:8023, the other entry, only handles raw chains (the songs are LZ blocks
// and the game starts them through 0C:8062), so it is not hooked. Only registered when a mod adds the song.
#include "cpu.h"
#include "res/audio.h"
#include "res/music.h"
#include "hooks.h"

static uint32_t g_addr[MUSIC_NEW_MAX];

// 0C:806D, the block behind the compare with $D3 (STA $D3 / TAY / ASL / TAX / LDA $81ED,Y / BMI): A = the upload id,
// 8-bit registers. The hook does the first four instructions for an added entry and the pointer reads that follow.
static int hook_upload(void) {
    unsigned id = cpu.a & 0xff;
    if (id < AUDIO_UPLOAD_COUNT || id >= AUDIO_UPLOAD_COUNT + MUSIC_NEW_MAX || !g_addr[id - AUDIO_UPLOAD_COUNT]) return 0;
    uint32_t addr = g_addr[id - AUDIO_UPLOAD_COUNT];
    g_wram[0xD3] = (uint8_t)id;
    cpu.y = id;
    g_wram[(cpu.d + 0x49) & 0x1ffff] = (uint8_t)(addr >> 16);
    g_wram[(cpu.d + 0) & 0x1ffff] = (uint8_t)addr;
    g_wram[(cpu.d + 1) & 0x1ffff] = (uint8_t)(addr >> 8);
    cpu.x = (2 * id + 1) & 0xff;
    SETA8(addr >> 8);
    NZ8(addr >> 8);
    cpu.pc = 0x8096;
    return 1;
}

void musicov_install(void) {
    int any = 0;
    for (int i = 0; i < MUSIC_NEW_MAX; i++) any |= (g_addr[i] = music_new_address(i)) != 0;
    if (!any) return;
    hook_register(HOOK_KEY(0x0C, 0x806D, 1, 1), hook_upload, "music_upload");
}
