// Song text (res/song.h): export/import round trip, edits and errors; songs in the image (res/music.h),
// audio table relocation in lzblock and the [song] mod section. Synthetic data, no ROM.
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "mod/mod.h"
#include "res/fsutil.h"
#include "res/lz.h"
#include "res/lzblock.h"
#include "res/music.h"
#include "res/song.h"

#define IMG 0x180000u

static unsigned rng = 12345;
static unsigned rnd(void) { rng = rng * 1103515245u + 12345u; return rng >> 16 & 0xFF; }

// ---- a hand-built song covering every item kind ----
static int cur;
static uint8_t sb[1024];
#define B(x) (sb[cur++] = (uint8_t)(x))
#define W(x) (B((x) & 255), B((x) >> 8))

enum { LA, LB, P1, P2, T0, T1, T2, T3, S1, NADDR };

static void build(const unsigned *a, unsigned *out) {
    cur = 0;
    #define MARK(k) out[k] = SONG_BASE + (unsigned)cur
    B(2); W(a[LA]); W(a[LB]);
    MARK(LA);
    W(a[P1]); B(3); B(0); W(a[LA]); W(a[P2]); W(0);                   // pattern, repeat 3, pattern, end
    MARK(LB);
    W(a[P2]); B(0xFF); B(0); W(a[LA]);                               // pattern, jump FF
    B(0); B(0);                                                       // uncovered terminator
    MARK(P1);
    W(a[T1]); W(a[T2]); for (int i = 0; i < 6; i++) W(0);            // two channels used
    MARK(P2);
    W(a[T2]); W(a[T0]); for (int i = 0; i < 5; i++) W(0); W(a[T3]);
    MARK(T0);
    B(0);                                                             // an empty track right after a pattern
    MARK(T1);
    B(0x18); B(0xE0); B(5); B(0x80); B(0x0C); B(0x7F); B(0xC7); B(0xC8); B(0xC9); B(0xCA); B(0xDF);
    B(0x7F); B(0x01);                                                 // len with second byte 01
    for (int c = 0xE0; c <= 0xFF; c++) {
        static const int argc[32] = { 1, 1, 2, 3, 0, 1, 2, 1, 2, 1, 1, 3, 0, 1, 2, 3, 1, 3, 3, 0, 1, 3, 0, 3, 3, 3, 1, 2, 0, 0, 0, 0 };
        B(c);
        if (c == 0xEF) { W(a[S1]); B(2); }
        else for (int k = 0; k < argc[c - 0xE0]; k++) B(0x10 + k + (c & 15));
    }
    B(0);
    MARK(T2);
    B(0x30); B(0x95); B(0xA4); B(0x80); B(0xAD); B(0);
    MARK(T3);
    B(0xEF); W(a[S1]); B(1); B(0);
    MARK(S1);
    B(0x0C); B(0xB0); B(0);
    B(0xAA); B(0xBB); B(0xCC);                                        // padding
}

static void test_roundtrip(void) {
    char err[400];
    unsigned a[NADDR] = { 0 }, b[NADDR];
    build(a, b);
    build(b, a);
    size_t len = (size_t)cur;
    uint8_t orig[1024];
    memcpy(orig, sb, len);
    CHECK(len < 400);
    char *text;
    CHECK(song_to_text(orig, len, SONG_BASE, &text, err, sizeof err) == 0);
    if (!text) return;
    CHECK(strstr(text, "base 3400") && strstr(text, "lists L3405 L") && strstr(text, "  repeat 03 L3405"));
    CHECK(strstr(text, "jump FF L3405") && strstr(text, "  tracks L") && strstr(text, " - - - - - -"));
    CHECK(strstr(text, "len 0C 7F") && strstr(text, "note c1") && strstr(text, "note b6") && strstr(text, "perc 21"));
    CHECK(strstr(text, "instrument 05") && strstr(text, "call L") && strstr(text, " 02\n") && strstr(text, "cmd_FF"));
    CHECK(strstr(text, "  db 00 00\n") && strstr(text, "  db AA BB CC\n"));
    CHECK(strstr(text, "  endtrack\n"));   // after a pattern a bare end is ambiguous
    CHECK(strstr(text, "  end\n"));
    uint8_t *d;
    size_t dl;
    CHECK(song_from_text(text, SONG_BASE, &d, &dl, "t.txt", err, sizeof err) == 0);
    CHECK(d && dl == len && !memcmp(d, orig, len));
    free(d);

    // rename a label: same bytes
    {
        char *t2 = malloc(strlen(text) * 2), *o = t2;
        for (const char *p = text; *p;) {
            if (!strncmp(p, "L3405", 5)) { o += sprintf(o, "Intro_list"); p += 5; }
            else *o++ = *p++;
        }
        *o = 0;
        CHECK(strstr(t2, "Intro_list:") != NULL);
        CHECK(song_from_text(t2, SONG_BASE, &d, &dl, "t.txt", err, sizeof err) == 0 && dl == len && !memcmp(d, orig, len));
        free(d); free(t2);
    }
    // add a note after the first tie: one byte more, later pointers shift, and it still round trips
    {
        const char *at = strstr(text, "  tie\n");
        CHECK(at != NULL);
        size_t k = (size_t)(at - text) + 6;
        char *t2 = malloc(strlen(text) + 32);
        memcpy(t2, text, k);
        strcpy(t2 + k, "  note g4\n");
        strcpy(t2 + k + 10, text + k);
        CHECK(song_from_text(t2, SONG_BASE, &d, &dl, "t.txt", err, sizeof err) == 0 && dl == len + 1);
        if (d && dl == len + 1) {
            char *t3;
            uint8_t *d2;
            size_t dl2;
            CHECK(song_to_text(d, dl, SONG_BASE, &t3, err, sizeof err) == 0);
            CHECK(t3 && strstr(t3, "note g4") && song_from_text(t3, SONG_BASE, &d2, &dl2, "t3", err, sizeof err) == 0 &&
                  dl2 == dl && !memcmp(d2, d, dl));
            free(t3); free(d2);
        }
        free(d); free(t2);
    }
    // remove a whole item line (the repeat): 4 bytes less
    {
        const char *at = strstr(text, "  repeat 03 L3405\n");
        char *t2 = strdup(text);
        memmove(t2 + (at - text), at + strlen("  repeat 03 L3405\n"), strlen(at + strlen("  repeat 03 L3405\n")) + 1);
        CHECK(song_from_text(t2, SONG_BASE, &d, &dl, "t.txt", err, sizeof err) == 0 && dl == len - 4);
        free(d); free(t2);
    }
    free(text);
}

static int fails(const char *text, const char *want_loc, const char *want_msg) {
    char err[400];
    uint8_t *d;
    size_t dl;
    int rc = song_from_text(text, SONG_BASE, &d, &dl, "t.txt", err, sizeof err);
    if (rc == 0) { free(d); fprintf(stderr, "expected an error: %s\n", want_msg); return 0; }
    if (!strstr(err, want_loc) || !strstr(err, want_msg)) { fprintf(stderr, "got '%s', wanted %s %s\n", err, want_loc, want_msg); return 0; }
    return 1;
}

static void test_errors(void) {
    CHECK(fails("base 3400\nlists A\nA:\n  pattern Nope\n  end\n", "t.txt:4:", "unknown label Nope"));
    CHECK(fails("lists A\nA:\n  end\nT:\n  instrument\n", "t.txt:5:", "instrument takes 1 argument(s), got 0"));
    CHECK(fails("lists A\nA:\n  end\nT:\n  call T\n", "t.txt:5:", "call takes 2"));
    CHECK(fails("lists A\nA:\n  end\nT:\n  frobnicate 01\n", "t.txt:5:", "unknown command"));
    CHECK(fails("lists A\nA:\n  end\n  tracks A A\n", "t.txt:4:", "8 entries"));
    CHECK(fails("lists A\nA:\n  end\n  note h4\n", "t.txt:4:", "bad note"));
    CHECK(fails("lists A\nA:\n  end\n  len 80\n", "t.txt:4:", "out of range"));
    CHECK(fails("lists A\nA:\n  end\nA:\n", "t.txt:4:", "defined twice"));
    CHECK(fails("base 3500\n", "t.txt:1:", "base must be 3400"));
    CHECK(fails("  db 12\n  end\n", "t.txt:2:", "endlist or endtrack"));
    CHECK(fails("lists A\nA:\n  repeat 80 A\n", "t.txt:3:", "out of range"));
    {   // too large: reported at the line that crosses the limit
        size_t n = 0x1C00 / 16 + 4;
        char *t = malloc(n * 60 + 100), *o = t;
        o += sprintf(o, "lists A\nA:\n  end\n");
        for (size_t i = 0; i < n; i++) o += sprintf(o, "  db 00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F\n");
        CHECK(fails(t, "t.txt:", "larger than 7168"));
        free(t);
    }
    {   // exactly the limit is fine
        size_t n = 0x1C00 - 5;
        char *t = malloc(n * 9 + 100), *o = t;
        uint8_t *d;
        size_t dl;
        char err[200];
        o += sprintf(o, "lists A\nA:\n  end\n");   // 1 + 2 + 2 bytes
        for (size_t i = 0; i < n; i++) o += sprintf(o, "  db 7F\n");
        CHECK(song_from_text(t, SONG_BASE, &d, &dl, "t.txt", err, sizeof err) == 0 && dl == SONG_MAX_SIZE);
        free(d); free(t);
    }
    // export errors
    {
        char err[200], *t;
        uint8_t bad1[] = { 1, 0x03, 0x34, 0xFF };               // pointer at the end of its own list: not a list
        CHECK(song_to_text(bad1, sizeof bad1, SONG_BASE, &t, err, sizeof err) != 0);
        uint8_t bad2[] = { 1, 0x03, 0x34, 0x02, 0x34, 0x00, 0x00 };   // pattern inside the header runs past the end
        CHECK(song_to_text(bad2, sizeof bad2, SONG_BASE, &t, err, sizeof err) != 0);
        uint8_t bad3[] = { 1, 0x03, 0x34, 0x00, 0x90 };         // pointer outside the data
        CHECK(song_to_text(bad3, sizeof bad3, SONG_BASE, &t, err, sizeof err) != 0);
    }
}

// ---- songs in an image ----
static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

// Store song data as an upload chain LZ block at file offset off, referenced by audio entry e.
static void put_song(uint8_t *img, int e, size_t off, const uint8_t *song, size_t len, int bit7) {
    uint8_t *ch = malloc(len + 8);
    put16(ch, (unsigned)len); put16(ch + 2, SONG_BASE);
    memcpy(ch + 4, song, len);
    memcpy(ch + 4 + len, "\0\0\0\5", 4);
    size_t cl;
    uint8_t *c = lz_compress(ch, len + 8, &cl);
    memcpy(img + off, c, cl);
    free(c); free(ch);
    put16(img + LZB_AUDIO_TABLE + 2 * e, 0x8000u + (unsigned)(off & 0x7FFF));
    img[LZB_AUDIO_BANKS + e] = (uint8_t)((bit7 ? 0x80 : 0) | off >> 15);
}

static size_t block_end(const uint8_t *img, size_t size, LzRef r, size_t *start) {
    size_t off;
    char err[100];
    CHECK(lzblock_offset(img, size, r, &off, err, sizeof err) == 0);
    size_t cs = img[off + 2] | img[off + 3] << 8, ds = img[off] | img[off + 1] << 8;
    *start = off;
    return off + 4 + (cs ? cs : ds);
}

static char *big_text(size_t bytes) {   // header + empty list + `bytes` random db bytes
    char *t = malloc(bytes * 5 + 100), *o = t;
    o += sprintf(o, "lists A\nA:\n  end\n");
    for (size_t i = 0; i < bytes; i += 16) {
        o += sprintf(o, "  db");
        for (size_t k = 0; k < 16 && i + k < bytes; k++) o += sprintf(o, " %02X", rnd());
        o += sprintf(o, "\n");
    }
    return t;
}

static void test_image(void) {
    char err[400];
    unsigned a[NADDR] = { 0 }, b[NADDR];
    build(a, b);
    build(b, a);
    size_t slen = (size_t)cur;
    uint8_t song[1024];
    memcpy(song, sb, slen);

    uint8_t *img = calloc(1, IMG);
    size_t size = IMG;
    for (int n = 0; n < MUSIC_COUNT; n++) put_song(img, MUSIC_FIRST_ENTRY + n, 0x70000 + (size_t)n * 0x800, song, slen, n != 4);
    // master block 0 at 0x20000 (raw, small), to share the expansion area
    uint8_t m0[600];
    for (size_t i = 0; i < sizeof m0; i++) m0[i] = (uint8_t)(i * 7);
    {
        size_t cl;
        uint8_t *c = lz_compress(m0, 32, &cl);
        memcpy(img + 0x20000, c, cl);
        free(c);
        img[LZB_MASTER_TABLE] = 0; img[LZB_MASTER_TABLE + 1] = 0x80; img[LZB_MASTER_TABLE + 2] = 4;
    }
    uint8_t *orig = malloc(IMG);
    memcpy(orig, img, IMG);

    // pack export
    char dir[200];
    snprintf(dir, sizeof dir, "test_song_tmp");
    fs_rmtree(dir);
    CHECK(music_write_pack(dir, img, size, err, sizeof err) == 0);
    {
        char p[300];
        uint8_t *f;
        size_t fl;
        snprintf(p, sizeof p, "%s/audio/songs/song_19.txt", dir);
        CHECK(fs_read_file(p, &f, &fl) == 0 && fl > 50 && strstr((char *)f, "lists L3405"));
        // unchanged text applies without touching the image
        char *t = strdup((char *)f);
        free(f);
        CHECK(music_apply_text(&img, &size, 3, t, "song_03.txt", err, sizeof err) == 0 && size == IMG && !memcmp(img, orig, IMG));
        free(t);
        snprintf(p, sizeof p, "%s/audio/songs.ini", dir);
        CHECK(fs_read_file(p, &f, &fl) == 0 && strstr((char *)f, "[song_00]\nupload = 4\nsource = 0x70000\nbytes = ") &&
              strstr((char *)f, "[song_19]\nupload = 23"));
        free(f);
    }
    fs_rmtree(dir);

    // a smaller song fits in place; the pointer does not move
    {
        const char *t = "lists A\nA:\n  end\n";
        CHECK(music_apply_text(&img, &size, 0, t, "s.txt", err, sizeof err) == 0 && size == IMG);
        CHECK(!memcmp(img + LZB_AUDIO_TABLE, orig + LZB_AUDIO_TABLE, 74) && !memcmp(img + LZB_AUDIO_BANKS, orig + LZB_AUDIO_BANKS, 37));
        uint8_t *chain;
        size_t dl;
        chain = lzblock_load(img, size, LZREF_AUDIO(4), NULL, &dl, NULL, err, sizeof err);
        CHECK(chain && dl == 4 + 5 + 4 && chain[0] == 5 && chain[2] == 0 && chain[3] == 0x34 && chain[4] == 1 && !memcmp(chain + 9, "\0\0\0\5", 4));
        free(chain);
    }
    // an error leaves the image alone
    {
        uint8_t *snap = malloc(size);
        memcpy(snap, img, size);
        CHECK(music_apply_text(&img, &size, 1, "lists X\n", "bad.txt", err, sizeof err) == -1 && strstr(err, "bad.txt:1:") && strstr(err, "unknown label X"));
        CHECK(music_apply_text(&img, &size, 20, "lists A\nA:\n  end\n", "bad.txt", err, sizeof err) == -1);
        CHECK(!memcmp(snap, img, size) && size == IMG);
        free(snap);
    }
    // growth: song 3 (bit 7 set) and song 4 (bit 7 clear) relocate to the expansion area
    {
        char *big = big_text(5000), *big2 = big_text(3000);
        CHECK(music_apply_text(&img, &size, 3, big, "a.txt", err, sizeof err) == 0);
        CHECK(size == 0x200000);
        CHECK(img[LZB_AUDIO_TABLE + 14] == 0x00 && img[LZB_AUDIO_TABLE + 15] == 0x80 && img[LZB_AUDIO_BANKS + 7] == 0xB0);
        size_t s3, e3 = block_end(img, size, LZREF_AUDIO(7), &s3);
        CHECK(s3 == 0x180000);
        CHECK(music_apply_text(&img, &size, 4, big2, "b.txt", err, sizeof err) == 0);
        CHECK(img[LZB_AUDIO_BANKS + 8] == 0x30);   // bit 7 stays clear
        size_t s4, e4 = block_end(img, size, LZREF_AUDIO(8), &s4);
        CHECK(s4 >= e3 && e4 > s4);
        // then a master block grows: it goes after both songs
        for (size_t i = 0; i < sizeof m0; i++) m0[i] = (uint8_t)rnd();
        CHECK(lzblock_store(&img, &size, LZREF_MASTER(0), m0, sizeof m0, "m0", err, sizeof err) == 0);
        size_t sm, em = block_end(img, size, LZREF_MASTER(0), &sm);
        CHECK(sm >= e4 && sm >= e3 && em > sm && em <= 0x200000);
        // and another song after the master block does not overlap it
        CHECK(music_apply_text(&img, &size, 5, big, "c.txt", err, sizeof err) == 0);
        size_t s5, e5 = block_end(img, size, LZREF_AUDIO(9), &s5);
        CHECK(s5 >= em && e5 > s5);
        // everything still decodes: the songs came out as written, the master block as stored
        size_t dl;
        uint8_t *d = lzblock_load(img, size, LZREF_MASTER(0), NULL, &dl, NULL, err, sizeof err);
        CHECK(d && dl == sizeof m0 && !memcmp(d, m0, dl));
        free(d);
        d = lzblock_load(img, size, LZREF_AUDIO(7), NULL, &dl, NULL, err, sizeof err);
        CHECK(d && dl == 4 + 1 + 2 + 2 + 5000 + 4);
        free(d);
        // song text of a relocated song exports again
        uint8_t *chain = lzblock_load(img, size, LZREF_AUDIO(8), NULL, &dl, NULL, err, sizeof err);
        CHECK(chain && dl == 4 + 5 + 3000 + 4);
        free(chain);
        free(big); free(big2);
    }
    // master first, then a song: no overlap that way round either
    {
        memcpy(img, orig, IMG);
        img = realloc(img, IMG);
        size = IMG;
        for (size_t i = 0; i < sizeof m0; i++) m0[i] = (uint8_t)rnd();
        CHECK(lzblock_store(&img, &size, LZREF_MASTER(0), m0, sizeof m0, "m0", err, sizeof err) == 0);
        size_t sm, em = block_end(img, size, LZREF_MASTER(0), &sm);
        char *big = big_text(4000);
        CHECK(music_apply_text(&img, &size, 2, big, "d.txt", err, sizeof err) == 0);
        size_t s2, e2 = block_end(img, size, LZREF_AUDIO(6), &s2);
        CHECK(sm == 0x180000 && s2 >= em && e2 > s2);
        free(big);
    }
    // an upload entry that does not exist
    {
        size_t o;
        CHECK(lzblock_offset(img, size, LZREF_AUDIO(37), &o, err, sizeof err) == -1 && strstr(err, "audio upload entry 37"));
    }
    free(img); free(orig);
}

// ---- [song] ----
static void test_mod(const char *argv0) {
    char root[300], p[400], err[600];
    snprintf(root, sizeof root, "%s.tmp", argv0);
    fs_rmtree(root);
    unsigned a[NADDR] = { 0 }, b[NADDR];
    build(a, b);
    build(b, a);
    uint8_t *img = calloc(1, IMG);
    size_t size = IMG;
    put_song(img, MUSIC_FIRST_ENTRY + 7, 0x70000, sb, (size_t)cur, 1);
    snprintf(p, sizeof p, "%s/m", root);
    fs_mkdir_p(p);
    FILE *f;
#define WRITE(name, txt) do { snprintf(p, sizeof p, "%s/m/%s", root, name); f = fopen(p, "wb"); fputs(txt, f); fclose(f); } while (0)
    WRITE("s.txt", "lists A\nA:\n  end\n");
    WRITE("mod.ini", "[mod]\nname = Song\n[song]\nfile = s.txt\nsong = 7\n");
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == 0);
    size_t dl;
    uint8_t *ch = lzblock_load(img, size, LZREF_AUDIO(11), NULL, &dl, NULL, err, sizeof err);
    CHECK(ch && dl == 13 && ch[0] == 5 && ch[4] == 1);
    free(ch);
    WRITE("mod.ini", "[song]\nfile = s.txt\nsong = 20\n");
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "mod.ini:1:") && strstr(err, "0..19"));
    WRITE("mod.ini", "[song]\nfile = s.txt\n");
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "needs 'file' and 'song'"));
    WRITE("s.txt", "lists A\nA:\n  end\n  bogus\n");
    WRITE("mod.ini", "[song]\nfile = s.txt\nsong = 7\n");
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "s.txt:4:") && strstr(err, "unknown command"));
    // the added song (OGRE-113): song 33 = upload id 37; 20..32 and 34 are errors; table rows may name 37 only with it
    WRITE("s.txt", "lists A\nA:\n  end\n");
    music_reset();
    CHECK(music_new_address(0) == 0 && music_upload_limit() == 36);
    WRITE("mod.ini", "[mod]\nname = Song\n[song]\nfile = s.txt\nsong = 33\n");
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == 0);
    uint32_t addr = music_new_address(0);
    CHECK(addr != 0 && music_upload_limit() == 37 && size > 0x180000u - 1);
    size_t aoff = ((size_t)(addr >> 16) << 15) | (addr & 0x7FFF);
    CHECK(aoff >= 0x180000u && aoff < size);
    WRITE("mod.ini", "[song]\nfile = s.txt\nsong = 21\n");
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "mod.ini:1:") && strstr(err, "33"));
    CHECK(music_new_address(0) == 0 && music_upload_limit() == 36);   // a new mod run starts without the song
    WRITE("mod.ini", "[song]\nfile = s.txt\nsong = 34\n");   // 34 before 33: the added songs come in order
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "add song 33 first"));
    // up to four added songs (OGRE-132): 33..36 = upload ids 37..40; song 37 (upload id 41) is an error naming the limit
    WRITE("mod.ini", "[mod]\nname = Song\n[song]\nfile = s.txt\nsong = 33\n[song]\nfile = s.txt\nsong = 34\n[song]\nfile = s.txt\nsong = 35\n"
                     "[song]\nfile = s.txt\nsong = 36\n");
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == 0 && music_upload_limit() == 40);
    for (int i = 0; i < MUSIC_NEW_MAX; i++) CHECK(music_new_address(i) != 0);
    CHECK(music_new_address(MUSIC_NEW_MAX) == 0 && music_new_address(1) != music_new_address(0));
    WRITE("mod.ini", "[mod]\nname = Song\n[song]\nfile = s.txt\nsong = 37\n");
    CHECK(mod_apply_all(root, NULL, 0, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "mod.ini:3:") && strstr(err, "33..36") &&
          strstr(err, "at most 4"));
    CHECK(music_new_address(0) == 0 && music_upload_limit() == 36);
    {
        static const TableColumn cols[] = { { .name = "upload", .kind = COL_U8, .offset = 0x100, .count = 3, .upload = 2 } };
        static const TableSchema sch = { "ups", 3, cols, 1 };
        const TableSchema *sp = &sch;
        WRITE("t.tsv", "id\tupload\n1\t4\n2\t255\n3\t37\n");
        WRITE("mod.ini", "[mod]\nname = T\n[table]\nfile = t.tsv\nschema = ups\n");
        CHECK(mod_apply_all(root, &sp, 1, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "t.tsv:4:") && strstr(err, "upload id 37"));
        WRITE("mod.ini", "[mod]\nname = T\n[table]\nfile = t.tsv\nschema = ups\n[song]\nfile = s.txt\nsong = 33\n");   // the song comes after the table
        CHECK(mod_apply_all(root, &sp, 1, &img, &size, NULL, err, sizeof err) == 0 && img[0x102] == 37 && img[0x101] == 255);
        WRITE("t.tsv", "id\tupload\n1\t38\n");
        CHECK(mod_apply_all(root, &sp, 1, &img, &size, NULL, err, sizeof err) == -1 && strstr(err, "t.tsv:2:"));
        WRITE("mod.ini", "[mod]\nname = T\n[table]\nfile = t.tsv\nschema = ups\n[song]\nfile = s.txt\nsong = 33\n[song]\nfile = s.txt\nsong = 34\n");
        CHECK(mod_apply_all(root, &sp, 1, &img, &size, NULL, err, sizeof err) == 0 && img[0x100] == 38);
    }
    music_reset();
    fs_rmtree(root);
    free(img);
}

int main(int argc, char **argv) {
    (void)argc;
    test_roundtrip();
    test_errors();
    test_image();
    test_mod(argv[0]);
    return g_failures != 0;
}
