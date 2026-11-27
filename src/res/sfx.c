#include "res/sfx.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/audio.h"
#include "res/fsutil.h"
#include "res/song.h"

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    if (!err || !errlen) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

// The block of upload chain 0 at ARAM $1E00.
static int sfx_block(const uint8_t *img, size_t size, size_t *off, size_t *len, char *err, size_t errlen) {
    if (audio_chain_block(img, size, 0, SFX_BASE, off, len, err, errlen) != 0) return -1;
    if (*len < SFX_TABLE_BYTES || *len > SFX_MAX_SIZE || *off + *len > size) {
        seterr(err, errlen, "sound effect block has an unexpected size (%zu bytes)", *len);
        return -1;
    }
    return 0;
}

int sfx_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen) {
    size_t off, len;
    char e[300], dir[1300], path[1400];
    if (sfx_block(img, size, &off, &len, e, sizeof e) != 0) { seterr(err, errlen, "%s", e); return -1; }
    char *text;
    if (sfx_to_text(img + off, len, &text, e, sizeof e) != 0) { seterr(err, errlen, "sound effects: %s", e); return -1; }
    snprintf(dir, sizeof dir, "%s/audio", pack_dir);
    if (fs_mkdir_p(dir) != 0) { free(text); seterr(err, errlen, "cannot create %s", dir); return -1; }
    snprintf(path, sizeof path, "%s/sfx.txt", dir);
    FILE *f = fopen(path, "wb");
    int ok = f && fputs(text, f) != EOF;
    if (f && fclose(f) != 0) ok = 0;
    free(text);
    if (!ok) { seterr(err, errlen, "cannot write %s", path); return -1; }
    return 0;
}

int sfx_apply_text(uint8_t *img, size_t size, const char *text, const char *label, char *err, size_t errlen) {
    size_t off, len, dlen;
    char e[300];
    uint8_t *data;
    if (sfx_block(img, size, &off, &len, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); return -1; }
    if (sfx_from_text(text, len, &data, &dlen, label, err, errlen) != 0) return -1;
    memcpy(img + off, data, dlen);
    memset(img + off + dlen, 0, len - dlen);
    free(data);
    return 0;
}
