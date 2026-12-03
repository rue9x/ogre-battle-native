// The sidecar of the mods (OGRE-129): entries per slot, text format, unknown versions, limits.
#include <string.h>
#include "check.h"
#include "res/modsave.h"

int main(void) {
    int v;
    modsave_reset();
    CHECK(!modsave_slot_used(0));
    CHECK(!modsave_get(0, "a.b", &v));
    CHECK(modsave_put(0, "new_stage.played", 3));
    CHECK(modsave_put(2, "new_stage.30.cleared", 1));
    CHECK(modsave_put(0, "new_stage.played", 4));          // replaces
    CHECK(modsave_get(0, "new_stage.played", &v) && v == 4);
    CHECK(modsave_slot_used(0) && !modsave_slot_used(1) && modsave_slot_used(2));
    CHECK(!modsave_put(3, "x", 1) && !modsave_put(-1, "x", 1));
    CHECK(!modsave_put(0, "bad key", 1) && !modsave_put(0, "", 1));

    char buf[1024];
    size_t n = modsave_format(buf, sizeof buf);
    CHECK(n && n == strlen(buf));
    CHECK(!strncmp(buf, "ogre-mods 1\n", 12));
    CHECK(strstr(buf, "slot 0 new_stage.played 4\n") && strstr(buf, "slot 2 new_stage.30.cleared 1\n"));
    char small[8];
    CHECK(modsave_format(small, sizeof small) == 0);       // too small

    unsigned h = modsave_hash();
    modsave_reset();
    CHECK(modsave_hash() != h && !modsave_slot_used(0));
    CHECK(modsave_parse(buf));                             // round trip
    CHECK(modsave_hash() == h);
    CHECK(modsave_get(2, "new_stage.30.cleared", &v) && v == 1);

    // unknown version or no header: refused, nothing changed
    CHECK(!modsave_parse("ogre-mods 2\nslot 0 a 1\n"));
    CHECK(!modsave_parse("slot 0 a 1\n"));
    CHECK(modsave_hash() == h);
    // bad lines are skipped, unknown keys are kept, CRLF is fine
    CHECK(modsave_parse("ogre-mods 1\r\nslot 1 other.key -5\r\nnonsense\r\nslot 9 a 1\r\nslot 1 b 2\r\n"));
    CHECK(modsave_get(1, "other.key", &v) && v == -5);
    CHECK(modsave_get(1, "b", &v) && v == 2);
    CHECK(!modsave_slot_used(0) && !modsave_slot_used(2));
    // the slot is limited
    modsave_clear_slot(1);
    char k[16];
    int ok = 1;
    for (int i = 0; i < MODSAVE_MAX; i++) { snprintf(k, sizeof k, "k%d", i); ok &= modsave_put(1, k, i); }
    CHECK(ok && !modsave_put(1, "extra", 1));
    return g_failures != 0;
}
