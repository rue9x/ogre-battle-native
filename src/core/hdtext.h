// Optional HD font (OGRE-123): the PPU notes where the game draws glyphs of its system font, the
// platform layer draws a higher-resolution font over them. The notes are passive: they never change
// the framebuffer or any game state, so state hashes are the same with the option on or off.
#pragma once
#include <stdint.h>

#define HD_MAX_CELLS 2048

typedef struct {
    uint8_t x, y;      // screen position of the top-left pixel of the 8x8 tile
    uint8_t ch;        // character code of the game's text engine (tile number in the system font)
    uint8_t px[64];    // colour index (0..15) of each tile pixel, row by row
} HdCell;

extern int g_hd_text;  // 1 = collect cells while rendering

// Reference tiles: the 4096 byte 2bpp system font (256 tiles). A BG tile that has the same pixels as the
// tile of one of `chars` (codes '!'..'Z' only; the game's code is the ASCII code) is reported as that character.
void ppu_hd_set_font(const uint8_t *font_2bpp, const char *chars);
// Cells of the frame rendered last (lines 1..224); valid until the next frame starts.
int ppu_hd_cells(const HdCell **cells);
