#include "res/song.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void seterr(char *err, size_t errlen, const char *fmt, ...) __attribute__((format(printf, 3, 4)));
static void seterr(char *err, size_t errlen, const char *fmt, ...) {
    if (!err || !errlen) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errlen, fmt, ap);
    va_end(ap);
}

typedef enum {
    K_NONE, K_HEADER, K_PATTERN, K_REPEAT, K_JUMP, K_LISTEND, K_TRACKS, K_LEN, K_NOTE, K_TIE, K_REST, K_PERC,
    K_CMD, K_TRACKEND, K_DB, K_SFXTAB, K_RECORD
} Kind;

// What a bare "end" means after the previous item.
typedef enum { C_NONE, C_LIST, C_TRACK } Ctx;

static Ctx ctx_after(Kind k, Ctx c) {
    switch (k) {
    case K_HEADER: case K_PATTERN: case K_REPEAT: case K_JUMP: return C_LIST;
    case K_LEN: case K_NOTE: case K_TIE: case K_REST: case K_PERC: case K_CMD: return C_TRACK;
    case K_LISTEND: case K_TRACKEND: return c;
    default: return C_NONE;
    }
}

// Commands 0xE0..0xFF: name and argument bytes (0xEF takes a u16 address and a count byte).
static const struct { const char *name; int argc; } CMD[32] = {
    { "instrument", 1 }, { "pan", 1 }, { "pan_fade", 2 }, { "vibrato", 3 }, { "vibrato_off", 0 },
    { "master_volume", 1 }, { "master_volume_fade", 2 }, { "tempo", 1 }, { "tempo_fade", 2 },
    { "global_transpose", 1 }, { "transpose", 1 }, { "tremolo", 3 }, { "tremolo_off", 0 }, { "volume", 1 },
    { "volume_fade", 2 }, { "call", 3 }, { "vibrato_fade", 1 }, { "pitch_env_to", 3 }, { "pitch_env_from", 3 },
    { "pitch_env_off", 0 }, { "tuning", 1 }, { "echo", 3 }, { "echo_off", 0 }, { "echo_params", 3 },
    { "echo_fade", 3 }, { "pitch_slide", 3 }, { "perc_base", 1 }, { "pan_flag", 2 }, { "cmd_FC", 0 },
    { "cmd_FD", 0 }, { "cmd_FE", 0 }, { "cmd_FF", 0 },
};

static const char *const NOTE[12] = { "c", "c+", "d", "d+", "e", "f", "f+", "g", "g+", "a", "a+", "b" };
static const int NOTE_SEMI[7] = { 9, 11, 0, 2, 4, 5, 7 };   // a b c d e f g

static unsigned rd16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }

// Byte offset of the table word of sound effect `id` in the sound effect data: ids 01-7F at (id - 1) * 2 from
// $1E00, ids 80-9E at $1F00 + (id - 80) * 2. -1 for any other id.
static long sfx_slot(int id) {
    if (id >= 1 && id <= 0x7F) return (id - 1) * 2;
    if (id >= 0x80 && id <= SFX_MAX_ID) return 0x100 + (id - 0x80) * 2;
    return -1;
}

// ---- bytes -> text ----

typedef struct {
    const uint8_t *d;
    size_t n;
    int base;
    uint8_t *kind;    // item kind at the first byte of an item
    uint16_t *ilen;
    uint8_t *occ;     // byte covered by an item
    uint8_t *tgt;     // byte is a pointer target
    int *stk;         // work list: off << 2 | type
    size_t nstk;
    int sfx;          // sound effect data (FD takes two track addresses)
    char *err;
    size_t errlen;
} Exp;

enum { W_LIST, W_PATTERN, W_TRACK, W_RECORD };

static int push(Exp *x, size_t off, int type) {
    if (x->kind[off]) return 0;
    x->stk[x->nstk++] = (int)(off << 2) | type;
    return 0;
}

// Record a pointer to address a and queue what it points to.
static int target(Exp *x, unsigned a, int type, size_t from) {
    if (a < (unsigned)x->base || a - (unsigned)x->base >= x->n) {
        seterr(x->err, x->errlen, "pointer %04X at %04zX is outside the song data", a, (size_t)x->base + from);
        return -1;
    }
    x->tgt[a - (unsigned)x->base] = 1;
    return push(x, a - (unsigned)x->base, type);
}

static int place(Exp *x, size_t off, Kind k, size_t len) {
    if (off + len > x->n) {
        seterr(x->err, x->errlen, "item at %04zX runs past the end of the song data", (size_t)x->base + off);
        return -1;
    }
    for (size_t i = 0; i < len; i++)
        if (x->occ[off + i]) {
            seterr(x->err, x->errlen, "item at %04zX overlaps another item", (size_t)x->base + off);
            return -1;
        }
    for (size_t i = 0; i < len; i++) x->occ[off + i] = 1;
    x->kind[off] = (uint8_t)k;
    x->ilen[off] = (uint16_t)len;
    return 0;
}

static int walk_list(Exp *x, size_t off) {
    for (;;) {
        if (off + 2 > x->n) { seterr(x->err, x->errlen, "phrase list at %04zX has no end", (size_t)x->base + off); return -1; }
        if (x->kind[off]) return 0;
        unsigned w = rd16(x->d + off);
        if (w == 0) return place(x, off, K_LISTEND, 2);
        if (w < 0x100) {
            if (off + 4 > x->n) { seterr(x->err, x->errlen, "control at %04zX runs past the end", (size_t)x->base + off); return -1; }
            int jump = w >= 0x80;
            if (place(x, off, jump ? K_JUMP : K_REPEAT, 4) != 0 || target(x, rd16(x->d + off + 2), W_LIST, off) != 0) return -1;
            if (jump) return 0;
            off += 4;
        } else {
            if (place(x, off, K_PATTERN, 2) != 0 || target(x, w, W_PATTERN, off) != 0) return -1;
            off += 2;
        }
    }
}

static int walk_pattern(Exp *x, size_t off) {
    if (place(x, off, K_TRACKS, 16) != 0) return -1;
    for (int k = 0; k < 8; k++) {
        unsigned t = rd16(x->d + off + 2 * (size_t)k);
        if (t && target(x, t, W_TRACK, off) != 0) return -1;
    }
    return 0;
}

static int walk_track(Exp *x, size_t off) {
    for (;;) {
        if (off >= x->n) { seterr(x->err, x->errlen, "track runs past the end of the song data"); return -1; }
        if (x->kind[off]) return 0;
        unsigned b = x->d[off];
        size_t len = 1;
        Kind k;
        if (b == 0) return place(x, off, K_TRACKEND, 1);
        if (b < 0x80) {
            k = K_LEN;
            if (off + 1 < x->n && x->d[off + 1] >= 1 && x->d[off + 1] < 0x80) len = 2;
        } else if (b < 0xC8) k = K_NOTE;
        else if (b == 0xC8) k = K_TIE;
        else if (b == 0xC9) k = K_REST;
        else if (b < 0xE0) k = K_PERC;
        else { k = K_CMD; len = 1 + (size_t)CMD[b - 0xE0].argc; }
        int flagcall = x->sfx && b == 0xFD;   // FD a1 a2: call a1 or a2
        if (flagcall) len = 5;
        if (place(x, off, k, len) != 0) return -1;
        if (b == 0xEF && target(x, rd16(x->d + off + 1), W_TRACK, off) != 0) return -1;
        if (flagcall && (target(x, rd16(x->d + off + 1), W_TRACK, off) != 0 ||
                         target(x, rd16(x->d + off + 3), W_TRACK, off) != 0))
            return -1;
        off += len;
    }
}

// Sound effect record: up to 4 track pointers (one per voice of the effect slot), ended by a 0000 word when
// fewer than 4 are given.
static int walk_record(Exp *x, size_t off) {
    unsigned t[4];
    int n = 0;
    while (n < 4) {
        if (off + 2 * (size_t)n + 2 > x->n) { seterr(x->err, x->errlen, "sound effect record at %04zX runs past the end", (size_t)x->base + off); return -1; }
        unsigned w = rd16(x->d + off + 2 * (size_t)n);
        if ((w >> 8) == 0) {
            if (w != 0) { seterr(x->err, x->errlen, "sound effect record at %04zX ends with %04X, not 0000", (size_t)x->base + off, w); return -1; }
            break;
        }
        t[n++] = w;
    }
    if (place(x, off, K_RECORD, 2 * (size_t)n + (n < 4 ? 2 : 0)) != 0) return -1;
    for (int k = 0; k < n; k++)
        if (target(x, t[k], W_TRACK, off) != 0) return -1;
    return 0;
}

typedef struct { char *p; size_t n, cap; } Buf;

static void bput(Buf *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void bput(Buf *b, const char *fmt, ...) {
    va_list ap;
    char tmp[256];
    va_start(ap, fmt);
    int k = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (k < 0 || !b->p) return;
    if (b->n + (size_t)k + 1 > b->cap) {
        size_t c = (b->cap + (size_t)k + 1) * 2;
        char *g = realloc(b->p, c);
        if (!g) { free(b->p); b->p = NULL; return; }
        b->p = g;
        b->cap = c;
    }
    memcpy(b->p + b->n, tmp, (size_t)k + 1);
    b->n += (size_t)k;
}

static void label(Buf *b, unsigned a) { bput(b, "L%04X", a); }

static int to_text(const uint8_t *data, size_t len, int base, int sfx, char **text, char *err, size_t errlen) {
    *text = NULL;
    if (len == 0) { seterr(err, errlen, "empty song"); return -1; }
    Exp x = { .d = data, .n = len, .base = base, .sfx = sfx, .err = err, .errlen = errlen };
    x.kind = calloc(len, 1);
    x.ilen = calloc(len, sizeof *x.ilen);
    x.occ = calloc(len, 1);
    x.tgt = calloc(len, 1);
    x.stk = malloc((2 * len + 16) * sizeof *x.stk);
    Buf b = { malloc(1024), 0, 1024 };
    int rc = -1;
    if (!x.kind || !x.ilen || !x.occ || !x.tgt || !x.stk || !b.p) { seterr(err, errlen, "out of memory"); goto done; }
    if (sfx) {
        if (len < SFX_TABLE_BYTES) { seterr(err, errlen, "sound effect data is shorter than its tables"); goto done; }
        if (rd16(data + 0xFE) != 0) { seterr(err, errlen, "unexpected data in the spare table word at %04X", base + 0xFE); goto done; }
        if (place(&x, 0, K_SFXTAB, SFX_TABLE_BYTES) != 0) goto done;
        for (int id = 1; id <= SFX_MAX_ID; id++) {
            long pos = sfx_slot(id);
            if (pos >= 0 && rd16(data + pos) && target(&x, rd16(data + pos), W_RECORD, (size_t)pos) != 0) goto done;
        }
    } else {
        size_t nl = data[0];
        if (place(&x, 0, K_HEADER, 1 + 2 * nl) != 0) goto done;
        for (size_t k = 0; k < nl; k++)
            if (target(&x, rd16(data + 1 + 2 * k), W_LIST, 1 + 2 * k) != 0) goto done;
    }
    while (x.nstk) {
        int w = x.stk[--x.nstk];
        size_t off = (size_t)w >> 2;
        int t = w & 3;
        int r = t == W_LIST ? walk_list(&x, off) : t == W_PATTERN ? (x.kind[off] ? 0 : walk_pattern(&x, off))
                : t == W_RECORD ? (x.kind[off] ? 0 : walk_record(&x, off)) : walk_track(&x, off);
        if (r != 0) goto done;
    }
    for (size_t i = 0; i < len; i++)
        if (x.tgt[i] && x.occ[i] && !x.kind[i]) {
            seterr(err, errlen, "pointer to %04zX lands inside an item", (size_t)base + i);
            goto done;
        }

    if (sfx) {
        bput(&b, "; Ogre Battle sound effects (N-SPC tracks, docs/AUDIO.md section 5).\n");
        bput(&b, "; 'sfx ID LABEL' puts the effect with that id (01-7F, 80-9E) on the record at LABEL; ids not listed are unused.\n");
        bput(&b, "; A record lists up to 4 tracks (one per voice of the effect slot). Items after the sfx lines are in address\n");
        bput(&b, "; order; labels may be renamed. db lines are bytes no item covers.\n");
        bput(&b, "; Reassembled at mod time, at most %zu bytes (the size of the original).\n", len);
        bput(&b, "base %X\n", base);
        for (int id = 1; id <= SFX_MAX_ID; id++) {
            long pos = sfx_slot(id);
            if (pos < 0 || !rd16(data + pos)) continue;
            bput(&b, "sfx %02X ", id);
            label(&b, rd16(data + pos));
            bput(&b, "\n");
        }
    } else {
        bput(&b, "; Ogre Battle song (N-SPC). Items in address order; labels may be renamed, items added or removed.\n"
                 "; db lines are bytes no item covers. Reassembled at install/mod time, at most %d bytes.\n"
                 "base %X\n", SONG_MAX_SIZE, base);
    }
    Ctx ctx = C_NONE;
    for (size_t i = 0; i < len;) {
        unsigned addr = (unsigned)base + (unsigned)i;
        if (x.tgt[i]) { label(&b, addr); bput(&b, ":\n"); }
        Kind k = (Kind)x.kind[i];
        if (!k) {   // uncovered bytes up to the next item, label or 16 bytes
            size_t j = i;
            bput(&b, "  db");
            do bput(&b, " %02X", data[j++]); while (j < len && !x.occ[j] && !x.tgt[j] && j - i < 16);
            bput(&b, "\n");
            ctx = C_NONE;
            i = j;
            continue;
        }
        const uint8_t *p = data + i;
        if (k == K_SFXTAB) { i += x.ilen[i]; continue; }
        bput(&b, "  ");
        switch (k) {
        case K_RECORD:
            bput(&b, "record");
            for (size_t q = 0; q < x.ilen[i] / 2 && rd16(p + 2 * q); q++) {   // up to the 0000 terminator
                bput(&b, " ");
                label(&b, rd16(p + 2 * q));
            }
            break;
        case K_HEADER:
            bput(&b, "lists");
            for (size_t q = 0; q < p[0]; q++) { bput(&b, " "); label(&b, rd16(p + 1 + 2 * q)); }
            break;
        case K_PATTERN: bput(&b, "pattern "); label(&b, rd16(p)); break;
        case K_REPEAT: case K_JUMP:
            bput(&b, "%s %02X ", k == K_JUMP ? "jump" : "repeat", p[0]);
            label(&b, rd16(p + 2));
            break;
        case K_LISTEND: bput(&b, ctx == C_LIST ? "end" : "endlist"); break;
        case K_TRACKEND: bput(&b, ctx == C_TRACK ? "end" : "endtrack"); break;
        case K_TRACKS:
            bput(&b, "tracks");
            for (int q = 0; q < 8; q++) {
                unsigned t = rd16(p + 2 * q);
                bput(&b, " ");
                if (t) label(&b, t); else bput(&b, "-");
            }
            break;
        case K_LEN:
            bput(&b, "len %02X", p[0]);
            if (x.ilen[i] == 2) bput(&b, " %02X", p[1]);
            break;
        case K_NOTE: bput(&b, "note %s%d", NOTE[(p[0] - 0x80) % 12], (p[0] - 0x80) / 12 + 1); break;
        case K_TIE: bput(&b, "tie"); break;
        case K_REST: bput(&b, "rest"); break;
        case K_PERC: bput(&b, "perc %d", p[0] - 0xCA); break;
        case K_CMD:
            if (sfx && p[0] == 0xFD) {
                bput(&b, "flag_call ");
                label(&b, rd16(p + 1));
                bput(&b, " ");
                label(&b, rd16(p + 3));
                break;
            }
            bput(&b, "%s", CMD[p[0] - 0xE0].name);
            if (p[0] == 0xEF) { bput(&b, " "); label(&b, rd16(p + 1)); bput(&b, " %02X", p[3]); }
            else for (int q = 1; q < x.ilen[i]; q++) bput(&b, " %02X", p[q]);
            break;
        default: break;
        }
        bput(&b, "\n");
        ctx = ctx_after(k, ctx);
        i += x.ilen[i];
    }
    if (!b.p) { seterr(err, errlen, "out of memory"); goto done; }
    *text = b.p;
    b.p = NULL;
    rc = 0;
done:
    free(b.p); free(x.kind); free(x.ilen); free(x.occ); free(x.tgt); free(x.stk);
    return rc;
}

int song_to_text(const uint8_t *data, size_t len, int base, char **text, char *err, size_t errlen) {
    return to_text(data, len, base, 0, text, err, errlen);
}

int sfx_to_text(const uint8_t *data, size_t len, char **text, char *err, size_t errlen) {
    return to_text(data, len, SFX_BASE, 1, text, err, errlen);
}

// ---- text -> bytes ----

typedef struct { char name[64]; unsigned addr; } Label;
typedef struct { size_t pos; int line; char name[64]; } Fixup;

typedef struct {
    uint8_t *out;
    size_t n;
    Label *labels;
    size_t nlab, caplab;
    Fixup *fix;
    size_t nfix, capfix;
    int base;
    int sfx;            // assembling sound effect data
    size_t limit;       // most bytes
    uint8_t seen[256];  // sfx ids given
    int line;
    const char *fname;
    char *err;
    size_t errlen;
} Asm;

static int fail(Asm *a, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static int fail(Asm *a, const char *fmt, ...) {
    char m[300];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m, sizeof m, fmt, ap);
    va_end(ap);
    seterr(a->err, a->errlen, "%s:%d: %s", a->fname, a->line, m);
    return -1;
}

static int room(Asm *a, size_t k) {
    if (a->n + k > a->limit) {
        if (a->sfx) return fail(a, "sound effect data would be larger than %zu bytes (the size of the original)", a->limit);
        return fail(a, "song would be larger than %d bytes (ARAM 3400..4FFF)", SONG_MAX_SIZE);
    }
    return 0;
}

static int put8(Asm *a, unsigned v) {
    if (room(a, 1) != 0) return -1;
    a->out[a->n++] = (uint8_t)v;
    return 0;
}

static int hexval(Asm *a, const char *t, unsigned lo, unsigned hi, unsigned *v) {
    char *end;
    unsigned long n = *t && strlen(t) <= 2 && isxdigit((unsigned char)*t) ? strtoul(t, &end, 16) : 0xFFFF;
    if (n == 0xFFFF || *end) return fail(a, "'%s' is not a hex byte", t);
    if (n < lo || n > hi) return fail(a, "%s is out of range (%02X..%02X)", t, lo, hi);
    *v = (unsigned)n;
    return 0;
}

static int is_ident(const char *t) {
    if (!(isalpha((unsigned char)*t) || *t == '_')) return 0;
    size_t k = 0;
    for (; t[k]; k++)
        if (!(isalnum((unsigned char)t[k]) || t[k] == '_')) return 0;
    return k < sizeof ((Label *)0)->name;
}

static int add_fixup(Asm *a, size_t pos, const char *t);

// Append a u16 pointer to label t, patched once every label is known.
static int put_ptr(Asm *a, const char *t) {
    if (!is_ident(t)) return fail(a, "'%s' is not a label", t);
    if (room(a, 2) != 0) return -1;
    if (add_fixup(a, a->n, t) != 0) return -1;
    a->out[a->n++] = 0;
    a->out[a->n++] = 0;
    return 0;
}

static int add_fixup(Asm *a, size_t pos, const char *t) {
    if (a->nfix == a->capfix) {
        size_t c = a->capfix ? a->capfix * 2 : 256;
        Fixup *g = realloc(a->fix, c * sizeof *g);
        if (!g) return fail(a, "out of memory");
        a->fix = g;
        a->capfix = c;
    }
    Fixup *f = &a->fix[a->nfix++];
    f->pos = pos;
    f->line = a->line;
    snprintf(f->name, sizeof f->name, "%s", t);
    return 0;
}

static int add_label(Asm *a, const char *name) {
    for (size_t i = 0; i < a->nlab; i++)
        if (!strcmp(a->labels[i].name, name)) return fail(a, "label %s is defined twice", name);
    if (a->nlab == a->caplab) {
        size_t c = a->caplab ? a->caplab * 2 : 256;
        Label *g = realloc(a->labels, c * sizeof *g);
        if (!g) return fail(a, "out of memory");
        a->labels = g;
        a->caplab = c;
    }
    Label *l = &a->labels[a->nlab++];
    snprintf(l->name, sizeof l->name, "%s", name);
    l->addr = (unsigned)a->base + (unsigned)a->n;
    return 0;
}

static int parse_note(const char *t, unsigned *v) {
    int semi = -1;
    if (*t >= 'a' && *t <= 'g') semi = NOTE_SEMI[*t - 'a'];
    else return -1;
    t++;
    if (*t == '+') { semi++; t++; }
    if (semi > 11 || t[0] < '1' || t[0] > '6' || t[1]) return -1;
    *v = 0x80u + (unsigned)(t[0] - '1') * 12 + (unsigned)semi;
    return *v <= 0xC7 ? 0 : -1;
}

static int ieq(const char *a, const char *b) {
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
    return *a == *b;
}

// One item line (tokens already split). *ctx is the meaning of a bare "end".
static int assemble(Asm *a, char **tok, int nt, Ctx *ctx) {
    const char *op = tok[0];
    unsigned v, v2;
    Kind kind = K_NONE;
    if (!strcmp(op, "base")) {
        if (nt != 2) return fail(a, "base needs one hex address");
        char *end;
        unsigned long n = strtoul(tok[1], &end, 16);
        if (*end || !*tok[1] || (int)n != a->base) return fail(a, "base must be %X", a->base);
        if (a->n > (a->sfx ? (size_t)SFX_TABLE_BYTES : 0)) return fail(a, "base must come before the data");
        return 0;
    }
    if (a->sfx && (!strcmp(op, "lists") || !strcmp(op, "pattern") || !strcmp(op, "repeat") || !strcmp(op, "jump") ||
                   !strcmp(op, "endlist") || !strcmp(op, "tracks")))
        return fail(a, "'%s' is for songs; sound effects have sfx lines, records and tracks", op);
    if (!a->sfx && (!strcmp(op, "sfx") || !strcmp(op, "record") || !strcmp(op, "flag_call")))
        return fail(a, "'%s' is for sound effect data, not songs", op);
    if (!strcmp(op, "sfx")) {
        if (nt != 3) return fail(a, "sfx needs a hex id and a label (or -)");
        if (hexval(a, tok[1], 1, SFX_MAX_ID, &v) != 0) return -1;
        long pos = sfx_slot((int)v);
        if (pos < 0) return fail(a, "sfx id %02X does not exist (01-7F, 80-%02X)", v, SFX_MAX_ID);
        if (a->seen[v]) return fail(a, "sfx %02X is given twice", v);
        a->seen[v] = 1;
        if (strcmp(tok[2], "-")) {
            if (!is_ident(tok[2])) return fail(a, "'%s' is not a label", tok[2]);
            if (add_fixup(a, (size_t)pos, tok[2]) != 0) return -1;
        }
        return 0;
    }
    if (!strcmp(op, "record")) {
        if (nt < 1 || nt > 5) return fail(a, "record takes 0 to 4 track labels");
        for (int i = 1; i < nt; i++)
            if (put_ptr(a, tok[i]) != 0) return -1;
        if (nt < 5 && (put8(a, 0) != 0 || put8(a, 0) != 0)) return -1;
        *ctx = C_NONE;
        return 0;
    }
    if (!strcmp(op, "flag_call")) {
        if (nt != 3) return fail(a, "flag_call needs two track labels");
        if (put8(a, 0xFD) != 0 || put_ptr(a, tok[1]) != 0 || put_ptr(a, tok[2]) != 0) return -1;
        *ctx = C_TRACK;
        return 0;
    }
    if (!strcmp(op, "lists")) {
        if (nt - 1 > 255) return fail(a, "at most 255 phrase lists");
        if (put8(a, (unsigned)(nt - 1)) != 0) return -1;
        for (int i = 1; i < nt; i++)
            if (put_ptr(a, tok[i]) != 0) return -1;
        kind = K_HEADER;
    } else if (!strcmp(op, "pattern")) {
        if (nt != 2) return fail(a, "pattern needs one label");
        if (put_ptr(a, tok[1]) != 0) return -1;
        kind = K_PATTERN;
    } else if (!strcmp(op, "repeat") || !strcmp(op, "jump")) {
        int jump = op[0] == 'j';
        if (nt != 3) return fail(a, "%s needs a hex count and a label", op);
        if (hexval(a, tok[1], jump ? 0x80 : 1, jump ? 0xFF : 0x7F, &v) != 0) return -1;
        if (put8(a, v) != 0 || put8(a, 0) != 0 || put_ptr(a, tok[2]) != 0) return -1;
        kind = jump ? K_JUMP : K_REPEAT;
    } else if (!strcmp(op, "end") || !strcmp(op, "endlist") || !strcmp(op, "endtrack")) {
        if (nt != 1) return fail(a, "%s takes no arguments", op);
        int list = !strcmp(op, "endlist") || (!strcmp(op, "end") && *ctx == C_LIST);
        if (!strcmp(op, "end") && *ctx == C_NONE)
            return fail(a, "cannot tell a phrase list end from a track end here; write endlist or endtrack");
        if (put8(a, 0) != 0 || (list && put8(a, 0) != 0)) return -1;
        kind = list ? K_LISTEND : K_TRACKEND;
    } else if (!strcmp(op, "tracks")) {
        if (nt != 9) return fail(a, "tracks needs 8 entries (a label or -), got %d", nt - 1);
        for (int i = 1; i < 9; i++) {
            if (!strcmp(tok[i], "-")) { if (put8(a, 0) != 0 || put8(a, 0) != 0) return -1; }
            else if (put_ptr(a, tok[i]) != 0) return -1;
        }
        kind = K_TRACKS;
    } else if (!strcmp(op, "len")) {
        if (nt < 2 || nt > 3) return fail(a, "len needs a length and an optional second byte (hex)");
        if (hexval(a, tok[1], 1, 0x7F, &v) != 0 || put8(a, v) != 0) return -1;
        if (nt == 3 && (hexval(a, tok[2], 1, 0x7F, &v2) != 0 || put8(a, v2) != 0)) return -1;
        kind = K_LEN;
    } else if (!strcmp(op, "note")) {
        if (nt != 2) return fail(a, "note needs a pitch such as c4 or f+3");
        if (parse_note(tok[1], &v) != 0) return fail(a, "bad note '%s' (c c+ d d+ e f f+ g g+ a a+ b, octave 1..6)", tok[1]);
        if (put8(a, v) != 0) return -1;
        kind = K_NOTE;
    } else if (!strcmp(op, "tie") || !strcmp(op, "rest")) {
        if (nt != 1) return fail(a, "%s takes no arguments", op);
        if (put8(a, op[0] == 't' ? 0xC8 : 0xC9) != 0) return -1;
        kind = op[0] == 't' ? K_TIE : K_REST;
    } else if (!strcmp(op, "perc")) {
        char *end;
        long n = nt == 2 ? strtol(tok[1], &end, 10) : -1;
        if (nt != 2 || *end || n < 0 || n > 21) return fail(a, "perc needs a number 0..21");
        if (put8(a, 0xCAu + (unsigned)n) != 0) return -1;
        kind = K_PERC;
    } else if (!strcmp(op, "db")) {
        if (nt < 2) return fail(a, "db needs at least one byte");
        for (int i = 1; i < nt; i++)
            if (hexval(a, tok[i], 0, 0xFF, &v) != 0 || put8(a, v) != 0) return -1;
        kind = K_DB;
    } else {
        int c;
        for (c = 0; c < 32; c++)
            if (ieq(op, CMD[c].name)) break;
        if (c == 32) return fail(a, "unknown command or item '%s'", op);
        if (a->sfx && c == 0x1D) return fail(a, "in sound effects command FD is written flag_call LABEL LABEL");
        int want = c == 0x0F ? 2 : CMD[c].argc;
        if (nt - 1 != want) return fail(a, "%s takes %d argument(s), got %d", CMD[c].name, want, nt - 1);
        if (put8(a, 0xE0u + (unsigned)c) != 0) return -1;
        if (c == 0x0F) {
            if (put_ptr(a, tok[1]) != 0 || hexval(a, tok[2], 0, 0xFF, &v) != 0 || put8(a, v) != 0) return -1;
        } else {
            for (int i = 1; i < nt; i++)
                if (hexval(a, tok[i], 0, 0xFF, &v) != 0 || put8(a, v) != 0) return -1;
        }
        kind = K_CMD;
    }
    *ctx = ctx_after(kind, *ctx);
    return 0;
}

static int from_text(const char *text, int base, int sfx, size_t limit, uint8_t **data, size_t *len,
                     const char *fname, char *err, size_t errlen) {
    *data = NULL;
    *len = 0;
    Asm a = { .base = base, .sfx = sfx, .limit = limit, .fname = fname, .err = err, .errlen = errlen };
    a.out = calloc(limit + 4, 1);
    char *copy = strdup(text);
    int rc = -1;
    if (!a.out || !copy) { seterr(err, errlen, "out of memory"); goto done; }
    if (sfx) a.n = SFX_TABLE_BYTES;   // the two id tables come first; 'sfx' lines fill them
    Ctx ctx = C_NONE;
    char *p = copy;
    a.line = 0;
    while (*p) {
        char *eol = strchr(p, '\n'), *next = eol ? eol + 1 : p + strlen(p);
        if (eol) *eol = 0;
        a.line++;
        char *sc = strchr(p, ';');
        if (sc) *sc = 0;
        char *tok[300];
        int nt = 0;
        for (char *t = strtok(p, " \t\r"); t; t = strtok(NULL, " \t\r")) {
            if (nt == 300) { fail(&a, "too many fields on a line"); goto done; }
            tok[nt++] = t;
        }
        int first = 0;
        if (nt && tok[0][strlen(tok[0]) - 1] == ':') {
            tok[0][strlen(tok[0]) - 1] = 0;
            if (!is_ident(tok[0])) { fail(&a, "'%s' is not a valid label name", tok[0]); goto done; }
            if (add_label(&a, tok[0]) != 0) goto done;
            first = 1;
        }
        if (nt > first && assemble(&a, tok + first, nt - first, &ctx) != 0) goto done;
        p = next;
    }
    for (size_t i = 0; i < a.nfix; i++) {
        size_t k;
        for (k = 0; k < a.nlab; k++)
            if (!strcmp(a.labels[k].name, a.fix[i].name)) break;
        if (k == a.nlab) {
            a.line = a.fix[i].line;
            fail(&a, "unknown label %s", a.fix[i].name);
            goto done;
        }
        a.out[a.fix[i].pos] = (uint8_t)a.labels[k].addr;
        a.out[a.fix[i].pos + 1] = (uint8_t)(a.labels[k].addr >> 8);
    }
    if (a.n == (sfx ? (size_t)SFX_TABLE_BYTES : 0)) { seterr(err, errlen, "%s: no %s data", fname, sfx ? "sound effect" : "song"); goto done; }
    *data = a.out;
    *len = a.n;
    a.out = NULL;
    rc = 0;
done:
    free(a.out); free(copy); free(a.labels); free(a.fix);
    return rc;
}

int song_from_text(const char *text, int base, uint8_t **data, size_t *len, const char *fname, char *err,
                   size_t errlen) {
    return from_text(text, base, 0, SONG_MAX_SIZE, data, len, fname, err, errlen);
}

int sfx_from_text(const char *text, size_t limit, uint8_t **data, size_t *len, const char *fname, char *err,
                  size_t errlen) {
    if (limit < SFX_TABLE_BYTES || limit > SFX_MAX_SIZE) {
        seterr(err, errlen, "%s: bad sound effect data size %zu", fname, limit);
        return -1;
    }
    return from_text(text, SFX_BASE, 1, limit, data, len, fname, err, errlen);
}
