// Mods: directories under <install>/mods/, each with a mod.ini, applied on top of the image
// built from the base pack (docs/MODDING.md).
//
//   [mod]
//   name = Stronger Fighters      ; shown in the log (default: the directory name)
//   enabled = true                ; false skips the mod
//   priority = 0                  ; load order: lower first, ties by directory name;
//                                 ; a later mod overrides an earlier one
//   [table]                       ; repeatable: a partial table (overlay) for a schema
//   file = classes.tsv
//   schema = classes
//   [dialogue]                    ; repeatable: a partial stage dialogue block (res/dialogue.h)
//   file = intro.tsv
//   block = 117                   ; 117..152
//   [sample]                      ; repeatable: replace an instrument sample (res/audio.h)
//   file = hit.wav
//   name = s00                    ; see audio/samples.ini
//   loop = 32                     ; optional loop start in samples (multiple of 16)
//   [song]                        ; repeatable: replace a song by its text (res/music.h)
//   [sfx]                         ; file = sound effect text (res/sfx.h), once per mod
//   file = song_00.txt
//   song = 0                      ; 0..19, see audio/songs.ini
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "res/table.h"

typedef struct {
    char *dir;       // directory name under mods/
    char *name;
    int priority;
    int enabled;
} ModInfo;

// Discover mods in mods_dir and sort them into load order (disabled mods are listed too). A
// missing mods_dir gives an empty list. Directories without mod.ini are skipped. Returns 0, or
// -1 with a message naming the mod.ini file and line.
int mod_list(const char *mods_dir, ModInfo **out, int *count, char *err, size_t errlen);
void mod_list_free(ModInfo *mods, int count);

// Apply every enabled mod in load order to *img. A [dialogue] overlay can grow the image (then *img is
// reallocated and *size updated). [table] schemas are resolved in the given list.
// Progress lines go to log (may be NULL). On error img may be partly modified. Returns 0, or -1
// with a message naming the mod, file and line.
int mod_apply_all(const char *mods_dir, const TableSchema *const *schemas, int nschemas, uint8_t **img,
                  size_t *size, FILE *log, char *err, size_t errlen);
