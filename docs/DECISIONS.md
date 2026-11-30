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

**Cost and limits:** one new stage; the stage plays with the base stage's rules, music, towns and scripts; a mod that
wants another set of those picks another base. A new map is at most 6 windows of 8 KB of compressed blocks. See
docs/CAMPAIGN.md "Adding a stage" for what is and is not replaceable.
