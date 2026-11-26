#include "res/crc32.h"

static uint32_t tab[256];

uint32_t crc32_update(uint32_t crc, const void *data, size_t n) {
    if (!tab[1])
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t k = i;
            for (int j = 0; j < 8; j++) k = k & 1 ? 0xedb88320u ^ (k >> 1) : k >> 1;
            tab[i] = k;
        }
    const uint8_t *p = data;
    crc ^= 0xffffffffu;
    while (n--) crc = tab[(crc ^ *p++) & 0xff] ^ (crc >> 8);
    return crc ^ 0xffffffffu;
}
