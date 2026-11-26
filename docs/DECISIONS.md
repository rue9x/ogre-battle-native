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
