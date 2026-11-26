// Tiny test helper: CHECK(cond) prints the failure and remembers it; main returns failures != 0.
#pragma once
#include <stdio.h>
static int g_failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); g_failures++; } } while (0)
