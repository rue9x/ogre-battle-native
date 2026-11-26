// Native overrides of game routines.
//
// The recompiled game is a set of blocks keyed by (address, M flag, X flag). A hook replaces the
// block at one key with hand-written C. The hook either handles the block itself (leaving the
// next address in cpu.pc and returning 1) or returns 0 to let the original code run unchanged.
#pragma once
#include <stdint.h>

typedef int (*HookFn)(void);

#define HOOK_KEY(bank, addr, m, x) (((uint32_t)(bank) << 16) | (addr) | ((uint32_t)(m) << 24) | ((uint32_t)(x) << 25))

void hook_register(uint32_t key, HookFn fn, const char *name);
HookFn hook_find(uint32_t key);
void hooks_install_all(void); // registers every native game module
