// Minimal WAV files: mono 16-bit PCM writer, RIFF WAVE PCM reader (8/16-bit, mono or stereo).
// Readers treat input as untrusted. Functions return 0 on success, -1 with a message in err.
#pragma once
#include <stddef.h>
#include <stdint.h>

int wav_write(const char *path, const int16_t *pcm, size_t n, int rate, char *err, size_t errlen);

// Decode to mono 16-bit (stereo is averaged, 8-bit unsigned is widened). *pcm is malloc'd, *n samples,
// *rate = the file's rate (no resampling).
int wav_read(const uint8_t *data, size_t len, int16_t **pcm, size_t *n, int *rate, char *err, size_t errlen);
