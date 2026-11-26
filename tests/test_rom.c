// ROM validation with synthetic data (the real ROM is never used by tests).
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/rom.h"

int main(void) {
    char err[256];
    size_t out;
    size_t n = ROM_SIZE + 512;
    uint8_t *buf = calloc(n, 1);

    // right size and title, wrong content: stops at the CRC check
    memcpy(buf + ROM_TITLE_OFFSET, ROM_TITLE, sizeof ROM_TITLE - 1);
    CHECK(rom_check(buf, ROM_SIZE, &out, err, sizeof err) == ROM_ERR_CRC);
    CHECK(out == ROM_SIZE && strstr(err, "CRC32"));

    // 512-byte copier header is stripped before checking (title now found at its shifted place)
    memmove(buf + 512, buf, ROM_SIZE);
    memset(buf, 0xAA, 512);
    CHECK(rom_check(buf, n, &out, err, sizeof err) == ROM_ERR_CRC);
    CHECK(out == ROM_SIZE);
    CHECK(!memcmp(buf + ROM_TITLE_OFFSET, ROM_TITLE, sizeof ROM_TITLE - 1));

    // wrong size
    CHECK(rom_check(buf, 1000, &out, err, sizeof err) == ROM_ERR_SIZE);
    CHECK(rom_check(buf, ROM_SIZE - 0x8000, &out, err, sizeof err) == ROM_ERR_SIZE);

    // right size, wrong title
    memset(buf + ROM_TITLE_OFFSET, 'x', 15);
    CHECK(rom_check(buf, ROM_SIZE, &out, err, sizeof err) == ROM_ERR_TITLE);

    // missing file
    uint8_t *img;
    CHECK(rom_load("/nonexistent/ogre.sfc", &img, &out, err, sizeof err) == ROM_ERR_OPEN);
    free(buf);
    return g_failures != 0;
}
