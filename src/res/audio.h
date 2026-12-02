// Instrument samples (SNES BRR) inside the program image (docs/AUDIO.md). The sound driver is uploaded to
// ARAM from "upload chains" (blocks [len u16][aram addr u16][data], ended by len 0) found through a
// 37 entry table (address words at file 0x601A3, bank bytes at 0x601ED). Chains 0 and 2 hold the
// boot sample directory (ARAM 0x1800, 4-byte entries start/loop) and the samples; chains 30..36 each
// hold one alternative sample for directory slot 60. Samples are addressed in ARAM: one may run from the
// end of a block into the next block (chain 0's samples end at A000, where chain 2 continues). The installer exports every distinct sample as a
// 32000 Hz mono WAV; the [sample] mod section encodes a WAV back in place (it must not grow).
#pragma once
#include <stddef.h>
#include <stdint.h>

#define AUDIO_UPLOAD_TABLE 0x601A3u
#define AUDIO_UPLOAD_BANKS 0x601EDu
#define AUDIO_UPLOAD_COUNT 37
#define AUDIO_MAX_SLOTS 256
#define AUDIO_RATE 32000

typedef struct {
    char name[16];                    // sNN (lowest directory slot using it) or swapK
    size_t offset;                    // file offset of the first BRR byte (a sample may continue in the next upload block)
    int swap;                         // -1 = boot directory sample, else k of swapK
    int loopflag;                     // loop bit of the end block
    size_t bytes;                     // length through the end block
    int aram;                         // ARAM start address
    long loop;                        // loop start in samples (multiple of 16), -1 = does not loop
    int nslots;
    int slots[AUDIO_MAX_SLOTS];       // directory slots using the sample
    size_t dirent[AUDIO_MAX_SLOTS];   // file offset of each slot's 4-byte entry
} AudioSample;

// Sample inventory (boot directory samples by slot order, then swap0..swap6). *out is malloc'd.
// Returns 0, or -1 with a message.
int audio_inventory(const uint8_t *img, size_t size, AudioSample **out, int *count, char *err, size_t errlen);

// Installer: <pack_dir>/audio/samples/<name>.wav and <pack_dir>/audio/samples.ini.
int audio_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen);

// Mods: replace sample `name` by the WAV (any rate, not resampled). loop = loop start in samples (multiple
// of 16), or -1 to keep the original policy (a looping sample keeps its loop point, a one-shot stays
// one-shot). A BRR longer than the original is added to upload chain 2 at free sound RAM (docs/AUDIO.md 2b; the
// image may grow and move: *img); an error says how many bytes are free. Directory entries of every slot using the
// sample are updated. label names the file in errors. On error the image is unchanged.
int audio_apply_wav(uint8_t **img, size_t *size, const char *name, const uint8_t *wav, size_t wavlen, long loop,
                    const char *label, char *err, size_t errlen);

// File offset and length of the data block that upload chain `entry` (a raw chain, not an LZ block) writes to
// ARAM address `aram`. Returns 0, or -1 with a message.
int audio_chain_block(const uint8_t *img, size_t size, int entry, int aram, size_t *off, size_t *len, char *err,
                      size_t errlen);

// First ARAM address at or above 0x3400 that holds a replacement sample added by a mod (0x5000 when none): a song
// loaded at 0x3400 must end before it.
int audio_song_limit(const uint8_t *img, size_t size);
