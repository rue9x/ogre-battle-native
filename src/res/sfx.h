// Sound effects in the program image (docs/AUDIO.md section 5). The effect sequences are the block that upload
// chain 0 writes to ARAM $1E00 (res/audio.h); the installer exports them as one text file and the [sfx] mod
// section assembles a text back into the same block (res/song.h). The block keeps its size: the chain is raw
// data between the driver and the samples, so an effect set cannot grow.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Installer: <pack_dir>/audio/sfx.txt.
int sfx_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen);

// Mods: replace the sound effect data by the assembled text; the rest of the block is zero filled. label names
// the file in errors. On error the image is unchanged.
int sfx_apply_text(uint8_t *img, size_t size, const char *text, const char *label, char *err, size_t errlen);
