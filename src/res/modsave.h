// Mod-only save state (OGRE-129). The game's own save (ogre.srm, 3 slots) keeps its layout so it stays compatible with emulator
// saves; the state a mod adds that must survive a save lives in a sidecar file, <user>/ogre.srm.mods, which travels with ogre.srm.
// Per slot a list of named integers. The engine writes a slot's entries when the game saves that slot and reads them when the game
// loads it (src/core/stageov.c is the first user: the clear flags of the new stages and the stage being played).
//
// File format (text, versioned): the first line is "ogre-mods 1"; then one entry per line, "slot N key value", N = 0..2, key =
// letters, digits, '.', '_' (at most MODSAVE_KEY - 1 chars), value = a decimal integer. Unknown keys are kept and written back.
// Parsing and writing need no ROM and are unit tested (tests/test_modsave.c).
#pragma once
#include <stddef.h>

#define MODSAVE_SLOTS 3
#define MODSAVE_KEY 40
#define MODSAVE_MAX 24                   // entries per slot

typedef struct { char key[MODSAVE_KEY]; int val; } ModEntry;
typedef struct { ModEntry e[MODSAVE_MAX]; int n; } ModSlot;

extern ModSlot g_modsave[MODSAVE_SLOTS];

void modsave_reset(void);                                   // forget every entry
int modsave_slot_used(int slot);                            // 1 when the slot has at least one entry
int modsave_get(int slot, const char *key, int *val);       // 1 and *val when the entry exists
int modsave_put(int slot, const char *key, int val);        // 0 when the slot is full or the arguments are bad
void modsave_clear_slot(int slot);
// Parse the text of a sidecar file (replaces all entries). Returns 0 when the header is missing or its version is unknown
// (then nothing is changed); bad lines are skipped.
int modsave_parse(const char *text);
// Write the entries as text into buf (NUL terminated); returns the length, or 0 when buf is too small. 0 entries still give the header.
size_t modsave_format(char *buf, size_t cap);
unsigned modsave_hash(void);                                // changes when an entry changes (detects a write is due)
