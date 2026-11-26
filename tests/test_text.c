// Text markup codec and COL_MSG tests with synthetic data (no game data).
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/table.h"
#include "res/textcodec.h"

#define N 0x4000u

static const TableColumn cols[] = {
    { .name = "text", .kind = COL_MSG, .offset = 0x0100, .count = 4,
      .bank_base = 0, .block_start = 0x3000, .block_end = 0x3030 },
};
static const TableSchema sch = { .name = "msgs", .rows = 4, .cols = cols, .ncols = 1 };

// id1 "Hi{NL}There", id2 "Wow{NL}No tigers.", id3 = tail of id2, id4 "{POS 00 05}x" (a $00 argument)
static const uint8_t block[] = {
    'H', 'i', 0x0D, 'T', 'h', 'e', 'r', 'e', 0,
    'W', 'o', 'w', 0x0D, 'N', 'o', ' ', 't', 'i', 'g', 'e', 'r', 's', '.', 0,
    0x01, 0x00, 0x05, 'x', 0,
};

static void make_image(uint8_t *img) {
    memset(img, 0, N);
    memcpy(img + 0x3000, block, sizeof block);
    const unsigned off[4] = { 0, 9, 9 + 4, sizeof block - 5 };   // id 3 points into the middle of id 2
    for (int i = 0; i < 4; i++) {
        unsigned p = 0x8000 + 0x3000 + off[i];
        img[0x100 + 2 * i] = (uint8_t)p;
        img[0x101 + 2 * i] = (uint8_t)(p >> 8);
    }
}

int main(void) {
    char err[256];

    // arguments and names
    CHECK(text_code_args(0) == 0 && text_code_args(1) == 2 && text_code_args(4) == 4 && text_code_args(7) == 3 &&
          text_code_args(0x16) == 2 && text_code_args(0x1F) == 0 && text_code_args(0x20) == -1);
    CHECK(!strcmp(text_code_name(0x0D), "NL") && !strcmp(text_code_name(0x14), "VAR") && !text_code_name(0x20));

    // every control code with its arguments, plus braces and high bytes, round trips
    uint8_t all[512];
    size_t n = 0;
    for (int c = 0; c < 0x20; c++) {
        all[n++] = (uint8_t)c;
        for (int k = 0; k < text_code_args(c); k++) all[n++] = (uint8_t)(0xA0 + k);
    }
    const uint8_t tail[] = { 'A', '{', '}', 0x7F, 0x80, 0xFF, ' ' };
    memcpy(all + n, tail, sizeof tail);
    n += sizeof tail;
    char *m = text_markup_decode(all, n);
    CHECK(m && strstr(m, "{END}{POS A0 A1}{WAITFLAG A0}") && strstr(m, "{NL}") && strstr(m, "{BTNMASK A0 A1 A2 A3}") &&
          strstr(m, "A{7B}{7D}{7F}{80}{FF} "));
    size_t bl;
    uint8_t *b = m ? text_markup_encode(m, &bl, err, sizeof err) : NULL;
    CHECK(b && bl == n && !memcmp(b, all, n));
    free(b);
    free(m);

    // a $00 inside an argument is not the end; length honours it
    const uint8_t a0[] = { 0x01, 0x00, 0x05, 'x', 0x00, 'y' };
    CHECK(text_string_length(a0, sizeof a0, 0) == 5);
    CHECK(text_string_length(a0, sizeof a0, 5) == 0);           // not terminated
    CHECK(text_string_length(a0, 3, 0) == 0);                   // argument runs past the end
    m = text_markup_decode(a0, 4);
    CHECK(m && !strcmp(m, "{POS 00 05}x"));
    free(m);
    b = text_markup_encode("{POS 00 05}x", &bl, err, sizeof err);
    CHECK(b && bl == 4 && !memcmp(b, a0, 4));
    free(b);
    // truncated arguments decode to raw bytes and still round trip
    m = text_markup_decode(a0, 2);
    CHECK(m && !strcmp(m, "{01}{END}"));
    free(m);

    // errors
    CHECK(!text_markup_encode("{BOGUS}", &bl, err, sizeof err) && strstr(err, "unknown markup name 'BOGUS'"));
    CHECK(!text_markup_encode("{POS 00}", &bl, err, sizeof err) && strstr(err, "takes 2"));
    CHECK(!text_markup_encode("{NL 01}", &bl, err, sizeof err) && strstr(err, "takes 0"));
    CHECK(!text_markup_encode("{POS 00 GG}", &bl, err, sizeof err) && strstr(err, "bad hex"));
    CHECK(!text_markup_encode("{7", &bl, err, sizeof err) && strstr(err, "unterminated"));
    CHECK(!text_markup_encode("a}b", &bl, err, sizeof err) && strstr(err, "unmatched"));
    CHECK(!text_markup_encode("a\tb", &bl, err, sizeof err) && strstr(err, "raw control"));
    CHECK(!text_markup_encode("a\nb", &bl, err, sizeof err));
    CHECK(!text_markup_encode("{}", &bl, err, sizeof err));
    b = text_markup_encode("", &bl, err, sizeof err);
    CHECK(b && bl == 0);
    free(b);

    // COL_MSG decode: cells have no END; id 3 is the tail of id 2
    uint8_t *img = malloc(N), *img2 = malloc(N);
    make_image(img);
    char *tsv;
    size_t len;
    CHECK(table_decode(&sch, img, N, &tsv, &len, err, sizeof err) == 0);
    CHECK(tsv && !strcmp(tsv, "id\ttext\n1\tHi{NL}There\n2\tWow{NL}No tigers.\n3\tNo tigers.\n4\t{POS 00 05}x\n"));
    // round trip: complete table into a blank image gives the same block and pointers
    memset(img2, 0, N);
    CHECK(table_encode(&sch, tsv, "m.tsv", img2, N, 0, err, sizeof err) == 0);
    CHECK(!memcmp(img2 + 0x100, img + 0x100, 8) && !memcmp(img2 + 0x3000, img + 0x3000, 0x30));
    free(tsv);

    // overlay changes one message; the shared tail is stored separately once id 2 changes
    memcpy(img2, img, N);
    CHECK(table_encode(&sch, "id\ttext\n1\tHello\n", "m.tsv", img2, N, 1, err, sizeof err) == 0);
    CHECK(!memcmp(img2 + 0x3000, "Hello\0Wow\rNo tigers.\0", 21) && img2[0x102] == 0x06 && img2[0x104] == 0x0A &&
          img2[0x106] == 0x15);
    CHECK(table_decode(&sch, img2, N, &tsv, &len, err, sizeof err) == 0 && strstr(tsv, "\n1\tHello\n") &&
          strstr(tsv, "\n3\tNo tigers.\n") && strstr(tsv, "\n4\t{POS 00 05}x\n"));
    free(tsv);
    memcpy(img2, img, N);
    CHECK(table_encode(&sch, "id\ttext\n2\tOne{NL}Two\n", "m.tsv", img2, N, 1, err, sizeof err) == 0);
    CHECK(table_decode(&sch, img2, N, &tsv, &len, err, sizeof err) == 0 && strstr(tsv, "\n2\tOne{NL}Two\n") &&
          strstr(tsv, "\n3\tNo tigers.\n"));
    free(tsv);

    // errors: END inside a cell, bad markup (with file:line), a cell with a raw tab cannot exist, overflow
    memcpy(img2, img, N);
    CHECK(table_encode(&sch, "id\ttext\n1\ta{END}b\n", "m.tsv", img2, N, 1, err, sizeof err) == -1 && strstr(err, "m.tsv:2:") &&
          strstr(err, "END"));
    CHECK(table_encode(&sch, "id\ttext\n1\t{NOPE}\n", "m.tsv", img2, N, 1, err, sizeof err) == -1 && strstr(err, "m.tsv:2:") &&
          strstr(err, "unknown markup name"));
    CHECK(table_encode(&sch, "id\ttext\n1\t{POS 00 00}{POS}\n", "m.tsv", img2, N, 1, err, sizeof err) == -1);
    CHECK(table_encode(&sch, "id\ttext\n1\tabcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyz\n", "m.tsv", img2, N, 1, err,
                       sizeof err) == -1 && strstr(err, "does not fit"));

    // a block that is not what the encoder writes fails the decode
    make_image(img2);
    img2[0x3030 - 1] = 7;                                       // stray byte after the last string
    CHECK(table_decode(&sch, img2, N, &tsv, &len, err, sizeof err) == -1 && strstr(err, "re-encode"));
    make_image(img2);
    img2[0x102] += 2;                                           // pointer into the middle of a string, not a tail share
    CHECK(table_decode(&sch, img2, N, &tsv, &len, err, sizeof err) == -1);

    // edge spaces are written as {20}
    make_image(img2);
    CHECK(table_encode(&sch, "id\ttext\n1\t{20}a{20}\n", "m.tsv", img2, N, 1, err, sizeof err) == 0);
    CHECK(!memcmp(img2 + 0x3000, " a \0", 4));
    CHECK(table_decode(&sch, img2, N, &tsv, &len, err, sizeof err) == 0 && strstr(tsv, "\n1\t{20}a{20}\n"));
    free(tsv);

    free(img);
    free(img2);
    return g_failures != 0;
}
