// Ogre Battle native: command line, game data loading, and dispatch to the frontend or the
// headless harness.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL.h>
#include "cpu.h"
#include "paths.h"
#include "platform.h"
#include "res/image.h"
#include "res/tilemap.h"
#include "mod/mod.h"
#include "res/table.h"
#include "savestate.h"
#include "hooks.h"
#include "hdfont.h"
#include "res/ini.h"

// --trace-call BB:AAAA: print the registers each time the game enters that routine (reverse engineering).
static int trace_call(void) {
    uint32_t sp = cpu.s;
    fprintf(stderr, "call %02X:%04X frame %u A=%04X X=%04X Y=%04X DB=%02X D=%04X dp48=%02X%02X stack %02X %02X %02X wram[D2..D6]=%02X %02X %02X %02X %02X\n",
            cpu.pb, cpu.pc, g_frame_count, cpu.a, cpu.x, cpu.y, cpu.db, cpu.d, g_wram[(cpu.d + 0x49) & 0xffff],
            g_wram[(cpu.d + 0x48) & 0xffff], g_wram[(sp + 1) & 0xffff], g_wram[(sp + 2) & 0xffff], g_wram[(sp + 3) & 0xffff],
            g_wram[0xD2], g_wram[0xD3], g_wram[0xD4], g_wram[0xD5], g_wram[0xD6]);
    return 0;   // let the original code run
}

// --trace-lz: one line per run of the LZ decoder 00:9893: frame, source image offset and, when the source is a
// tilemap block (res/tilemap.h), its name. Off unless asked: the hook is not registered in a normal run.
static uint32_t lz_base;   // g_frame_count when the run starts (after a state load), so frames match --shot / --poke16
static int trace_lz(void) {
    uint32_t bank = g_wram[(cpu.d + 0x49) & 0xffff];
    size_t off = ((size_t)(bank & 0x7f) << 15) | (cpu.x & 0x7fff);
    const TilemapBlock *t = tilemap_at_offset(g_rom, g_rom_size, off);
    fprintf(stderr, "lz frame %u src %06zX %s\n", g_frame_count - lz_base, off, t ? t->name : "-");
    return 0;   // let the original code run
}

// --trace-turns: one line per run of the battle turn picker 03:889B (docs/BATTLE.md 9): previous attacker slot $F939,
// list index $F92F, attacks left $F941, the round list $F977 (10 slots, FF ends it), the round's sort keys $F9E4 (words,
// valid only on the first pick of a round), the flags $F982 and the random pool index $11C6. The picker runs once per attack, plus once at the end of a round.
static int trace_turns(void) {
    fprintf(stderr, "turn frame %u prev=%02X idx=%02X left=%02X list=", g_frame_count - lz_base, g_wram[0xF939], g_wram[0xF92F], g_wram[0xF941]);
    for (int i = 0; i < 11; i++) fprintf(stderr, "%02X", g_wram[0xF977 + i]);
    fprintf(stderr, " keys=");
    for (int i = 0; i < 10; i++) fprintf(stderr, "%s%04X", i ? "," : "", g_wram[0xF9E4 + 2 * i] | g_wram[0xF9E5 + 2 * i] << 8);
    fprintf(stderr, " flags=");
    for (int i = 0; i < 10; i++) fprintf(stderr, "%02X", g_wram[0xF982 + i]);
    fprintf(stderr, " rnd=%04X\n", g_wram[0x11C6] | g_wram[0x11C7] << 8);
    return 0;   // let the original code run
}

// --trace-turns also logs the start of a round (03:8712, the list build and sort): the slots in use n (the length of the
// list up to its FF), the terrain $F925, the random pool
// index $11C6 with the pool's words $11C8.., and per slot 0..9 the unit $F98C, roster id $0E81, class $085A,
// flags $F982, base key $F8C9 (word), luck $F490 and agility $F2EC (the inputs of the sort key, docs/BATTLE.md 9), after `squads=` the squad numbers $F93D / $F93E and the squad leaders $F94B / $F94C (the +1 rule, 9).
static int trace_round(void) {
    int n = 0;
    while (n < 10 && g_wram[0xF977 + n] != 0xFF) n++;   // the last round's list ends in FF after the slots in use
    fprintf(stderr, "round frame %u n=%d terrain=%02X rnd=%04X pool=", g_frame_count - lz_base, n, g_wram[0xF925], g_wram[0x11C6] | g_wram[0x11C7] << 8);
    for (int i = 0; i < 0x6E; i += 2) fprintf(stderr, "%04X", g_wram[0x11C8 + i] | g_wram[0x11C9 + i] << 8);
    fprintf(stderr, " squads=%02X:%02X:%02X:%02X", g_wram[0xF93D], g_wram[0xF94B], g_wram[0xF93E], g_wram[0xF94C]);
    fprintf(stderr, " slots=");
    for (int s = 0; s < 10; s++) {
        unsigned u = g_wram[0xF98C + s], r = g_wram[0x0E81 + u];
        fprintf(stderr, "%s%02X:%02X:%02X:%02X:%04X:%02X:%02X", s ? "," : "", u, r, g_wram[0x085A + r], g_wram[0xF982 + s],
                g_wram[0xF8C9 + 2 * s] | g_wram[0xF8CA + 2 * s] << 8, g_wram[0xF490 + r], g_wram[0xF2EC + r]);
    }
    fputc('\n', stderr);
    return 0;   // let the original code run
}

// --trace-turns also logs the target pick of the attacking slot (03:8D9E, docs/BATTLE.md 10): the attacker slot $F939, the
// stance $F92E, the candidate list $F9C8 (slots, FF ends) with each candidate's HP word ($099A by roster id, from $F98C and
// $0E81), and (03:8DA8, after the pick routine) the chosen slot, which the routine leaves in direct page $08 (03:8DAA stores it to $F9C8).
static int trace_target(void) {
    fprintf(stderr, "target frame %u att=%02X mode=%02X cand=", g_frame_count - lz_base, g_wram[0xF939], g_wram[0xF92E]);
    for (int i = 0; i < 10 && g_wram[0xF9C8 + i] != 0xFF; i++) {
        unsigned u = g_wram[0xF98C + g_wram[0xF9C8 + i]], r = g_wram[0x0E81 + u];
        fprintf(stderr, "%s%02X:%04X", i ? "," : "", g_wram[0xF9C8 + i], g_wram[0x099A + 2 * r] | g_wram[0x099B + 2 * r] << 8);
    }
    fputc('\n', stderr);
    return 0;   // let the original code run
}

static int trace_target_chosen(void) {
    fprintf(stderr, "chosen frame %u slot=%02X\n", g_frame_count - lz_base, g_wram[(cpu.d + 8) & 0xffff]);
    return 0;   // let the original code run
}

// --trace-damage: the damage line (docs/BATTLE.md 4). Every input of the formula is printed, so tools/battle_damage.py predicts the
// result from the line alone (the ROM is read for the tables only). The two random draws (03:C22D, 03:C0A7: rand(8), the A register
// when 03:E569 returns) are kept in rnd_att / rnd_tgt. "dmgbase" at 03:C24E (end of the attacker base 03:C1D5): attack code $F93A,
// mode $F92E, attacker slot $F939, its alignment $F8B5[slot] (one byte per slot), daylight $F926, terrain $F925, attacker class
// $F938 (the argument of 03:BCD9), the attacker's flags $F982, its power word (dp $0D points at $F879 or $F8A1), the draw and the
// base $F949, plus the daylight inputs $1571 (clock), $15FD (offset) and $1667 (scripted battle). "dmghit" at 03:C27B (the HP subtraction): the target slot (dp $08 -> $F9C8), its alignment, class ($085A of its roster id),
// flags and power word, the draw, the resistance byte ([dp $10]+dp $0C, bank dp $12), element $F93B, side $F934, modifier flags $F931,
// the stance word index $F901[id], the base dp $02 and the damage dp $04, then for the special codes (docs/BATTLE.md 4.2) the attacker's
// alignment aali, magic power apow ($F8A1), the draw of 03:BE02 srnd and the target's HP before the hit hp ($099A + 2 * roster id), $F947 and $F949 (the base before the code table
// of 03:BFD3) and self = 1 when the hit is the attacker's own (03:C3FD, hooks 03:C44D and 03:C46F). Both hit lines also carry effect =
// $F937 (the Tarot card of the battle, docs/BATTLE.md 11) and card = 1 when a card handler makes the hit.
static unsigned rnd_att, rnd_tgt, rnd_spec, self_hit, in_card, fx_before, fx_pending, card_roll, card_thr;

static int trace_dmgrnd_att(void) { rnd_att = cpu.a & 0xff; return 0; }
static int trace_dmgrnd_tgt(void) { rnd_tgt = cpu.a & 0xff; return 0; }
static int trace_dmgself(void) { self_hit = 1; return 0; }   // 03:C44D (code 0xAE) / 03:C46F (the others): the attacker's own hit of state 03:C3FD, dp $04 is set next
static int trace_dmgrnd_spec(void) { rnd_spec = cpu.a & 0xff; return 0; }   // 03:BE02, the draw of the code 0xA0 / 0xA2 handler

static unsigned dp8(unsigned o) { return g_wram[(cpu.d + o) & 0xffff]; }
static unsigned dp16(unsigned o) { return dp8(o) | dp8(o + 1) << 8; }
static unsigned slot_power(unsigned slot) { unsigned p = (dp16(0x0D) + 2 * slot) & 0xffff; return g_wram[p] | g_wram[(p + 1) & 0xffff] << 8; }

static unsigned slot_power_at(unsigned base, unsigned slot) { return g_wram[base + 2 * slot] | g_wram[base + 2 * slot + 1] << 8; }

// --trace-damage also logs the status effects (docs/BATTLE.md 11). Hooks fire at interpreter block starts only. "card" at 03:CDB5: the
// hand index $F9C8, the card id A about to be stored in $F937 and the 15 hand bytes $0DBE. "cardcode" at 03:CFA3: $F93A as the table
// 03:CF27 set it. "status" after one target's handler: a card (03:D00A before, 03:D015 after; fail = carry, roll/thr = the draw and limit
// of card 5 at 03:D354) or a special attack code (03:BDAF before, A = target slot; 03:BDB7 after; code 0xAA leaves the loop through
// 03:BD4C). tgt is the slot, before/after $F982.
static int trace_card(void) {
    fprintf(stderr, "card frame %u idx=%u effect=%u hand=", g_frame_count - lz_base, g_wram[0xF9C8], cpu.a & 0xff);
    for (int i = 0; i < 15; i++) fprintf(stderr, "%02X", g_wram[0x0DBE + i]);
    fputc('\n', stderr);
    return 0;   // let the original code run
}

static int trace_cardcode(void) {
    fprintf(stderr, "cardcode frame %u effect=%u code=%u\n", g_frame_count - lz_base, g_wram[0xF937], g_wram[0xF93A]);
    return 0;
}

static unsigned dp8(unsigned o);
static void trace_status(int card, int fail) {
    unsigned t = dp8(0x16);
    fprintf(stderr, "status frame %u card=%d effect=%u code=%u tgt=%u before=%u after=%u fail=%d roll=%u thr=%u\n", g_frame_count - lz_base, card,
            g_wram[0xF937], g_wram[0xF93A], t, fx_before, g_wram[0xF982 + t], fail, card_roll, card_thr);
}

static int trace_fxbefore_card(void) { in_card = 1; card_roll = card_thr = 0; fx_before = g_wram[0xF982 + dp8(0x16)]; return 0; }
static int trace_fxafter_card(void) { trace_status(1, cpu.fc); in_card = 0; return 0; }
static int trace_fxroll(void) { card_roll = cpu.a & 0xff; card_thr = dp8(0); return 0; }
static int trace_fxbefore(void) { in_card = 0; card_roll = card_thr = 0; fx_pending = 1; fx_before = g_wram[0xF982 + (cpu.a & 0xff)]; return 0; }
static int trace_fxafter(void) { fx_pending = 0; trace_status(0, 0); return 0; }
static int trace_fxafter_aa(void) { return fx_pending && g_wram[0xF93A] == 0xAA ? trace_fxafter() : 0; }

static int trace_dmgbase(void) {
    unsigned a = g_wram[0xF939];
    fprintf(stderr, "dmgbase frame %u code=%u clock=%u off=%u scripted=%u mode=%u att=%u acls=%u ali=%u day=%u terrain=%u flags=%u pow=%u rnd=%u base=%u\n",
            g_frame_count - lz_base, g_wram[0xF93A], g_wram[0x1571], g_wram[0x15FD], g_wram[0x1667], g_wram[0xF92E], a, g_wram[0xF938], g_wram[0xF8B5 + a], g_wram[0xF926], g_wram[0xF925],
            g_wram[0xF982 + a], slot_power(a), rnd_att, g_wram[0xF949] | g_wram[0xF94A] << 8);
    return 0;   // let the original code run
}

static int trace_hit(const char *tag) {
    unsigned t = g_wram[0xF9C8 + dp8(8)];
    unsigned rid = g_wram[0x0E81 + g_wram[0xF98C + t]], side = g_wram[0xF934];
    unsigned id = side ? g_wram[0xF93E] : g_wram[0xF93D];
    fprintf(stderr, "%s frame %u code=%u att=%u tgt=%u tcls=%u tali=%u day=%u terrain=%u tflags=%u tpow=%u rnd=%u res=%u elem=%u side=%u mod=%u stance=%u base=%u dmg=%u aali=%u apow=%u srnd=%u hp=%u f947=%u f949=%u self=%u effect=%u card=%u\n",
            tag, g_frame_count - lz_base, g_wram[0xF93A], g_wram[0xF939], t, g_wram[0x085A + rid], g_wram[0xF8B5 + t], g_wram[0xF926], g_wram[0xF925],
            g_wram[0xF982 + t], slot_power(t), rnd_tgt, rd8((dp8(0x12) << 16) | ((dp16(0x10) + dp8(0x0C)) & 0xffff)), g_wram[0xF93B], side,
            g_wram[0xF931], g_wram[0xF901 + id], dp16(2), dp16(4),
            g_wram[0xF8B5 + g_wram[0xF939]], slot_power_at(0xF8A1, g_wram[0xF939]), rnd_spec, g_wram[0x099A + 2 * rid] | g_wram[0x099B + 2 * rid] << 8,
            g_wram[0xF947] | g_wram[0xF948] << 8, g_wram[0xF949] | g_wram[0xF94A] << 8, self_hit, g_wram[0xF937], in_card);
    self_hit = 0;
    return 0;   // let the original code run
}

// 03:C27B: HP subtraction (damage). 03:C30E: the heal branch of the same routine ($F93C bit 4), dp $04 is added to the HP, capped at max HP.
static int trace_dmghit(void) { return trace_hit("dmghit"); }
static int trace_dmgheal(void) { return trace_hit("dmgheal"); }

// --trace-sfx: one line per call of the sound driver sender 0C:8157 that carries a sound effect request ($D5 = slot A,
// $D6 = slot B): frame, the two request bytes, the JSL return address (the code that called the sender) and the return
// address of the routine above it. A request the driver does not take yet (handshake) shows again on the next call.
static int trace_sfx(void) {
    uint8_t a = g_wram[0xD5], b = g_wram[0xD6];
    if (!a && !b) return 0;
    uint32_t sp = cpu.s;
    unsigned lo = g_wram[(sp + 1) & 0xffff] | (g_wram[(sp + 2) & 0xffff] << 8), bk = g_wram[(sp + 3) & 0xffff];
    unsigned up = g_wram[(sp + 4) & 0xffff] | (g_wram[(sp + 5) & 0xffff] << 8);
    fprintf(stderr, "sfx frame %u A=%02X B=%02X from %02X:%04X up %04X\n", g_frame_count - lz_base, a, b, bk, (lo + 1) & 0xffff, (up + 1) & 0xffff);
    return 0;   // let the original code run
}

extern int g_use_recomp;
extern FILE *g_cov_file;
void cpu_reset(void);

static void power_on(void) {
    mem_init();
    soft_reset();
}

static void usage(void) {
    fprintf(stderr,
            "usage: ogre [options]\n"
            "  The game runs from the data written by ogre-install (never from the ROM itself).\n"
            "  --data DIR          install directory holding data/base (default: the executable's directory)\n"
            "  --user DIR          where saves, save states and screenshots go (default: <install>/user)\n"
            "  --no-sram           don't read or write the save file\n"
            "  --no-mods           don't apply mods from <install>/mods\n"
            "  --check-mods        apply the mods without running the game; list changes, conflicts and errors\n"
            "  --interp            run everything through the interpreter (no recompiled code)\n"
            "  --headless N        run N frames without a window\n"
            "  --script FILE       scripted joypad input: 'from to BUTTON,BUTTON' per line\n"
            "  --shot F:FILE.png   save a screenshot at frame F (repeatable)\n"
            "  --trace-damage      log the inputs and the result of each hit's damage line and status effect to stderr\n"
            "  --trace-turns       log each battle turn pick (previous attacker, round list, sort keys) to stderr\n"
            "  --trace-sfx         log each sound effect request (frame, slot A/B ids, caller address) to stderr\n"
            "  --trace-lz          log each run of the LZ decoder (frame, source offset, tilemap block name) to stderr\n"
            "  --trace-cgram       log CGRAM writes and DMAs to stderr (use with --interp)\n"
            "  --force-class S=C   (testing) unit slot S is created with class id C\n"
            "  --test-place34 X,Y,STATE,SELECT   (testing) enable world-map object 34 at (X,Y), label \"LAKE\", marker state from WRAM byte STATE (hex), selections counted in WRAM byte SELECT (hex)\n"
            "  --hash              print per-frame state hash (headless)\n"
            "  --cov FILE          append interpreter-fallback block keys to FILE\n"
            "  --hd-font           draw game text with a higher-resolution font at the output scale (also: hd_font = 1 in <user>/ogre.ini)\n"
            "  --no-hd-font        the original text, overriding ogre.ini\n"
            "  --scale N           window scale (default 3); also the size of --shot pictures with --hd-font\n");
}

static int has_rom_extension(const char *a) {
    const char *dot = strrchr(a, '.');
    return dot && (!strcmp(dot, ".sfc") || !strcmp(dot, ".smc") || !strcmp(dot, ".SFC") || !strcmp(dot, ".SMC"));
}

static Options opt = {.scale = 3, .hd_font = -1, .trace_frame = -1, .oam_frame = -1};

// --force-class SLOT=CLASS (testing): unit creation (03:EC5F, class id in the high byte of A) gives unit slot SLOT
// the class CLASS, to make a unit of a mod's new class without a recruit record that names it.
static int g_force_slot = -1, g_force_class;
static int force_class_hook(void) {
    if ((int)cpu.x == g_force_slot) cpu.a = (uint16_t)((cpu.a & 0xff) | (g_force_class << 8));
    return 0;
}

int main(int argc, char **argv) {
    const char *data_dir = NULL, *user_dir = NULL;
    Options *o = &opt;
    uint32_t trace[8];
    int ntrace = 0, check_mods = 0, do_trace_lz = 0, do_trace_sfx = 0, do_trace_turns = 0, do_trace_damage = 0;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--interp")) g_use_recomp = 0;
        else if (!strcmp(argv[i], "--data") && i + 1 < argc) data_dir = argv[++i];
        else if (!strcmp(argv[i], "--user") && i + 1 < argc) user_dir = argv[++i];
        else if (!strcmp(argv[i], "--headless") && i + 1 < argc) { o->headless = 1; o->frames = atoi(argv[++i]); }
        else if (!strcmp(argv[i], "--script") && i + 1 < argc) headless_load_script(argv[++i]);
        else if (!strcmp(argv[i], "--shot") && i + 1 < argc && o->nshots < 64) {
            char *s = argv[++i]; char *c = strchr(s, ':');
            if (c) { *c = 0; o->shots[o->nshots].f = atoi(s); o->shots[o->nshots].p = c + 1; o->nshots++; }
        } else if ((!strcmp(argv[i], "--dump-ppu") || !strcmp(argv[i], "--dump-apu")) && i + 1 < argc && o->nhw < 16) {
            int apu = argv[i][7] == 'a';
            char *s = argv[++i]; char *c = strchr(s, ':');
            if (c) { *c = 0; o->hwdumps[o->nhw].f = atoi(s); o->hwdumps[o->nhw].p = c + 1; o->hwdumps[o->nhw].apu = apu; o->nhw++; }
        } else if (!strcmp(argv[i], "--hash")) o->do_hash = 1;
        else if (!strcmp(argv[i], "--diag")) { extern int g_diag; g_diag = 1; }
        else if (!strcmp(argv[i], "--no-sram")) o->no_sram = 1;
        else if (!strcmp(argv[i], "--no-mods")) o->no_mods = 1;
        else if (!strcmp(argv[i], "--check-mods")) check_mods = 1;
        else if (!strcmp(argv[i], "--poke16") && i + 1 < argc && o->npokes < 64) {
            // F:ADDR=VALUE (hex address, decimal value): debug write to WRAM at frame F
            sscanf(argv[++i], "%d:%x=%d", &o->pokes[o->npokes].f, &o->pokes[o->npokes].a, &o->pokes[o->npokes].v); o->npokes++;
        }
        else if (!strcmp(argv[i], "--call") && i + 1 < argc && o->ncalls < 8) {
            // F:BB:AAAA[:A[:X[:Y]]]: at the start of frame F run the routine BB:AAAA (m1 x0, JSR/RTS) with the hex registers A, X, Y; see headless.c
            unsigned b = 0, a = 0, ra = 0, rx = 0, ry = 0;
            int f = 0, n = sscanf(argv[++i], "%d:%x:%x:%x:%x:%x", &f, &b, &a, &ra, &rx, &ry);
            if (n < 3) { fprintf(stderr, "bad --call\n"); return 2; }
            o->calls[o->ncalls].f = f; o->calls[o->ncalls].bank = b; o->calls[o->ncalls].addr = a;
            o->calls[o->ncalls].a = ra; o->calls[o->ncalls].x = rx; o->calls[o->ncalls++].y = ry;
        }
        else if (!strcmp(argv[i], "--hold16") && i + 1 < argc && o->npokes < 64) {
            // F[-G]:ADDR=VALUE like --poke16, but written again every frame from F to G (default: to the end), for a
            // value the game keeps changing
            int f, g = 0x7fffffff; unsigned a; int v;
            const char *t = argv[++i];
            if (sscanf(t, "%d-%d:%x=%d", &f, &g, &a, &v) != 4 && sscanf(t, "%d:%x=%d", &f, &a, &v) != 3) continue;
            o->pokes[o->npokes].f = f; o->pokes[o->npokes].a = a; o->pokes[o->npokes].v = v;
            o->pokes[o->npokes].hold = 1; o->pokes[o->npokes++].last = g;
        }
        else if (!strcmp(argv[i], "--auto-dismiss")) o->auto_dismiss = 1;
#ifdef OGRE_WATCH
        else if (!strcmp(argv[i], "--watch") && i + 1 < argc) { extern uint32_t g_watch_lo, g_watch_hi; sscanf(argv[++i], "%x-%x", &g_watch_lo, &g_watch_hi); }
#endif
        else if (!strcmp(argv[i], "--joy-trace")) { extern int g_joy_trace; g_joy_trace = 1; }
        else if (!strcmp(argv[i], "--click") && i + 1 < argc && o->nclicks < 4096) {
            // F:x,y[,r|,m|,h|,u|,d]  right click, middle click, hover only, wheel up, wheel down
            int f, x, y; char r = 0;
            if (sscanf(argv[++i], "%d:%d,%d,%c", &f, &x, &y, &r) >= 3) {
                int n = o->nclicks++;
                o->clicks[n].f = f; o->clicks[n].x = x; o->clicks[n].y = y; o->clicks[n].r = r == 'r' ? 1 : r == 'h' ? 2 : r == 'u' ? 3 : r == 'd' ? 4 : r == 'm' ? 5 : 0;
            }
        }
        else if (!strcmp(argv[i], "--oam-dump") && i + 1 < argc) o->oam_frame = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--load-state") && i + 1 < argc) o->load_state = argv[++i];
        else if (!strcmp(argv[i], "--save-state") && i + 1 < argc && o->nss < 16) {
            char *a = argv[++i]; char *c = strchr(a, ':');
            if (c) { *c = 0; o->sstates[o->nss].f = atoi(a); o->sstates[o->nss].p = c + 1; o->nss++; }
        }
        else if (!strcmp(argv[i], "--ppu-trace") && i + 1 < argc) o->trace_frame = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--dump-wram") && i + 1 < argc) o->dump_wram = argv[++i];
        else if (!strcmp(argv[i], "--trace-call") && i + 1 < argc && ntrace < 8) {
            unsigned b, a;
            if (sscanf(argv[++i], "%x:%x", &b, &a) == 2) trace[ntrace++] = b << 16 | a;
        }
        else if (!strcmp(argv[i], "--force-class") && i + 1 < argc) {
            if (sscanf(argv[++i], "%d=%d", &g_force_slot, &g_force_class) != 2) g_force_slot = -1;
        }
        else if (!strcmp(argv[i], "--test-place34") && i + 1 < argc) {
            static const uint8_t lake[] = {0x00, 0x27, 0x00, 0x89, 0xA6, 0x00, 0x06, 0x00, 0x89, 0x80, 0x00, 0x06, 0x00,
                                           0x89, 0xA4, 0x00, 0x06, 0x00, 0x09, 0x88, 0x00};
            unsigned x, y, st, sel;
            if (sscanf(argv[++i], "%u,%u,%x,%x", &x, &y, &st, &sel) == 4) {
                g_place[0].enabled = 1; g_place[0].x = (uint8_t)x; g_place[0].y = (uint8_t)y;
                memcpy(g_place[0].label, lake, sizeof lake); g_place[0].label_len = sizeof lake;
                g_place[0].state_addr = st; g_place[0].select_addr = sel;
            }
        }
        else if (!strcmp(argv[i], "--trace-lz")) do_trace_lz = 1;
        else if (!strcmp(argv[i], "--trace-sfx")) do_trace_sfx = 1;
        else if (!strcmp(argv[i], "--trace-turns")) do_trace_turns = 1;
        else if (!strcmp(argv[i], "--trace-damage")) do_trace_damage = 1;
        else if (!strcmp(argv[i], "--trace-cgram")) g_trace_cgram = 1;
        else if (!strcmp(argv[i], "--log-interp")) { extern int g_interp_log; g_interp_log = 1; }
        else if (!strcmp(argv[i], "--cov") && i + 1 < argc) g_cov_file = fopen(argv[++i], "a");
        else if (!strcmp(argv[i], "--hd-font")) o->hd_font = 1;
        else if (!strcmp(argv[i], "--no-hd-font")) o->hd_font = 0;
        else if (!strcmp(argv[i], "--scale") && i + 1 < argc) o->scale = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--wav") && i + 1 < argc) o->wav = fopen(argv[++i], "wb");
        else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) { usage(); return 0; }
        else if (has_rom_extension(argv[i])) {
            fprintf(stderr, "The game no longer reads the ROM directly. Run ogre-install with %s first, then start the game.\n", argv[i]);
            return 1;
        } else { fprintf(stderr, "unknown argument: %s\n", argv[i]); usage(); return 1; }
    }

    // Build the cartridge image from the installed resource pack.
    paths_init(data_dir, user_dir);
    char err[512];
    if (o->hd_font < 0) {   // settings file: <user>/ogre.ini, key hd_font (0 or 1)
        char p[1300];
        Ini ini;
        snprintf(p, sizeof p, "%s/ogre.ini", paths_user());
        o->hd_font = 0;
        if (ini_load(&ini, p, err, sizeof err) == 0) {
            for (int k = 0; k < ini.nsections; k++) {
                const char *v = ini_get(&ini.sections[k], "hd_font");
                if (v) o->hd_font = atoi(v) != 0;
            }
            ini_free(&ini);
        }
    }
    size_t rom_size;
    if (image_build(paths_pack(), &g_rom, &rom_size, err, sizeof err) != 0) {
        fprintf(stderr, "Game data not installed (%s): %s\n", paths_pack(), err);
        if (!o->headless)
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Ogre Battle",
                                     "Game data not installed. Start ogre-install (next to this program) and drop your Ogre Battle (USA) ROM, ogre.sfc, onto its window. Or run: ogre-install path/to/ogre.sfc", NULL);
        return 1;
    }
    g_rom_base_size = (uint32_t)rom_size;
    if (check_mods) {
        char mods[1200];
        snprintf(mods, sizeof mods, "%s/mods", paths_install());
        int nschemas;
        const TableSchema *const *schemas = schemas_all(&nschemas);
        ModReport rep;
        int rc = mod_apply_all_report(mods, schemas, nschemas, &g_rom, &rom_size, &rep, err, sizeof err);
        int nerr = mod_report_print(&rep, stdout);
        if (rc != 0 && !nerr) { fprintf(stdout, "error: %s\n", err); nerr = 1; }
        mod_report_free(&rep);
        printf("%s\n", nerr ? "mod check: errors found" : "mod check: ok");
        return nerr ? 1 : 0;
    }
    if (!o->no_mods) {
        char mods[1200];
        snprintf(mods, sizeof mods, "%s/mods", paths_install());
        int nschemas;
        const TableSchema *const *schemas = schemas_all(&nschemas);
        if (mod_apply_all(mods, schemas, nschemas, &g_rom, &rom_size, stderr, err, sizeof err) != 0) {
            fprintf(stderr, "Mod error: %s\n", err);
            if (!o->headless) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Ogre Battle: mod error", err, NULL);
            return 1;
        }
    }
    g_rom_size = (uint32_t)rom_size;
    if (o->hd_font && hdfont_init(g_rom, g_rom_size) != 0) {
        fprintf(stderr, "HD font: the system font is not in the game data, using the original text\n");
        o->hd_font = 0;
    }
    itemov_install();
    atkov_install();
    musicov_install();
    if (g_force_slot >= 0) hook_register(HOOK_KEY(3, 0xEC5F, 1, 1), force_class_hook, "force_class");
    classov_install();
    stageov_install();
    place34_install();
    endov_install();
    sram_init(o->no_sram);
    recomp_init();
    for (int t = 0; t < ntrace; t++)
        for (int mx = 0; mx < 4; mx++)
            hook_register(HOOK_KEY(trace[t] >> 16, trace[t] & 0xffff, mx & 1, mx >> 1), trace_call, "trace");
    if (do_trace_lz)
        for (int mx = 0; mx < 4; mx++) hook_register(HOOK_KEY(0, 0x9893, mx & 1, mx >> 1), trace_lz, "trace_lz");
    if (do_trace_turns)
        for (int mx = 0; mx < 4; mx++) {
            hook_register(HOOK_KEY(3, 0x889B, mx & 1, mx >> 1), trace_turns, "trace_turns");
            hook_register(HOOK_KEY(3, 0x8712, mx & 1, mx >> 1), trace_round, "trace_round");
            hook_register(HOOK_KEY(3, 0x8D9E, mx & 1, mx >> 1), trace_target, "trace_target");
            hook_register(HOOK_KEY(3, 0x8DA8, mx & 1, mx >> 1), trace_target_chosen, "trace_target_chosen");
        }
    if (do_trace_damage)
        for (int mx = 0; mx < 4; mx++) {
            hook_register(HOOK_KEY(3, 0xC22D, mx & 1, mx >> 1), trace_dmgrnd_att, "trace_dmgrnd_att");
            hook_register(HOOK_KEY(3, 0xC0A7, mx & 1, mx >> 1), trace_dmgrnd_tgt, "trace_dmgrnd_tgt");
            hook_register(HOOK_KEY(3, 0xC44D, mx & 1, mx >> 1), trace_dmgself, "trace_dmgself");
            hook_register(HOOK_KEY(3, 0xC46F, mx & 1, mx >> 1), trace_dmgself, "trace_dmgself");
            hook_register(HOOK_KEY(3, 0xBE02, mx & 1, mx >> 1), trace_dmgrnd_spec, "trace_dmgrnd_spec");
            hook_register(HOOK_KEY(3, 0xC24E, mx & 1, mx >> 1), trace_dmgbase, "trace_dmgbase");
            hook_register(HOOK_KEY(3, 0xC27B, mx & 1, mx >> 1), trace_dmghit, "trace_dmghit");
            hook_register(HOOK_KEY(3, 0xC30E, mx & 1, mx >> 1), trace_dmgheal, "trace_dmgheal");
            hook_register(HOOK_KEY(3, 0xCDB5, mx & 1, mx >> 1), trace_card, "trace_card");
            hook_register(HOOK_KEY(3, 0xCFA3, mx & 1, mx >> 1), trace_cardcode, "trace_cardcode");
            hook_register(HOOK_KEY(3, 0xD00A, mx & 1, mx >> 1), trace_fxbefore_card, "trace_fxbefore_card");
            hook_register(HOOK_KEY(3, 0xD015, mx & 1, mx >> 1), trace_fxafter_card, "trace_fxafter_card");
            hook_register(HOOK_KEY(3, 0xD354, mx & 1, mx >> 1), trace_fxroll, "trace_fxroll");
            hook_register(HOOK_KEY(3, 0xBDAF, mx & 1, mx >> 1), trace_fxbefore, "trace_fxbefore");
            hook_register(HOOK_KEY(3, 0xBDB7, mx & 1, mx >> 1), trace_fxafter, "trace_fxafter");
            hook_register(HOOK_KEY(3, 0xBD4C, mx & 1, mx >> 1), trace_fxafter_aa, "trace_fxafter_aa");
        }
    if (do_trace_sfx)
        for (int mx = 0; mx < 4; mx++) hook_register(HOOK_KEY(0x0C, 0x8157, mx & 1, mx >> 1), trace_sfx, "trace_sfx");
    power_on();
    if (o->load_state && !state_load(o->load_state)) { fprintf(stderr, "failed to load state %s\n", o->load_state); return 1; }

    lz_base = g_frame_count;
    int rc = o->headless ? headless_run(o) : frontend_run(o);
    if (g_cov_file) fclose(g_cov_file);
    return rc;
}
