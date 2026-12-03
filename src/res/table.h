// Data-driven tables: a schema describes where a table's values live in the program image;
// the installer decodes them to TSV (image -> text) and the game encodes TSV back (text -> image).
//
// All offsets are headerless image (ROM file) offsets. Entry id k of a numeric column is at
// offset + (k - 1) * stride (stride 0 = the value width), little-endian. A column may have fewer entries than the schema has
// rows; cells for the higher ids are empty and stay empty.
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef enum {
    COL_U8, COL_S8, COL_U16, COL_S16,
    COL_COLOR,  // SNES colour: 16-bit little-endian BGR555 (bits 0-4 red, 5-9 green, 10-14 blue, bit 15 must be 0).
                // TSV cell = #RRGGBB (uppercase), each 5-bit channel c shown as (c << 3) | (c >> 2); parsing
                // takes channel >> 3, so every exported cell round-trips. Numeric: same layout as COL_U16.
    COL_BITS,   // bit field in a 16-bit little-endian word: bits shift..shift+width-1 (columns .shift, .width).
                // TSV cell = decimal 0..2^width-1. Several COL_BITS columns may share one word (same offset
                // and stride); encoding changes only its own bits and keeps the rest. Layout as COL_U16.
    COL_TEXT,   // name stored as 16-bit pointer table + NUL-terminated string block
    COL_STRS,   // text without a pointer table: count NUL-terminated strings packed back to back from
                // block_start (the game finds string n by skipping n strings). Cell as COL_TEXT. A string cannot
                // grow: the strings must still fit [block_start, block_end); the rest stays zero.
    COL_LIST,   // list of ids (bytes 1..255): same storage as COL_TEXT; TSV cell = decimals, space-separated
    COL_MSG,    // text-engine message: like COL_TEXT but ends at the END control code (arguments may hold
                // $00), the cell is markup (res/textcodec.h) without the END, and a string that is the tail
                // of the previous one shares its bytes
    COL_SPRITES, // sprite-text label (the world-map location plaque): like COL_TEXT (16-bit pointer table + block),
                // but each entry is a list of OBJ pieces and the entries need not be stored in id order (they are
                // re-packed in their current address order). The pointer table is NOT owned by the table: it stays in the raw
                // image, because it carries that order (the encoder reads it from the image and rewrites it in place).
                // TSV cell: "@X tile:dx tile:dx ... tile" - X (and an
                // optional ,Y) is the start offset, each piece is a hex OBJ tile with the signed advance to the next
                // piece (the last piece has none). Stored as 00 X Y, then 89 tile16 dx dy per piece, 09 tile16 last.
    COL_INFO,   // read-only annotation written by the installer, ignored when encoding
} ColKind;

typedef struct TableColumn {
    const char *name;
    ColKind kind;
    uint32_t offset;       // numeric: entry for id 1. text: the pointer table (16-bit, one per id)
    int count;             // number of entries
    uint32_t stride;       // numeric only: bytes from one entry to the next (0 = packed). Several
                           // columns with the same stride describe an array of records.
    int upload;            // numeric only, optional: the cell is an audio upload id (OGRE-113): a mod may name the ids of
                           // the game's songs and the added song, 2 also allows 255 (keep the running song)
    const char *(*check)(long v); // numeric only, optional: returns NULL when a mod may write v, else why not (error text)
    int shift, width;      // COL_BITS only: lowest bit and number of bits (shift + width <= 16)
    const uint32_t *offsets; // numeric only, optional: start of the record for each id (count
                             // entries); the entry is at offsets[id - 1] + offset. For record
                             // lists that are not evenly spaced.
    // text, list and message columns only. A pointer p refers to image offset bank_base + (p - 0x8000). The strings
    // occupy [block_start, block_end), packed in id order, each followed by a NUL.
    uint32_t bank_base, block_start, block_end;
    uint32_t max_len;      // text columns, optional: longest string a mod may write (bytes, without the NUL); 0 = no limit
    // info columns only (may be NULL = always empty): write the cell text for id.
    void (*info)(const uint8_t *img, size_t size, int id, char *out, size_t outlen);
} TableColumn;

typedef struct {
    const char *name;          // also the TSV file stem
    int rows;
    const TableColumn *cols;
    int ncols;
    // Optional names a mod may use instead of numbers (OGRE-98): col_alias[i] is another header for cols[i] (NULL = none),
    // row_alias[id - 1] another id cell for row id. Both arrays are NULL or full length; export stays numeric.
    const char *const *col_alias;
    const char *const *row_alias;
} TableSchema;

typedef struct { uint32_t offset, len; } TableRange;

// Image bytes that the schema owns (and that the installer cuts out of the raw regions), sorted
// by offset with touching runs merged. Writes up to max ranges to out and returns the number
// needed (or -1 when out of memory).
int table_ranges(const TableSchema *s, TableRange *out, int max);

// Decode the table from img into TSV text. *out is malloc'd and NUL-terminated (free it).
// Fails if the schema does not fit the image or a text column does not have the packed layout
// that encoding reproduces (so an install never produces a table that cannot round-trip).
int table_decode(const TableSchema *s, const uint8_t *img, size_t size, char **out, size_t *len,
                 char *err, size_t errlen);

// Encode TSV text into img. fname is used in error messages (file:line: ...).
//   overlay = 0: a complete table (every id, every column); anything missing is an error.
//   overlay = 1: a partial table (id plus any columns and rows); only the given cells are
//                written, empty cells are skipped. Text and list columns are re-packed from the image's
//                current strings with the given ones replaced.
// On error img may be partly modified: apply to a copy if that matters.
int table_encode(const TableSchema *s, const char *text, const char *fname, uint8_t *img, size_t size,
                 int overlay, char *err, size_t errlen);

// Optional observer (mod check, OGRE-65): called by table_encode for every cell that is written (non-empty, id and
// column valid), with the text line of the row. NULL = off.
extern void (*g_table_touch)(const TableSchema *s, long id, const TableColumn *c, int line);

// Schema registry (src/res/schemas.c).
const TableSchema *const *schemas_all(int *count);
const TableSchema *schema_find(const char *name);

// Text cell escapes: bytes outside printable ASCII 0x20..0x7E, plus '{', '}' and a space at either
// end, are written as {XX}. Exposed for tests.
char *table_text_escape(const uint8_t *s, size_t n);   // malloc'd, NUL-terminated
// Parse a cell into bytes (no NUL allowed). Returns 0, or -1 with a message in err.
// Parse a sprite-text cell (`@X tile:dx ... tile`) into bytes; out needs 3 + 5 * pieces bytes (2 * strlen(cell) + 8 is plenty).
int table_sprites_parse(const char *cell, uint8_t *out, size_t *n, char *err, size_t errlen);
int table_text_unescape(const char *cell, uint8_t *out, size_t *n, size_t outcap, char *err, size_t errlen);

// Text-engine string (bytes without the END) -> TSV cell as in message columns: markup, a space at
// either end written as {20}. malloc'd, NULL on out of memory.
char *table_msg_cell(const uint8_t *s, size_t l);
