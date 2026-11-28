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

// Mod check (OGRE-65): what each mod changed, collected while the mods are applied. A touch is one
// item a mod writes: group names the kind ("table classes", "dialogue block 117", "song", "events"),
// item names the thing in it ("id 5 hp", "string 3", "song 4"); an empty item means the whole group
// (a whole-list section such as [endings], or a full events listing) and overlaps every item of it.
typedef struct {
    int mod;            // index into ModReport.mods (load order)
    char *group, *item;
    char *file;         // file as printed in messages
    int line;           // 0 = unknown
} ModTouch;

typedef struct {
    ModInfo *mods;      // all mods in load order, disabled ones too
    int nmods;
    ModTouch *t;
    int nt, cap;
    char **errors;      // one message per mod that failed (that mod's later items are not listed)
    int nerr;
} ModReport;

typedef struct {
    int mod_a, mod_b;   // mod_a loads first, mod_b overrides it
    char what[260];     // group and item
    char where_a[320], where_b[320];
} ModConflict;

// Like mod_apply_all, and fills *rep. A mod with an error is skipped and the next mods still run, so all
// errors are collected. Returns 0, or -1 when a mod failed (rep->errors) or the list could not be read (err).
int mod_apply_all_report(const char *mods_dir, const TableSchema *const *schemas, int nschemas, uint8_t **img,
                         size_t *size, ModReport *rep, char *err, size_t errlen);
void mod_report_free(ModReport *rep);
// Items written by two or more mods. *out is malloc'ed (free it); returns the count.
int mod_report_conflicts(const ModReport *rep, ModConflict **out);
// Print each mod with its changes, then the conflicts and errors. Returns the number of errors.
int mod_report_print(const ModReport *rep, FILE *out);
