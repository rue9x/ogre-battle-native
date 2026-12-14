# Goblin Tussle: Jog of the YASSQUEEN (or, Ogre Battle: The March of the Black Queen — native static recompilation, totally AI-slop coded, if you prefer)

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

A native Linux/Windows build of the SNES game, produced by **statically recompiling** the
65816 machine code in your own ROM (`ogre.sfc`, *Ogre Battle USA*, LoROM, 12 Mbit, 8 KB battery SRAM)
into C. A C runtime replaces the console hardware.

No ROM data is in this repository or in the built programs. You install the game data from your
own ROM with `ogre-install`, and the game runs from that installed data. See
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for the design.

**You must supply your own ROM.** This project does not include, distribute or link to the game.
It is an unofficial fan project, not affiliated with or endorsed by the game's makers or
publishers. Do not share your ROM or the installed `data/` folder.

Releases (Linux tarball, Windows zip) are on the GitHub releases page. Install and play steps for
both systems: [docs/GETTING_STARTED.md](docs/GETTING_STARTED.md).

New to the game? See [docs/GETTING_STARTED.md](docs/GETTING_STARTED.md) (install, run, saves, mods, controls).
Linux release tarball: `cmake --build build --target package`, checked by `tools/check_package.py`. Windows release zip: `tools/build_win_package.sh` (cross build from Linux, user-space toolchain).

## Why!?

I saw all of the recomp hype with AI and wanted to try my hand at it. Educational experience more than anything. Nice that something came out of it. 

## Building

Requirements: CMake >= 3.16, Python 3, a C11 compiler, and SDL2 development files. No ROM is
needed to build.

```sh
cmake -S . -B build
cmake --build build -j
ctest --test-dir build --output-on-failure    # optional
```

This produces `build/ogre` (the game) and `build/ogre-install` (the installer).

## Installing the game data

**No terminal:** start `ogre-install` with no arguments (double-click it). A small window opens: drop
`ogre.sfc` onto it. It says in plain words if the file is wrong, shows progress, and ends with a Play
button. It needs a display; without one it runs as the command line below. `ogre-install --no-gui`
never opens the window.

Or run the installer on the command line with your *Ogre Battle (USA)* ROM (`ogre.sfc`; a 512-byte copier header is
accepted). The ROM must be the 12 Mbit dump with CRC32 `ACFDB7B8`.

```sh
./build/ogre-install /path/to/ogre.sfc          # installs next to the executable
./build/ogre-install ogre.sfc --dest ~/ogre     # or into another directory
```

Without a path it looks for `ogre.sfc` in the current directory, then next to the installer.
The installer writes `data/base/` (the converted game data), and creates `user/` and `mods/`
in the install directory, then checks the result against the ROM. Run `./build/ogre` from the
same directory as `data/` (or pass `--data DIR`). The game never reads the ROM itself.
Editable game tables (classes, items) are in `data/base/tables/*.tsv`; mods go in `mods/`
(see [docs/MODDING.md](docs/MODDING.md) and `examples/mods/`). When the data format
changes, the game reports an unsupported pack format: run the installer again.

With [RecompLauncher](https://recomplauncher.com), none of this is needed: pick your ROM on the
setup screen, and the launcher runs `ogre-install --prepare` (a windowless setup step) and keeps the
game data, saves and mods in the game's `recompdata` folder (see `recomplauncher.json`).

Options for the game: `--data DIR` (install directory; default is the executable's directory) and
`--user DIR` (where saves, save states and screenshots go; default `<install>/user`).

### Recompiled build (optional, local only)

`-DOGRE_RECOMP=ON` (with `-DOGRE_ROM=/path/to/ogre.sfc`, default `./ogre.sfc`) additionally
recompiles the ROM into C at configure time for speed and coverage work. The resulting binary
contains ROM-derived code: do not distribute it. It still needs an installed pack to run.

```sh
cmake -S . -B build-recomp -DOGRE_RECOMP=ON && cmake --build build-recomp -j
```

### Windows

- **MSYS2 / MinGW-w64:** install `mingw-w64-x86_64-{gcc,cmake,SDL2,python}`, then use the same
  commands. `SDL2.dll` is copied next to `ogre.exe` after the build.
- **Visual Studio 2019+:** install the SDL2 VC dev package, then run
  `cmake -S . -B build -DSDL2_DIR=<SDL2>/cmake` and `cmake --build build --config Release`.
- **Cross-compiling from Linux:** `tools/fetch_win_toolchain.sh` fetches llvm-mingw and SDL2 into
  `~/.local/opt` (no root), then
  `cmake -S . -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DOGRE_MINGW_COMPILER=clang -DOGRE_MINGW_ROOT=~/.local/opt/llvm-mingw -DSDL2_DIR=~/.local/opt/SDL2-mingw/x86_64-w64-mingw32/lib/cmake/SDL2`.
  Without the `OGRE_MINGW_*` options it uses system mingw-w64 gcc. Smoke test under wine:
  `tools/wine_smoke.sh build-win ogre.sfc`. Details in `docs/GETTING_STARTED.md`.

Run `ogre-install.exe` (it opens a window: drop your ROM onto it, or drag the ROM onto the .exe) before starting `ogre.exe`.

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
- **Right click:** cancels or goes back, wherever the game offers that. On the map with nothing
  to cancel, it opens the map menu (items, edit units, Tarot cards, ...), like X.
- **Middle click:** shows an option's info page where the game has one (the Select button, e.g.
  item descriptions in a shop).
- **Wheel:** changes amounts, such as how many items to buy: the wheel steps the digit under the
  pointer, or the digit under the cursor when the pointer is elsewhere (anywhere on screen
  while the amount prompt is open); a click on the number confirms. Where you pick a unit, the
  wheel also scrolls to further units and the stock (as does a click at the screen edge).
- Clicks that don't land on an option do nothing.
- The keyboard and gamepad keep working alongside the mouse.

| Screen | Game routine | Module |
|---|---|---|
| Title: New Game / Continue | `05:B1F8` | `src/game/title_screen.c` |
| Last screen (Chaos Frame / Conquest, after the credits): a left click resets to the boot screens and the title; the save file is kept | `05:A4AB` | `src/game/final_screen.c` |
| Before the title: publisher text (click ends the hold), copyright text, logo and castle scenes, story scroll (a click ends them like a pressed button) | `10:96EB`, `07:8166`, `05:B17F`, `07:E0E9` | `src/game/title_screen.c` |
| Save-slot list (DATA LOAD) | `04:B905` | `src/game/save_slots.c` |
| Name entry grid | `04:EA8F` | `src/game/name_entry.c` |
| Text windows: dialogue choices (Tarot questions, yes/no, unit lists, battle plan and Tarot lists, shop item lists, ...) | `00:E8C7` | `src/game/text_engine.c` |
| Amount prompt (how many to buy) | `00:DD22` | `src/game/text_engine.c` |
| "Next page" / info boxes / messages, town info plaque, unit info page (click closes it) | `00:DBAF`, `00:DE0F`, `02:8505`, `05:CE48`, `02:EC3E` | `src/game/prompts.c` |
| World-map scroll (pick the next stage): hover moves the hand, click starts the stage, edge scrolling | `04:ABEF` | `src/game/scroll_map.c` |
| Tarot card pick (fan of 16 cards) | `04:F4A6` | `src/game/tarot_deck.c` |
| World map: cursor follows the pointer, click commands (select unit, choose destination, ...), edge scrolling | `00:B1E0`, `00:AF87`, `00:B590` | `src/game/world_map.c` |
| Map widget menus (unit commands, X menu, army screen icon bars) | `02:ED39` | `src/game/widget_menu.c` |
| Battle command bar (Tarot card / attack plan / retreat); right click in a fight opens it | `03:CB02`, `03:86F4`, `03:8828` | `src/game/battle_menu.c` |
| Stage map menus (edit units / options / save, save submenu, save slots) | `04:AD5A`, `04:B169`, `04:B30B` | `src/game/icon_rows.c` |
| Music Mode (hidden sound test: click plays, wheel changes the line, right click stops) | `04:E8D9` | `src/game/music_mode.c` |
| Edit Units: pick a unit panel (after VIEW STATUS and other unit commands; also the panels of the 2nd and 3rd column in ADD CHARACTER) | `02:AF09` | `src/game/unit_picker.c` |
| Edit Units: unit command bar, character pick in a panel (status page follows the pointer), formation grid | `02:ED39` | `src/game/widget_menu.c` |

How it works: the recompiled game is a set of blocks keyed by ROM address, and
`src/core/hooks.c` lets a hand-written C function replace the block at one address. Each module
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

Screens not covered yet still work with the
keyboard or pad. Per-screen coverage and gaps: [docs/UI.md](docs/UI.md).

- **F5 / F7, or Guide+RB / Guide+LB:** save / load state (`user/ogre.state`)
- **Tab, hold right-stick click, or hold the mouse back side button (mouse4):** fast-forward
- **P, or click the mouse forward side button (mouse5):** pause / resume (audio stops, "PAUSED" shows)
- **F11, or Guide+Start:** fullscreen
- **F12:** screenshot
- **Esc:** quit

### HD font (optional)

`ogre --hd-font` draws the game's own text (numbers, names, command and window labels: the letters, digits and punctuation `! " % & + , - . / : = ?` of the
system font) with a smooth, higher-resolution font at the window's output scale. It is off by default and the original look
stays unchanged. To keep it on, put `hd_font = 1` in `user/ogre.ini` (`--no-hd-font` overrides it). Game state and
per-frame state hashes are the same with it on or off; only the picture on screen (and screenshots, F12 and `--shot`, which
are then `256*scale` wide, `--scale N`) changes. Not covered yet: the small pre-drawn labels (`Lv:`, `Str.`, `Hp.`), text on
sprites, the story text and menu frames. Font: DejaVu Sans Bold ([licence](third_party/fonts/DejaVu-LICENSE.txt));
`tools/gen_hdfont.py` made `src/platform/hdfont_data.c` from it. Details: [docs/GRAPHICS.md](docs/GRAPHICS.md) section 3.14.

In-game saves go to `user/ogre.srm` (`--user DIR` to change). This is the same format as emulator
`.srm` files, so existing saves can be copied in. F5/F7 states use `user/ogre.state`, and F12
screenshots are written to `user/` too.

## How it works

```
ogre.sfc ──► ogre-install ──► data/base/ ──► ogre (runs the original 65816 program)
tools/gen_interp.py ──► build/gen/interp.c   (interpreter, always built)
tools/recomp.py ──► build/gen/rc_XX.c        (only with -DOGRE_RECOMP=ON, from a local ROM)
     both generated from tools/ops65816.py (single instruction-semantics spec)
```

The default build runs every block through the generated interpreter. With `OGRE_RECOMP=ON`
the blocks listed below are compiled to native code instead.

- **Recompiler** (`tools/recomp.py`): finds code by recursive descent from the interrupt vectors,
  from coverage traces (`coverage/*.txt`), from heuristically parsed `JMP/JSR (abs,X)` jump
  tables, and from return sites. It tracks the M/X register-width flags through `REP`/`SEP`.
  Each block, keyed by (address, M, X), becomes a C function that runs straight-line code up to
  the next control-flow instruction. Operands, addresses and branch targets are baked in as
  constants.
- **Runtime** (`src/core/runtime.c`): a dispatcher looks up and calls the next block. Between blocks it
  services scanline events, NMI/IRQ and `WAI`. Code with no recompiled block runs through the
  generated interpreter. The game copies a few tiny self-modifying trampolines into WRAM
  (`$0061`, `$1199`, `$11A0`), and these also run through the interpreter. The interpreter
  guarantees correctness for any path the recompiler hasn't seen.
- **Hardware layer:**
  - `src/video/ppu.c`: scanline PPU. Modes 0–7 (Mode 7 drives the perspective world map), sprites,
    windows, color math, mosaic, offset-per-tile.
  - `src/core/dma.c`: DMA and HDMA.
  - `src/audio/apu.c`: SPC700 + S-DSP. BRR, Gaussian interpolation, ADSR/GAIN, noise, echo/FIR.
  - `src/core/snes.c`: LoROM memory map, I/O registers, multiply/divide, joypads, H/V IRQ timing.

## Verification

- **CPU semantics:** `tools/cputest.c` runs the generated interpreter against the public
  SingleStepTests 65816 vectors (native mode, all 256 opcodes): 76,207 / 76,207 pass.
  `tools/sst_recomp.py` turns 25,307 of those vectors into recompiled blocks (constant-operand
  code path); all pass.
- **Recompiled vs interpreted:** the per-frame state hash (all WRAM + framebuffer + registers) is
  bit-identical between an `OGRE_RECOMP=ON` build and `--interp` over a scripted 6,000-frame
  run (`--hash`).
- **Soak:** `tools/soak.py` (see above) ran 40 jobs (cold boot plus the three save states,
  10 seeds each) x 50,000 frames, recompiled vs `--interp`: 2,000,000 frames, no divergence, crash or hang
  (534 newly seen blocks were recompiled via `coverage/soak.txt` after the first 24 jobs, then re-checked).
- **Save states** reproduce a straight run's per-frame hash exactly.

```sh
# CPU tests (download v1/*.n.json from github.com/SingleStepTests/65816 into DIR first)
python3 tools/sst_convert.py tests.txt DIR 300
cc -O1 -Isrc/core tools/cputest.c build/gen/interp.c -o build/cputest && ./build/cputest tests.txt
```

## Improving coverage

In an `OGRE_RECOMP=ON` build, code paths that haven't been recompiled yet still run correctly
through the interpreter. To make them native, record them and rebuild:

```sh
./build-recomp/ogre --cov coverage/mine.txt      # play normally; new block entries are appended
cmake -S . -B build-recomp -DOGRE_RECOMP=ON && cmake --build build-recomp
```

### Soak test (local only)

`tools/soak.py` runs fuzz-script inputs for long runs (cold boot and from the save states) in both
the interpreter build and the `OGRE_RECOMP=ON` build, compares the per-frame `--hash`, and writes
`report.txt` (divergences with the first frame and PC, crashes, timeouts, hangs, unmapped-register
diagnostics, and block entries not yet in `coverage/*.txt`). It needs your ROM and an installed pack,
so it is not run in CI.

```sh
cmake -S . -B build && cmake --build build -j
cmake -S . -B build-recomp -DOGRE_RECOMP=ON && cmake --build build-recomp -j
./build/ogre-install ogre.sfc --dest /tmp/inst
python3 tools/soak.py --data /tmp/inst --states . --seeds 5 --frames 50000 -j 12 --out soak-report
```

`--starts` picks `cold,ogre,stage0,world` (the last three need `ogre.state`, `stage0-start.state`,
`worldmap.state` in `--states`). Newly seen blocks land in `soak-report/new-coverage.txt`;
`--merge-coverage` appends them to `coverage/soak.txt` for the next recompile. The exit status is 0 only
when nothing diverged, crashed, timed out or froze. A hang is `--stall` (default 3000) consecutive frames
with identical hash and PC.

Headless test tools:

- `--headless N`: run N frames with no window.
- `--script FILE`: scripted joypad input; lines look like `from to BUTTON,BUTTON`.
- `--shot F:file.png`: save a screenshot at frame F.
- `--hash`: print a per-frame state hash.
- `--diag`: at the end of a headless run, report accesses to unmapped system registers and a stopped (STP) CPU.
- `--interp`: interpreter only.
- `--save-state F:file` / `--load-state file`: write or restore a save state.
- `--wav file`: record audio.
- `--no-sram`: don't read or write the `.srm` file.
- `--data DIR` / `--user DIR`: install directory and user directory (see above).
- `--click F:x,y[,r|,m|,h|,u|,d]`: simulate the mouse at frame F (`,r` = right click, `,m` =
  middle click, `,h` = just move the pointer there, `,u` / `,d` = wheel up/down one step at that point).
- `--auto-dismiss`: press A whenever a text box is on screen.
- `--force-class SLOT=CLASS`: (testing) unit slot SLOT is created with class id CLASS, e.g. a class a mod adds.
- `--poke16 F:ADDR=VALUE`: write a 16-bit WRAM value at frame F (for reverse engineering).
- `--hold16 F[-G]:ADDR=VALUE`: like `--poke16`, but the value is written again every frame from frame F to G (default: the end).
- `--oam-dump F`: print the sprites and per-line background state at frame F.
- `--dump-ppu F:file`: write the PPU state at frame F (VRAM, CGRAM, OAM, then registers, in save-state order).
- `--trace-call BB:AAAA`: print the registers each time the game enters that routine (up to 8; e.g. `00:9893`, the LZ decoder).
- `--call F:BB:AAAA[:A[:X[:Y]]]`: at the start of frame F run the routine BB:AAAA once as a `JSR` (m1 x0, DB = BB; hex registers), print `call-ret` with A, X, Y, carry, zero, the 16 bytes at the direct page and (`mem:`) 32 bytes at the address A:X at its `RTS`, then go on (tests of game routines; combine with `--poke16 F:ADDR=VALUE`).
- `--trace-lz`: print one line per run of the LZ decoder (`00:9893`) to stderr: `lz frame N src OFFSET NAME` (`N` counts from the start of the run, like `--shot`), `OFFSET` the image
  offset of the block header and `NAME` the `tilemap_NNN` block it is, or `-`. Not active unless given.
- `--trace-damage`: print a `dmgbase` line (the attacker base, `03:C24E`) and a `dmghit` line per target (`03:C27B`) to stderr with every input of the damage line: alignment `$F8B5`, daylight `$F926`, powers, the random draws, the resistance and the result (docs/BATTLE.md 4.1). It also logs Tarot cards and status changes (`card`, `cardcode`, `status` lines; docs/BATTLE.md 11). `tools/battle_damage.py ROM TRACE` predicts them. Not active unless given.
- `--trace-turns`: print one line per run of the battle turn picker `03:889B` to stderr: `turn frame N prev=SS idx=II left=LL list=... keys=... rnd=RRRR` (previous attacker slot `$F939`, list index `$F92F`, attacks left `$F941`, the round list `$F977`, the sort keys `$F9E4`, random pool index `$11C6`; docs/BATTLE.md 9). Not active unless given. It also prints `target` / `chosen` lines for the target pick (docs/BATTLE.md 10).
- `--trace-sfx`: print one line per sound effect request to stderr: `sfx frame N A=XX B=YY from BB:AAAA up UUUU` (slot A / B request bytes `$D5` / `$D6` at the sender `0C:8157`, the code that called it and the return address above it; docs/AUDIO.md 5.5). Not active unless given.
- `--trace-cgram`: log every CGRAM write and CGRAM DMA to stderr, one line each: frame, the PC of the code that
  ran (use `--interp` so the PC is the original code), the DMA source, and the colour index range. Off by default.
- `--dump-apu F:file`: write the APU state at frame F (64 KB audio RAM, SPC700 state, then the DSP registers).
- `tools/fuzzscript.py` generates randomized input scripts; `tools/soak.py` runs them at scale (see above).
- `tools/late_states.py` builds Music Mode, ending and credits states from a cold boot (docs/UI.md).
- `tools/probe.py` explores from a save state and writes a screenshot montage.

## License

The code in this repository is GPL-3.0 ([LICENSE](LICENSE)). The license covers this program's
code only and grants no rights to the game, its data or its ROM.
