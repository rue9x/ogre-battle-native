#include <string.h>
#include "check.h"
#include "res/crc32.h"

int main(void) {
    CHECK(crc32_buf("", 0) == 0);
    CHECK(crc32_buf("123456789", 9) == 0xCBF43926u);
    CHECK(crc32_buf("a", 1) == 0xE8B7BE43u);
    // incremental update equals one-shot
    uint32_t c = crc32_update(0, "1234", 4);
    c = crc32_update(c, "56789", 5);
    CHECK(c == 0xCBF43926u);
    return g_failures != 0;
}
