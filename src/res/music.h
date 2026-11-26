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

// Installer: <pack_dir>/audio/songs/song_NN.txt (NN = 00..19) and <pack_dir>/audio/songs.ini.
int music_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen);

// Mods: replace song `song` (0..19) by the assembled text. label names the file in errors (label:line:
// message). A song that assembles to its current bytes leaves the image untouched. On error the image is
// unchanged.
int music_apply_text(uint8_t **img, size_t *size, int song, const char *text, const char *label, char *err,
                     size_t errlen);
