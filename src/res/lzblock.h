// Generic handling of the game's LZ blocks (format in lz.h) inside a program image: find a block by
// master table index or by a fixed file offset, decompress it, and store new contents back.
//
// Master table: 00:FB50 (file 0x7B50), 325 entries of 3-byte LoROM pointers (lo hi bank), see
// docs/GRAPHICS.md. Entry 172 + n is entry n of the stage dialogue table at 00:FD54. Blocks that are
// not in the master table are referenced from code by immediates, so they can only be rewritten in
// place.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define LZB_MASTER_TABLE 0x7B50u
#define LZB_MASTER_COUNT 325
// Where relocated blocks go: image offsets 0x180000..0x1FFFFF (LoROM banks $30-$3F).
#define LZB_EXPANSION_START 0x180000u
#define LZB_EXPANSION_END 0x200000u

// The audio upload table (see res/audio.h): address words at file 0x601A3 + 2i, bank bytes at 0x601ED + i.
// Entries 4..23 are the songs, each one LZ block. A relocated block rewrites the word and the low 7 bits of
// the bank byte (bit 7 is kept).
#define LZB_AUDIO_TABLE 0x601A3u
#define LZB_AUDIO_BANKS 0x601EDu
#define LZB_AUDIO_COUNT 37

// Code pointer sites: a block referenced from code by 3-byte LoROM pointers (lo hi bank) at fixed file offsets.
// The bust palette block (file 0x131ED7) is loaded by JSL $00DEE6 with inline arguments, at 05:BB7E and 05:BE18.
#define LZB_BUST_PAL_SITE_COUNT 2
extern const size_t LZB_BUST_PAL_SITES[LZB_BUST_PAL_SITE_COUNT];
// The credits text block (2F:8D84) is loaded by JSL $00DEE6 at 05:C86F with the inline pointer at file 0x2C873 (OGRE-60).
#define LZB_CREDITS_SITE_COUNT 1
extern const size_t LZB_CREDITS_SITES[LZB_CREDITS_SITE_COUNT];

// Split pointer site: the 16-bit address word (>= 0x8000) at one file offset and the bank byte at another
// (bit 7 of the bank byte is kept when relocating). The terrain pool block is loaded that way, see below.
#define LZB_TERRAIN_WORD 0x4FA4u
#define LZB_TERRAIN_BANK 0x4FA7u

// Added blocks (OGRE-69): blocks that no pointer table of the game knows. They are stored in the expansion area and
// the caller keeps the index; the engine finds the block again through lzblock_extra_offset (hooks load it to RAM). Mods
// add them, so a program image starts with none: lzblock_extra_reset() at the start of every mod run.
#define LZB_EXTRA_MAX 32
void lzblock_extra_reset(void);
// Compress data and store it as a new block at the next free spot of the expansion area (the image grows to
// LZB_EXPANSION_END). Returns the index (0..LZB_EXTRA_MAX-1), or -1 with a message; the image is unchanged on error.
int lzblock_extra_add(uint8_t **img, size_t *size, const uint8_t *data, size_t len, const char *what, char *err, size_t errlen);
// The same, but stored uncompressed (header csize 0, then the bytes), like lzblock_store_raw.
int lzblock_extra_add_raw(uint8_t **img, size_t *size, const uint8_t *data, size_t len, const char *what, char *err,
                          size_t errlen);
// Image offset of the block header of added block i (it moves when a later lzblock_store relocates it). 0, or -1.
int lzblock_extra_offset(int i, size_t *off);

// A block: master table entry (master >= 0), audio upload entry (audio >= 0), code pointer sites (sites != NULL;
// nsites pointers, all must agree) or fixed file offset (master < 0, audio < 0, no sites).
typedef struct {
    int master;
    size_t offset;
    int audio;
    const size_t *sites;
    int nsites;
    size_t split_word, split_bank;   // split pointer site (split_word != 0)
    int extra1;                      // 1 + index of an added block (lzblock_extra_add), 0 = none
} LzRef;

#define LZREF_EXTRA(i) ((LzRef){ -1, 0, -1, NULL, 0, 0, 0, (i) + 1 })
#define LZREF_MASTER(i) ((LzRef){ (i), 0, -1, NULL, 0 })
#define LZREF_OFFSET(o) ((LzRef){ -1, (o), -1, NULL, 0 })
#define LZREF_AUDIO(i) ((LzRef){ -1, 0, (i), NULL, 0 })
#define LZREF_SITES(arr, n) ((LzRef){ -1, 0, -1, (arr), (n) })
#define LZREF_SPLIT(w, b) ((LzRef){ -1, 0, -1, NULL, 0, (w), (b) })

// Image offset of the block header. Returns 0, or -1 with a message.
int lzblock_offset(const uint8_t *img, size_t size, LzRef ref, size_t *off, char *err, size_t errlen);

// Decompress the block (malloc'd, *dlen bytes). *off = header offset, *used = stored block bytes
// (header included); either may be NULL. NULL with a message on error.
uint8_t *lzblock_load(const uint8_t *img, size_t size, LzRef ref, size_t *off, size_t *dlen, size_t *used,
                      char *err, size_t errlen);

// Store new decompressed contents (1..LZ_MAX_SIZE bytes). The data is recompressed. If it fits in the
// space of the current block it is written in place. Otherwise a master table block is moved to the
// expansion area: the next free spot after every master pointer >= 0x180000, never across a 0x8000
// boundary, the image grown to LZB_EXPANSION_END (*img may be reallocated) and the pointer updated.
// An audio upload entry moves the same way; the next free spot takes relocated blocks of both tables into
// account. A block referenced from a split pointer site moves the same way (word and bank byte rewritten). A block referenced from code pointer sites moves the same way and every site is rewritten (bank bit 7 kept); the next free spot also respects the blocks of every registered site list (the bust palettes). A block referenced from code by a plain offset ref that does not fit is an error. `what` names the block in
// error messages. On error the image is unchanged.
int lzblock_store(uint8_t **img, size_t *size, LzRef ref, const uint8_t *data, size_t len, const char *what,
                  char *err, size_t errlen);

// The same, but the data is stored uncompressed (header csize 0, then the bytes), so that a hook can serve it from the
// image without unpacking it (dialogue blocks over the game's unpack buffer, res/dialogue.h).
int lzblock_store_raw(uint8_t **img, size_t *size, LzRef ref, const uint8_t *data, size_t len, const char *what,
                      char *err, size_t errlen);

// Store a raw audio upload chain (blocks and terminator, `len` bytes; audio upload entries 0-3 and 30-36) that has
// grown: in place when it was moved before and fits, else at the next free spot of the expansion area, with the audio
// upload table entry pointing there (OGRE-104). On error the image is unchanged.
int lzblock_audio_chain_store(uint8_t **img, size_t *size, int entry, const uint8_t *chain, size_t len, const char *what,
                              char *err, size_t errlen);
