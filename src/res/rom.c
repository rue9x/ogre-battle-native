#include "res/rom.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/crc32.h"

RomStatus rom_check(uint8_t *buf, size_t n, size_t *out_size, char *err, size_t errlen) {
    if (n % 0x8000 == 512) {   // copier header
        memmove(buf, buf + 512, n - 512);
        n -= 512;
    }
    *out_size = n;
    if (n != ROM_SIZE) {
        snprintf(err, errlen, "wrong file size: %zu bytes (expected %u). This is not Ogre Battle (USA)", n, ROM_SIZE);
        return ROM_ERR_SIZE;
    }
    if (memcmp(buf + ROM_TITLE_OFFSET, ROM_TITLE, sizeof ROM_TITLE - 1) != 0) {
        snprintf(err, errlen, "internal title is not '%s'. This is not Ogre Battle (USA)", ROM_TITLE);
        return ROM_ERR_TITLE;
    }
    uint32_t crc = crc32_buf(buf, n);
    if (crc != ROM_CRC32) {
        snprintf(err, errlen, "CRC32 mismatch: %08X (expected %08X). The ROM is modified, damaged, or another revision",
                 crc, ROM_CRC32);
        return ROM_ERR_CRC;
    }
    return ROM_OK;
}

RomStatus rom_load(const char *path, uint8_t **out, size_t *size, char *err, size_t errlen) {
    FILE *f = fopen(path, "rb");
    if (!f) { snprintf(err, errlen, "cannot open %s", path); return ROM_ERR_OPEN; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    // Refuse absurd sizes before allocating; a real ROM is ~1.5 MB.
    if (n < 0 || n > 64 * 1024 * 1024) {
        fclose(f);
        snprintf(err, errlen, "%s: wrong file size. This is not Ogre Battle (USA)", path);
        return ROM_ERR_SIZE;
    }
    uint8_t *buf = malloc(n ? n : 1);
    if (!buf) { fclose(f); snprintf(err, errlen, "out of memory"); return ROM_ERR_NOMEM; }
    if (fread(buf, 1, n, f) != (size_t)n) {
        fclose(f); free(buf);
        snprintf(err, errlen, "cannot read %s", path);
        return ROM_ERR_READ;
    }
    fclose(f);
    RomStatus st = rom_check(buf, n, size, err, errlen);
    if (st != ROM_OK) { free(buf); return st; }
    *out = buf;
    return ROM_OK;
}
