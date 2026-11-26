// Minimal INI parser. Sections may repeat ([region] appears many times), so the result is an
// ordered list of sections rather than a map. Syntax: "[name]", "key = value", and comments
// starting with ';' or '#' (a whole line, or after whitespace at the end of a line).
#pragma once
#include <stddef.h>

typedef struct { char *key, *value; } IniPair;
typedef struct {
    char *name;      // "" for keys that appear before any [section]
    int line;        // line of the header, for error messages
    IniPair *pairs;
    int npairs;
} IniSection;
typedef struct { IniSection *sections; int nsections; } Ini;

// Return 0 on success; on failure write a message (with line number) to err and return -1.
int ini_parse(Ini *ini, const char *text, char *err, size_t errlen);
int ini_load(Ini *ini, const char *path, char *err, size_t errlen);
void ini_free(Ini *ini);
// First value for key in a section, or NULL.
const char *ini_get(const IniSection *s, const char *key);
