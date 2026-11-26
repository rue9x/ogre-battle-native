// SNES BRR sample codec. 9-byte blocks: header (shift<<4 | filter<<2 | loop<<1 | end) and 16 signed
// 4-bit samples, high nibble first. The decoder uses the same arithmetic as the S-DSP in audio/apu.c
// (output samples are the DSP's 16-bit values). A sample ends at the first block with the end bit.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Decode up to the first end block. Returns malloc'd PCM (*n samples, multiple of 16), or NULL with a
// message when no end block is found within len bytes. *loop = loop bit of the end block, *used =
// bytes through the end block. loop and used may be NULL.
int16_t *brr_decode(const uint8_t *brr, size_t len, size_t *n, int *loop, size_t *used, char *err, size_t errlen);

// Encode n samples (n >= 1; padded with zeros to a multiple of 16). loop_start = sample index (multiple
// of 16, below the padded length) or -1. Per block the filter (0-3) and shift (0-12) with the least
// squared error are chosen; the first block and the loop start block use filter 0. The last block gets
// the end bit, plus the loop bit when looping. Returns malloc'd bytes (*outlen), or NULL with a message.
uint8_t *brr_encode(const int16_t *pcm, size_t n, long loop_start, size_t *outlen, char *err, size_t errlen);
