// Song data (Nintendo N-SPC, as uploaded to the sound processor's ARAM at 0x3400) as editable text.
//
// A song is: byte 0 = n phrase lists, then n u16 pointers to the lists. A phrase list is u16 words: 0 = end,
// 1..0xFF = control (1..0x7F repeat count, 0x80..0xFF jump) followed by a u16 target, else a pattern pointer.
// A pattern is 8 u16 track pointers (0 = unused channel). A track is bytes: 0 = end, 1..0x7F note length
// (optionally followed by a second byte 1..0x7F), 0x80..0xC7 notes (0x80 = C1), 0xC8 tie, 0xC9 rest,
// 0xCA..0xDF percussion, 0xE0..0xFF commands with a fixed number of argument bytes (0xEF = call a
// subroutine track: u16 address, u8 count).
//
// Text, one item per line, in address order; ';' starts a comment:
//   base 3400                    ARAM address of the first byte
//   L3405:                       label (any identifier); pointers are written as labels
//   lists L3405 L4144            song header
//   pattern L340F                phrase list: play a pattern
//   repeat 02 L3405 / jump FF L3405   control word (hex byte) and target
//   tracks L341B L3464 - - ...   pattern: 8 tracks, - = unused
//   len 18 / len 18 7F           track: note length (hex), optional second byte
//   note c4 / tie / rest / perc 3     c c+ d d+ e f f+ g g+ a a+ b, octave 1..6; perc 0..21
//   instrument 05, call L3D12 02      commands by name, arguments in hex (cmd_FC for unnamed ones)
//   end                          0000 in a phrase list, 00 in a track (endlist / endtrack when it cannot be told)
//   db 12 34                     bytes that no item covers
// Assembling lays the items out in file order, so exporting and re-importing gives the original bytes.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define SONG_BASE 0x3400
// ARAM room of a song: 0x3400..0x4FFF (samples start at 0x5000).
#define SONG_MAX_SIZE 0x1C00

// Bytes -> text (*text malloc'd, NUL-terminated). Follows every phrase list, pattern, track and subroutine
// from the header. Returns 0, or -1 with a message when the data does not parse.
int song_to_text(const uint8_t *data, size_t len, int base, char **text, char *err, size_t errlen);

// Text -> bytes (*data malloc'd, *len bytes, at most SONG_MAX_SIZE). fname names the text in errors
// (fname:line: message). Returns 0, or -1 with a message.
int song_from_text(const char *text, int base, uint8_t **data, size_t *len, const char *fname, char *err,
                   size_t errlen);

// ---- sound effects (docs/AUDIO.md section 5) ----
// The sound effect data of the driver lives at ARAM $1E00: a table of u16 record pointers for ids 01-7F (word
// (id - 1) at $1E00, the word at $1EFE is unused), a second table for ids 80-9E at $1F00, then records and tracks.
// A record is up to 4 u16 track pointers (0000 ends it when fewer than 4). A track is the song track format
// (above); FD takes two track addresses (called by the effect's request flag). Text as for songs, with
//   sfx 6C L2BD4        id (hex) -> record label        record L2BD8 L2BE5   up to 4 track labels
//   flag_call L1 L2     FD (sound effects only)         pan_flag 06 0E       FB (both): pan by request flag
#define SFX_BASE 0x1E00
#define SFX_TABLE_BYTES 0x13E   // both id tables
#define SFX_MAX_ID 0x9E
#define SFX_MAX_SIZE 0x1600     // ARAM $1E00..$33FF; songs start at $3400

// Bytes -> text. len = size of the data (the whole block, tables included). Same errors as song_to_text.
int sfx_to_text(const uint8_t *data, size_t len, char **text, char *err, size_t errlen);

// Text -> bytes (*data malloc'd, *len bytes, at most limit). The tables are filled from the sfx lines.
int sfx_from_text(const char *text, size_t limit, uint8_t **data, size_t *len, const char *fname, char *err,
                  size_t errlen);
