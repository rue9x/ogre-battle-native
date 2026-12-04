#include "res/music.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/audio.h"
#include "res/fsutil.h"
#include "res/lzblock.h"
#include "res/song.h"

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    if (!err || !errlen) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

// Load song n: *block = decompressed upload chain, *song points into it (*slen bytes).
static int song_load(const uint8_t *img, size_t size, int n, uint8_t **block, const uint8_t **song, size_t *slen,
                     size_t *off, char *err, size_t errlen) {
    char e[200];
    size_t dlen;
    *block = lzblock_load(img, size, LZREF_AUDIO(MUSIC_FIRST_ENTRY + n), off, &dlen, NULL, e, sizeof e);
    if (!*block) { seterr(err, errlen, "song %d: %s", n, e); return -1; }
    const uint8_t *d = *block;
    size_t len = dlen >= 4 ? (size_t)(d[0] | d[1] << 8) : 0;
    if (dlen < 8 || 4 + len + 4 > dlen || (d[2] | d[3] << 8) != SONG_BASE || len == 0) {
        seterr(err, errlen, "song %d: not an upload chain of one block at ARAM %04X", n, SONG_BASE);
        free(*block);
        return -1;
    }
    *song = d + 4;
    *slen = len;
    return 0;
}

int music_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen) {
    char dir[1300], path[1400];
    snprintf(dir, sizeof dir, "%s/audio/songs", pack_dir);
    if (fs_mkdir_p(dir) != 0) { seterr(err, errlen, "cannot create %s", dir); return -1; }
    snprintf(path, sizeof path, "%s/audio/songs.ini", pack_dir);
    FILE *ini = fopen(path, "wb");
    if (!ini) { seterr(err, errlen, "cannot write %s", path); return -1; }
    fprintf(ini, "; Songs exported as text (docs/AUDIO.md). Mods replace one with [song] file = x.txt / song = <number>.\n"
                 "; 'upload' is the entry of the audio upload table, 'source' the image offset of the song's LZ block,\n"
                 "; 'bytes' the size of the song data (at most %d).\n", SONG_MAX_SIZE);
    int rc = -1;
    for (int n = 0; n < MUSIC_COUNT; n++) {
        uint8_t *blk;
        const uint8_t *song;
        size_t slen, off;
        char e[300];
        if (song_load(img, size, n, &blk, &song, &slen, &off, e, sizeof e) != 0) { seterr(err, errlen, "%s", e); goto done; }
        char *text;
        int r = song_to_text(song, slen, SONG_BASE, &text, e, sizeof e);
        free(blk);
        if (r != 0) { seterr(err, errlen, "song %d: %s", n, e); goto done; }
        snprintf(path, sizeof path, "%s/song_%02d.txt", dir, n);
        FILE *f = fopen(path, "wb");
        if (!f || fputs(text, f) == EOF) {
            seterr(err, errlen, "cannot write %s", path);
            if (f) fclose(f);
            free(text);
            goto done;
        }
        free(text);
        if (fclose(f) != 0) { seterr(err, errlen, "cannot write %s", path); goto done; }
        fprintf(ini, "\n[song_%02d]\nupload = %d\nsource = 0x%zX\nbytes = %zu\n", n, MUSIC_FIRST_ENTRY + n, off, slen);
    }
    rc = 0;
done:
    if (fclose(ini) != 0 && rc == 0) { seterr(err, errlen, "cannot write songs.ini"); rc = -1; }
    return rc;
}

static int g_new_extra[MUSIC_NEW_MAX];   // 1 + index of the added block, 0 = none
static int g_new_declared;               // number of added songs the mod declares (the highest song - 32)

void music_reset(void) { memset(g_new_extra, 0, sizeof g_new_extra); g_new_declared = 0; }
void music_declare_new(int song) {
    if (song - MUSIC_NEW_SONG + 1 > g_new_declared) g_new_declared = song - MUSIC_NEW_SONG + 1;
}
int music_upload_limit(void) { return AUDIO_UPLOAD_COUNT - 1 + g_new_declared; }
uint32_t music_new_address(int i) {
    size_t off;
    if (i < 0 || i >= MUSIC_NEW_MAX || !g_new_extra[i] || lzblock_extra_offset(g_new_extra[i] - 1, &off) != 0) return 0;
    return ((uint32_t)(off >> 15) << 16) | 0x8000u | (uint32_t)(off & 0x7FFF);
}

int music_apply_text(uint8_t **img, size_t *size, int song, const char *text, const char *label, char *err,
                     size_t errlen) {
    int added = song >= MUSIC_NEW_SONG && song < MUSIC_NEW_SONG + MUSIC_NEW_MAX;
    if (!added && (song < 0 || song >= MUSIC_COUNT)) {
        seterr(err, errlen, "%s: song %d is not in 0..%d or %d..%d (at most %d added songs)", label, song, MUSIC_COUNT - 1,
               MUSIC_NEW_SONG, MUSIC_NEW_SONG + MUSIC_NEW_MAX - 1, MUSIC_NEW_MAX);
        return -1;
    }
    if (added && song > MUSIC_NEW_SONG && !g_new_extra[song - MUSIC_NEW_SONG - 1]) {
        seterr(err, errlen, "%s: song %d: the added songs come in order, add song %d first", label, song, song - 1);
        return -1;
    }
    uint8_t *data;
    size_t len;
    if (song_from_text(text, SONG_BASE, &data, &len, label, err, errlen) != 0) return -1;
    int limit = audio_song_limit(*img, *size);
    if (SONG_BASE + len + 8 > (size_t)limit) {
        seterr(err, errlen, "%s: song %d is %zu bytes and reaches ARAM %04zX, where a replacement sample is stored (from %04X)",
               label, song, len, SONG_BASE + len + 8, limit);
        free(data);
        return -1;
    }
    uint8_t *blk = malloc(len + 8);
    if (!blk) { free(data); seterr(err, errlen, "out of memory"); return -1; }
    blk[0] = (uint8_t)len;
    blk[1] = (uint8_t)(len >> 8);
    blk[2] = (uint8_t)SONG_BASE;
    blk[3] = (uint8_t)(SONG_BASE >> 8);
    memcpy(blk + 4, data, len);
    memcpy(blk + 4 + len, "\0\0\0\5", 4);
    free(data);
    int rc = -1;
    char e[300];
    if (added) {
        char what[40];
        snprintf(what, sizeof what, "added song %d", song);
        int idx = lzblock_extra_add(img, size, blk, len + 8, what, e, sizeof e);
        if (idx < 0) { seterr(err, errlen, "%s: %s", label, e); goto done; }
        g_new_extra[song - MUSIC_NEW_SONG] = idx + 1;
        music_declare_new(song);
        rc = 0;
        goto done;
    }
    uint8_t *old;
    const uint8_t *os;
    size_t olen, off;
    if (song_load(*img, *size, song, &old, &os, &olen, &off, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); goto done; }
    int same = olen == len && !memcmp(os, blk + 4, len);
    free(old);
    if (same) { rc = 0; goto done; }
    char what[40];
    snprintf(what, sizeof what, "song %d", song);
    if (lzblock_store(img, size, LZREF_AUDIO(MUSIC_FIRST_ENTRY + song), blk, len + 8, what, e, sizeof e) != 0) {
        seterr(err, errlen, "%s: %s", label, e);
        goto done;
    }
    rc = 0;
done:
    free(blk);
    return rc;
}
