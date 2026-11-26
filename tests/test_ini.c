#include <string.h>
#include "check.h"
#include "res/ini.h"

int main(void) {
    const char *text =
        "; leading comment\n"
        "# another\n"
        "\n"
        "[pack]   ; trailing comment\n"
        "format = 1\n"
        "  source_crc32=ACFDB7B8   # inline\n"
        "[region]\n"
        "file = code/000000.bin\n"
        "offset = 0x000000\n"
        "[region]\n"
        "file = code/008000.bin\r\n"
        "offset = 0x008000";   // no final newline
    Ini ini;
    char err[128];
    CHECK(ini_parse(&ini, text, err, sizeof err) == 0);
    CHECK(ini.nsections == 3);
    CHECK(!strcmp(ini.sections[0].name, "pack"));
    CHECK(!strcmp(ini_get(&ini.sections[0], "format"), "1"));
    CHECK(!strcmp(ini_get(&ini.sections[0], "source_crc32"), "ACFDB7B8"));
    CHECK(ini_get(&ini.sections[0], "nope") == NULL);
    CHECK(!strcmp(ini.sections[1].name, "region") && !strcmp(ini.sections[2].name, "region"));
    CHECK(!strcmp(ini_get(&ini.sections[1], "file"), "code/000000.bin"));
    CHECK(!strcmp(ini_get(&ini.sections[2], "file"), "code/008000.bin"));
    CHECK(!strcmp(ini_get(&ini.sections[2], "offset"), "0x008000"));
    CHECK(ini.sections[2].line == 10);
    ini_free(&ini);

    CHECK(ini_parse(&ini, "[broken\nx=1\n", err, sizeof err) == -1 && strstr(err, "line 1"));
    CHECK(ini_parse(&ini, "[a]\njust text\n", err, sizeof err) == -1 && strstr(err, "line 2"));
    CHECK(ini_parse(&ini, "[a]\n= v\n", err, sizeof err) == -1);

    CHECK(ini_parse(&ini, "k = v\n[s]\n", err, sizeof err) == 0);   // key before any section
    CHECK(ini.nsections == 2 && !strcmp(ini.sections[0].name, "") && !strcmp(ini_get(&ini.sections[0], "k"), "v"));
    ini_free(&ini);
    return g_failures != 0;
}
