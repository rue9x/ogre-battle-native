# Getting started (Linux and Windows)

The game does not contain any Ogre Battle data. You bring your own ROM, and `ogre-install`
converts it into game data on your disk. The game then runs from that data and never reads the ROM.

## 1. What you need

- Your own *Ogre Battle: The March of the Black Queen* (USA) ROM, `ogre.sfc`: the 12 Mbit dump
  with CRC32 `ACFDB7B8`. A 512-byte copier header is accepted.
- Linux x86-64 with SDL2 installed (for example `sudo pacman -S sdl2` or `sudo apt install libsdl2-2.0-0`).
- The release package `ogre-<version>-linux-<arch>.tar.gz` (Linux) or `ogre-<version>-windows-x86_64.zip` (Windows, see "Windows" below), or build it yourself (below).

## 2. Install

**Without a terminal.** Open the package folder and start `ogre-install` (double-click it in your file
manager; `./install-desktop-entries.sh` adds "Ogre Battle" and "Ogre Battle installer" to your
application menu). A window opens. Drag `ogre.sfc` onto it. The window tells you if the file is not
the right ROM (wrong file, wrong version or region), says when it skipped a copier header, shows
progress, and ends with a **Play** button that starts the game. A wrong file changes nothing. SDL2 has
no file-chooser dialog, so dropping the file is the only way to pick it. The window needs a display;
without one `ogre-install` runs as the command line. If the game shows "Game data not installed",
start `ogre-install` the same way.

**Command line.**

```sh
tar xzf ogre-1.0.2-linux-x86_64.tar.gz
cd ogre-1.0.2-linux-x86_64          # keep ogre, ogre-install and data/ together
./ogre-install /path/to/ogre.sfc
```

The installer checks the ROM, writes `data/base/` (the converted game data), creates `user/` and
`mods/`, and verifies the result against the ROM. Run it again after a new release if the game
reports an unsupported pack format. `--dest DIR` installs somewhere else; then start the game with
`--data DIR`. `--no-gui` forces the console even where a window is possible.

The package folder holds `ogre`, `ogre-install`, `install-desktop-entries.sh` and `packaging/` (the menu entries), `README.md`, `LICENSE` (GPL-3.0 for this
program's code only; it grants no rights to the game), `docs/` and `examples/mods/`.

## 3. Run

```sh
./ogre
```

Options: `--data DIR` (install directory, default: the executable's directory), `--user DIR`
(saves and screenshots, default `<install>/user`), `--no-mods` (start without mods), `--check-mods` (list mod changes and conflicts, no window).
Quick check without a window: `./ogre --headless 300`.

## 4. Saves

| What | Where |
|---|---|
| In-game saves | `user/ogre.srm` (the same format as emulator `.srm` files; copy one in to import it) |
| State a mod keeps with a save (new-stage progress) | `user/ogre.srm.mods` (a small text file; copy it with `ogre.srm`, a save without it simply shows no such progress; it is only written once a mod uses it) |
| Save state (F5 / F7) | `user/ogre.state` |
| Screenshots (F12) | `user/` |

## 5. Mods

A mod is a directory in `mods/` with a `mod.ini`. To try one, copy it from `examples/mods/`:

```sh
cp -r examples/mods/hardy-fighters mods/
./ogre              # prints "mod: ... applied"
```

Set `enabled = false` in a mod's `mod.ini`, or delete its directory, to turn it off. `./ogre --no-mods`
skips all mods for one run. `./ogre --check-mods` applies the mods without starting the game and lists
what each mod changes, which mods overlap (the later one wins) and any error with file and line. Mods are applied on every start and never change `data/base/`.
Details: [MODDING.md](MODDING.md).

## 6. Controls

| SNES | Keyboard | Gamepad (by position) |
|---|---|---|
| D-pad | Arrow keys | D-pad / left stick |
| B / A | Z / X | bottom / right face button |
| Y / X | A / S | left / top face button |
| L / R | Q / W | LB / RB (or triggers) |
| Start / Select | Enter / Right Shift (or Backspace) | Start / Back |

Mouse: move to point (the world map cursor follows, hovering selects menu options), left click
activates, right click cancels (on the map: opens the map menu), middle click shows info, wheel
changes amounts. Side buttons: hold the back button (mouse4) for fast-forward, click the forward
button (mouse5) to pause or resume. The keyboard and pad keep working with the mouse.

Other keys: F5 / F7 save / load state, Tab fast-forward, P pause, F11 fullscreen, F12 screenshot, Esc quit.
Pad shortcuts: Guide+RB / Guide+LB save / load state, Guide+Start fullscreen, hold right-stick
click for fast-forward.

## Building the package yourself

Needs CMake 3.16+, Python 3, a C compiler and SDL2 development files. Use the default (interpreter)
build: `-DOGRE_RECOMP=ON` builds contain code made from your ROM and are refused by the packager.

```sh
cmake -S . -B build
cmake --build build -j
cmake --build build --target package      # build/ogre-<version>-linux-<arch>.tar.gz
python3 tools/check_package.py build/ogre-*.tar.gz   # no ROM data, saves or generated code
```

`cmake --install build --prefix DIR` installs the same layout into `DIR`.

## Cross-building for Windows from Linux

No root and no system packages: `tools/fetch_win_toolchain.sh` downloads llvm-mingw and the SDL2
mingw dev package (sha256 checked) into `~/.local/opt` and is safe to rerun.

```sh
tools/fetch_win_toolchain.sh
cmake -S . -B build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake \
  -DOGRE_MINGW_COMPILER=clang -DOGRE_MINGW_ROOT=$HOME/.local/opt/llvm-mingw \
  -DSDL2_DIR=$HOME/.local/opt/SDL2-mingw/x86_64-w64-mingw32/lib/cmake/SDL2
cmake --build build-win --target ogre ogre-install
```

`build-win` then holds `ogre.exe`, `ogre-install.exe` and `SDL2.dll`; the exes import only Windows
system DLLs and `SDL2.dll`. Without `OGRE_MINGW_*` the file uses system mingw-w64 gcc. Keep
`OGRE_RECOMP` off. With wine installed, `tools/wine_smoke.sh build-win path/to/ogre.sfc` installs
from the ROM and boots the installed game headless (it also runs as CTest `wine_smoke`, skipped
when wine, `build-win` or the ROM is missing).

### Windows zip

One command builds the zip (fetching the toolchain on first use) and checks it:

```sh
tools/build_win_package.sh      # build-win/ogre-<version>-windows-x86_64.zip
```

The zip has the same flat layout as the Linux tarball (`ogre.exe`, `ogre-install.exe`, `SDL2.dll`,
`README.md`, `LICENSE`, `docs/`, `examples/`) and is checked by `tools/check_package.py` (no ROM, saves,
installed data or recompiled code). `tools/wine_smoke.sh <zip> <rom>` unzips it, installs from the ROM
and boots the game under wine (CTest `win_package` and `wine_smoke_zip`).

## Windows: install and play

1. Unzip `ogre-<version>-windows-x86_64.zip` to a folder you can write to (for example on the
   Desktop; not `C:\Program Files`, because the game writes `data/` and `user/` beside the exes).
2. Put your own `ogre.sfc` anywhere (next to the exes is fine). Never share it or the installed `data/` folder.
3. Start `ogre-install.exe` (double-click). A window opens: drag `ogre.sfc` onto it. It checks the ROM
   and writes the game data to `data\base\` in the same folder. Or from a terminal:
   `ogre-install.exe --no-gui ogre.sfc`.
4. Start `ogre.exe`. The game never reads the ROM.
5. Saves, states and screenshots go to `user\` in the same folder; mods go in `mods\` (see `docs/MODDING.md`).
   To move or back up your progress, copy `user\`.

