# Design decisions

## D1. Run the original program code instead of rewriting the game logic

**Decision:** the game executes the original 65816 program from the installed resource pack
on an exact CPU/PPU/APU implementation. Native C replaces parts of it only where the PC
interface needs to (input handling, menus), and those hooks call back into the original
routines.

**Why:** fidelity is the first priority. Battle formulas, AI, the Chaos Frame and reputation,
alignment, promotion rules, event scripting and the campaign are thousands of routines.
A hand-written rewrite would be an approximation until every routine was re-derived and
verified, and the request explicitly rules out approximations. Executing the original code
makes the original game the authority by construction.

**Cost:** gameplay changes that the data tables cannot express need native hooks or patches
to the program. Mods get data-driven tables first (D3), and code-level hooks as needed.

## D2. Interpreter in the distributed build, recompilation optional

**Decision:** the distributed `ogre` executable runs the program through the generated
interpreter. Static recompilation (`OGRE_RECOMP=ON`) is a local-only option.

**Why:** recompiled C is derived from the ROM, so a binary containing it could not be
distributed. The interpreter runs about 18x real time on a desktop CPU (3,000 frames in
2.7 s, measured 2026-11-26), so there is no need for native code.

## D3. Mods are data overlays on the resource pack

**Decision:** a mod is a directory with `mod.ini` plus any of: replacement or partial
tables (TSV), raw region patches, and later decoded assets. The game applies mods to the
assembled image at startup. No recompilation is needed.

**Why:** the original code reads its rules from tables (class stats, growth, resistances,
costs, items, shops, promotions, encounters). Changing a table changes the rules exactly as
the original code applies them.

**Limit:** tables have fixed sizes inside the original program. Adding rows (new classes,
items) requires relocating the table and patching its readers; that is tracked in
[ROADMAP.md](ROADMAP.md).

## D4. Plain-text formats, no third-party parser dependencies

INI for manifests, TSV for tables (opens in any spreadsheet), with small parsers in `src/res/`.
SDL2 is the only external library, and the installer does not link it.

## D5. ROM validation

The installer accepts only *Ogre Battle USA* (1,572,864 bytes after removing an optional
512-byte copier header, CRC32 `ACFDB7B8`). The CRC identifies the dump; it is not data from
the game.

## D6. A new stage plays as a copy of a base stage, served by an engine overlay (OGRE-68)

**Decision:** a mod adds one stage (id 30) with `[new_stage]`. The stage number the game sees (`$15FC`) is the
mod's `base` stage while the new stage is played, so every table the mod does not replace is read from that stage.
The parts a mod can replace are served by the engine (`src/core/stageov.c`, data in `src/res/stageext.c`): the
map, the roster, the name and the title, through shadows of the base stage's rows in four ROM tables and windows in
unmapped address ranges (the way new classes serve their names at `11:6000`). The world-map location is the hidden
location of stage 29 (object 32), which the mod's position and label fill in. Three native hooks (`04:AC14` start,
`04:B5AA` world map opens, `04:B620` marker states) and three event-flag bytes (`7E:8F1F..8F21`) complete it. Nothing
is written into the program image.

**Why not extend the tables (as for items):** the per-stage data is spread over about 25 tables with fixed addresses
that are baked into the recompiled code (docs/CAMPAIGN.md "Adding a stage", survey): 12 pointer tables read by the stage
loader `05:8000`, the map record, the graphics record index, the name and title pointers, shops, encounters, towns, music,
the HDMA table `05:D443`, the clear flags `$1723 + stage` (30 bytes, directly followed by the seven conditional flags
`$1741..$1747`, so the array cannot grow) and the unlock state `7F:7000 + stage`. Giving each reader an index 30 would
need a hook on each of about 30 code sites, and a mod would still have to fill every table. The alias keeps one stage
number, so the game's own code (clear test, results, title card, event opcodes, music, towns) works unchanged; the data
that makes a stage recognisable (map, units, name, place on the world map, unlock rule) is the mod's.

**Why not a native overlay of its own for the world map:** the scroll has 31 objects (3..33), a draw-order list and
loops with fixed bounds. Object 32 is stage 29's location. It is hidden in the original (it is only reached by the
`FIRESEAL` name code, which starts stage 29 without the scroll) and the original code already draws, scrolls, selects and
labels it, so a new stage uses it and only the marker state is set natively.

**Amended (OGRE-105): object 34.** "Why not a native overlay of its own for the world map" holds for one new stage, which has object 32.
A second new stage has no place: objects 3..31 are stages 0..28, 32 is the new stage's, 33 is the SAVE plaque, and the loops with fixed
bounds stop at 33. A place cannot be borrowed from the original code, so the map now gets one object of its own: object 34, slot 34 of the
object arrays (unused on the map), drawn by the original draw loop and set up, scrolled, selected and marked by native hooks right after
each fixed loop (`src/core/place34.c`, docs/CAMPAIGN.md 3.1). It is still hooks only (nothing is written into the image) and nothing is registered
when no place is enabled. 

**Amended (OGRE-86): two new stages.** The overlay is per stage (`g_stageext[2]`, ids 30 and 31): each stage has its own shadow rows,
windows, clear flag and unlock rule, and the active flag is 1 and holds the index in two more bytes (OGRE-110). The first keeps object 32; the second is object 34 (above), started
through `g_place34.on_select`. The cost of a third is another world-map object plus a place hook; the maximum is `STAGEEXT_MAX`.

**Amended (OGRE-109): three new stages.** The place hooks of `place34.c` are per place (`g_place[PLACE_MAX]`, object 34 + i, label frame `$80` + i, label window `01:6000 + $80 * i`), not copied: each hook loops over the enabled places. Stage 32 is object 35. Its two bytes are the last free event-flag bytes, `7E:8F26` (clear flag) and `7E:8F27` (marker state); `7E:8F28` on is the palette mirror. They are free because the per-stage bytes of ids 30 and 31 end at `8F25` and nothing else uses `8F26..8F27` (event flags `0x21E`, `0x21F`, saved with the game). Original stages store their flags where they did, so no move was needed. 

**Amended (OGRE-110): four new stages.** Stage 33 is object 36, label frame `$82`, label window `01:6100`, clear flag `7E:8F25` (event flag `0x21D`). The flags were not moved: the marker state bytes (`8F25`, `8F27`) were never needed in saved memory, because `hk_states` recomputes them from the clear flag and the unlock rule at each map build; they now live in the state array `7F:7000 + stage` (stages 31..33, bytes the original never reads), which frees the two bytes. The active flag is 1 and the index sits in `8F27` and `8F23` because the game saves only bit 0 of each flag byte (an active value of 2 or 4 was lost in the Data Save); the cursor hint is a C variable. A save made by an OGRE-109 build with a place selectable at `8F25` would show stage 33 cleared once a mod defines it (a stored 0/1 flag).

**Amended (OGRE-124): five new stages.** Stage 34 is object 37, label frame `$83`, label window `01:6180`, clear flag `7E:8F22`, marker state `7F:7022`. The flag home came from two changes inside `8F1F..8F27`, with no move of the game's flags: the played stage is a 3 bit number (0 = none, else index + 1) in bit 0 of `8F1F`, `8F27`, `8F23` (the old active flag plus two index bits could not name five stages), and the "opening ran" mark, which needs no Data Save, moved from `8F22` to bit 1 of `8F23` (the game saves bit 0 of each flag byte only; Continue restores 0/1). The nine saved bits are now the played number (3), the base stage's saved flag (1) and five clear flags (5). A sixth stage needs another home.


**Amended (OGRE-127): six new stages.** Stage 35 is object 38, label frame `$84`, label window `01:6200`, clear flag `7E:8F21`, marker state `7F:7023`. The byte `8F21` was the base stage's saved flag. That flag now lives in the idle clear flag byte of the stage being played (it is only read after the map opens, when it is put back), so the nine saved bits are the played number (3) and six clear flags. A seventh stage needs a new home again (the played number has room for ids up to 36, but no free saved byte is left). No-mod runs register no hook, so state hashes are unchanged.

**Amended (OGRE-128): seven new stages.** Stage 36 is object 39, label frame `$85`, label window `01:6280`, marker state `7F:7024`, clear flag `7E:8F27`. No save format change (the user's decision): since OGRE-129 nothing of `8F1F..8F27` goes into the slot (the save zeroes them and writes the sidecar `ogre.srm.mods`), so a byte can hold more than a bit. The played number is a whole byte in `8F1F`, which frees `8F27`, the home of the clear flag. Proof the bytes are unused: the game's scripts use event flags 0..0x216, the engine already owned all nine. A first try with a byte of `7F` (`7F:7040`) lost the flag when the world map opened (in game test), so it was dropped. A save made before the sidecar is converted at load (the 3 bit number is rebuilt from bit 0 of `8F1F`, `8F27`, `8F23`, then `8F27` is zeroed). No-mod runs register no hook, so state hashes are unchanged.

**The story of the stage (OGRE-71):** the same alias serves more of the per-stage tables, each through a shadow row of the base stage and
a window: the dialogue block pointer (`00:FEB3`), the script pointers and lists (`07:8782`, `07:87BE`, `07:84AE`, `07:87FA`), the town list
(`05:D227`) with names in bank 09, the shop rows (`07:CACA`), the music type (`05:D443`) and one row of `scene_music`. The scripts, the
dialogue block and the town records are built from the mod's files by the same code as `[events]`, `[dialogue]` and the cities table (the item
parser of the partial events form, `dialogue_build`, the 9-byte record of `cities`), not a second implementation. The new stage's own opening,
the state of its towns and the cursor on the world map need three more native blocks. The scripts and the records are in windows, so a mod
can have more towns than the base stage (up to the 20 the stage loader's arrays hold) and its own shop rows without a bigger table.

**Cost and limits:** two new stages; the stage plays with the base stage's rules, tile set and terrain; a mod that
wants another set of those picks another base. A new map is at most 6 windows of 8 KB of compressed blocks. See
docs/CAMPAIGN.md "Adding a stage" for what is and is not replaceable.

## D7. Optional HD font: drawn over the game's text tiles, off by default (OGRE-123)

**Decision (user, 2026-12-02):** nicer graphics, mainly the font, as an opt-in; the original look stays the default.

**Choice:** the PPU only *notes* where system-font glyph tiles are shown; the frontend and `--shot` draw a smooth font over those
cells in a copy of the picture at the output scale. Emulated video, the framebuffer and every state hash stay as they are, so
recompiled and `--interp` runs, tests and save states are unaffected. The glyph is found by comparing tile pixels with the font in
the program image, not by a table of screens, so it works on every screen that uses the font. The glyph atlas is generated from
DejaVu Sans Bold (free licence, shipped with the build) and committed as C data, so there is no font library at run time.

**Cost and limits:** unmapped text (pre-drawn labels, sprite text, story text) keeps its pixels, so the screens mix both looks until
more is mapped. Menu frames are a follow-up item.
