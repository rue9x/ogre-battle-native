// The added song (OGRE-113, res/music.h). The loader 0C:8062 (A = upload id; it first compares A with the last id in $D3)
// reads the source of entry A from the tables at 0C:81A3 / 0C:81ED: a bank byte with bit 7 set marks an LZ block, whose
// bank (bit 7 cleared) goes to $49 and address to $00/$01 before it is unpacked to $7F:0000 and uploaded. The table has
// 37 entries and the bytes behind it are other data, so the hook serves entry 37 here: it writes the pointer of the added
// song's LZ block (the expansion area) as if the table had it and goes on behind the table reads (0C:8096). Entries
// below 37 take the original code unchanged. 0C:8023, the other entry, only handles raw chains (the songs are LZ blocks
// and the game starts them through 0C:8062), so it is not hooked. Only registered when a mod adds the song.
#include "cpu.h"
#include "res/audio.h"
#include "res/music.h"
#include "hooks.h"

static uint32_t g_addr;

// 0C:806D, the block behind the compare with $D3 (STA $D3 / TAY / ASL / TAX / LDA $81ED,Y / BMI): A = the upload id,
// 8-bit registers. The hook does the first four instructions for entry 37 and the pointer reads that follow.
static int hook_upload(void) {
    if ((cpu.a & 0xff) != AUDIO_UPLOAD_COUNT) return 0;
    g_wram[0xD3] = AUDIO_UPLOAD_COUNT;
    cpu.y = AUDIO_UPLOAD_COUNT;
    g_wram[(cpu.d + 0x49) & 0x1ffff] = (uint8_t)(g_addr >> 16);
    g_wram[(cpu.d + 0) & 0x1ffff] = (uint8_t)g_addr;
    g_wram[(cpu.d + 1) & 0x1ffff] = (uint8_t)(g_addr >> 8);
    cpu.x = (2 * AUDIO_UPLOAD_COUNT + 1) & 0xff;
    SETA8(g_addr >> 8);
    NZ8(g_addr >> 8);
    cpu.pc = 0x8096;
    return 1;
}

void musicov_install(void) {
    g_addr = music_new_address();
    if (!g_addr) return;
    hook_register(HOOK_KEY(0x0C, 0x806D, 1, 1), hook_upload, "music_upload");
}
