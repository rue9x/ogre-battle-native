# Project rules

1. Keep responses concise unless asked otherwise. Use caveman mode (`/caveman`).
2. Opus is the decision maker, planner, and lead developer. Delegate coding tasks to Sonnet subagents (`model: sonnet`) where possible to reduce usage. Opus reviews their output.
3. Never commit ROM or save files (`*.sfc`, `*.smc`, `*.srm`, `*.state`). Never commit API keys, secrets, or personal information.
4. Follow the goal the user set. Ask questions only when necessary.

# Repository

GitHub: http://github.com/rue9x/ogre/ (set up; default branch `main`).

# Architecture

Native build of *Ogre Battle USA* (SNES, 65816): two programs. `ogre-install` (`src/installer/`) validates the user's ROM and writes a resource pack to `<install>/data/base/`; `ogre` (`src/platform/`) builds the program image from that pack and runs the original 65816 code through a generated interpreter (`tools/gen_interp.py`). Optional `-DOGRE_RECOMP=ON` also links recompiled blocks (`tools/recomp.py`, needs local ROM; never distribute). The game never reads the ROM. No ROM data or generated code is in the repo.

Full design: `docs/ARCHITECTURE.md`, `docs/DECISIONS.md`, `docs/ROADMAP.md`. Build, controls, test flags: `README.md`.

**Layout (`src/`):** `core/` (CPU helpers, dispatcher, memory map, DMA, hooks), `video/ppu.c`, `audio/apu.c`, `res/` (pack, ROM check, INI, CRC; no SDL), `ui/` + `game/` (native mouse UI hooks; WRAM names in `game/wram.h`), `platform/` (SDL frontend, headless harness, paths, save states), `installer/`, `tests/` (CTest). Include path is `src` + `src/core`.

**Invariants:**
- Recompiled and `--interp` runs must give bit-identical per-frame state hashes (`--hash`).
- Mouse support calls game routines; it never emulates pad presses.
- New source files must be added to the matching target in `CMakeLists.txt` (`ogre_res`, `ogre_engine`, `ogre`, `ogre-install`).
