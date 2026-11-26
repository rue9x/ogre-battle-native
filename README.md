# Ogre Battle: The March of the Black Queen — native static recompilation

A native Linux/Windows build of the SNES game, produced by **statically recompiling** the
65816 machine code in your own ROM (`ogre.sfc`, *Ogre Battle USA*, LoROM, 12 Mbit, 8 KB battery SRAM)
into C. A C runtime replaces the console hardware.

No ROM data or generated code is in this repository. The build reads your ROM and generates the
C code locally.

## Building

Requirements: CMake ≥ 3.16, Python 3, a C11 compiler, and SDL2 development files.

```sh
cp /path/to/your/ogre.sfc .
cmake -S . -B build            # recompiles the ROM into build/gen/*.c
cmake --build build -j
./build/ogre                   # looks for ./ogre.sfc, or pass a path
```

Pass `-DOGRE_ROM=/path/to/ogre.sfc` if the ROM is somewhere else. The ROM is also needed at
run time: graphics, music and data tables are read from it, not embedded in the binary.

### Windows

- **MSYS2 / MinGW-w64:** install `mingw-w64-x86_64-{gcc,cmake,SDL2,python}`, then use the same
  commands. `SDL2.dll` is copied next to `ogre.exe` after the build.
- **Visual Studio 2019+:** install the SDL2 VC dev package, then run
  `cmake -S . -B build -DSDL2_DIR=<SDL2>/cmake` and `cmake --build build --config Release`.
- **Cross-compiling from Linux:**
  `cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DSDL2_DIR=<SDL2-mingw>/x86_64-w64-mingw32/lib/cmake/SDL2`

Put `ogre.sfc` next to `ogre.exe`, or pass its path.

## Controls

| SNES | Keyboard | Gamepad (by position) |
|---|---|---|
| D-pad | Arrow keys | D-pad / left stick |
| B / A | Z / X | bottom / right face button |
| Y / X | A / S | left / top face button |
| L / R | Q / W | LB / RB (or triggers) |
| Start / Select | Enter / Right Shift (or Backspace) | Start / Back |

Pads are mapped by physical position, so the SNES layout matches on both Xbox and Nintendo
controllers. Up to 4 pads can be connected at once, all controlling player 1, and they can be
plugged in or out while the game runs. For an unusual pad, put a `gamecontrollerdb.txt` next to
the executable.

### Mouse

The mouse is a first-class input, built into the game's own UI code rather than translated
into controller presses:

- **Point:** on the world map the cursor follows the pointer, and resting the pointer at the
  screen border scrolls the map. In menus, hovering an option selects it the way the game would
  (cursor, caption and sound).
- **Left click:** activates the option under the pointer, or continues a text box. On the map
  it selects the unit or spot under the pointer, including choosing where a unit should march.
- **Right click:** cancels or goes back, wherever the game offers that.
- Clicks that don't land on an option do nothing.
- The keyboard and gamepad keep working alongside the mouse.

| Screen | Game routine | Module |
|---|---|---|
| Title: New Game / Continue | `05:B1F8` | `src/game/title_screen.c` |
| Save-slot list (DATA LOAD) | `04:B905` | `src/game/save_slots.c` |
| Name entry grid | `04:EA8F` | `src/game/name_entry.c` |
| Text windows: dialogue choices (Tarot questions, yes/no, unit lists, battle plan and Tarot lists, ...) | `00:E8C7` | `src/game/text_engine.c` |
| "Next page" / info boxes / messages | `00:DBAF`, `00:DE0F`, `02:8505` | `src/game/prompts.c` |
| World map: cursor follows the pointer, click commands (select unit, choose destination, ...), edge scrolling | `00:B1E0`, `00:AF87`, `00:B590` | `src/game/world_map.c` |
| Map widget menus (unit commands, X menu, army screen icon bars) | `02:ED39` | `src/game/widget_menu.c` |
| Battle command bar (Tarot card / attack plan / retreat) | `03:CB02` | `src/game/battle_menu.c` |
| Stage map menus (edit units / options / save, save submenu, save slots) | `04:AD5A`, `04:B169`, `04:B30B` | `src/game/icon_rows.c` |

How it works: the recompiled game is a set of blocks keyed by ROM address, and
`src/hooks.c` lets a hand-written C function replace the block at one address. Each module
above hooks the place where the game waits for input on that screen:

1. The module reads the game's own data for the screen, such as the choice table at `$1272`,
   the widget table at `$0426`/`$0446`/`$04B2`, or the map cursor at `$14DE`/`$14E0`.
2. It turns that data into clickable rectangles (`src/ui/ui.h`).
3. When one is clicked, the module jumps into the game's own handler for that action
   (confirm, cancel, move focus).

Because options come from the game's data, a screen with more options or a different layout
works without changes. Named WRAM locations live in `src/game/wram.h`.

**Adding support for another screen:**
1. Find its input loop: `--watch 0000A7-0000AC` in an `-DOGRE_WATCH` build shows which code
   reads the pad.
2. Disassemble it with `tools/disasm.py`.
3. Write a module that registers a hook at the loop and calls `ui_add_target` for each option.

Screens not covered yet (shops, formation editing, status pages, ...) still work with the
keyboard or pad.

- **F5 / F7, or Guide+RB / Guide+LB:** save / load state (`ogre.state`)
- **Tab, or hold right-stick click:** fast-forward
- **F11, or Guide+Start:** fullscreen
- **F12:** screenshot
- **Esc:** quit

In-game saves go to `ogre.srm` next to the ROM. This is the same format as emulator `.srm` files,
so existing saves work.

## How it works

```
ogre.sfc ──► tools/recomp.py ──► build/gen/rc_XX.c   (one C function per 65816 basic block)
             tools/gen_interp.py ► build/gen/interp.c (fallback interpreter)
                  ▲ both generated from tools/ops65816.py (single instruction-semantics spec)
```

- **Recompiler** (`tools/recomp.py`): finds code by recursive descent from the interrupt vectors,
  from coverage traces (`coverage/*.txt`), from heuristically parsed `JMP/JSR (abs,X)` jump
  tables, and from return sites. It tracks the M/X register-width flags through `REP`/`SEP`.
  Each block, keyed by (address, M, X), becomes a C function that runs straight-line code up to
  the next control-flow instruction. Operands, addresses and branch targets are baked in as
  constants.
- **Runtime** (`src/runtime.c`): a dispatcher looks up and calls the next block. Between blocks it
  services scanline events, NMI/IRQ and `WAI`. Code with no recompiled block runs through the
  generated interpreter. The game copies a few tiny self-modifying trampolines into WRAM
  (`$0061`, `$1199`, `$11A0`), and these also run through the interpreter. The interpreter
  guarantees correctness for any path the recompiler hasn't seen.
- **Hardware layer:**
  - `src/ppu.c`: scanline PPU. Modes 0–7 (Mode 7 drives the perspective world map), sprites,
    windows, color math, mosaic, offset-per-tile.
  - `src/dma.c`: DMA and HDMA.
  - `src/apu.c`: SPC700 + S-DSP. BRR, Gaussian interpolation, ADSR/GAIN, noise, echo/FIR.
  - `src/snes.c`: LoROM memory map, I/O registers, multiply/divide, joypads, H/V IRQ timing.

## Verification

- **CPU semantics:** `tools/cputest.c` runs the generated interpreter against the public
  SingleStepTests 65816 vectors (native mode, all 256 opcodes): 76,207 / 76,207 pass.
  `tools/sst_recomp.py` turns 25,307 of those vectors into recompiled blocks (constant-operand
  code path); all pass.
- **Recompiled vs interpreted:** the per-frame state hash (all WRAM + framebuffer + registers) is
  bit-identical between `./build/ogre` and `./build/ogre --interp` over a scripted 6,000-frame
  run (`--hash`).
- **Save states** reproduce a straight run's per-frame hash exactly.

```sh
# CPU tests (download v1/*.n.json from github.com/SingleStepTests/65816 into DIR first)
python3 tools/sst_convert.py tests.txt DIR 300
cc -O1 -Isrc tools/cputest.c build/gen/interp.c -o build/cputest && ./build/cputest tests.txt
```

## Improving coverage

Code paths that haven't been recompiled yet still run correctly through the interpreter. To make
them native, record them and rebuild:

```sh
./build/ogre --cov coverage/mine.txt      # play normally; new block entries are appended
cmake -S . -B build && cmake --build build
```

Headless test tools:

- `--headless N`: run N frames with no window.
- `--script FILE`: scripted joypad input; lines look like `from to BUTTON,BUTTON`.
- `--shot F:file.png`: save a screenshot at frame F.
- `--hash`: print a per-frame state hash.
- `--interp`: interpreter only.
- `--save-state F:file` / `--load-state file`: write or restore a save state.
- `--wav file`: record audio.
- `--no-sram`: don't read or write the `.srm` file.
- `--click F:x,y[,r|,h]`: simulate the mouse at frame F (`,r` = right click, `,h` = just move
  the pointer there).
- `--auto-dismiss`: press A whenever a text box is on screen.
- `--poke16 F:ADDR=VALUE`: write a 16-bit WRAM value at frame F (for reverse engineering).
- `--oam-dump F`: print the sprites and per-line background state at frame F.
- `tools/fuzzscript.py` generates randomized input scripts.
- `tools/probe.py` explores from a save state and writes a screenshot montage.
