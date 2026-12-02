#include "res/audio.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "res/brr.h"
#include "res/fsutil.h"
#include "res/lzblock.h"
#include "res/wav.h"

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    if (!err || !errlen) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

#define MAX_BLOCKS 16
typedef struct { int addr; int len; size_t off; } Blk;   // off = file offset of the data
typedef struct { Blk b[MAX_BLOCKS]; int n; size_t end; } Chain;   // end = file offset of the terminator

static unsigned rd16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }

static int chain_load(const uint8_t *img, size_t size, int entry, Chain *c, char *err, size_t errlen) {
    if (AUDIO_UPLOAD_BANKS + AUDIO_UPLOAD_COUNT > size) { seterr(err, errlen, "image too small for the upload table"); return -1; }
    unsigned word = rd16(img + AUDIO_UPLOAD_TABLE + 2 * entry), bank = img[AUDIO_UPLOAD_BANKS + entry] & 0x7Fu;
    if (word < 0x8000) { seterr(err, errlen, "upload entry %d: bad address %04X", entry, word); return -1; }
    size_t pos = (size_t)bank * 0x8000 + (word - 0x8000);
    c->n = 0;
    for (;;) {
        if (pos + 4 > size) { seterr(err, errlen, "upload entry %d: chain runs past the image", entry); return -1; }
        int len = (int)rd16(img + pos), addr = (int)rd16(img + pos + 2);
        if (len == 0) { c->end = pos; return 0; }
        if (c->n >= MAX_BLOCKS || pos + 4 + (size_t)len > size) {
            seterr(err, errlen, "upload entry %d: malformed chain", entry);
            return -1;
        }
        c->b[c->n++] = (Blk){ addr, len, pos + 4 };
        pos += 4 + (size_t)len;
    }
}

int audio_chain_block(const uint8_t *img, size_t size, int entry, int aram, size_t *off, size_t *len, char *err,
                      size_t errlen) {
    Chain c;
    if (entry < 0 || entry >= AUDIO_UPLOAD_COUNT) { seterr(err, errlen, "upload entry %d does not exist", entry); return -1; }
    if (chain_load(img, size, entry, &c, err, errlen) != 0) return -1;
    for (int i = 0; i < c.n; i++)
        if (c.b[i].addr == aram) {
            *off = c.b[i].off;
            *len = (size_t)c.b[i].len;
            return 0;
        }
    seterr(err, errlen, "upload chain %d has no block at ARAM %04X", entry, aram);
    return -1;
}

// ARAM as the driver sees it after the uploads: the blocks of one or more chains, a later block hiding an
// earlier one. A sample may run from one block into the next one (chain 0's 5000 block ends at A000,
// where chain 2 continues), so samples are read and written through this map.
typedef struct { Blk b[2 * MAX_BLOCKS]; int n; } AMap;

static void amap_add(AMap *m, const Chain *c) {
    for (int i = 0; i < c->n; i++) m->b[m->n++] = c->b[i];
}

// File offset of ARAM address a, or -1 when no block covers it.
static long amap_off(const AMap *m, int a) {
    for (int i = m->n - 1; i >= 0; i--)
        if (a >= m->b[i].addr && a < m->b[i].addr + m->b[i].len) return (long)(m->b[i].off + (size_t)(a - m->b[i].addr));
    return -1;
}

// Locate the BRR data at ARAM address `start`; fill offset, aram, bytes and the end block's flags.
static int locate(const uint8_t *img, const AMap *m, int start, AudioSample *s, const char *what, char *err,
                  size_t errlen) {
    long off = amap_off(m, start);
    if (off < 0) { seterr(err, errlen, "%s: sample at ARAM %04X is not inside an upload block", what, start); return -1; }
    s->offset = (size_t)off;
    s->aram = start;
    for (size_t k = 0;; k++) {
        int a = start + (int)k * 9;
        if (a + 9 > 0x10000 || amap_off(m, a) < 0 || amap_off(m, a + 8) < 0) {
            seterr(err, errlen, "%s: sample at ARAM %04X has no end block inside the uploaded data", what, start);
            return -1;
        }
        int hdr = img[amap_off(m, a)];
        if (hdr & 1) { s->bytes = (k + 1) * 9; s->loopflag = hdr >> 1 & 1; return 0; }
    }
}

static void aram_gather(const uint8_t *img, const AMap *m, int a, size_t n, uint8_t *out) {
    for (size_t i = 0; i < n; i++) out[i] = img[amap_off(m, a + (int)i)];
}
static void aram_scatter(uint8_t *img, const AMap *m, int a, size_t n, const uint8_t *in) {
    for (size_t i = 0; i < n; i++) img[amap_off(m, a + (int)i)] = in[i];
}

static void add_slot(AudioSample *s, int slot, size_t dirent) {
    if (s->nslots < AUDIO_MAX_SLOTS) { s->slots[s->nslots] = slot; s->dirent[s->nslots++] = dirent; }
}

static int set_loop(AudioSample *s, int loopaddr, const char *what, char *err, size_t errlen) {
    s->loop = -1;
    if (!s->loopflag) return 0;   // end block without the loop flag: one-shot
    int d = loopaddr - s->aram;
    if (d < 0 || (size_t)d >= s->bytes || d % 9) {
        seterr(err, errlen, "%s: loop address %04X is not a block of the sample at %04X", what, loopaddr, s->aram);
        return -1;
    }
    s->loop = (long)(d / 9) * 16;
    return 0;
}

int audio_inventory(const uint8_t *img, size_t size, AudioSample **out, int *count, char *err, size_t errlen) {
    Chain c0, c2, sw[7];
    if (chain_load(img, size, 0, &c0, err, errlen) || chain_load(img, size, 2, &c2, err, errlen)) return -1;
    AMap boot = { .n = 0 };
    amap_add(&boot, &c0);
    amap_add(&boot, &c2);
    // The directory (DSP DIR = $18) is uploaded in pieces: blocks inside $1800..$19FF (entries 0-44 at $1800,
    // 64-82 at $1900). Entry n is at $1800 + 4n.
    int total = 0;
    for (int i = 0; i < c0.n; i++)
        if (c0.b[i].addr >= 0x1800 && c0.b[i].addr < 0x1A00) total += c0.b[i].len / 4;
    if (!total) { seterr(err, errlen, "upload chain 0 has no sample directory at ARAM 1800"); return -1; }
    AudioSample *v = calloc((size_t)total + 7, sizeof *v);
    if (!v) { seterr(err, errlen, "out of memory"); return -1; }
    int n = 0;
    for (int slot = 0; slot < 0x80; slot++) {
        const Blk *dir = NULL;
        for (int i = 0; i < c0.n; i++)
            if (c0.b[i].addr >= 0x1800 && c0.b[i].addr <= 0x1800 + 4 * slot &&
                0x1800 + 4 * slot + 4 <= c0.b[i].addr + c0.b[i].len && (c0.b[i].addr & 3) == 0)
                dir = &c0.b[i];
        if (!dir) continue;
        size_t dirent = dir->off + (size_t)(0x1800 + 4 * slot - dir->addr);
        const uint8_t *e = img + dirent;
        int start = (int)rd16(e), loop = (int)rd16(e + 2), j;
        for (j = 0; j < n; j++)
            if (v[j].aram == start) break;
        char what[40];
        snprintf(what, sizeof what, "directory slot %d", slot);
        if (j == n) {
            AudioSample *s = &v[n];
            s->swap = -1;
            if (locate(img, &boot, start, s, what, err, errlen) != 0) goto fail;
            if (set_loop(s, loop, what, err, errlen) != 0) goto fail;
            snprintf(s->name, sizeof s->name, "s%02d", slot);
            n++;
        }
        add_slot(&v[j], slot, dirent);
    }
    for (int k = 0; k < 7; k++) {
        char what[16];
        snprintf(what, sizeof what, "swap%d", k);
        if (chain_load(img, size, 30 + k, &sw[k], err, errlen) != 0) goto fail;
        const Blk *de = NULL;
        for (int i = 0; i < sw[k].n; i++)
            if (sw[k].b[i].addr == 0x18F0 && sw[k].b[i].len == 4) de = &sw[k].b[i];
        if (!de) { seterr(err, errlen, "%s: upload chain %d has no directory entry at ARAM 18F0", what, 30 + k); goto fail; }
        int start = (int)rd16(img + de->off), loop = (int)rd16(img + de->off + 2);
        AMap one = { .n = 0 };
        amap_add(&one, &sw[k]);
        AudioSample *s = &v[n];
        s->swap = k;
        if (locate(img, &one, start, s, what, err, errlen) != 0) goto fail;
        if (set_loop(s, loop, what, err, errlen) != 0) goto fail;
        snprintf(s->name, sizeof s->name, "%s", what);
        add_slot(s, 60, de->off);
        n++;
    }
    *out = v;
    *count = n;
    return 0;
fail:
    free(v);
    return -1;
}

// The map a sample was found in.
static int amap_for(const uint8_t *img, size_t size, const AudioSample *s, AMap *m, char *err, size_t errlen) {
    Chain c;
    m->n = 0;
    if (s->swap >= 0) {
        if (chain_load(img, size, 30 + s->swap, &c, err, errlen) != 0) return -1;
        amap_add(m, &c);
        return 0;
    }
    if (chain_load(img, size, 0, &c, err, errlen) != 0) return -1;
    amap_add(m, &c);
    if (chain_load(img, size, 2, &c, err, errlen) != 0) return -1;
    amap_add(m, &c);
    return 0;
}

int audio_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen) {
    AudioSample *v;
    int n;
    if (audio_inventory(img, size, &v, &n, err, errlen) != 0) return -1;
    char dir[1300], path[1400];
    snprintf(dir, sizeof dir, "%s/audio/samples", pack_dir);
    if (fs_mkdir_p(dir) != 0) { seterr(err, errlen, "cannot create %s", dir); free(v); return -1; }
    snprintf(path, sizeof path, "%s/audio/samples.ini", pack_dir);
    FILE *ini = fopen(path, "wb");
    if (!ini) { seterr(err, errlen, "cannot write %s", path); free(v); return -1; }
    fprintf(ini, "; Instrument samples exported as 32000 Hz mono WAV (decoded once, without looping). Mods replace one\n"
                 "; with [sample] file = x.wav / name = <section name> (docs/MODDING.md). 'loop' is the loop start\n"
                 "; in samples; 'bytes' is the most BRR data a replacement may use.\n");
    int rc = -1;
    for (int i = 0; i < n; i++) {
        const AudioSample *s = &v[i];
        char e[300];
        size_t ns;
        uint8_t *raw = malloc(s->bytes);
        AMap m;
        if (!raw || amap_for(img, size, s, &m, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", s->name, raw ? e : "out of memory"); free(raw); goto done; }
        aram_gather(img, &m, s->aram, s->bytes, raw);
        int16_t *pcm = brr_decode(raw, s->bytes, &ns, NULL, NULL, e, sizeof e);
        free(raw);
        if (!pcm) { seterr(err, errlen, "%s: %s", s->name, e); goto done; }
        snprintf(path, sizeof path, "%s/%s.wav", dir, s->name);
        int wrc = wav_write(path, pcm, ns, AUDIO_RATE, e, sizeof e);
        free(pcm);
        if (wrc != 0) { seterr(err, errlen, "%s: %s", path, e); goto done; }
        fprintf(ini, "\n[%s]\nsource = 0x%zX\nbytes = %zu\nsamples = %zu\n", s->name, s->offset, s->bytes, s->bytes / 9 * 16);
        if (s->loop >= 0) fprintf(ini, "loop = %ld\n", s->loop);
        else fprintf(ini, "loop = none\n");
        fprintf(ini, "slots =");
        for (int k = 0; k < s->nslots; k++) fprintf(ini, " %d", s->slots[k]);
        fprintf(ini, "\n");
    }
    rc = 0;
done:
    if (fclose(ini) != 0 && rc == 0) { seterr(err, errlen, "cannot write samples.ini"); rc = -1; }
    free(v);
    return rc;
}

// Sound RAM that no upload writes and the driver does not use (docs/AUDIO.md 2b). A replacement sample longer than
// the original goes into a block added to upload chain 2 at one of these ranges. The first range starts after the
// longest song (0x3400 + decompressed chain length) and is computed.
#define NFREE 4
static void free_ranges(const uint8_t *img, size_t size, int r[NFREE][2]) {
    int songend = 0x3400;
    for (int i = 0; i < 20; i++) {
        size_t dl;
        uint8_t *d = lzblock_load(img, size, LZREF_AUDIO(4 + i), NULL, &dl, NULL, NULL, 0);
        if (!d) continue;
        free(d);
        if (0x3400 + (int)dl > songend) songend = 0x3400 + (int)dl;
    }
    int t[NFREE][2] = { { songend, 0x5000 }, { 0xDA40, 0xDB00 }, { 0xFEF0, 0xFF00 }, { 0xFF04, 0xFFC0 } };
    memcpy(r, t, sizeof t);
}

static int in_free(int r[NFREE][2], int addr) {
    for (int i = 0; i < NFREE; i++)
        if (addr >= r[i][0] && addr < r[i][1]) return 1;
    return 0;
}

int audio_song_limit(const uint8_t *img, size_t size) {
    Chain c;
    int limit = 0x5000;
    if (chain_load(img, size, 2, &c, NULL, 0) != 0) return limit;
    for (int i = 0; i < c.n; i++)
        if (c.b[i].addr >= 0x3400 && c.b[i].addr < limit) limit = c.b[i].addr;
    return limit;
}

// Move the sample s (BRR data brr, blen bytes, loop block lp/16 or none) to a free range: rebuild upload chain 2 with
// the block of the sample's previous place (if it had one) left out and the new block added, store the chain and point
// the directory entries at the new place. On error the image is unchanged.
static int place_sample(uint8_t **img, size_t *size, const AudioSample *s, const uint8_t *brr, size_t blen, long lp,
                        const char *label, char *err, size_t errlen) {
    Chain c2;
    char e[300];
    if (s->swap >= 0) {
        seterr(err, errlen, "%s: sample '%s' is %zu BRR bytes, %zu bytes too long; it is a slot 60 sample that is uploaded "
               "with its own directory entry and cannot move (at most %zu bytes)", label, s->name, blen, blen - s->bytes, s->bytes);
        return -1;
    }
    if (chain_load(*img, *size, 2, &c2, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); return -1; }
    int r[NFREE][2];
    free_ranges(*img, *size, r);
    // blocks that stay: everything except the extra block holding the sample's old data
    Blk keep[MAX_BLOCKS];
    int nk = 0;
    for (int i = 0; i < c2.n; i++) {
        int addr = c2.b[i].addr;
        if (in_free(r, addr) && s->aram >= addr && s->aram < addr + c2.b[i].len) continue;
        keep[nk++] = c2.b[i];
    }
    // best fit gap
    int best = -1, bestgap = 0x10000;
    size_t total = 0, widest = 0;
    for (int i = 0; i < NFREE; i++) {
        int pos = r[i][0];
        for (;;) {
            int next = r[i][1];   // start of the next block in this range after pos
            for (int k = 0; k < nk; k++)
                if (keep[k].addr >= pos && keep[k].addr < next && in_free(r, keep[k].addr)) next = keep[k].addr;
            int gap = next - pos;
            if (gap > 0) {
                total += (size_t)gap;
                if ((size_t)gap > widest) widest = (size_t)gap;
                if ((size_t)gap >= blen && gap < bestgap) { best = pos; bestgap = gap; }
            }
            if (next >= r[i][1]) break;
            for (int k = 0; k < nk; k++)
                if (keep[k].addr == next) { pos = next + keep[k].len; break; }
        }
    }
    if (best < 0) {
        seterr(err, errlen, "%s: sample '%s' is %zu BRR bytes, %zu bytes longer than the original, and no free sound RAM holds it: "
               "%zu bytes are free in total, the largest range is %zu bytes (docs/AUDIO.md 2b)", label, s->name, blen,
               blen - s->bytes, total, widest);
        return -1;
    }
    size_t need = 4;
    for (int i = 0; i < nk; i++) need += 4 + (size_t)keep[i].len;
    need += 4 + blen;
    uint8_t *ch = malloc(need);
    if (!ch) { seterr(err, errlen, "out of memory"); return -1; }
    size_t p = 0;
    for (int i = 0; i < nk; i++) {
        ch[p] = (uint8_t)keep[i].len; ch[p + 1] = (uint8_t)(keep[i].len >> 8);
        ch[p + 2] = (uint8_t)keep[i].addr; ch[p + 3] = (uint8_t)(keep[i].addr >> 8);
        memcpy(ch + p + 4, *img + keep[i].off, (size_t)keep[i].len);
        p += 4 + (size_t)keep[i].len;
    }
    ch[p] = (uint8_t)blen; ch[p + 1] = (uint8_t)(blen >> 8);
    ch[p + 2] = (uint8_t)best; ch[p + 3] = (uint8_t)(best >> 8);
    memcpy(ch + p + 4, brr, blen);
    p += 4 + blen;
    memcpy(ch + p, *img + c2.end, 4);   // terminator: length 0, start address of the driver
    p += 4;
    int rc = lzblock_audio_chain_store(img, size, 2, ch, p, label, e, sizeof e);
    free(ch);
    if (rc != 0) { seterr(err, errlen, "%s", e); return -1; }
    for (int k = 0; k < s->nslots; k++) {
        (*img)[s->dirent[k]] = (uint8_t)best;
        (*img)[s->dirent[k] + 1] = (uint8_t)(best >> 8);
        if (lp >= 0) {
            unsigned la = (unsigned)best + (unsigned)(lp / 16) * 9;
            (*img)[s->dirent[k] + 2] = (uint8_t)la;
            (*img)[s->dirent[k] + 3] = (uint8_t)(la >> 8);
        }
    }
    return 0;
}

int audio_apply_wav(uint8_t **img, size_t *size, const char *name, const uint8_t *wav, size_t wavlen, long loop,
                    const char *label, char *err, size_t errlen) {
    char e[300];
    AudioSample *v;
    int n, rc = -1;
    if (audio_inventory(*img, *size, &v, &n, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); return -1; }
    const AudioSample *s = NULL;
    for (int i = 0; i < n; i++)
        if (!strcmp(v[i].name, name)) s = &v[i];
    int16_t *pcm = NULL;
    uint8_t *brr = NULL;
    if (!s) { seterr(err, errlen, "%s: unknown sample '%s' (see data/base/audio/samples.ini)", label, name); goto done; }
    size_t ns, blen, maxs = s->bytes / 9 * 16;
    int rate;
    if (wav_read(wav, wavlen, &pcm, &ns, &rate, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); goto done; }
    size_t padded = (ns + 15) / 16 * 16;
    int grow = padded > maxs;   // longer than the original: placed in free sound RAM (place_sample)
    long lp = loop >= 0 ? loop : s->loop;
    if (loop >= 0 && (loop % 16 != 0)) { seterr(err, errlen, "%s: loop %ld must be a multiple of 16", label, loop); goto done; }
    if (lp >= 0 && (size_t)lp >= padded) {
        seterr(err, errlen, "%s: loop start %ld is beyond the end of the new sample (%zu samples, padded to %zu)", label, lp, ns, padded);
        goto done;
    }
    brr = brr_encode(pcm, ns, lp, &blen, e, sizeof e);
    if (!brr) { seterr(err, errlen, "%s: %s", label, e); goto done; }
    if (grow) {
        rc = place_sample(img, size, s, brr, blen, lp, label, err, errlen);
        goto done;
    }
    AMap m;
    if (amap_for(*img, *size, s, &m, e, sizeof e) != 0) { seterr(err, errlen, "%s: %s", label, e); goto done; }
    aram_scatter(*img, &m, s->aram, blen, brr);
    if (lp >= 0) {
        unsigned la = (unsigned)s->aram + (unsigned)(lp / 16) * 9;
        for (int k = 0; k < s->nslots; k++) {
            (*img)[s->dirent[k] + 2] = (uint8_t)la;
            (*img)[s->dirent[k] + 3] = (uint8_t)(la >> 8);
        }
    }
    rc = 0;
done:
    free(pcm); free(brr); free(v);
    return rc;
}
