// Credits text (OGRE-60): export and edit of the credits block on a synthetic image (no game data).
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/credits.h"
#include "res/fsutil.h"
#include "res/lz.h"
#include "res/lzblock.h"

#define IMG 0x180000u

static uint16_t *g_w;   // the words of the block under construction

static void put(int row, int col, uint16_t v) { g_w[row * CREDITS_COLS + col] = v; }
static void put_text(int row, int col, const char *s) {
    for (; *s; s++, col++) {
        if (*s == ' ') continue;
        int g = *s == 'A' ? 0x2A : *s <= 'P' ? 1 + (*s - 'B') : 0x20 + (*s - 'Q');
        put(row, col, (uint16_t)(0x2000 + g));
        put(row + 1, col, (uint16_t)(0x2010 + g));
    }
}

static uint8_t *new_img(void) {
    uint8_t *img = calloc(1, IMG);
    uint16_t *w = malloc(CREDITS_BYTES);
    for (int i = 0; i < CREDITS_BYTES / 2; i++) w[i] = 0x1400;
    g_w = w;
    put_text(0, 10, "OGRE BATTLE");
    put_text(2, 4, "STAFF");
    put(2, 0, 0x00F0);
    put(4, 8, 0x203F);                       // an apostrophe: upper tile only
    put(4, 9, 0x2000 + 0x2A); put(5, 9, 0x2000 + 0x3A);
    put(6, 12, 0x2A01);                      // a pair that is not text: the tile below is not tile + $10
    put(8, 3, 0x2000 + 0x0F); put(9, 3, 0x2000 + 0x1F);
    put(9, 4, 0x203F);                       // a period: lower tile only
    put(8, 5, 0x6023); put(9, 5, 0x6033);    // a raw word (flipped T)
    memcpy(img + CREDITS_BLOCK + 4, w, CREDITS_BYTES);
    img[LZB_CREDITS_SITES[0]] = (uint8_t)CREDITS_BLOCK;                         // the code pointer 2F:8D84
    img[LZB_CREDITS_SITES[0] + 1] = (uint8_t)(0x80 | (CREDITS_BLOCK & 0x7FFF) >> 8);
    img[LZB_CREDITS_SITES[0] + 2] = (uint8_t)(CREDITS_BLOCK >> 15);
    img[CREDITS_BLOCK] = (uint8_t)(CREDITS_BYTES & 0xff);   // stored raw (csize 0): any edit fits in place
    img[CREDITS_BLOCK + 1] = (uint8_t)(CREDITS_BYTES >> 8);
    free(w);
    return img;
}

// the decompressed block of an image (an edit recompresses it)
static size_t g_size = IMG;
static uint8_t *block(const uint8_t *img) {
    char e[200];
    size_t n;
    uint8_t *d = lzblock_load(img, g_size, LZREF_SITES(LZB_CREDITS_SITES, LZB_CREDITS_SITE_COUNT), NULL, &n, NULL, e, sizeof e);
    CHECK(d && n == CREDITS_BYTES);
    return d;
}
static uint16_t word(const uint8_t *img, int row, int col) {
    uint8_t *d = block(img);
    const uint8_t *p = d + 2 * (row * CREDITS_COLS + col);
    uint16_t v = (uint16_t)(p[0] | p[1] << 8);
    free(d);
    return v;
}

int main(void) {
    char err[600], root[1024], p[1300];
    snprintf(root, sizeof root, "%s/ogre_test_credits_%d", getenv("TMPDIR") ? getenv("TMPDIR") : "/tmp", (int)(size_t)&root % 1000);
    fs_rmtree(root);
    fs_mkdir_p(root);
    uint8_t *img = new_img();

    CHECK(credits_write_pack(root, img, g_size, err, sizeof err) == 0);
    snprintf(p, sizeof p, "%s/campaign/credits.txt", root);
    uint8_t *t;
    size_t tl;
    CHECK(fs_read_file(p, &t, &tl) == 0);
    char *txt = malloc(tl + 1);
    memcpy(txt, t, tl);
    txt[tl] = 0;
    CHECK(strstr(txt, "\n0\t10\tOGRE BATTLE\n"));
    CHECK(strstr(txt, "\n2\t4\tSTAFF\n"));
    CHECK(strstr(txt, "\n4\t8\t'A\n"));
    CHECK(strstr(txt, "# row 6: not text"));
    CHECK(strstr(txt, "\n8\t3\tP.{6023}\n"));
    free(t);

    // the exported text applied unchanged keeps the block
    uint8_t *copy = malloc(IMG);
    memcpy(copy, img, IMG);
    CHECK(credits_apply(&img, &g_size, txt, "same.txt", err, sizeof err) == 0 && g_size == IMG);
    uint8_t *b1 = block(img), *b0 = block(copy);
    CHECK(!memcmp(b1, b0, CREDITS_BYTES));
    free(b1);
    free(b0);

    // change a line: new text at a new column, the old cells are cleared, lower case is accepted
    const char *mod = "0\t2\tHello. 'ok\n# a comment\n";
    CHECK(credits_apply(&img, &g_size, mod, "m.txt", err, sizeof err) == 0);
    CHECK(word(img, 0, 10) == 0x1400 && word(img, 1, 20) == 0x1400);
    CHECK(word(img, 0, 2) == 0x2007 && word(img, 1, 2) == 0x2017);        // H
    CHECK(word(img, 0, 3) == 0x2004 && word(img, 1, 3) == 0x2014);        // E
    CHECK(word(img, 0, 7) == 0x1400 && word(img, 1, 7) == 0x203F);        // the period: lower tile only
    CHECK(word(img, 0, 9) == 0x203F && word(img, 1, 9) == 0x1400);        // the apostrophe: upper tile only
    CHECK(word(img, 2, 4) == 0x2023 && word(img, 2, 0) == 0x00F0);        // other rows and the page mark are untouched
    CHECK(credits_apply(&img, &g_size, "0\t2\tHI\n", "m.txt", err, sizeof err) == 0);
    CHECK(word(img, 0, 9) == 0x1400);

    // a blank pair takes a new line; a pair that is not text is refused
    CHECK(credits_apply(&img, &g_size, "20\t1\tNEW LINE\n", "m.txt", err, sizeof err) == 0);
    CHECK(word(img, 20, 1) == 0x2000 + 0x0D && word(img, 21, 1) == 0x2010 + 0x0D);
    CHECK(credits_apply(&img, &g_size, "6\t1\tNO\n", "m.txt", err, sizeof err) != 0 && strstr(err, "m.txt:1") && strstr(err, "not text"));

    // errors
    CHECK(credits_apply(&img, &g_size, "1\t1\tA\n", "m.txt", err, sizeof err) != 0 && strstr(err, "even"));
    CHECK(credits_apply(&img, &g_size, "0\t0\tA\n", "m.txt", err, sizeof err) != 0 && strstr(err, "col"));
    CHECK(credits_apply(&img, &g_size, "0\t30\tABC\n", "m.txt", err, sizeof err) != 0 && strstr(err, "fit"));
    CHECK(credits_apply(&img, &g_size, "0\t1\tA1\n", "m.txt", err, sizeof err) != 0 && strstr(err, "no glyph for '1'"));
    CHECK(credits_apply(&img, &g_size, "0\t1\tA\n0\t2\tB\n", "m.txt", err, sizeof err) != 0 && strstr(err, "twice"));
    CHECK(credits_apply(&img, &g_size, "0\t1\t{12}\n", "m.txt", err, sizeof err) != 0 && strstr(err, "raw tile"));
    CHECK(credits_apply(&img, &g_size, "0 1 A\n", "m.txt", err, sizeof err) != 0 && strstr(err, "m.txt:1"));
    CHECK(credits_apply(&img, &g_size, "182\t1\tA\n", "m.txt", err, sizeof err) != 0 && strstr(err, "row"));

    // text that compresses worse than the old block moves it to the expansion area and rewrites the code pointer
    {
        char big[8000] = "";
        unsigned r = 7;
        for (int row = 10; row <= 110; row += 2) {
            char line[80] = "";
            snprintf(line, sizeof line, "%d\t1\t", row);
            for (int k = 0; k < 31; k++) {
                r = r * 1103515245u + 12345u;
                size_t l = strlen(line);
                line[l] = (char)('A' + (r >> 16) % 26);
                line[l + 1] = 0;
            }
            strcat(line, "\n");
            strcat(big, line);
        }
        CHECK(credits_apply(&img, &g_size, big, "big.txt", err, sizeof err) == 0);
        CHECK(g_size > IMG);
        uint8_t *d = block(img);
        free(d);
        const uint8_t *q = img + LZB_CREDITS_SITES[0];
        CHECK((size_t)(q[2] & 0x7F) * 0x8000 + (q[0] | (q[1] << 8 & 0x7F00)) >= 0x180000);
        CHECK(word(img, 20, 2) >= 0x2001 && word(img, 21, 2) == word(img, 20, 2) + 0x10);
    }

    free(txt);
    free(copy);
    free(img);
    fs_rmtree(root);
    return 0;
}
