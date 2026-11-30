#include "res/sprites.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/gfx.h"
#include "res/lzblock.h"

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

static int g_sheet_extra[SPRITES_NSHEETS];   // 1 + added block index, 0 = not defined
static uint8_t g_map_def[SPRITES_MAP_NSLOTS];

void sprites_reset(void) {
    lzblock_extra_reset();
    memset(g_sheet_extra, 0, sizeof g_sheet_extra);
    memset(g_map_def, 0, sizeof g_map_def);
}

int sprites_sheet_defined(int id) {
    return id >= SPRITES_FIRST_SHEET && id < SPRITES_FIRST_SHEET + SPRITES_NSHEETS && g_sheet_extra[id - SPRITES_FIRST_SHEET];
}
int sprites_map_defined(int slot) {
    return slot >= SPRITES_MAP_FIRST && slot <= SPRITES_MAP_LAST && g_map_def[slot - SPRITES_MAP_FIRST];
}
int sprites_any_sheet(void) {
    for (int i = 0; i < SPRITES_NSHEETS; i++) if (g_sheet_extra[i]) return 1;
    return 0;
}

int sprites_sheet_pointer(int id, uint32_t *bank, uint32_t *addr) {
    if (!sprites_sheet_defined(id)) return -1;
    size_t off;
    if (lzblock_extra_offset(g_sheet_extra[id - SPRITES_FIRST_SHEET] - 1, &off) != 0) return -1;
    *bank = (uint32_t)(off >> 15);
    *addr = 0x8000u | (uint32_t)(off & 0x7FFF);
    return 0;
}

// Width and height of a PNG from its IHDR. 0, or -1 when it is not a PNG.
static int png_size(const uint8_t *png, size_t len, int *w, int *h) {
    if (len < 33 || memcmp(png, "\x89PNG\r\n\x1a\n", 8) != 0) return -1;
    *w = (int)((uint32_t)png[16] << 24 | (uint32_t)png[17] << 16 | (uint32_t)png[18] << 8 | png[19]);
    *h = (int)((uint32_t)png[20] << 24 | (uint32_t)png[21] << 16 | (uint32_t)png[22] << 8 | png[23]);
    return 0;
}

int sprites_apply_sheet(uint8_t **img, size_t *size, int id, const uint8_t *png, size_t pnglen, const char *label,
                        char *err, size_t errlen) {
    int w, h;
    if (id < SPRITES_FIRST_SHEET || id >= SPRITES_FIRST_SHEET + SPRITES_NSHEETS) {
        seterr(err, errlen, "%s: sheet id must be in %d..%d (0..49 are the game's own sheets, see [graphics])", label,
               SPRITES_FIRST_SHEET, SPRITES_FIRST_SHEET + SPRITES_NSHEETS - 1);
        return -1;
    }
    if (png_size(png, pnglen, &w, &h) != 0) { seterr(err, errlen, "%s: not a PNG file", label); return -1; }
    if (w != 128 || h < SPRITES_SHEET_MIN_H || h > SPRITES_SHEET_MAX_H || h % 8) {
        seterr(err, errlen, "%s: image is %dx%d, a battle sheet is 128 wide and %d..%d high (a multiple of 8)", label, w, h,
               SPRITES_SHEET_MIN_H, SPRITES_SHEET_MAX_H);
        return -1;
    }
    GfxBlock g = { "sprite sheet", -1, 0, GFX_4BPP, (uint32_t)(w / 8 * (h / 8) * 32), GFX_PAL_NONE, 0, 0 };
    uint8_t *px = NULL, *tiles = NULL;
    int pw, ph, rc = -1;
    char e[300];
    if (gfx_png_pixels(&g, *img, *size, png, pnglen, label, &px, &pw, &ph, err, errlen) != 0) return -1;
    if (pw != w || ph != h) { seterr(err, errlen, "%s: image size does not match its header", label); goto done; }
    tiles = malloc(g.size);
    if (!tiles) { seterr(err, errlen, "out of memory"); goto done; }
    if (gfx_image_to_tiles(&g, px, tiles, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); goto done; }
    char what[700];
    snprintf(what, sizeof what, "%s: sprite sheet %d", label, id);
    int *slot = &g_sheet_extra[id - SPRITES_FIRST_SHEET];
    if (*slot) {
        rc = lzblock_store(img, size, LZREF_EXTRA(*slot - 1), tiles, g.size, what, err, errlen);
    } else {
        int k = lzblock_extra_add(img, size, tiles, g.size, what, err, errlen);
        if (k >= 0) { *slot = k + 1; rc = 0; }
    }
done:
    free(px);
    free(tiles);
    return rc;
}

int sprites_apply_map(uint8_t **img, size_t *size, int slot, const uint8_t *png, size_t pnglen, const char *label,
                      char *err, size_t errlen) {
    int w, h;
    if (slot < SPRITES_MAP_FIRST || slot > SPRITES_MAP_LAST) {
        seterr(err, errlen, "%s: map sprite must be in %d..%d (the values below are the game's own sprites)", label,
               SPRITES_MAP_FIRST, SPRITES_MAP_LAST);
        return -1;
    }
    if (png_size(png, pnglen, &w, &h) != 0) { seterr(err, errlen, "%s: not a PNG file", label); return -1; }
    if (w != 16 || h != 16) { seterr(err, errlen, "%s: image is %dx%d, a map sprite is 16x16", label, w, h); return -1; }
    size_t s = (size_t)slot - 1, tile = (s & 0xF8) << 2 | (s & 7) << 1, off = SPRITES_MAP_SHEET_OFFSET + tile * 32;
    if (off + 0x200 + 64 > *size) { seterr(err, errlen, "%s: image too small for the map sprite sheet", label); return -1; }
    if (!g_map_def[slot - SPRITES_MAP_FIRST]) {
        for (int i = 0; i < 64; i++) {
            if ((*img)[off + i] || (*img)[off + 0x200 + i]) {
                seterr(err, errlen, "%s: the map sprite sheet is not empty at sprite %d (a changed image?)", label, slot);
                return -1;
            }
        }
    }
    // a strip of the four 8x8 tiles in the order of the sheet: top left, top right, bottom left, bottom right
    GfxBlock g = { "map sprite", -1, 0, GFX_4BPP, 128, GFX_PAL_NONE, 0, 0 };
    uint8_t *px = NULL, quad[32 * 8], tiles[128];
    int pw, ph;
    char e[300];
    if (gfx_png_pixels(&g, *img, *size, png, pnglen, label, &px, &pw, &ph, err, errlen) != 0) return -1;
    if (pw != 16 || ph != 16) { free(px); seterr(err, errlen, "%s: image size does not match its header", label); return -1; }
    for (int t = 0; t < 4; t++)
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++) quad[y * 32 + t * 8 + x] = px[((t >> 1) * 8 + y) * 16 + (t & 1) * 8 + x];
    free(px);
    if (gfx_image_to_tiles(&g, quad, tiles, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); return -1; }
    memcpy(*img + off, tiles, 64);
    memcpy(*img + off + 0x200, tiles + 64, 64);
    g_map_def[slot - SPRITES_MAP_FIRST] = 1;
    return 0;
}

int sprites_check_classes(const ClassExt *x, char *err, size_t errlen) {
    for (int i = 0; i < x->n; i++) {
        if (x->has_own[CLASSEXT_OWN_SPRITE][i]) {
            int v = x->own[CLASSEXT_OWN_SPRITE][i];
            if (v >= SPRITES_FIRST_SHEET && !sprites_sheet_defined(v)) {
                seterr(err, errlen, "%s: sprite %d is not defined (no [sprite_sheet] id = %d in any mod)", x->src[i], v, v);
                return -1;
            }
        }
        if (x->has_own[CLASSEXT_OWN_MAPSPRITE][i]) {
            int v = x->own[CLASSEXT_OWN_MAPSPRITE][i];
            if (v >= SPRITES_MAP_FIRST && !sprites_map_defined(v)) {
                seterr(err, errlen, "%s: map_sprite %d is not defined (no [map_sprite] slot = %d in any mod)", x->src[i], v, v);
                return -1;
            }
        }
    }
    return 0;
}
