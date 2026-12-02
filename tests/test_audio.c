// Sample inventory, export, in place replacement and the [sample] mod section (synthetic image).
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "check.h"
#include "mod/mod.h"
#include "res/audio.h"
#include "res/brr.h"
#include "res/fsutil.h"
#include "res/wav.h"

#define SIZE 0x70000u
#define CH0 0x60212u
#define CH2 0x68000u
#define SWAP(k) (0x40000u + (size_t)(k) * 0x100)

static void put16(uint8_t *p, unsigned v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static size_t add_block(uint8_t *img, size_t pos, unsigned addr, const uint8_t *d, unsigned len) {
    put16(img + pos, len); put16(img + pos + 2, addr);
    if (d) memcpy(img + pos + 4, d, len);
    return pos + 4 + len;
}
static void set_entry(uint8_t *img, int i, size_t file) {
    put16(img + AUDIO_UPLOAD_TABLE + 2 * i, 0x8000 + (unsigned)(file & 0x7FFF));
    img[AUDIO_UPLOAD_BANKS + i] = (uint8_t)(0x80 | file >> 15);
}

static uint8_t *brr_sine(int blocks, int loop_block, double w) {
    int n = blocks * 16;
    int16_t *pcm = malloc((size_t)n * 2);
    for (int i = 0; i < n; i++) pcm[i] = (int16_t)(9000 * sin(i * w));
    size_t len;
    char err[200];
    uint8_t *b = brr_encode(pcm, (size_t)n, loop_block < 0 ? -1 : loop_block * 16, &len, err, sizeof err);
    free(pcm);
    return b;
}

// Slots: 0,1 -> A (5 blocks, loop at block 2), 2 -> B (3 blocks, one-shot, loop field = C), 3 -> C (2 blocks, loops at 0).
// A at ARAM 5000, B at 502D, C at 5048. Swap k: one sample of 2 + k blocks, loops at block 1.
static uint8_t *make_img(void) {
    uint8_t *img = calloc(1, SIZE);
    uint8_t dirb[16], smp[0x80];
    memset(smp, 0, sizeof smp);
    uint8_t *a = brr_sine(5, 2, 0.1), *b = brr_sine(3, -1, 0.2), *c = brr_sine(2, 0, 0.3);
    memcpy(smp, a, 45); memcpy(smp + 45, b, 27); memcpy(smp + 72, c, 18);
    free(a); free(b); free(c);
    put16(dirb + 0, 0x5000); put16(dirb + 2, 0x5000 + 18);
    put16(dirb + 4, 0x5000); put16(dirb + 6, 0x5000 + 18);
    put16(dirb + 8, 0x502D); put16(dirb + 10, 0x5048);
    put16(dirb + 12, 0x5048); put16(dirb + 14, 0x5048);
    uint8_t junk[8] = { 1, 2, 3, 4, 5, 6, 7, 8 };
    size_t p = CH0;
    p = add_block(img, p, 0x0500, junk, 8);
    p = add_block(img, p, 0x1800, dirb, 16);
    p = add_block(img, p, 0x5000, smp, 0x80);
    uint8_t dir2[8];   // second directory piece: entries 64 (-> C) and 65 (-> B), as at ARAM $1900 in the game
    put16(dir2 + 0, 0x5048); put16(dir2 + 2, 0x5048);
    put16(dir2 + 4, 0x502D); put16(dir2 + 6, 0x5048);
    p = add_block(img, p, 0x1900, dir2, 8);
    add_block(img, p, 0x0500, NULL, 0);
    set_entry(img, 0, CH0);
    p = add_block(img, CH2, 0xA000, junk, 8);
    add_block(img, p, 0, NULL, 0);
    set_entry(img, 2, CH2);
    for (int k = 0; k < 7; k++) {
        uint8_t d[4], par[6] = { 9, 9, 9, 9, 9, 9 };
        uint8_t *s = brr_sine(2 + k, 1, 0.15 + 0.01 * k);
        put16(d, 0xE900); put16(d + 2, 0xE900 + 9);
        p = add_block(img, SWAP(k), 0x18F0, d, 4);
        p = add_block(img, p, 0xE900, s, (unsigned)(2 + k) * 9);
        p = add_block(img, p, 0x1DF8, par, 6);
        add_block(img, p, 0x18F0, NULL, 0);
        set_entry(img, 30 + k, SWAP(k));
        free(s);
    }
    return img;
}

static int find(AudioSample *v, int n, const char *name) {
    for (int i = 0; i < n; i++) if (!strcmp(v[i].name, name)) return i;
    return -1;
}

static uint8_t *square_wav(size_t n, size_t *len) {
    uint8_t *w = malloc(44 + n * 2);
    int16_t *pcm = malloc(n * 2);
    for (size_t i = 0; i < n; i++) pcm[i] = (i / 16) & 1 ? 8000 : -8000;
    char tmp[] = "test_audio_tmp.wav", err[200];
    wav_write(tmp, pcm, n, 22050, err, sizeof err);
    FILE *f = fopen(tmp, "rb");
    *len = fread(w, 1, 44 + n * 2, f);
    fclose(f);
    remove(tmp);
    free(pcm);
    return w;
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    char err[400];
    uint8_t *img = make_img();
    AudioSample *v;
    int n;
    CHECK(audio_inventory(img, SIZE, &v, &n, err, sizeof err) == 0);
    CHECK(n == 3 + 7);
    int a = find(v, n, "s00"), b = find(v, n, "s02"), c = find(v, n, "s03"), s3 = find(v, n, "swap3");
    CHECK(a >= 0 && b >= 0 && c >= 0 && s3 >= 0 && find(v, n, "s01") < 0 && find(v, n, "swap6") >= 0);
    if (a >= 0) CHECK(v[a].bytes == 45 && v[a].loop == 32 && v[a].nslots == 2 && v[a].slots[1] == 1 && v[a].aram == 0x5000);
    if (b >= 0) CHECK(v[b].bytes == 27 && v[b].loop == -1 && v[b].nslots == 2 && v[b].offset == CH0 + 4 + 8 + 4 + 16 + 4 + 45);
    if (c >= 0) CHECK(v[c].bytes == 18 && v[c].loop == 0 && v[c].nslots == 2 && v[c].slots[1] == 64);
    if (b >= 0) CHECK(v[b].nslots == 2 && v[b].slots[1] == 65);
    if (s3 >= 0) CHECK(v[s3].bytes == 45 && v[s3].loop == 16 && v[s3].slots[0] == 60 && v[s3].aram == 0xE900);
    free(v);

    // export
    char root[1024], path[1200];
    snprintf(root, sizeof root, "test_audio_tmp_dir");
    fs_rmtree(root);
    CHECK(audio_write_pack(root, img, SIZE, err, sizeof err) == 0);
    snprintf(path, sizeof path, "%s/audio/samples/s00.wav", root);
    uint8_t *w;
    size_t wl;
    CHECK(fs_read_file(path, &w, &wl) == 0 && wl == 44 + 5 * 16 * 2);
    int16_t *pcm = NULL;
    size_t ns = 0;
    int rate = 0;
    CHECK(wav_read(w, wl, &pcm, &ns, &rate, err, sizeof err) == 0 && ns == 80 && rate == 32000);
    free(w); free(pcm);
    snprintf(path, sizeof path, "%s/audio/samples/swap6.wav", root);
    CHECK(fs_exists(path));
    snprintf(path, sizeof path, "%s/audio/samples.ini", root);
    CHECK(fs_read_file(path, &w, &wl) == 0 && strstr((char *)w, "[s00]\nsource = 0x") && strstr((char *)w, "loop = 32\nslots = 0 1")
          && strstr((char *)w, "[s02]") && strstr((char *)w, "loop = none"));
    free(w);
    fs_rmtree(root);

    // apply: shorter square wave on s00 keeps the loop point and updates both slots
    size_t wlen, sz = SIZE, sz2 = SIZE;
    uint8_t *sq = square_wav(64, &wlen);
    uint8_t *orig = malloc(SIZE);
    memcpy(orig, img, SIZE);
    CHECK(audio_apply_wav(&img, &sz, "s00", sq, wlen, -1, "t.wav", err, sizeof err) == 0);
    CHECK(memcmp(img, orig, SIZE) != 0);
    CHECK(img[CH0 + 4 + 8 + 4 + 16 + 4 + 36] & 1);          // end block of the 4 block sample at 36
    // inventory afterwards: s00 now ends after 36 bytes? the original 45 bytes remain addressable only up to the end block
    CHECK(audio_inventory(img, SIZE, &v, &n, err, sizeof err) == 0);
    a = find(v, n, "s00");
    CHECK(a >= 0 && v[a].bytes == 36 && v[a].loop == 32);
    free(v);
    // directory loop fields: A start 5000, loop block 2 -> 5012 for slots 0 and 1
    size_t dir = CH0 + 4 + 8 + 4;
    CHECK(img[dir + 2] == 0x12 && img[dir + 3] == 0x50 && img[dir + 6] == 0x12);
    // neighbours untouched
    CHECK(!memcmp(img + dir + 8, orig + dir + 8, 8));
    CHECK(!memcmp(img + CH0 + 4 + 8 + 4 + 16 + 4 + 45, orig + CH0 + 4 + 8 + 4 + 16 + 4 + 45, 35));

    size_t len32;
    uint8_t *sq32 = square_wav(32, &len32);
    const size_t S02 = CH0 + 4 + 8 + 4 + 16 + 4 + 45;
    // loop override on a one-shot: s02 gets loop 16 -> slot 2 loop field = 502D + 9
    uint8_t *img2 = malloc(SIZE);
    memcpy(img2, img, SIZE);
    CHECK(audio_apply_wav(&img2, &sz2, "s02", sq32, len32, 16, "t.wav", err, sizeof err) == 0);
    CHECK(img2[dir + 10] == 0x36 && img2[dir + 11] == 0x50);
    // one-shot stays one-shot without loop: loop field untouched, end block without loop bit
    memcpy(img2, img, SIZE);
    CHECK(audio_apply_wav(&img2, &sz2, "s02", sq32, len32, -1, "t.wav", err, sizeof err) == 0);
    CHECK(img2[dir + 10] == 0x48 && img2[dir + 11] == 0x50);
    CHECK((img2[S02 + 9] & 3) == 1);

    // swap sample: loop field in the 4 byte block
    memcpy(img2, img, SIZE);
    CHECK(audio_apply_wav(&img2, &sz2, "swap0", sq32, len32, 0, "t.wav", err, sizeof err) == 0);
    CHECK(img2[SWAP(0) + 4 + 2] == 0x00 && img2[SWAP(0) + 4 + 3] == 0xE9);

    // longer than the original: s03 has 2 blocks = 32 samples; 64 samples go to free sound RAM (chain 2 is copied to the
    // expansion area with an added block at 0xFF04, the smallest free range that fits) and the
    // directory entry (slot 3 and slot 64) points there; the old data and the other samples stay
    memcpy(img2, img, SIZE);
    sz2 = SIZE;
    CHECK(audio_apply_wav(&img2, &sz2, "s03", sq, wlen, -1, "t.wav", err, sizeof err) == 0);
    CHECK(sz2 > SIZE && !memcmp(img2, img, 0x601A3));
    CHECK(audio_inventory(img2, sz2, &v, &n, err, sizeof err) == 0);
    c = find(v, n, "s03");
    CHECK(c >= 0 && v[c].aram == 0xFF04 && v[c].bytes == 36 && v[c].loop == 0 && v[c].nslots == 2);
    a = find(v, n, "s00");
    CHECK(a >= 0 && v[a].bytes == 36 && v[a].aram == 0x5000 && find(v, n, "s02") >= 0 && v[find(v, n, "s02")].bytes == 27);
    free(v);
    {
        size_t o = CH0 + 4 + 8 + 4 + 16 + 4 + 72;   // old data of s03 stays
        CHECK(!memcmp(img2 + o, img + o, 18));
        uint8_t *chb = img2 + (size_t)(img2[AUDIO_UPLOAD_BANKS + 2] & 0x7F) * 0x8000 + (img2[AUDIO_UPLOAD_TABLE + 4] | (img2[AUDIO_UPLOAD_TABLE + 5] << 8)) - 0x8000;
        CHECK(chb[2] == 0x00 && chb[3] == 0xA0);   // the original block of chain 2 comes first
        uint8_t *nb = chb + 4 + 8;
        CHECK(nb[0] == 36 && nb[1] == 0 && nb[2] == 0x04 && nb[3] == 0xFF && nb[4 + 36] == 0 && nb[5 + 36] == 0);   // new block, terminator
        size_t one, ln;
        CHECK(audio_chain_block(img2, sz2, 2, 0xFF04, &one, &ln, err, sizeof err) == 0 && ln == 36);
        // a second, longer replacement of the same sample reuses the range (the old block is dropped)
        uint8_t *big = square_wav(96, &wlen);
        CHECK(audio_apply_wav(&img2, &sz2, "s03", big, wlen, -1, "t.wav", err, sizeof err) == 0);
        CHECK(audio_chain_block(img2, sz2, 2, 0xFF04, &one, &ln, err, sizeof err) == 0 && ln == 54);
        free(big);
    }
    // no room: more BRR than all free ranges together (the swap slot 60 samples cannot move at all)
    {
        size_t hl;
        uint8_t *huge = square_wav(14000, &hl);
        memcpy(img2, img, SIZE);
        sz2 = SIZE;
        CHECK(audio_apply_wav(&img2, &sz2, "s03", huge, hl, -1, "mods/m/huge.wav", err, sizeof err) != 0);
        CHECK(strstr(err, "mods/m/huge.wav") && strstr(err, "no free sound RAM") && strstr(err, "bytes are free in total"));
        CHECK(sz2 == SIZE && !memcmp(img2, img, SIZE));
        free(huge);
        CHECK(audio_apply_wav(&img2, &sz2, "swap0", sq, wlen, -1, "t.wav", err, sizeof err) != 0 && strstr(err, "cannot move"));
    }
    memcpy(img2, img, SIZE);
    sz2 = SIZE;
    // loop beyond end, loop not a multiple of 16, unknown name, bad wav: image unchanged
    CHECK(audio_apply_wav(&img2, &sz2, "s00", sq, wlen, 64, "t.wav", err, sizeof err) != 0 && strstr(err, "beyond"));
    CHECK(audio_apply_wav(&img2, &sz2, "s00", sq, wlen, 5, "t.wav", err, sizeof err) != 0 && strstr(err, "multiple of 16"));
    CHECK(audio_apply_wav(&img2, &sz2, "nope", sq, wlen, -1, "t.wav", err, sizeof err) != 0 && strstr(err, "unknown sample"));
    CHECK(audio_apply_wav(&img2, &sz2, "s00", sq, 10, -1, "t.wav", err, sizeof err) != 0 && strstr(err, "t.wav"));
    CHECK(!memcmp(img2, img, SIZE));

    // [sample] mod section
    char mods[1024];
    snprintf(mods, sizeof mods, "test_audio_tmp_mods");
    fs_rmtree(mods);
    snprintf(path, sizeof path, "%s/m/sq.wav", mods);
    fs_mkdir_p(mods);
    snprintf(path, sizeof path, "%s/m", mods);
    fs_mkdir_p(path);
    snprintf(path, sizeof path, "%s/m/sq.wav", mods);
    FILE *f = fopen(path, "wb"); fwrite(sq32, 1, len32, f); fclose(f);
    snprintf(path, sizeof path, "%s/m/mod.ini", mods);
    f = fopen(path, "wb");
    fputs("[mod]\nname = Squares\n[sample]\nfile = sq.wav\nname = s02\nloop = 16\n", f);
    fclose(f);
    memcpy(img2, orig, SIZE);
    sz = SIZE;
    CHECK(mod_apply_all(mods, NULL, 0, &img2, &sz, NULL, err, sizeof err) == 0);
    CHECK(img2[dir + 10] == 0x36 && memcmp(img2, orig, SIZE) != 0);
    f = fopen(path, "wb");
    fputs("[mod]\nname = Bad\n[sample]\nfile = sq.wav\nname = s99\n", f);
    fclose(f);
    CHECK(mod_apply_all(mods, NULL, 0, &img2, &sz, NULL, err, sizeof err) != 0 && strstr(err, "unknown sample") && strstr(err, "Bad"));
    f = fopen(path, "wb");
    fputs("[sample]\nfile = sq.wav\nname = s02\nloop = 7\n", f);
    fclose(f);
    CHECK(mod_apply_all(mods, NULL, 0, &img2, &sz, NULL, err, sizeof err) != 0 && strstr(err, "loop must be"));
    fs_rmtree(mods);

    free(sq); free(sq32); free(img); free(img2); free(orig);
    return g_failures != 0;
}
