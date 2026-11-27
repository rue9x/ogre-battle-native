#include "mod/mod.h"
#include <stdlib.h>
#include <string.h>
#include "res/audio.h"
#include "res/dialogue.h"
#include "res/fsutil.h"
#include "res/gfx.h"
#include "res/ini.h"
#include "res/music.h"
#include "res/sfx.h"
#include "res/stagemap.h"
#include "res/events.h"
#include "res/itemext.h"
#include "res/classext.h"
#include "res/endrules.h"
#include "res/credits.h"

static int parse_bool(const char *v, int *out) {
    if (!strcmp(v, "true") || !strcmp(v, "yes") || !strcmp(v, "1")) { *out = 1; return 0; }
    if (!strcmp(v, "false") || !strcmp(v, "no") || !strcmp(v, "0")) { *out = 0; return 0; }
    return -1;
}

static int parse_int(const char *v, int *out) {
    char *end;
    long n = strtol(v, &end, 10);
    if (end == v || *end || n < -1000000 || n > 1000000) return -1;
    *out = (int)n;
    return 0;
}

static int cmp_mods(const void *a, const void *b) {
    const ModInfo *x = a, *y = b;
    if (x->priority != y->priority) return x->priority < y->priority ? -1 : 1;
    return strcmp(x->dir, y->dir);
}

// Read the [mod] section of one mod.ini into m (dir already set).
static int read_header(const char *ini_path, const Ini *ini, ModInfo *m, char *err, size_t errlen) {
    m->name = NULL;
    m->priority = 0;
    m->enabled = 1;
    for (int i = 0; i < ini->nsections; i++) {
        const IniSection *s = &ini->sections[i];
        if (strcmp(s->name, "mod") != 0) continue;
        const char *v;
        if ((v = ini_get(s, "name"))) { free(m->name); m->name = strdup(v); }
        if ((v = ini_get(s, "enabled")) && parse_bool(v, &m->enabled) != 0) {
            snprintf(err, errlen, "%s:%d: enabled must be true or false", ini_path, s->line);
            return -1;
        }
        if ((v = ini_get(s, "priority")) && parse_int(v, &m->priority) != 0) {
            snprintf(err, errlen, "%s:%d: priority must be an integer", ini_path, s->line);
            return -1;
        }
    }
    if (!m->name) m->name = strdup(m->dir);
    return 0;
}

void mod_list_free(ModInfo *mods, int count) {
    for (int i = 0; i < count; i++) { free(mods[i].dir); free(mods[i].name); }
    free(mods);
}

int mod_list(const char *mods_dir, ModInfo **out, int *count, char *err, size_t errlen) {
    *out = NULL;
    *count = 0;
    if (!fs_is_dir(mods_dir)) return 0;
    char **names;
    int n;
    if (fs_list_dir(mods_dir, &names, &n) != 0) { snprintf(err, errlen, "cannot read %s", mods_dir); return -1; }
    ModInfo *mods = calloc(n ? (size_t)n : 1, sizeof *mods);
    int k = 0, rc = 0;
    for (int i = 0; i < n && mods; i++) {
        char path[1200];
        snprintf(path, sizeof path, "%s/%s/mod.ini", mods_dir, names[i]);
        if (!fs_exists(path)) continue;
        Ini ini;
        if (ini_load(&ini, path, err, errlen) != 0) { rc = -1; break; }
        mods[k].dir = strdup(names[i]);
        rc = read_header(path, &ini, &mods[k], err, errlen);
        ini_free(&ini);
        k++;
        if (rc != 0) break;
    }
    fs_list_free(names, n);
    if (!mods) { snprintf(err, errlen, "out of memory"); return -1; }
    if (rc != 0) { mod_list_free(mods, k); return -1; }
    qsort(mods, (size_t)k, sizeof *mods, cmp_mods);
    *out = mods;
    *count = k;
    return 0;
}

static const TableSchema *find_schema(const TableSchema *const *schemas, int n, const char *name) {
    for (int i = 0; i < n; i++)
        if (!strcmp(schemas[i]->name, name)) return schemas[i];
    return NULL;
}

// Apply the [table], [dialogue], [graphics], [bust_palettes], [stage_map], [terrain], [sample], [song], [sfx] and [events], [endings] and [credits] sections of one mod.
static int apply_mod(const char *mods_dir, const ModInfo *m, const TableSchema *const *schemas, int nschemas,
                     uint8_t **img, size_t *size, char *err, size_t errlen) {
    char path_buf[1200], ini_path[300];
    snprintf(path_buf, sizeof path_buf, "%s/%s/mod.ini", mods_dir, m->dir);
    snprintf(ini_path, sizeof ini_path, "mods/%s/mod.ini", m->dir);   // short name for messages
    Ini ini;
    if (ini_load(&ini, path_buf, err, errlen) != 0) return -1;
    int rc = 0;
    for (int i = 0; i < ini.nsections && rc == 0; i++) {
        const IniSection *s = &ini.sections[i];
        if (!strcmp(s->name, "mod") || !*s->name) continue;
        enum { TABLE, DIALOGUE, GRAPHICS, SAMPLE, SONG, EVENTS, BUSTPAL, STAGEMAP, TERRAIN, SFX, ENDINGS, CREDITS } kind;
        const char *key;   // the second required key
        if (!strcmp(s->name, "table")) kind = TABLE, key = "schema";
        else if (!strcmp(s->name, "dialogue")) kind = DIALOGUE, key = "block";
        else if (!strcmp(s->name, "graphics")) kind = GRAPHICS, key = "name";
        else if (!strcmp(s->name, "sample")) kind = SAMPLE, key = "name";
        else if (!strcmp(s->name, "song")) kind = SONG, key = "song";
        else if (!strcmp(s->name, "events")) kind = EVENTS, key = "file";
        else if (!strcmp(s->name, "bust_palettes")) kind = BUSTPAL, key = "file";
        else if (!strcmp(s->name, "stage_map")) kind = STAGEMAP, key = "stage";
        else if (!strcmp(s->name, "terrain")) kind = TERRAIN, key = "file";
        else if (!strcmp(s->name, "sfx")) kind = SFX, key = "file";
        else if (!strcmp(s->name, "endings")) kind = ENDINGS, key = "file";
        else if (!strcmp(s->name, "credits")) kind = CREDITS, key = "file";
        else {
            snprintf(err, errlen, "%s:%d: unknown section [%s]", ini_path, s->line, s->name);
            rc = -1;
            break;
        }
        const char *file = ini_get(s, "file"), *val = ini_get(s, key);
        if (!file || !val) {
            if (kind == EVENTS || kind == BUSTPAL || kind == TERRAIN || kind == SFX || kind == ENDINGS || kind == CREDITS) snprintf(err, errlen, "%s:%d: [%s] needs 'file'", ini_path, s->line, s->name);
            else snprintf(err, errlen, "%s:%d: [%s] needs 'file' and '%s'", ini_path, s->line, s->name, key);
            rc = -1;
            break;
        }
        int block = 0;
        if (kind == DIALOGUE && (parse_int(val, &block) != 0 || block < DLG_FIRST_BLOCK || block > DLG_LAST_BLOCK)) {
            snprintf(err, errlen, "%s:%d: block must be a number in %d..%d", ini_path, s->line, DLG_FIRST_BLOCK, DLG_LAST_BLOCK);
            rc = -1;
            break;
        }
        int song = 0;
        if (kind == SONG && (parse_int(val, &song) != 0 || song < 0 || song >= MUSIC_COUNT)) {
            snprintf(err, errlen, "%s:%d: song must be a number in 0..%d", ini_path, s->line, MUSIC_COUNT - 1);
            rc = -1;
            break;
        }
        int stage = 0;
        if (kind == STAGEMAP && (parse_int(val, &stage) != 0 || stage < 0 || stage >= STAGEMAP_COUNT)) {
            snprintf(err, errlen, "%s:%d: stage must be a number in 0..%d", ini_path, s->line, STAGEMAP_COUNT - 1);
            rc = -1;
            break;
        }
        const TableSchema *ts = kind == TABLE ? find_schema(schemas, nschemas, val) : NULL;
        if (kind == TABLE && !ts) {
            snprintf(err, errlen, "%s:%d: unknown schema '%s'", ini_path, s->line, val);
            rc = -1;
            break;
        }
        const GfxBlock *gb = kind == GRAPHICS ? gfx_find(val) : NULL;
        if (kind == GRAPHICS && !gb) {
            snprintf(err, errlen, "%s:%d: unknown graphics block '%s' (see data/base/graphics/graphics.ini)", ini_path,
                     s->line, val);
            rc = -1;
            break;
        }
        long loop = -1;
        if (kind == SAMPLE) {
            const char *lv = ini_get(s, "loop");
            int li = 0;
            if (lv && (parse_int(lv, &li) != 0 || li < 0 || li % 16)) {
                snprintf(err, errlen, "%s:%d: loop must be a sample index, a multiple of 16", ini_path, s->line);
                rc = -1;
                break;
            }
            if (lv) loop = li;
        }
        if (strstr(file, "..")) {
            snprintf(err, errlen, "%s:%d: file must stay inside the mod directory", ini_path, s->line);
            rc = -1;
            break;
        }
        char path[1300], label[600];
        snprintf(path, sizeof path, "%s/%s/%s", mods_dir, m->dir, file);
        snprintf(label, sizeof label, "mods/%s/%s", m->dir, file);
        uint8_t *text;
        size_t len;
        if (fs_read_file(path, &text, &len) != 0) {
            snprintf(err, errlen, "%s:%d: cannot read %s", ini_path, s->line, label);
            rc = -1;
            break;
        }
        if (kind == SAMPLE) {
            rc = audio_apply_wav(*img, *size, val, text, len, loop, label, err, errlen);
        } else if (kind == SONG) {
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : music_apply_text(img, size, song, (char *)text, label, err, errlen);
        } else if (kind == SFX) {
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : sfx_apply_text(*img, *size, (char *)text, label, err, errlen);
        } else if (kind == EVENTS) {
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : events_from_text((char *)text, img, size, label, err, errlen);
        } else if (kind == STAGEMAP) {
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : stagemap_apply(img, size, stage, (char *)text, label, err, errlen);
        } else if (kind == TERRAIN) {
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : terrain_apply(img, size, (char *)text, label, err, errlen);
        } else if (kind == ENDINGS) {
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : endrules_parse((char *)text, label, &g_endrules, err, errlen);
        } else if (kind == CREDITS) {
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : credits_apply(img, size, (char *)text, label, err, errlen);
        } else if (kind == BUSTPAL) {
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : gfx_apply_bust_palettes(img, size, (char *)text, label, err, errlen);
        } else if (kind == GRAPHICS) {
            rc = gfx_apply_png(img, size, gb, text, len, label, err, errlen);
        } else if (strlen((char *)text) != len) {
            snprintf(err, errlen, "%s: contains a NUL byte", label);
            rc = -1;
        } else {
            if (kind == DIALOGUE) {
                rc = dialogue_apply(img, size, block, (char *)text, label, err, errlen);
            } else if (!strcmp(ts->name, "items")) {
                // rows above 200 are new items (OGRE-48): they go to the engine's item overlay
                char *rest = NULL;
                rc = itemext_split((char *)text, label, &rest, err, errlen);
                if (rc == 0) rc = table_encode(ts, rest, label, *img, *size, 1, err, errlen);
                free(rest);
            } else if (!strcmp(ts->name, "classes")) {
                // rows above 125 are new classes (OGRE-52): they go to the engine's class overlay
                char *rest = NULL;
                rc = classext_split((char *)text, label, &rest, err, errlen);
                if (rc == 0) rc = table_encode(ts, rest, label, *img, *size, 1, err, errlen);
                free(rest);
            } else {
                rc = table_encode(ts, (char *)text, label, *img, *size, 1, err, errlen);
            }
        }
        free(text);
    }
    ini_free(&ini);
    return rc;
}

int mod_apply_all(const char *mods_dir, const TableSchema *const *schemas, int nschemas, uint8_t **img,
                  size_t *size, FILE *log, char *err, size_t errlen) {
    ModInfo *mods;
    int n;
    itemext_reset();
    classext_reset();
    endrules_reset();
    if (mod_list(mods_dir, &mods, &n, err, errlen) != 0) return -1;
    int rc = 0;
    for (int i = 0; i < n; i++) {
        if (!mods[i].enabled) {
            if (log) fprintf(log, "mod: %s (%s): disabled\n", mods[i].name, mods[i].dir);
            continue;
        }
        char e[2048];
        if (apply_mod(mods_dir, &mods[i], schemas, nschemas, img, size, e, sizeof e) != 0) {
            snprintf(err, errlen, "mod '%s': %s", mods[i].name, e);
            rc = -1;
            break;
        }
        if (log) fprintf(log, "mod: %s (%s): applied\n", mods[i].name, mods[i].dir);
    }
    mod_list_free(mods, n);
    if (rc == 0 && itemext_finalize(&g_itemext, err, errlen) != 0) rc = -1;
    if (rc == 0 && classext_finalize(&g_classext, err, errlen) != 0) rc = -1;
    return rc;
}
