# Architecture

Ogre Battle native is two programs and a set of data files.

```
 ogre.sfc ──► ogre-install ──► <install>/data/base/   (converted resources, never committed)
                                    │
           <install>/mods/*/ ──────►├─► ogre (game) ──► window, audio, input
                                    │
           <install>/user/  ◄───────┘   (saves, save states, screenshots, settings)
```

- **`ogre-install`** (`src/installer/`) validates the user's ROM, converts it into the resource
  pack in `data/base/`, and writes `data/base/manifest.ini`. It is the only program that reads
  `ogre.sfc`. With no arguments and a display it opens a small SDL window (`gui.c`): drop the ROM
  on it, see the result in plain words and progress, press Play. The window and the command line
  share one install routine (`install.c`); the game executable never contains window code for
  reading the ROM.
- **`ogre`** (`src/platform/`) loads the resource pack and the enabled mods, builds the game's
  program image from them, and runs it. It never opens the ROM.

Neither executable contains any data from the ROM, so both can be built from this repository
and distributed. See [DECISIONS.md](DECISIONS.md) for why the game runs the original program
code rather than a rewrite.

## Source layout

| Directory | Owns | Depends on |
|---|---|---|
| `src/core/` | 65816 CPU state and helper semantics, block dispatcher, interrupts, memory map, DMA | nothing |
| `src/video/` | S-PPU registers and scanline renderer | core |
| `src/audio/` | SPC700, S-DSP | core |
| `src/res/` | resource pack format, table schemas, text/TSV/INI parsing, program-image assembly, CRC/ROM validation | nothing (no SDL) |
| `src/mod/` | mod discovery, load order, applying mod content on top of the base pack | res |
| `src/ui/` | clickable targets for the native mouse interface | core |
| `src/game/` | per-screen native UI modules that hook game routines (see README "Mouse") | core, ui |
| `src/platform/` | SDL2 frontend: window, audio device, input, paths, save states, screenshots, headless test harness | everything |
| `src/installer/` | installer: command line and the drop-the-ROM window | res (+ SDL2 for the window) |
| `tools/` | Python code generators and reverse-engineering tools | — |
| `tests/` | automated tests (CTest) | res, core |

`build/gen/interp.c` (the 65816 interpreter) is generated from `tools/ops65816.py`. It contains
no ROM data.

## Resource pack

`data/base/manifest.ini` lists every file in the pack:

```ini
[pack]
format = 2
source_crc32 = ACFDB7B8
image_size = 1572864

[region]          ; raw program/data bytes, placed at a ROM offset
file = code/0000.bin
offset = 0x000000
...

[table]           ; a decoded table, re-encoded into the image at load time
file = tables/classes.tsv
schema = classes
```

At startup `src/res/image.c` builds the cartridge image in memory:

1. Every `[region]` is copied to its offset.
2. Every `[table]` is parsed and encoded at the addresses its schema names.
3. Each enabled mod is applied in load order (see [MODDING.md](MODDING.md)). Items 201..254 added by mods are not
   written to the image: the engine's item overlay (`src/core/itemov.c`, docs/TABLES.md) answers the reads. Classes
   126..254 added by mods are not written either: `src/res/classext.c` holds the rows and block hooks in
   `src/core/classov.c` (unit creation, recruit row, battle palette) and a name text window at `11:6000` use them.

Decoded tables are cut out of the raw regions by the installer, so each byte has exactly one
source. Regions are 32 KiB chunks; a chunk that holds table bytes is split into smaller regions
(named by start offset) around them. Table schemas (`src/res/schemas.c`) name each column's
offset, width and entry count; `src/res/table.c` converts between image bytes and TSV. As more of the game's data is decoded (text, graphics, music), it moves out of raw
regions into editable formats in the same way.

## Execution

The game runs the original 65816 program through the dispatcher in `src/core/runtime.c`.
Every block is executed by the generated interpreter, except where a native hook
(`src/game/`, registered through `src/core/hooks.c`) replaces it. Hooks are how the PC
interface is built: they read the game's own state, draw/handle clickable targets, and call
the game's own routines, so behavior and rules stay the original ones.

The optional `OGRE_RECOMP` CMake option additionally links statically recompiled blocks
generated from a local ROM (`tools/recomp.py`). Such a build contains ROM-derived code and
must not be distributed; it exists for profiling and coverage work.

### Interrupt and line timing (OGRE-122)

The dispatcher samples NMI and IRQ only between blocks, and draws each visible scanline from the PPU state it has
at `RENDER_START` (dot 22, the first visible dot; `src/core/snes.h`). Both limits matter to the game's raster
splits. During a stage-map dialogue the game hides the sprite layer for the top lines of the text box: an IRQ at
V = 136, H = 184 runs `00:9FE3` (TM = `$01`) and a second one `00:A003` (TM = `$11`). The first handler has about
150 dots of work, so its TM write lands in the last dots of line 136 or the first of line 137. When the IRQ was
taken one block late (blocks were up to 300 dots long) or line 137 was drawn at its dot 0, the box's stale sprite
row (OAM 96-103, `y = 136`) showed as black dashes on screen row 136, for a frame now and then. This was not the
original's behaviour: the hardware takes the IRQ within one instruction and draws dot 22 on. The fix is
`MAX_BLOCK_INSNS = 4` in `tools/ops65816.py` (a block also ends after 4 instructions; the interpreter and the
recompiler share the constant, so their hashes stay identical) and the render event at `RENDER_START`.
Test `dialogue_split` (`tests/run_dialogue_split_check.py`) takes 63 frames of the boss dialogue and requires
screen row 136 to stay unchanged.

## Invariants

- The recompiled and interpreter-only paths produce bit-identical per-frame state hashes.
- The image assembled from an unmodded pack is byte-identical to the validated ROM
  (`tests/` checks this when an install is available).
- Mouse support calls game routines; it never emulates controller presses.
- Nothing ROM-derived is committed: no `.sfc`, `.srm`, `.state`, `data/`, or generated code.
