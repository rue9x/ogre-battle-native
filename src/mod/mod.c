#include "mod/mod.h"
#include <stdlib.h>
#include <string.h>
#include "res/audio.h"
#include "res/dialogue.h"
#include "res/fsutil.h"
#include "res/gfx.h"
#include "res/tilemap.h"
#include "res/sprites.h"
#include "res/ini.h"
#include "res/music.h"
#include "res/sfx.h"
#include "res/stagemap.h"
#include "res/events.h"
#include "res/itemext.h"
#include "res/attackname.h"
#include "res/classext.h"
#include "res/stageext.h"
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


// ---- change log for --check-mods ----

static ModReport *g_rep;       // set while mod_apply_all_report runs
static int g_rep_mod;          // index of the mod being applied
static const char *g_rep_file; // file label of the table being encoded

static void touch(const char *group, const char *item, const char *file, int line) {
    ModReport *r = g_rep;
    if (!r) return;
    if (r->nt && !strcmp(r->t[r->nt - 1].group, group) && !strcmp(r->t[r->nt - 1].item, item) && r->t[r->nt - 1].mod == g_rep_mod)
        return;   // the same item twice in a row
    if (r->nt == r->cap) {
        r->cap = r->cap ? r->cap * 2 : 256;
        r->t = realloc(r->t, (size_t)r->cap * sizeof *r->t);
    }
    ModTouch *t = &r->t[r->nt++];
    t->mod = g_rep_mod;
    t->group = strdup(group);
    t->item = strdup(item);
    t->file = strdup(file);
    t->line = line;
}

static void table_touch(const TableSchema *s, long id, const TableColumn *c, int line) {
    char group[100], item[100];
    snprintf(group, sizeof group, "table %s", s->name);
    snprintf(item, sizeof item, "id %ld %s", id, c->name);
    touch(group, item, g_rep_file, line);
}

// Lines of a tab-separated file: first cell of each data row (after the header) as a number. Calls fn(id, line).
static void scan_ids(const char *text, void (*fn)(long id, int line, void *u), void *u) {
    int line = 0, hdr = 0;
    for (const char *p = text; *p;) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        line++;
        if (n && p[0] != '#' && p[0] != '\r') {
            if (!hdr) hdr = 1;
            else {
                char *end;
                long id = strtol(p, &end, 10);
                if (end != p) fn(id, line, u);
            }
        }
        p += n + (e ? 1 : 0);
    }
}

typedef struct { const char *group, *file; long min; const char *prefix; } IdScan;
static void id_note(long id, int line, void *u) {
    const IdScan *s = u;
    if (id < s->min) return;
    char item[64];
    snprintf(item, sizeof item, "%s%ld", s->prefix, id);
    touch(s->group, item, s->file, line);
}

// Partial events file: "script NAME" sections and table lines after "tables". A full listing ("region ...")
// replaces everything.
static void scan_events(const char *text, const char *file) {
    int line = 0, in_tables = 0;
    for (const char *p = text; *p;) {
        const char *e = strchr(p, '\n');
        size_t n = e ? (size_t)(e - p) : strlen(p);
        char buf[256];
        snprintf(buf, sizeof buf, "%.*s", (int)(n < sizeof buf - 1 ? n : sizeof buf - 1), p);
        line++;
        char *sc = strchr(buf, ';');
        if (sc) *sc = 0;
        char *save, *t0 = strtok_r(buf, " \t\r", &save), *t1 = t0 ? strtok_r(NULL, " \t\r", &save) : NULL;
        char *t2 = t1 ? strtok_r(NULL, " \t\r", &save) : NULL;
        if (t0 && !strcmp(t0, "region")) { touch("events", "", file, line); return; }
        if (t0 && !strcmp(t0, "tables")) in_tables = 1;
        else if (t0 && in_tables && t1) {
            char item[120];
            snprintf(item, sizeof item, "table line %s %s", t0, t1);
            (void)t2;
            touch("events", item, file, line);
        } else if (t0 && !in_tables && !strcmp(t0, "script") && t1) {
            char item[120];
            snprintf(item, sizeof item, "script %s", t1);
            touch("events", item, file, line);
        }
        p += n + (e ? 1 : 0);
    }
}

// A stage added by a mod (OGRE-68): read the stage ini into the engine's stage overlay and write the world-map position and
// label of the stage into the `locations` / `location_labels` rows of its object.
static int apply_new_stage(const char *dir, const char *label, const char *text, int id, const char *ini_path, int line,
                           const TableSchema *const *schemas, int nschemas, uint8_t **img, size_t *size, char *err, size_t errlen) {
    char where[320];
    snprintf(where, sizeof where, "%s:%d", ini_path, line);
    if (stageext_load(dir, label, text, id, where, err, errlen) != 0) return -1;
    const StageExt *x = &g_stageext[id - STAGEEXT_ID];
    char tsv[1000];
    if (id > STAGEEXT_ID) return 0;     // the other new stages have no row: the engine draws their place (src/core/place34.c)
    if (x->has_pos) {
        const TableSchema *ts = find_schema(schemas, nschemas, "locations");
        if (!ts) { snprintf(err, errlen, "%s: no schema 'locations'", label); return -1; }
        snprintf(tsv, sizeof tsv, "id\tx\ty\n%d\t%d\t%d\n", STAGEEXT_ROW, x->x, x->y);
        if (table_encode(ts, tsv, label, *img, *size, 1, err, errlen) != 0) return -1;
    }
    if (x->label[0]) {
        const TableSchema *ts = find_schema(schemas, nschemas, "location_labels");
        if (!ts) { snprintf(err, errlen, "%s: no schema 'location_labels'", label); return -1; }
        snprintf(tsv, sizeof tsv, "id\tlabel\n%d\t%.399s\n", STAGEEXT_ROW, x->label);
        if (table_encode(ts, tsv, label, *img, *size, 1, err, errlen) != 0) return -1;
    }
    return 0;
}

// Apply the [table], [dialogue], [graphics], [tilemap], [sprite_sheet], [map_sprite], [bust], [new_stage], [bust_palettes], [stage_map], [terrain], [sample], [song], [sfx] and [events], [endings], [attacks] and [credits] sections of one mod.
static int apply_mod(const char *mods_dir, const ModInfo *m, const TableSchema *const *schemas, int nschemas,
                     uint8_t **img, size_t *size, char *err, size_t errlen) {
    char path_buf[1200], ini_path[300];
    snprintf(path_buf, sizeof path_buf, "%s/%s/mod.ini", mods_dir, m->dir);
    snprintf(ini_path, sizeof ini_path, "mods/%s/mod.ini", m->dir);   // short name for messages
    Ini ini;
    if (ini_load(&ini, path_buf, err, errlen) != 0) return -1;
    int rc = 0;
    for (int i = 0; i < ini.nsections; i++) {   // the added song counts for the tables and stages of the whole mod
        const char *sv = !strcmp(ini.sections[i].name, "song") ? ini_get(&ini.sections[i], "song") : NULL;
        int sn;
        if (sv && parse_int(sv, &sn) == 0 && sn >= MUSIC_NEW_SONG && sn < MUSIC_NEW_SONG + MUSIC_NEW_MAX) music_declare_new(sn);
    }
    for (int i = 0; i < ini.nsections && rc == 0; i++) {
        const IniSection *s = &ini.sections[i];
        if (!strcmp(s->name, "mod") || !*s->name) continue;
        enum { TABLE, DIALOGUE, GRAPHICS, SAMPLE, SONG, EVENTS, BUSTPAL, STAGEMAP, TERRAIN, SFX, ENDINGS, CREDITS, SPRITESHEET, MAPSPRITE, NEWSTAGE, BUST, TILEMAP, ATTACKS } kind;
        const char *key;   // the second required key
        if (!strcmp(s->name, "table")) kind = TABLE, key = "schema";
        else if (!strcmp(s->name, "dialogue")) kind = DIALOGUE, key = "block";
        else if (!strcmp(s->name, "graphics")) kind = GRAPHICS, key = "name";
        else if (!strcmp(s->name, "tilemap")) kind = TILEMAP, key = "name";
        else if (!strcmp(s->name, "sample")) kind = SAMPLE, key = "name";
        else if (!strcmp(s->name, "song")) kind = SONG, key = "song";
        else if (!strcmp(s->name, "events")) kind = EVENTS, key = "file";
        else if (!strcmp(s->name, "bust_palettes")) kind = BUSTPAL, key = "file";
        else if (!strcmp(s->name, "stage_map")) kind = STAGEMAP, key = "stage";
        else if (!strcmp(s->name, "terrain")) kind = TERRAIN, key = "file";
        else if (!strcmp(s->name, "sfx")) kind = SFX, key = "file";
        else if (!strcmp(s->name, "attacks")) kind = ATTACKS, key = "file";
        else if (!strcmp(s->name, "endings")) kind = ENDINGS, key = "file";
        else if (!strcmp(s->name, "credits")) kind = CREDITS, key = "file";
        else if (!strcmp(s->name, "sprite_sheet")) kind = SPRITESHEET, key = "id";
        else if (!strcmp(s->name, "map_sprite")) kind = MAPSPRITE, key = "slot";
        else if (!strcmp(s->name, "new_stage")) kind = NEWSTAGE, key = "file";
        else if (!strcmp(s->name, "bust")) kind = BUST, key = "id";
        else {
            snprintf(err, errlen, "%s:%d: unknown section [%s]", ini_path, s->line, s->name);
            rc = -1;
            break;
        }
        const char *file = ini_get(s, "file"), *val = ini_get(s, key);
        if (!file || !val) {
            if (kind == EVENTS || kind == BUSTPAL || kind == TERRAIN || kind == SFX || kind == ENDINGS || kind == ATTACKS || kind == CREDITS || kind == NEWSTAGE) snprintf(err, errlen, "%s:%d: [%s] needs 'file'", ini_path, s->line, s->name);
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
        if (kind == SONG && (parse_int(val, &song) != 0 || (song < 0 || (song >= MUSIC_COUNT && (song < MUSIC_NEW_SONG || song >= MUSIC_NEW_SONG + MUSIC_NEW_MAX))))) {
            snprintf(err, errlen, "%s:%d: song must be a number in 0..%d, or %d..%d for an added song (upload ids %d..%d; at most %d added songs)", ini_path,
                     s->line, MUSIC_COUNT - 1, MUSIC_NEW_SONG, MUSIC_NEW_SONG + MUSIC_NEW_MAX - 1, MUSIC_NEW_UPLOAD,
                     MUSIC_NEW_UPLOAD + MUSIC_NEW_MAX - 1, MUSIC_NEW_MAX);
            rc = -1;
            break;
        }
        int sid = STAGEEXT_ID;
        if (kind == NEWSTAGE && ini_get(s, "id") && parse_int(ini_get(s, "id"), &sid) != 0) {
            snprintf(err, errlen, "%s:%d: id must be a number (%d..%d)", ini_path, s->line, STAGEEXT_ID, STAGEEXT_ID + STAGEEXT_MAX - 1);
            rc = -1;
            break;
        }
        int stage = 0;
        if (kind == STAGEMAP && (parse_int(val, &stage) != 0 || stage < 0 || stage >= STAGEMAP_COUNT)) {
            snprintf(err, errlen, "%s:%d: stage must be a number in 0..%d", ini_path, s->line, STAGEMAP_COUNT - 1);
            rc = -1;
            break;
        }
        int sprite = 0;
        if ((kind == SPRITESHEET || kind == MAPSPRITE || kind == BUST) && parse_int(val, &sprite) != 0) {
            snprintf(err, errlen, "%s:%d: %s must be a number", ini_path, s->line, key);
            rc = -1;
            break;
        }
        if (kind == BUST && (sprite < SPRITES_BUST_FIRST || sprite > SPRITES_BUST_LAST)) {
            snprintf(err, errlen, "%s:%d: unknown bust id %d (a mod's busts are %d..%d; 0..76 are the game's own pictures)",
                     ini_path, s->line, sprite, SPRITES_BUST_FIRST, SPRITES_BUST_LAST);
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
        const TilemapBlock *tb = kind == TILEMAP ? tilemap_find(val) : NULL;
        if (kind == TILEMAP && !tb) {
            snprintf(err, errlen, "%s:%d: unknown tilemap '%s' (see data/base/tilemaps/tilemaps.ini)", ini_path, s->line, val);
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
        g_rep_file = label;
        uint8_t *text;
        size_t len;
        if (fs_read_file(path, &text, &len) != 0) {
            snprintf(err, errlen, "%s:%d: cannot read %s", ini_path, s->line, label);
            rc = -1;
            break;
        }
        if (kind == SAMPLE) {
            rc = audio_apply_wav(img, size, val, text, len, loop, label, err, errlen);
            if (rc != 0) {   // name the line of the section too
                char msg[600];
                snprintf(msg, sizeof msg, "%s:%d: %s", ini_path, s->line, err);
                snprintf(err, errlen, "%s", msg);
            }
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
        } else if (kind == ATTACKS) {
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : attackext_parse(*img, *size, (char *)text, label, err, errlen);
        } else if (kind == ENDINGS) {
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : endrules_parse((char *)text, label, &g_endrules, err, errlen);
        } else if (kind == CREDITS) {
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : credits_apply(img, size, (char *)text, label, err, errlen);
        } else if (kind == NEWSTAGE) {
            char dir[1300];
            snprintf(dir, sizeof dir, "%s/%s", mods_dir, m->dir);
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : apply_new_stage(dir, label, (char *)text, sid, ini_path, s->line, schemas, nschemas, img, size, err, errlen);
        } else if (kind == BUSTPAL) {
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : gfx_apply_bust_palettes(img, size, (char *)text, label, err, errlen);
        } else if (kind == GRAPHICS) {
            rc = gfx_apply_png(img, size, gb, text, len, label, err, errlen);
        } else if (kind == TILEMAP) {
            rc = strlen((char *)text) != len ? (snprintf(err, errlen, "%s: contains a NUL byte", label), -1)
                                             : tilemap_apply(img, size, tb, (char *)text, label, err, errlen);
        } else if (kind == SPRITESHEET) {
            rc = sprites_apply_sheet(img, size, sprite, text, len, label, err, errlen);
        } else if (kind == MAPSPRITE) {
            rc = sprites_apply_map(img, size, sprite, text, len, label, err, errlen);
        } else if (kind == BUST) {
            char e[1500];
            rc = sprites_apply_bust(img, size, sprite, text, len, label, e, sizeof e);
            if (rc != 0) snprintf(err, errlen, "%s:%d: %s", ini_path, s->line, e);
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
            } else if (!strcmp(ts->name, "attack_names")) {
                // names that outgrow the block go to the added area (OGRE-93)
                rc = attackname_apply(ts, (char *)text, label, img, size, err, errlen);
            } else {
                rc = table_encode(ts, (char *)text, label, *img, *size, 1, err, errlen);
            }
        }
        if (rc == 0 && g_rep) {
            char num[32];
            switch (kind) {
            case TABLE: {   // new rows of items and classes are split off before table_encode: log them here
                int is_items = !strcmp(ts->name, "items"), is_classes = !strcmp(ts->name, "classes");
                if (is_items || is_classes) {
                    IdScan sc = { is_items ? "table items" : "table classes", label, is_items ? ITEMEXT_FIRST : CLASSEXT_FIRST, "new id " };
                    scan_ids((char *)text, id_note, &sc);
                }
                break;
            }
            case DIALOGUE: {
                char g[40];
                snprintf(g, sizeof g, "dialogue block %d", block);
                IdScan sc = { g, label, 0, "string " };
                scan_ids((char *)text, id_note, &sc);
                break;
            }
            case GRAPHICS: touch("graphics", val, label, 0); break;
            case TILEMAP: touch("tilemap", val, label, 0); break;
            case SAMPLE: touch("sample", val, label, 0); break;
            case SONG: snprintf(num, sizeof num, "song %d", song); touch("song", num, label, 0); break;
            case SFX: touch("sfx", "", label, 0); break;
            case EVENTS: scan_events((char *)text, label); break;
            case BUSTPAL: break;   // logged cell by cell by table_encode
            case STAGEMAP: snprintf(num, sizeof num, "stage %d", stage); touch("stage_map", num, label, 0); break;
            case TERRAIN: touch("terrain", "", label, 0); break;
            case ATTACKS: touch("attacks", "", label, 0); break;
            case ENDINGS: touch("endings", "", label, 0); break;
            case CREDITS: touch("credits", "", label, 0); break;
            case SPRITESHEET: snprintf(num, sizeof num, "sheet %d", sprite); touch("sprite_sheet", num, label, 0); break;
            case MAPSPRITE: snprintf(num, sizeof num, "slot %d", sprite); touch("map_sprite", num, label, 0); break;
            case BUST: snprintf(num, sizeof num, "bust %d", sprite); touch("bust", num, label, 0); break;
            case NEWSTAGE: {
                char id[32];
                snprintf(id, sizeof id, "new id %d", sid);
                touch("stage", id, label, 0);
                const StageExt *sx = &g_stageext[sid - STAGEEXT_ID];
                static const char *const parts[] = { "dialogue", "scripts", "music", "towns", "shops" };
                const int have[] = { sx->dialogue != NULL, sx->has_events, sx->has_music, sx->has_towns, sx->shops_set != 0 };
                for (int k = 0; k < 5; k++) {
                    if (!have[k]) continue;
                    snprintf(id, sizeof id, "new id %d %s", sid, parts[k]);
                    touch("stage", id, label, 0);
                }
                break;
            }
            }
        }
        free(text);
    }
    ini_free(&ini);
    return rc;
}

int mod_apply_all_report(const char *mods_dir, const TableSchema *const *schemas, int nschemas, uint8_t **img,
                         size_t *size, ModReport *rep, char *err, size_t errlen) {
    ModInfo *mods;
    int n;
    itemext_reset();
    classext_reset();
    attackname_reset();
    music_reset();
    sprites_reset();
    stageext_reset();
    endrules_reset();
    events_overflow_reset();
    memset(rep, 0, sizeof *rep);
    if (mod_list(mods_dir, &mods, &n, err, errlen) != 0) return -1;
    rep->mods = mods;
    rep->nmods = n;
    g_rep = rep;
    g_table_touch = table_touch;
    int rc = 0;
    for (int i = 0; i < n; i++) {
        if (!mods[i].enabled) continue;
        char e[2048];
        g_rep_mod = i;
        if (apply_mod(mods_dir, &mods[i], schemas, nschemas, img, size, e, sizeof e) != 0) {
            char m[2200];
            snprintf(m, sizeof m, "mod '%s': %s", mods[i].name, e);
            rep->errors = realloc(rep->errors, (size_t)(rep->nerr + 1) * sizeof *rep->errors);
            rep->errors[rep->nerr++] = strdup(m);
            rc = -1;
        }
    }
    g_rep = NULL;
    g_table_touch = NULL;
    if (rc == 0 && attackext_finalize(img, size, err, errlen) != 0) rc = -1;
    if (rc == 0 && itemext_finalize(&g_itemext, err, errlen) != 0) rc = -1;
    if (rc == 0 && classext_finalize(&g_classext, err, errlen) != 0) rc = -1;
    if (rc == 0 && sprites_check_classes(&g_classext, err, errlen) != 0) rc = -1;
    if (rc == 0 && stageext_finalize_all(img, size, err, errlen) != 0) rc = -1;
    return rc;
}

void mod_report_free(ModReport *rep) {
    for (int i = 0; i < rep->nt; i++) { free(rep->t[i].group); free(rep->t[i].item); free(rep->t[i].file); }
    free(rep->t);
    for (int i = 0; i < rep->nerr; i++) free(rep->errors[i]);
    free(rep->errors);
    mod_list_free(rep->mods, rep->nmods);
    memset(rep, 0, sizeof *rep);
}

int mod_apply_all(const char *mods_dir, const TableSchema *const *schemas, int nschemas, uint8_t **img,
                  size_t *size, FILE *log, char *err, size_t errlen) {
    ModInfo *mods;
    int n;
    itemext_reset();
    classext_reset();
    attackname_reset();
    music_reset();
    sprites_reset();
    stageext_reset();
    endrules_reset();
    events_overflow_reset();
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
    if (rc == 0 && attackext_finalize(img, size, err, errlen) != 0) rc = -1;
    if (rc == 0 && itemext_finalize(&g_itemext, err, errlen) != 0) rc = -1;
    if (rc == 0 && classext_finalize(&g_classext, err, errlen) != 0) rc = -1;
    if (rc == 0 && sprites_check_classes(&g_classext, err, errlen) != 0) rc = -1;
    if (rc == 0 && stageext_finalize_all(img, size, err, errlen) != 0) rc = -1;
    if (rc == 0 && log && g_events_overflow.len)
        fprintf(log, "events: %u of %u bytes of the overflow area (07:%04X) hold event scripts that do not fit the ROM regions\n",
                g_events_overflow.len, (unsigned)EVOVER_SIZE, (unsigned)EVOVER_LO);
    return rc;
}
