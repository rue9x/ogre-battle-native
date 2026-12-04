// Songs in the program image (docs/AUDIO.md). Songs 0..19 are entries 4..23 of the audio upload table
// (res/audio.h); each is an LZ block holding one upload chain [len u16][aram u16 = 0x3400][len bytes]
// [0000][0500] with the N-SPC song data (res/song.h). The installer exports every song as text; the
// [song] mod section assembles a text back and stores the block, relocating it to the expansion area when
// it no longer fits (res/lzblock.h).
#pragma once
#include <stddef.h>
#include <stdint.h>

#define MUSIC_FIRST_ENTRY 4
#define MUSIC_COUNT 20

// A mod can add up to MUSIC_NEW_MAX songs with the first free upload ids (OGRE-113, OGRE-132): song numbers
// MUSIC_NEW_SONG.. (33..36), upload id = song + 4 (37..40; the table at 0C:81A3 has 37 entries, a native hook at
// 0C:806D serves the pointers of entries 37.., core/musicov.c). Each block is stored as an added block (res/lzblock.h)
// in the expansion area. The songs are added in order: 33 first, then 34, and so on.
#define MUSIC_NEW_SONG 33
#define MUSIC_NEW_UPLOAD 37
#define MUSIC_NEW_MAX 4

// Forget the added songs (start of a mod run).
void music_reset(void);
// A [song] section of an added song is part of the mods; music_upload_limit counts it from now on (a mod's tables may
// come before its [song] section). song is MUSIC_NEW_SONG..MUSIC_NEW_SONG + MUSIC_NEW_MAX - 1.
void music_declare_new(int song);
// Highest upload id a table row or a new stage may name (36, plus one per declared added song, up to 40).
int music_upload_limit(void);
// Engine side: 24-bit LoROM address of the LZ block of added song i (0..MUSIC_NEW_MAX - 1), or 0 when a mod does not add it.
uint32_t music_new_address(int i);

// Installer: <pack_dir>/audio/songs/song_NN.txt (NN = 00..19) and <pack_dir>/audio/songs.ini.
int music_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen);

// Mods: replace song `song` (0..19), or add an added song (MUSIC_NEW_SONG..), by the assembled text. label names the file in errors (label:line:
// message). A song that assembles to its current bytes leaves the image untouched. On error the image is
// unchanged.
int music_apply_text(uint8_t **img, size_t *size, int song, const char *text, const char *label, char *err,
                     size_t errlen);
