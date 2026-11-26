// Text engine markup codec (engine at 00:E12B, see docs/TEXT.md; mirrors tools/textdump.py).
//
// Markup: printable ASCII $20-$7E as is except '{' '}', control codes as {NAME} or {NAME aa bb}
// (hex arguments, {NL} for $0D, {END} for $00), any other byte as {XX} (also {7B} and {7D} for the
// braces). Raw bytes outside $20-$7E (tabs, newlines, ...) are never produced and not accepted.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Number of argument bytes after control code 0..0x1F; -1 for other bytes.
int text_code_args(int code);
// Markup name of control code 0..0x1F (NULL for other bytes).
const char *text_code_name(int code);

// Bytes -> markup. Returns a malloc'd NUL-terminated string (NULL on out of memory). A $00 is written
// as {END}; a control code whose arguments run past len is written as {XX}.
char *text_markup_decode(const uint8_t *bytes, size_t len);

// Markup -> bytes (malloc'd with room for at least one byte more than *len; never NULL for an empty result). Accepts the code names and
// {XX}. On error returns NULL with a message in err (NULL is also returned for out of memory).
uint8_t *text_markup_encode(const char *markup, size_t *len, char *err, size_t errlen);

// Length in bytes of the string at img[start], including the terminating END ($00 outside of
// arguments, so $00 bytes inside arguments are fine). Returns 0 if it is not terminated before size
// or an argument runs past size.
size_t text_string_length(const uint8_t *img, size_t size, size_t start);
