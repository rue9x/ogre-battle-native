#pragma once
#include "snes.h"
typedef struct {
    uint32_t key; // pb:pc | m<<24 | x<<25
    BlockFn fn;
} RecompEntry;
extern const RecompEntry *const rc_tables[];
