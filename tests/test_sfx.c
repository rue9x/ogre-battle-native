// Sound effect text (res/song.h sfx_*), the effect block in an upload chain (res/sfx.h) and the [sfx] mod
// section. Synthetic data, no ROM.
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "mod/mod.h"
#include "res/audio.h"
#include "res/fsutil.h"
#include "res/sfx.h"
#include "res/song.h"

#define IMG 0x180000u
#define CHAIN 0x60212u   // where upload chain 0 is placed in the synthetic image (bank 0x0C, word 0x8212)
#define BLEN 0x400u      // length of the effect block

static uint8_t blk[BLEN];
static int cur;
#define B(x) (blk[cur++] = (uint8_t)(x))
#define W(x) (B((x) & 255), B((x) >> 8))
#define AT(addr) ((addr) - SFX_BASE)
#define PUT16(addr, v) (blk[AT(addr)] = (uint8_t)(v), blk[AT(addr) + 1] = (uint8_t)((v) >> 8))

// Layout: tables 1E00..1F3D, then records and tracks.
enum { R_ONE = 0x1F3E, R_NONE = 0x1F42, R_FOUR = 0x1F44, R_THREE = 0x1F4C, T_A = 0x1F56, T_B = 0x1F67, T_C = 0x1F74, T_D = 0x1F77 };

static void build(void) {
    memset(blk, 0, sizeof blk);
    PUT16(0x1E00, R_ONE);                 // id 01
    PUT16(0x1E00 + 2 * (0x6C - 1), R_FOUR);   // id 6C
    PUT16(0x1E00 + 2 * (0x7F - 1), R_NONE);   // id 7F
    PUT16(0x1F00, R_THREE);               // id 80
    PUT16(0x1F00 + 2 * (0x9E - 0x80), R_ONE); // id 9E shares a record with id 01
    cur = (int)AT(R_ONE);
    W(T_A); W(0);                          // record with one track
    W(0);                                  // record with no track (R_NONE = 1F42)
    W(T_A); W(T_B); W(T_C); W(T_D);        // four tracks, no terminator (R_FOUR = 1F44)
    W(T_A); W(T_C); W(T_D); W(0);          // three tracks (R_THREE = 1F4C)
    B(0xAA); B(0xBB);                      // two bytes no item covers (1F54)
    cur = (int)AT(T_A);
    B(0xFB); B(0x06); B(0x0E);             // pan_flag
    B(0xE0); B(0x14); B(0x03); B(0x72); B(0xB0); B(0x0C); B(0xC8); B(0xC9); B(0xCA);
    B(0xEF); W(T_C); B(2);                 // call
    B(0);
    cur = (int)AT(T_B);
    B(0xE0); B(0x21); B(0x05); B(0x90); B(0xFE); B(0xED); B(0x40);
    B(0xFD); W(T_C); W(T_D); B(0);         // flag_call to two tracks
    cur = (int)AT(T_C);
    B(0x0A); B(0x80); B(0);
    cur = (int)AT(T_D);
    B(0x0A); B(0x84); B(0);
}

static char *text_of(char *err) {
    char *t = NULL;
    if (sfx_to_text(blk, BLEN, &t, err, 400) != 0) return NULL;
    return t;
}

static void test_roundtrip(void) {
    char err[400];
    build();
    char *t = text_of(err);
    CHECK(t != NULL);
    if (!t) { fprintf(stderr, "%s\n", err); return; }
    CHECK(strstr(t, "base 1E00\nsfx 01 L1F3E\nsfx 6C L1F44\nsfx 7F L1F42\nsfx 80 L1F4C\nsfx 9E L1F3E\n"));
    CHECK(strstr(t, "L1F3E:\n  record L1F56\n") && strstr(t, "L1F42:\n  record\n"));
    CHECK(strstr(t, "  record L1F56 L1F67 L1F74 L1F77\n") && strstr(t, "  record L1F56 L1F74 L1F77\n"));
    CHECK(strstr(t, "  pan_flag 06 0E\n") && strstr(t, "  flag_call L1F74 L1F77\n") && strstr(t, "  call L1F74 02\n"));
    CHECK(strstr(t, "  cmd_FE\n") && strstr(t, "  db AA BB\n"));
    uint8_t *d;
    size_t dl;
    CHECK(sfx_from_text(t, BLEN, &d, &dl, "t.txt", err, sizeof err) == 0);
    CHECK(d && dl <= BLEN && !memcmp(d, blk, dl));
    for (size_t i = dl; d && i < BLEN; i++) CHECK(blk[i] == 0);   // the rest of the block is zero
    free(d);

    // moving an id to another record and changing a note
    {
        char *t2 = strdup(t);
        char *p = strstr(t2, "sfx 6C L1F44");
        CHECK(p != NULL);
        memcpy(p, "sfx 6C L1F3E", 12);
        CHECK(sfx_from_text(t2, BLEN, &d, &dl, "t.txt", err, sizeof err) == 0);
        CHECK(d && d[AT(0x1E00) + 2 * (0x6C - 1)] == (R_ONE & 255) && d[AT(0x1E00) + 2 * (0x6C - 1) + 1] == R_ONE >> 8);
        free(d); free(t2);
    }
    // an id left out is unused (0000), a '-' too
    {
        char *t2 = strdup(t);
        char *p = strstr(t2, "sfx 01 L1F3E");
        memcpy(p, "sfx 01 -    ", 12);
        CHECK(sfx_from_text(t2, BLEN, &d, &dl, "t.txt", err, sizeof err) == 0);
        CHECK(d && d[0] == 0 && d[1] == 0);
        free(d); free(t2);
    }
    free(t);
}

static int fails(const char *text, size_t limit, const char *want) {
    char err[400];
    uint8_t *d;
    size_t dl;
    int r = sfx_from_text(text, limit, &d, &dl, "e.txt", err, sizeof err);
    if (r == 0) { free(d); return 0; }
    if (!strstr(err, want)) fprintf(stderr, "wanted '%s' in '%s'\n", want, err);
    return strstr(err, want) != NULL;
}

static void test_errors(void) {
    char err[400];
    const char *ok = "base 1E00\nsfx 01 A\nA:\n  record T\nT:\n  len 05\n  note c4\n  end\n";
    uint8_t *d;
    size_t dl;
    CHECK(sfx_from_text(ok, BLEN, &d, &dl, "e.txt", err, sizeof err) == 0 && dl == SFX_TABLE_BYTES + 2 + 2 + 3);
    CHECK(d && d[0] == (SFX_BASE + SFX_TABLE_BYTES) % 256 && d[1] == (SFX_BASE + SFX_TABLE_BYTES) / 256);
    CHECK(d && d[SFX_TABLE_BYTES] == (SFX_BASE + SFX_TABLE_BYTES + 4) % 256);   // record points at the track after it
    free(d);
    CHECK(fails("sfx 01 A\nsfx 01 A\nA:\n record\n", BLEN, "e.txt:2: sfx 01 is given twice"));
    CHECK(fails("sfx 00 A\nA:\n record\n", BLEN, "e.txt:1: 00 is out of range"));
    CHECK(fails("sfx 9F A\nA:\n record\n", BLEN, "e.txt:1: 9F is out of range"));
    CHECK(fails("sfx 01 A\n", BLEN, "unknown label A"));
    CHECK(fails("sfx 01\n", BLEN, "sfx needs a hex id"));
    CHECK(fails("A:\n record A A A A A\n", BLEN, "record takes 0 to 4"));
    CHECK(fails("lists A\nA:\n end\n", BLEN, "'lists' is for songs"));
    CHECK(fails("A:\n  cmd_FD\n  end\n", BLEN, "flag_call"));
    CHECK(fails("A:\n  flag_call A\n", BLEN, "flag_call needs two track labels"));
    CHECK(fails("A:\n  record\n", BLEN, "no sound effect data") == 0);   // a record alone is data
    CHECK(fails("base 1E00\n", BLEN, "no sound effect data"));
    CHECK(fails("A:\n  db 01\nbase 1E00\n", BLEN, "base must come before the data"));
    // size: the text must fit in the block
    {
        char big[12000];
        strcpy(big, "sfx 01 A\nA:\n  record T\nT:\n");
        for (int i = 0; i < 800; i++) strcat(big, "  note c4\n");
        strcat(big, "  end\n");
        CHECK(fails(big, BLEN, "larger than 1024 bytes"));
        CHECK(fails(big, 0x20, "bad sound effect data size"));
    }
    // songs reject the sound effect items
    CHECK(song_from_text("record A\n", SONG_BASE, &d, &dl, "s.txt", err, sizeof err) == -1 && strstr(err, "not songs"));
    // data that cannot be a table or record
    {
        uint8_t bad[BLEN];
        char *t;
        memset(bad, 0, sizeof bad);
        bad[0] = 0x3E; bad[1] = 0x1F;
        bad[AT(0x1F3E)] = 0x01;   // record whose pointer has a zero high byte and nonzero low byte
        CHECK(sfx_to_text(bad, BLEN, &t, err, sizeof err) == -1 && strstr(err, "not 0000"));
        memset(bad, 0, sizeof bad);
        bad[0xFE] = 1;
        CHECK(sfx_to_text(bad, BLEN, &t, err, sizeof err) == -1 && strstr(err, "spare table word"));
        CHECK(sfx_to_text(bad, 0x20, &t, err, sizeof err) == -1 && strstr(err, "shorter"));
    }
}

// ---- the block in an image, installer export, [sfx] ----
static uint8_t *make_image(void) {
    uint8_t *img = calloc(1, IMG);
    // audio upload table entry 0 -> 0C:8212
    img[AUDIO_UPLOAD_TABLE] = 0x12; img[AUDIO_UPLOAD_TABLE + 1] = 0x82; img[AUDIO_UPLOAD_BANKS] = 0x0C;
    size_t p = CHAIN;
    img[p++] = 0x10; img[p++] = 0; img[p++] = 0x00; img[p++] = 0x18;   // 0x10 bytes at 1800
    memset(img + p, 0x55, 0x10);
    p += 0x10;
    img[p++] = BLEN & 255; img[p++] = BLEN >> 8; img[p++] = 0x00; img[p++] = 0x1E;
    memcpy(img + p, blk, BLEN);
    p += BLEN;
    img[p++] = 0x08; img[p++] = 0; img[p++] = 0x00; img[p++] = 0x50;   // the next block (samples) must stay put
    memset(img + p, 0x77, 8);
    return img;
}

static void test_image(const char *argv0) {
    char err[600], root[300], p[400];
    build();
    uint8_t *img = make_image(), *orig = make_image();
    size_t off, len;
    CHECK(audio_chain_block(img, IMG, 0, 0x1E00, &off, &len, err, sizeof err) == 0 && len == BLEN && off == CHAIN + 4 + 0x10 + 4);
    CHECK(audio_chain_block(img, IMG, 0, 0x1234, &off, &len, err, sizeof err) == -1 && strstr(err, "no block at ARAM 1234"));
    CHECK(audio_chain_block(img, IMG, 40, 0x1E00, &off, &len, err, sizeof err) == -1);

    snprintf(root, sizeof root, "%s.tmp", argv0);
    fs_rmtree(root);
    CHECK(sfx_write_pack(root, img, IMG, err, sizeof err) == 0);
    snprintf(p, sizeof p, "%s/audio/sfx.txt", root);
    uint8_t *f;
    size_t fl;
    CHECK(fs_read_file(p, &f, &fl) == 0 && fl > 100 && strstr((char *)f, "sfx 6C L1F44"));
    // the exported text applies without changing a byte
    CHECK(f && sfx_apply_text(img, IMG, (char *)f, "sfx.txt", err, sizeof err) == 0 && !memcmp(img, orig, IMG));
    free(f);

    // an edit: a longer effect, rest zero filled, neighbours untouched
    const char *t = "base 1E00\nsfx 05 A\nA:\n  record T\nT:\n  note c4\n  end\n";
    CHECK(sfx_apply_text(img, IMG, t, "e.txt", err, sizeof err) == 0);
    CHECK(img[off + 10] == 0 && !memcmp(img + off + SFX_TABLE_BYTES + 4, "\xA4\x00", 2) && img[off + 8] == 0x3E);
    size_t i;
    for (i = SFX_TABLE_BYTES + 6; i < BLEN; i++) CHECK(img[off + i] == 0);
    CHECK(!memcmp(img, orig, off) && !memcmp(img + off + BLEN, orig + off + BLEN, 20));   // everything else stays
    // an error leaves the image alone
    memcpy(img, orig, IMG);
    CHECK(sfx_apply_text(img, IMG, "sfx 01 X\n", "bad.txt", err, sizeof err) == -1 && strstr(err, "bad.txt:1:") && strstr(err, "unknown label X"));
    CHECK(!memcmp(img, orig, IMG));

    // [sfx] in a mod
    snprintf(p, sizeof p, "%s/m", root);
    fs_mkdir_p(p);
    FILE *fp;
#define WRITE(name, txt) do { snprintf(p, sizeof p, "%s/m/%s", root, name); fp = fopen(p, "wb"); fputs(txt, fp); fclose(fp); } while (0)
    WRITE("e.txt", t);
    WRITE("mod.ini", "[mod]\nname = Sfx\n[sfx]\nfile = e.txt\n");
    size_t size = IMG;
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == 0);
    CHECK(img[off + 8] == 0x3E && img[off + 10] == 0);
    WRITE("mod.ini", "[sfx]\n");
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "[sfx] needs 'file'"));
    WRITE("e.txt", "sfx 01 A\nA:\n  record\n  bogus\n");
    WRITE("mod.ini", "[sfx]\nfile = e.txt\n");
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "e.txt:4:") && strstr(err, "unknown command"));
    fs_rmtree(root);
    free(img); free(orig);
}

int main(int argc, char **argv) {
    (void)argc;
    test_roundtrip();
    test_errors();
    test_image(argv[0]);
    return g_failures != 0;
}
