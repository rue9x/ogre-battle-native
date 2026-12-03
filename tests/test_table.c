// Table codec tests with a synthetic schema and image (no game data).
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "res/table.h"

#define N 0x4000u

static const TableColumn cols[] = {
    { .name = "name", .kind = COL_TEXT, .offset = 0x0100, .count = 3,
      .bank_base = 0, .block_start = 0x3000, .block_end = 0x300C },
    { .name = "hp", .kind = COL_U16, .offset = 0x1000, .count = 4 },
    { .name = "bonus", .kind = COL_S8, .offset = 0x1100, .count = 2 },
};
static const TableSchema sch = { .name = "units", .rows = 4, .cols = cols, .ncols = 3 };

static void make_image(uint8_t *img) {
    memset(img, 0xEE, N);
    const uint8_t ptrs[] = { 0x00, 0xB0, 0x04, 0xB0, 0x07, 0xB0 };   // 0x8000 + 0x3000 + k
    memcpy(img + 0x0100, ptrs, sizeof ptrs);
    memcpy(img + 0x3000, "ABC\0DE\0FGHI\0", 12);
    const uint8_t hp[] = { 10, 0, 20, 0, 0x34, 0x12, 0xFF, 0xFF };
    memcpy(img + 0x1000, hp, sizeof hp);
    img[0x1100] = 5;
    img[0x1101] = 0xFC;   // -4
}

static int encode(const char *text, uint8_t *img, int overlay, char *err) {
    return table_encode(&sch, text, "t.tsv", img, N, overlay, err, 256);
}

int main(void) {
    char err[256];
    uint8_t *img = malloc(N), *img2 = malloc(N);

    // escapes
    const uint8_t raw[] = { ' ', 'a', '{', 0x95, '}', ' ' };
    char *e = table_text_escape(raw, sizeof raw);
    CHECK(e && !strcmp(e, "{20}a{7B}{95}{7D}{20}"));
    uint8_t back[16];
    size_t bn;
    CHECK(table_text_unescape(e, back, &bn, sizeof back, err, sizeof err) == 0 && bn == sizeof raw && !memcmp(back, raw, bn));
    free(e);
    CHECK(table_text_unescape("{GG}", back, &bn, sizeof back, err, sizeof err) == -1);
    CHECK(table_text_unescape("{00}", back, &bn, sizeof back, err, sizeof err) == -1);

    // decode -> encode is byte-identical
    make_image(img);
    char *tsv;
    size_t len;
    CHECK(table_decode(&sch, img, N, &tsv, &len, err, sizeof err) == 0);
    CHECK(tsv && strstr(tsv, "id\tname\thp\tbonus\n"));
    CHECK(tsv && strstr(tsv, "\n2\tDE\t20\t-4\n"));
    CHECK(tsv && strstr(tsv, "\n4\t\t65535\t\n"));
    memset(img2, 0xEE, N);
    CHECK(encode(tsv, img2, 0, err) == 0);
    CHECK(!memcmp(img, img2, N));

    // CRLF input is accepted
    char *crlf = malloc(len * 2 + 1), *q = crlf;
    for (const char *p = tsv; *p; p++) { if (*p == '\n') *q++ = '\r'; *q++ = *p; }
    *q = 0;
    memset(img2, 0xEE, N);
    CHECK(encode(crlf, img2, 0, err) == 0 && !memcmp(img, img2, N));
    free(crlf);
    free(tsv);

    // overlay writes only the given cells
    memcpy(img2, img, N);
    CHECK(encode("id\thp\n3\t7\n", img2, 1, err) == 0);
    CHECK(img2[0x1004] == 7 && img2[0x1005] == 0);
    img2[0x1004] = img[0x1004];
    img2[0x1005] = img[0x1005];
    CHECK(!memcmp(img, img2, N));
    // empty overlay cells are skipped
    memcpy(img2, img, N);
    CHECK(encode("id\thp\tbonus\n1\t\t-1\n", img2, 1, err) == 0);
    CHECK(img2[0x1000] == 10 && img2[0x1100] == 0xFF);

    // text re-pack: the block is 12 bytes, so "ABCDE\0" + "X\0" + "FGHI\0" (13) does not fit
    memcpy(img2, img, N);
    CHECK(encode("id\tname\n1\tABCDE\n2\tX\n", img2, 1, err) == -1 && strstr(err, "does not fit"));
    // a longer name fits when another gets shorter; later strings move, pointers follow
    memcpy(img2, img, N);
    CHECK(encode("id\tname\n1\tABCDEF\n3\tG\n", img2, 1, err) == 0);
    CHECK(!memcmp(img2 + 0x3000, "ABCDEF\0DE\0G\0", 12));
    CHECK(img2[0x102] == 0x07 && img2[0x104] == 0x0A);
    // a shorter name packs the block and zero-fills the tail
    memcpy(img2, img, N);
    CHECK(encode("id\tname\n1\tA\n", img2, 1, err) == 0);
    CHECK(!memcmp(img2 + 0x3000, "A\0DE\0FGHI\0\0\0", 12));
    CHECK(img2[0x100] == 0x00 && img2[0x101] == 0xB0 && img2[0x102] == 0x02 && img2[0x103] == 0xB0 &&
          img2[0x104] == 0x05 && img2[0x105] == 0xB0);

    // errors name file and line
    memcpy(img2, img, N);
    CHECK(encode("id\tnope\n1\t1\n", img2, 1, err) == -1 && strstr(err, "t.tsv:1:") && strstr(err, "unknown column"));
    CHECK(encode("id\thp\n1\t70000\n", img2, 1, err) == -1 && strstr(err, "t.tsv:2:") && strstr(err, "out of range"));
    CHECK(encode("id\tbonus\n1\t-129\n", img2, 1, err) == -1 && strstr(err, "out of range"));
    CHECK(encode("id\thp\n1\t1\n1\t2\n", img2, 1, err) == -1 && strstr(err, "t.tsv:3:") && strstr(err, "duplicate id"));
    CHECK(encode("id\tbonus\n3\t1\n", img2, 1, err) == -1 && strstr(err, "must be empty"));
    CHECK(encode("id\thp\n9\t1\n", img2, 1, err) == -1 && strstr(err, "t.tsv:2:"));
    CHECK(encode("", img2, 1, err) == -1);
    // full mode needs every column and every id
    CHECK(encode("id\thp\n1\t1\n", img2, 0, err) == -1 && strstr(err, "missing column"));
    CHECK(encode("id\tname\thp\tbonus\n1\tA\t1\t1\n", img2, 0, err) == -1 && strstr(err, "missing id"));

    // a text block that is not packed cannot be decoded (it could not round-trip)
    make_image(img);
    img[0x102] = 0x05;   // id 2 points into the middle of a string
    CHECK(table_decode(&sch, img, N, &tsv, &len, err, sizeof err) == -1);

    // ranges: text gives pointer table + block; numeric gives offset + count * width
    TableRange r[8];
    int nr = table_ranges(&sch, r, 8);
    CHECK(nr == 4);
    CHECK(r[0].offset == 0x100 && r[0].len == 6 && r[1].offset == 0x1000 && r[1].len == 8);
    CHECK(r[2].offset == 0x1100 && r[2].len == 2 && r[3].offset == 0x3000 && r[3].len == 12);

    // strided columns: an array of 3-byte records (u8 a, u16 b), merged into one range
    static const TableColumn rcols[] = {
        { .name = "a", .kind = COL_U8, .offset = 0x2000, .count = 3, .stride = 3 },
        { .name = "b", .kind = COL_U16, .offset = 0x2001, .count = 3, .stride = 3 },
    };
    static const TableSchema rs = { .name = "recs", .rows = 3, .cols = rcols, .ncols = 2 };
    nr = table_ranges(&rs, r, 8);
    CHECK(nr == 1 && r[0].offset == 0x2000 && r[0].len == 9);
    const uint8_t recs[] = { 1, 0x10, 0x00, 2, 0x20, 0x01, 3, 0xFF, 0xFF };
    memcpy(img + 0x2000, recs, sizeof recs);
    CHECK(table_decode(&rs, img, N, &tsv, &len, err, sizeof err) == 0);
    CHECK(tsv && !strcmp(tsv, "id\ta\tb\n1\t1\t16\n2\t2\t288\n3\t3\t65535\n"));
    memset(img2, 0, N);
    CHECK(table_encode(&rs, tsv, "r.tsv", img2, N, 0, err, sizeof err) == 0 && !memcmp(img2 + 0x2000, recs, 9));
    free(tsv);
    CHECK(table_encode(&rs, "id\tb\n2\t7\n", "r.tsv", img2, N, 1, err, sizeof err) == 0);
    CHECK(img2[0x2003] == 2 && img2[0x2004] == 7 && img2[0x2005] == 0 && img2[0x2006] == 3);

    // per-row record offsets: records of (u8 a, u8 b) at uneven positions
    static const uint32_t offs[] = { 0x2100, 0x2104, 0x2102 };
    static const TableColumn ocols[] = {
        { .name = "a", .kind = COL_U8, .offset = 0, .count = 3, .offsets = offs },
        { .name = "b", .kind = COL_U8, .offset = 1, .count = 3, .offsets = offs },
    };
    static const TableSchema os = { .name = "list", .rows = 3, .cols = ocols, .ncols = 2 };
    const uint8_t lst[] = { 1, 2, 5, 6, 3, 4 };
    memcpy(img + 0x2100, lst, sizeof lst);
    CHECK(table_decode(&os, img, N, &tsv, &len, err, sizeof err) == 0);
    CHECK(tsv && !strcmp(tsv, "id\ta\tb\n1\t1\t2\n2\t3\t4\n3\t5\t6\n"));
    free(tsv);
    nr = table_ranges(&os, r, 8);
    CHECK(nr == 1 && r[0].offset == 0x2100 && r[0].len == 6);
    CHECK(table_encode(&os, "id\tb\n3\t9\n", "l.tsv", img, N, 1, err, sizeof err) == 0 && img[0x2103] == 9);

    // list columns: same storage as text, cell = decimal values separated by spaces
    static const TableColumn lcols[] = {
        { .name = "targets", .kind = COL_LIST, .offset = 0x0100, .count = 3,
          .bank_base = 0, .block_start = 0x3000, .block_end = 0x3008 },
    };
    static const TableSchema ls = { .name = "lists", .rows = 3, .cols = lcols, .ncols = 1 };
    make_image(img);
    memset(img + 0x3000, 0, 8);
    memcpy(img + 0x3000, "\x02\x04\xFF\0\0\x07\0", 7);   // {2,4,255} {} {7}
    const uint8_t lptr[] = { 0x00, 0xB0, 0x04, 0xB0, 0x05, 0xB0 };
    memcpy(img + 0x0100, lptr, sizeof lptr);
    CHECK(table_decode(&ls, img, N, &tsv, &len, err, sizeof err) == 0);
    CHECK(tsv && !strcmp(tsv, "id\ttargets\n1\t2 4 255\n2\t\n3\t7\n"));
    memset(img2, 0xEE, N);
    memset(img2 + 0x3000, 0, 8);
    CHECK(table_encode(&ls, tsv, "l.tsv", img2, N, 0, err, sizeof err) == 0);
    CHECK(!memcmp(img2 + 0x3000, img + 0x3000, 8) && !memcmp(img2 + 0x100, lptr, sizeof lptr));
    free(tsv);
    nr = table_ranges(&ls, r, 8);
    CHECK(nr == 2 && r[0].offset == 0x100 && r[0].len == 6 && r[1].offset == 0x3000 && r[1].len == 8);
    // overlay replaces one row; later lists move, pointers follow
    memcpy(img2, img, N);
    CHECK(table_encode(&ls, "id\ttargets\n2\t9\n", "l.tsv", img2, N, 1, err, sizeof err) == 0);
    CHECK(!memcmp(img2 + 0x3000, "\x02\x04\xFF\0\x09\0\x07\0", 8));
    CHECK(img2[0x102] == 0x04 && img2[0x104] == 0x06 && img2[0x105] == 0xB0);
    // value out of range, bad separators, overflow
    memcpy(img2, img, N);
    CHECK(table_encode(&ls, "id\ttargets\n1\t2 256\n", "l.tsv", img2, N, 1, err, sizeof err) == -1 &&
          strstr(err, "l.tsv:2:") && strstr(err, "1..255"));
    CHECK(table_encode(&ls, "id\ttargets\n1\t0\n", "l.tsv", img2, N, 1, err, sizeof err) == -1 && strstr(err, "1..255"));
    CHECK(table_encode(&ls, "id\ttargets\n1\t2  4\n", "l.tsv", img2, N, 1, err, sizeof err) == -1);
    CHECK(table_encode(&ls, "id\ttargets\n1\t2,4\n", "l.tsv", img2, N, 1, err, sizeof err) == -1);
    CHECK(table_encode(&ls, "id\ttargets\n2\t1 2 3 4\n", "l.tsv", img2, N, 1, err, sizeof err) == -1 &&
          strstr(err, "does not fit"));

    // colour columns: BGR555 <-> #RRGGBB
    static const TableColumn ccols[] = {
        { .name = "c0", .kind = COL_COLOR, .offset = 0x2200, .count = 5, .stride = 2 },
    };
    static const TableSchema cs = { .name = "pal", .rows = 5, .cols = ccols, .ncols = 1 };
    make_image(img);
    const uint8_t cv[] = { 0xFF, 0x7F, 0x1F, 0x00, 0xE0, 0x03, 0x00, 0x7C, 0x42, 0x08 };
    memcpy(img + 0x2200, cv, sizeof cv);
    CHECK(table_decode(&cs, img, N, &tsv, &len, err, sizeof err) == 0);
    CHECK(tsv && !strcmp(tsv, "id\tc0\n1\t#FFFFFF\n2\t#FF0000\n3\t#00FF00\n4\t#0000FF\n5\t#101010\n"));
    memset(img2, 0, N);
    CHECK(table_encode(&cs, tsv, "p.tsv", img2, N, 0, err, sizeof err) == 0 && !memcmp(img2 + 0x2200, cv, sizeof cv));
    free(tsv);
    nr = table_ranges(&cs, r, 8);
    CHECK(nr == 1 && r[0].offset == 0x2200 && r[0].len == 10);
    // every 15-bit value round-trips
    {
        static const TableColumn acols[] = {
            { .name = "c0", .kind = COL_COLOR, .offset = 0x0, .count = 0x8000 },
        };
        static const TableSchema as = { .name = "all", .rows = 0x8000, .cols = acols, .ncols = 1 };
        uint8_t *big = malloc(0x10000), *big2 = calloc(0x10000, 1);
        for (unsigned v = 0; v < 0x8000; v++) { big[v * 2] = (uint8_t)v; big[v * 2 + 1] = (uint8_t)(v >> 8); }
        CHECK(table_decode(&as, big, 0x10000, &tsv, &len, err, sizeof err) == 0);
        CHECK(tsv && table_encode(&as, tsv, "a.tsv", big2, 0x10000, 0, err, sizeof err) == 0 && !memcmp(big, big2, 0x10000));
        free(tsv);
        // bit 15 set cannot round-trip
        big[1] |= 0x80;
        CHECK(table_decode(&as, big, 0x10000, &tsv, &len, err, sizeof err) == -1 && strstr(err, "bit 15"));
        free(big);
        free(big2);
    }
    // malformed cells name file and line
    memcpy(img2, img, N);
    CHECK(table_encode(&cs, "id\tc0\n1\tFF0000\n", "p.tsv", img2, N, 1, err, sizeof err) == -1 && strstr(err, "p.tsv:2:"));
    CHECK(table_encode(&cs, "id\tc0\n1\t#FF00\n", "p.tsv", img2, N, 1, err, sizeof err) == -1 && strstr(err, "p.tsv:2:"));
    CHECK(table_encode(&cs, "id\tc0\n1\t#FF0000\n2\t#GG0000\n", "p.tsv", img2, N, 1, err, sizeof err) == -1 &&
          strstr(err, "p.tsv:3:"));
    // overlay edit of one colour (lowercase accepted)
    memcpy(img2, img, N);
    CHECK(table_encode(&cs, "id\tc0\n3\t#0000ff\n", "p.tsv", img2, N, 1, err, sizeof err) == 0);
    CHECK(img2[0x2204] == 0x00 && img2[0x2205] == 0x7C && !memcmp(img2 + 0x2200, cv, 4) && !memcmp(img2 + 0x2206, cv + 6, 4));

    // bit fields: three columns share one u16 word (5+5+5 bits, bit 15 unused), stride 2
    {
        static const TableColumn bcols[] = {
            { .name = "a", .kind = COL_BITS, .offset = 0x2400, .count = 3, .stride = 2, .shift = 10, .width = 5 },
            { .name = "b", .kind = COL_BITS, .offset = 0x2400, .count = 3, .stride = 2, .shift = 5, .width = 5 },
            { .name = "s", .kind = COL_BITS, .offset = 0x2400, .count = 3, .stride = 2, .shift = 0, .width = 5 },
        };
        static const TableSchema bs = { .name = "bits", .rows = 3, .cols = bcols, .ncols = 3 };
        // words: 0x8000 | 21<<10 | 28<<5 | 2, 0x0000, 0x7FFF
        const uint8_t bw[] = { 0x82, 0xD7, 0x00, 0x00, 0xFF, 0x7F };
        memcpy(img + 0x2400, bw, sizeof bw);
        CHECK(table_ranges(&bs, r, 8) == 1 && r[0].offset == 0x2400 && r[0].len == 6);
        CHECK(table_decode(&bs, img, N, &tsv, &len, err, sizeof err) == 0);
        CHECK(tsv && !strcmp(tsv, "id\ta\tb\ts\n1\t21\t28\t2\n2\t0\t0\t0\n3\t31\t31\t31\n"));
        memset(img2, 0, N);
        CHECK(table_encode(&bs, tsv, "b.tsv", img2, N, 0, err, sizeof err) == 0);
        CHECK(img2[0x2401] == 0x57);
        free(tsv);
        // overlay: only own bits change, the others and bit 15 stay
        memcpy(img2, img, N);
        CHECK(table_encode(&bs, "id\tb\n1\t9\n3\t0\n", "b.tsv", img2, N, 1, err, sizeof err) == 0);
        CHECK(img2[0x2400] == (uint8_t)(((9 << 5) | 2) & 0xFF) && img2[0x2401] == (uint8_t)(0x80 | (21 << 2) | (9 >> 3)));
        CHECK(img2[0x2404] == 0x1F && img2[0x2405] == 0x7C);
        CHECK(table_encode(&bs, "id\ta\ts\n2\t5\t7\n", "b.tsv", img2, N, 1, err, sizeof err) == 0);
        CHECK(img2[0x2402] == 7 && img2[0x2403] == (5 << 2));
        CHECK(table_encode(&bs, "id\ta\n1\t32\n", "b.tsv", img2, N, 1, err, sizeof err) == -1 && strstr(err, "out of range 0..31"));
        CHECK(table_encode(&bs, "id\ta\n1\t-1\n", "b.tsv", img2, N, 1, err, sizeof err) == -1 && strstr(err, "out of range"));
    }

    // sprite labels: stored out of id order, pointers stay in the image, relabelling re-packs in stored order
    {
        static const TableColumn sc[] = {
            { .name = "label", .kind = COL_SPRITES, .offset = 0x0200, .count = 2,
              .bank_base = 0, .block_start = 0x3100, .block_end = 0x3120 },
        };
        static const TableSchema ss = { .name = "labels", .rows = 2, .cols = sc, .ncols = 1 };
        TableRange r[4];
        CHECK(table_ranges(&ss, r, 4) == 1 && r[0].offset == 0x3100 && r[0].len == 0x20);
        memset(img, 0, N);
        // id 1 is stored second: 00 05 00, 89 0084 06 00, 09 0100 (11 bytes); id 2 first: 00 FD 01, 09 0080 (6 bytes)
        const uint8_t l2[] = { 0x00, 0xFD, 0x01, 0x09, 0x80, 0x00 };
        const uint8_t l1[] = { 0x00, 0x05, 0x00, 0x89, 0x84, 0x00, 0x06, 0x00, 0x09, 0x00, 0x01 };
        memcpy(img + 0x3100, l2, sizeof l2);
        memcpy(img + 0x3100 + sizeof l2, l1, sizeof l1);
        img[0x0200] = 0x06 + 0x00; img[0x0201] = 0xB1;      // id 1 at 0x3106 (+0x8000 window)
        img[0x0202] = 0x00; img[0x0203] = 0xB1;             // id 2 at 0x3100
        char *tsv = NULL;
        size_t len = 0;
        CHECK(table_decode(&ss, img, N, &tsv, &len, err, sizeof err) == 0);
        CHECK(tsv && !strcmp(tsv, "id\tlabel\n1\t@5 84:6 100\n2\t@-3,1 80\n"));
        memcpy(img2, img, N);
        CHECK(table_encode(&ss, tsv, "l.tsv", img2, N, 0, err, sizeof err) == 0 && !memcmp(img, img2, N));
        free(tsv);
        // a longer label 1 moves nothing else in front of id 2 (stored order kept) and shifts after it
        CHECK(table_encode(&ss, "id\tlabel\n1\t@0 80:6 82:6 84\n", "l.tsv", img2, N, 1, err, sizeof err) == 0);
        CHECK(img2[0x0200] == 0x06 && img2[0x0201] == 0xB1 && img2[0x0202] == 0x00);
        CHECK(img2[0x3106] == 0x00 && img2[0x3109] == 0x89 && img2[0x310E] == 0x89 && img2[0x3113] == 0x09);
        // too long, bad syntax
        CHECK(table_encode(&ss, "id\tlabel\n1\t@0 80:6 82:6 84:6 86:6 88:6 8A:6 8C\n", "l.tsv", img2, N, 1, err, sizeof err) == -1 &&
              strstr(err, "does not fit"));
        CHECK(table_encode(&ss, "id\tlabel\n1\t0 80\n", "l.tsv", img2, N, 1, err, sizeof err) == -1 && strstr(err, "@X"));
        CHECK(table_encode(&ss, "id\tlabel\n1\t@0 80:6\n", "l.tsv", img2, N, 1, err, sizeof err) == -1 && strstr(err, "no advance"));
        CHECK(table_encode(&ss, "id\tlabel\n1\t@0 80 82\n", "l.tsv", img2, N, 1, err, sizeof err) == -1 && strstr(err, "only the last"));
        CHECK(table_encode(&ss, "id\tlabel\n1\t@0 200\n", "l.tsv", img2, N, 1, err, sizeof err) == -1 && strstr(err, "bad tile"));
    }

    // world-map tables: sizes and the last byte of each stay inside the 1.5 MB image
    {
        const TableSchema *lo = schema_find("locations"), *sl = schema_find("stage_links");
        CHECK(lo && lo->rows == 31 && lo->ncols == 2);
        CHECK(sl && sl->rows == 40 && sl->ncols == 1);
        CHECK(lo && lo->cols[1].offset + 2u * 30 < 0x180000u);
        CHECK(sl && sl->cols[0].offset + 39u < 0x180000u);
    }

    // COL_STRS: strings packed without a pointer table; ranges have no pointer range, strings can shrink but not grow
    {
        static const TableColumn scols[] = {
            { .name = "code", .kind = COL_U8, .offset = 0x1200, .count = 3 },
            { .name = "name", .kind = COL_STRS, .count = 3, .block_start = 0x3000, .block_end = 0x300C },
        };
        static const TableSchema ss = { .name = "strs", .rows = 3, .cols = scols, .ncols = 2 };
        make_image(img);
        img[0x1200] = 7; img[0x1201] = 8; img[0x1202] = 9;
        char *t = NULL;
        size_t tl = 0;
        CHECK(table_decode(&ss, img, N, &t, &tl, err, sizeof err) == 0);
        CHECK(t && !strcmp(t, "id\tcode\tname\n1\t7\tABC\n2\t8\tDE\n3\t9\tFGHI\n"));
        TableRange rr[4];
        CHECK(table_ranges(&ss, rr, 4) == 2 && rr[0].offset == 0x1200 && rr[0].len == 3 && rr[1].offset == 0x3000 &&
              rr[1].len == 12);
        memcpy(img2, img, N);
        CHECK(table_encode(&ss, "id\tname\n2\tX\n", "s.tsv", img2, N, 1, err, sizeof err) == 0);
        CHECK(!memcmp(img2 + 0x3000, "ABC\0X\0FGHI\0\0\0", 12));
        CHECK(table_encode(&ss, "id\tname\n2\tXYZUVW\n", "s.tsv", img2, N, 1, err, sizeof err) == -1 &&
              strstr(err, "does not fit"));
        free(t);
    }

    // music tables: sizes, and an unchanged decode -> encode leaves a pseudo-random image identical
    {
        const char *names[] = { "music_menu", "scene_music", "stage_music_type", "music_type_entry" };
        const int rows[] = { 24, 26, 30, 7 };
        size_t big = 0x180000;
        uint8_t *im = malloc(big), *im2 = malloc(big);
        for (size_t i = 0; i < big; i++) im[i] = (uint8_t)(i * 2654435761u >> 13);
        for (int i = 0; i < 24; i++) im[0xE629 + 2 * i] = (uint8_t)(4 + i % 20);       // upload ids must exist (OGRE-113)
        for (int i = 0; i < 26; i++) im[0x2AB26 + 2 * i] = i % 5 ? (uint8_t)(4 + i) : 255;
        for (int k = 0; k < 4; k++) {
            const TableSchema *m = schema_find(names[k]);
            CHECK(m && m->rows == rows[k]);
            if (!m) continue;
            char *txt = NULL; size_t tl = 0;
            CHECK(table_decode(m, im, big, &txt, &tl, err, sizeof err) == 0);
            memcpy(im2, im, big);
            CHECK(txt && table_encode(m, txt, "m.tsv", im2, big, 0, err, sizeof err) == 0);
            CHECK(!memcmp(im, im2, big));
            free(txt);
        }
        free(im);
        free(im2);
    }

    // battle tables (OGRE-59): sizes, byte-exact round trip of the list tables, nibble columns of the attack counts
    {
        const char *names[] = { "random_spell_count", "random_spell", "spell_level" };
        const int rows[] = { 9, 28, 20 };
        size_t big = 0x180000;
        uint8_t *im = malloc(big), *im2 = malloc(big);
        for (size_t i = 0; i < big; i++) im[i] = (uint8_t)(i * 2654435761u >> 13);
        for (int k = 0; k < 3; k++) {
            const TableSchema *m = schema_find(names[k]);
            CHECK(m && m->rows == rows[k]);
            if (!m) continue;
            char *txt = NULL; size_t tl = 0;
            CHECK(table_decode(m, im, big, &txt, &tl, err, sizeof err) == 0);
            memcpy(im2, im, big);
            CHECK(txt && table_encode(m, txt, "m.tsv", im2, big, 0, err, sizeof err) == 0);
            CHECK(!memcmp(im, im2, big));
            free(txt);
        }
        // map_objects (OGRE-126): 203 rows, byte-exact round trip, a code only changes its own byte, bad codes name file and line
        {
            const TableSchema *mo = schema_find("map_objects");
            CHECK(mo && mo->rows == 203);
            memcpy(im2, im, big);
            for (int i = 0; i < 4 * 1024; i++) im2[0x2F8A2 + i] = 3;   // all codes valid; the list bytes FE FF are not checked
            uint8_t *im4 = malloc(big);
            memcpy(im4, im2, big);
            char *txt = NULL; size_t tl = 0;
            CHECK(mo && table_decode(mo, im2, big, &txt, &tl, err, sizeof err) == 0);
            CHECK(txt && strstr(txt, "stage\tobject\tcode") && strstr(txt, "\n204") == NULL);
            CHECK(txt && table_encode(mo, txt, "o.tsv", im4, big, 0, err, sizeof err) == 0 && !memcmp(im2, im4, big));
            free(txt);
            // row 4 = stage 1 object 0 (stage 0 has 3 objects, then FE FF)
            CHECK(mo && table_encode(mo, "id\tcode\n4\t195\n204\t0\n", "o.tsv", im4, big, 1, err, sizeof err) == -1);
            CHECK(mo && table_encode(mo, "id\tcode\n4\t195\n", "o.tsv", im4, big, 1, err, sizeof err) == 0 && im4[0x2F8A2 + 5] == 195);
            CHECK(mo && table_encode(mo, "id\tcode\n5\t254\n", "o.tsv", im4, big, 1, err, sizeof err) == -1 &&
                  strstr(err, "o.tsv:2") && strstr(err, "code"));
            CHECK(mo && table_encode(mo, "id\tcode\n5\t200\n", "o.tsv", im4, big, 1, err, sizeof err) == -1);
            CHECK(mo && table_encode(mo, "id\tcode\n5\t224\n", "o.tsv", im4, big, 1, err, sizeof err) == 0);
            free(im4);
        }
        // random_spell: row 3 is item 1 of list 2 (count byte at 0x19033, item at 0x19034); only that byte changes
        memcpy(im2, im, big);
        CHECK(table_encode(schema_find("random_spell"), "id\tcode\n3\t16\n", "r.tsv", im2, big, 1, err, sizeof err) == 0);
        CHECK(im2[0x19034] == 16 && im2[0x19033] == im[0x19033] && im2[0x19035] == im[0x19035]);
        CHECK(table_encode(schema_find("random_spell_count"), "id\tcount\n2\t4\n", "r.tsv", im2, big, 1, err, sizeof err) == 0 &&
              im2[0x19033] == 4);
        // classes: front_count / back_count are the nibbles of the byte at 0x1F50D + class - 1 and keep each other
        const TableSchema *cs = schema_find("classes");
        CHECK(cs);
        memcpy(im2, im, big);
        CHECK(cs && table_encode(cs, "id\tfront_count\n3\t9\n", "c.tsv", im2, big, 1, err, sizeof err) == 0);
        CHECK(im2[0x1F50F] == (uint8_t)((im[0x1F50F] & 0x0F) | 0x90) && im2[0x1F50E] == im[0x1F50E] && im2[0x1F510] == im[0x1F510]);
        CHECK(cs && table_encode(cs, "id\tback_count\n3\t5\n", "c.tsv", im2, big, 1, err, sizeof err) == 0 && im2[0x1F50F] == 0x95);
        CHECK(cs && table_encode(cs, "id\tfront_count\n3\t16\n", "c.tsv", im2, big, 1, err, sizeof err) == -1);
        // the last class (101) also leaves the next byte (attack_front of class 1) alone
        CHECK(cs && table_encode(cs, "id\tback_count\n101\t7\n", "c.tsv", im2, big, 1, err, sizeof err) == 0 &&
              im2[0x1F571] == (uint8_t)((im[0x1F571] & 0xF0) | 7) && im2[0x1F572] == im[0x1F572]);
        // terrain_speed names (OGRE-98): names and numbers give the same image; an unknown name names file and line
        const TableSchema *ts = schema_find("terrain_speed");
        CHECK(ts);
        memcpy(im2, im, big);
        uint8_t *im3 = malloc(big);
        CHECK(im3);
        memcpy(im3, im, big);
        CHECK(ts && table_encode(ts, "id\tt0\tt9\n3\t800\t700\n", "n.tsv", im2, big, 1, err, sizeof err) == 0);
        CHECK(ts && table_encode(ts, "id\tlight_water\tmountain\nhuman\t800\t700\n", "n.tsv", im3, big, 1, err, sizeof err) == 0);
        CHECK(!memcmp(im2, im3, big) && memcmp(im2, im, big));
        CHECK(ts && table_encode(ts, "id\tlake\n3\t1\n", "bad.tsv", im3, big, 1, err, sizeof err) == -1 &&
              strstr(err, "bad.tsv:1:") && strstr(err, "lake"));
        CHECK(ts && table_encode(ts, "id\tplains\nhorse\t1\n", "bad.tsv", im3, big, 1, err, sizeof err) == -1 &&
              strstr(err, "bad.tsv:2:") && strstr(err, "horse"));
        CHECK(ts && table_encode(ts, "id\tplains\tt3\n3\t1\t2\n", "bad.tsv", im3, big, 1, err, sizeof err) == -1 &&
              strstr(err, "duplicate column"));
        // characters names (OGRE-100): new names, old b0 / b2..b7 names and numbers of the columns write the same bytes
        const TableSchema *cc = schema_find("characters");
        CHECK(cc);
        memcpy(im2, im, big);
        memcpy(im3, im, big);
        CHECK(cc && table_encode(cc, "id\tlevel\tclass\tlevel2\tclass2\tlevel3\tclass3\tformation\tstance\n2\t9\t8\t7\t6\t5\t4\t3\t2\n",
                                 "c.tsv", im2, big, 1, err, sizeof err) == 0);
        CHECK(cc && table_encode(cc, "id\tb0\tclass\tb2\tb3\tb4\tb5\tb6\tb7\n2\t9\t8\t7\t6\t5\t4\t3\t2\n",
                                 "c.tsv", im3, big, 1, err, sizeof err) == 0);
        CHECK(!memcmp(im2, im3, big) && im2[0x2E7AD + 8] == 9 && im2[0x2E7AE + 8] == 8 && im2[0x2E7B3 + 8] == 3 &&
              im2[0x2E7B4 + 8] == 2);
        CHECK(cc && table_encode(cc, "id\tb0\tlevel\n2\t1\t2\n", "bad.tsv", im3, big, 1, err, sizeof err) == -1 &&
              strstr(err, "duplicate column"));
        CHECK(cc && table_encode(cc, "id\tb1\n2\t1\n", "bad.tsv", im3, big, 1, err, sizeof err) == -1 &&
              strstr(err, "bad.tsv:1:") && strstr(err, "b1"));
        // sfx_request names (OGRE-101): the row name and the row id (index + 1) give the same image
        const TableSchema *sq = schema_find("sfx_request");
        CHECK(sq);
        memcpy(im2, im, big);
        memcpy(im3, im, big);
        CHECK(sq && table_encode(sq, "id\tsound\n4\t99\n", "s.tsv", im2, big, 1, err, sizeof err) == 0);
        CHECK(sq && table_encode(sq, "id\tsound\nconfirm\t99\n", "s.tsv", im3, big, 1, err, sizeof err) == 0);
        CHECK(!memcmp(im2, im3, big) && memcmp(im2, im, big) && im3[0x2AB5A + 3] == 99);
        free(im3);
        free(im);
        free(im2);
    }

    free(img);
    free(img2);
    return g_failures != 0;
}
