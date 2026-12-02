#include "res/attackname.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/lzblock.h"

int g_attackname_extra;
uint32_t g_attackname_len;

void attackname_reset(void) {
    g_attackname_extra = 0;
    g_attackname_len = 0;
}

uint32_t attackname_address(void) {
    size_t off;
    if (!g_attackname_extra || lzblock_extra_offset(g_attackname_extra - 1, &off) != 0) return 0;
    off += 4;                                       // the strings follow the 4-byte block header
    return ((uint32_t)(off >> 15) << 16) | 0x8000u | (uint32_t)(off & 0x7FFF);
}

int attackname_apply(const TableSchema *s, const char *text, const char *label, uint8_t **img, size_t *size, char *err,
                     size_t errlen) {
    const TableColumn *code = &s->cols[0], *name = &s->cols[1];
    uint32_t orig = name->block_end - name->block_start, wide = (uint32_t)name->count * (ATTACKNAME_MAX_LEN + 1);
    if (name->block_start + wide > *size) { snprintf(err, errlen, "%s: image too small for the attack names", label); return -1; }
    // Encode into a copy where the block is as wide as the longest allowed names, so that the packing code is the one of
    // every other string table; the copy holds the names of the earlier mods, wherever they are stored.
    uint8_t *tmp = malloc(*size);
    if (!tmp) { snprintf(err, errlen, "out of memory"); return -1; }
    memcpy(tmp, *img, *size);
    if (g_attackname_extra) {
        size_t off;
        if (lzblock_extra_offset(g_attackname_extra - 1, &off) != 0) { free(tmp); snprintf(err, errlen, "%s: lost the added name block", label); return -1; }
        memcpy(tmp + name->block_start, *img + off + 4, g_attackname_len);
    }
    TableColumn cols[2] = { *code, *name };
    cols[1].block_end = name->block_start + wide;
    TableSchema ws = *s;
    ws.cols = cols;
    int rc = table_encode(&ws, text, label, tmp, *size, 1, err, errlen);
    if (rc == 0) {
        uint32_t total = 0;
        for (int k = 0; k < name->count; k++) total += (uint32_t)strlen((char *)tmp + name->block_start + total) + 1;
        memcpy(*img + code->offset, tmp + code->offset, (size_t)code->count);
        if (total <= orig) {
            memcpy(*img + name->block_start, tmp + name->block_start, orig);   // zero padded as table_encode does
            g_attackname_extra = 0;
        } else {
            int k = lzblock_extra_add_raw(img, size, tmp + name->block_start, total, label, err, errlen);
            if (k < 0) rc = -1;
            else {
                g_attackname_extra = k + 1;
                g_attackname_len = total;
            }
        }
    }
    free(tmp);
    return rc;
}
