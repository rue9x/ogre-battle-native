// Ending selection rules (OGRE-60, docs/CAMPAIGN.md section 4). The game picks the ending with the routine 05:B932:
// score = key items held + Lord alignment + Chaos Frame, then class and charisma tests give a number 0..12. Its
// thresholds, item ids and class ids are code immediates, so the engine replaces the routine with a native hook
// (src/core/endov.c) that walks this ordered rule list. The default list reproduces the original logic.
// Parsing, formatting and evaluation are ROM-free and unit tested.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define ENDR_MAX_RULES 64
#define ENDR_MAX_LIST 16
#define ENDR_MAX_KEYS 32
#define ENDR_MAX_ENDING 21          // the table `special` has 22 entries (0..21)

typedef struct {
    int ending;                     // result: the n-th entry of the table `special`
    int stage;                      // -1 any, else the stage number $15FC must equal it
    int score_min, score_max;       // score range, both inclusive (0..255)
    int nitems;
    uint8_t items[ENDR_MAX_LIST];   // every one of these items must be held
    int nclasses;
    uint8_t classes[ENDR_MAX_LIST]; // a unit of every one of these classes must be in the army
    int sprite;                     // $F620 (the Lord's sprite-sheet flag): -1 any, 0 must be 0, 1 must not be 0
    int cha_min, cha_max;           // charisma of the Lord ($F42C), both inclusive
} EndRule;

typedef struct {
    int custom;                     // set by a mod; the hook is only installed then
    int nkeys;
    uint8_t keys[ENDR_MAX_KEYS];    // the key items that count 1 each in the score
    int n;
    EndRule r[ENDR_MAX_RULES];
} EndRules;

extern EndRules g_endrules;         // the rules of the applied mods (custom = 0 without them)

void endrules_reset(void);
void endrules_default(EndRules *x);   // the original logic (custom = 0)

// Parse a rules file (format in docs/MODDING.md "Ending rules"). Errors name label:line.
int endrules_parse(const char *text, const char *label, EndRules *out, char *err, size_t errlen);
// Text of a rules file (malloc'd, NUL terminated), the form endrules_parse reads.
char *endrules_format(const EndRules *x);
// Installer: write <pack_dir>/campaign/endings.tsv with the default rules.
int endrules_write_pack(const char *pack_dir, char *err, size_t errlen);

// Engine side: the ending number for the game state. `wram` is the 128K of work RAM (bank 7E offsets).
int endrules_score(const EndRules *x, const uint8_t *wram);
int endrules_select(const EndRules *x, const uint8_t *wram);
