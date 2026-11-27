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
// and list lengths are fixed.
#pragma once
#include <stddef.h>
#include <stdint.h>

// Image -> listing (*text malloc'd). Returns 0, or -1 with a message when the scripts do not parse.
int events_to_text(const uint8_t *img, size_t size, char **text, char *err, size_t errlen);

// Listing -> image, in place (scripts and table pointers). fname names the text in errors (fname:line:
// message). On error the image is unchanged. Returns 0 or -1.
int events_from_text(const char *text, uint8_t **img, size_t *size, const char *fname, char *err, size_t errlen);

// Installer: <pack_dir>/events/events.txt and events/events.ini.
int events_write_pack(const char *pack_dir, const uint8_t *img, size_t size, char *err, size_t errlen);
