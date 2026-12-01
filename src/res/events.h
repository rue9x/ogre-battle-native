// Stage event scripts as one editable labelled listing (docs/EVENTS.md). Scripts live in bank 07 (LoROM,
// file offset 0x38000 + addr - 0x8000) in two regions: A = 0x88E4..0xB94F (reached from the stage and town
// tables) and B = 0xB97C..BD43-end (the 22 "special" scripts). The listing has a section per region (items
// in address order, labels S<addr> at script starts and branch targets) and a `tables` section that names
// the script of every table or list entry:
//   stage_start <stage> <label>      07:8782        stage_script2 <stage> <label>   07:87BE
//   town <stage> <k> <label>         lists of 07:84AE    list2 <stage> <k> <label>   lists of 07:87FA
//   special <i> <label>              07:B950
// Items: end, end_flag, jump L, say N (dialogue string, 1..160), nop 5B..5F, add_goth <decimal>,
// set_flag <hex flag 0..2FF>, if_flag <hex> L, if_not_flag <hex> L, if_stage_flag L, op_XX <hex args> (branch
// target as label) for the unnamed opcodes, db <hex bytes> for bytes no script reaches. ';' starts a comment.
// Partial form (a file with `script NAME` sections, no `region` lines): replaces or adds single scripts on top
// of the current image, optional `tables` lines retarget entries; unreachable scripts are dropped (docs/MODDING.md).
// Assembling lays each region out from its start address; it must fit the original region size. Table sizes
// and list lengths are fixed. A third, optional region C is the overflow area (OGRE-82): scripts that do not fit
// A or B live there, at 07:4400, an address range that is unmapped on the cartridge. It is never part of the image:
// the engine serves it (g_events_overflow, read by the memory map). The partial form moves a script there when it
// grew past its space or is new and the regions are full.
#pragma once
#include <stddef.h>
#include <stdint.h>

#define EVOVER_LO 0x4400u      // 07:4400..5FFF (bank 07 pages 4 and 5 hold no registers above $43FF)
#define EVOVER_SIZE 0x1C00u
typedef struct {
    uint8_t data[EVOVER_SIZE];
    unsigned len;               // bytes in use from EVOVER_LO; 0 = no overflow scripts, nothing is served
} EventsOverflow;
extern EventsOverflow g_events_overflow;
void events_overflow_reset(void);

// Image -> listing (*text malloc'd). Returns 0, or -1 with a message when the scripts do not parse.
int events_to_text(const uint8_t *img, size_t size, char **text, char *err, size_t errlen);

// Listing -> image, in place (scripts and table pointers). fname names the text in errors (fname:line:
// message). On error the image is unchanged. Returns 0 or -1.
int events_from_text(const char *text, uint8_t **img, size_t *size, const char *fname, char *err, size_t errlen);

// Installer: <pack_dir>/events/events.txt and events/events.ini.
int events_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen);

// Scripts of a stage added by a mod (OGRE-71, docs/MODDING.md "New stages"): not written into the image. The file has
// `script NAME` sections (items and labels as in the partial form) and a `tables` section with `stage_start L`,
// `stage_script2 L`, `town K L`, `list2 K L` and `opening L` (no stage number). The scripts are assembled to
// start at address `org` (bank 07 window); byte 0 of the block is a script that only ends.
#define EVSTAGE_MAX_TOWNS 20
typedef struct {
    uint8_t *code;                        // len bytes, the first one at address org
    size_t len;
    uint16_t org;
    int has_start, has_script2, has_opening;
    uint16_t start, script2, opening;     // addresses in bank 07
    uint8_t town_set[EVSTAGE_MAX_TOWNS], list2_set[EVSTAGE_MAX_TOWNS];
    uint16_t town[EVSTAGE_MAX_TOWNS], list2[EVSTAGE_MAX_TOWNS];
} EventsStage;
int events_assemble_stage(const char *text, const char *fname, uint16_t org, EventsStage *out, char *err, size_t errlen);
void events_stage_free(EventsStage *e);
// Table entries of a base stage in the image: the script addresses of its town list (second = 0) or second list
// (second = 1), at most EVSTAGE_MAX_TOWNS; *n = their number. And its stage_start (script2 = 0) / stage_script2 address.
int events_base_list(const uint8_t *img, size_t size, int stage, int second, uint16_t *ptrs, int *n, char *err, size_t errlen);
int events_base_script(const uint8_t *img, size_t size, int stage, int script2, uint16_t *addr, char *err, size_t errlen);
