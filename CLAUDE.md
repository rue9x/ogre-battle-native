# Project rules

1. Keep responses concise unless asked otherwise. Use caveman mode (`/caveman`).
2. Opus is the decision maker, planner, and lead developer. Delegate coding tasks to Sonnet subagents (`model: sonnet`) where possible to reduce usage. Opus reviews their output.
3. Never commit ROM or save files (`*.sfc`, `*.smc`, `*.srm`, `*.state`). Never commit API keys, secrets, or personal information.
4. Follow the goal the user set. Ask questions only when necessary.

# Repository

GitHub: http://github.com/rue9x/ogre/ (set up; default branch `main`).

# Architecture

Native static recompilation of *Ogre Battle USA* (SNES, LoROM, 65816). The user's ROM (`ogre.sfc`) is recompiled to C at CMake configure time; a C runtime + SDL2 frontend replaces the console. No ROM data or generated code is in the repo. See `README.md` for build, controls, and test flags.

**Code generation (`tools/`, Python):**
- `ops65816.py`: single source of truth for 65816 instruction semantics, emitted as C.
- `recomp.py`: static recompiler. Finds code from interrupt vectors, `coverage/*.txt` traces, jump tables, and return sites; tracks M/X flags. Emits one C function per basic block keyed by (address, M, X) into `build/gen/rc_XX.c`.
- `gen_interp.py`: emits the fallback interpreter `build/gen/interp.c`.
- Dev tools: `disasm.py`, `probe.py`, `wramdiff.py`, `fuzzscript.py`, `montage.py`, `sst_convert.py` / `sst_recomp.py` / `cputest.c` (SingleStepTests CPU verification).

**Runtime (`src/`, C11):**
- `runtime.c`: block dispatcher. Calls recompiled blocks, falls back to the interpreter for unseen code and WRAM trampolines (`$0061`, `$1199`, `$11A0`), services scanline events, NMI/IRQ, `WAI`.
- `cpu.h`: helper semantics shared by interpreter and recompiled code. `recomp.h`: block table interface.
- `snes.c`/`snes.h`: LoROM memory map, 8 KB SRAM, I/O registers, mul/div, joypads, H/V IRQ timing, shared state.
- `ppu.c` (scanline renderer, modes 0-7), `dma.c` (DMA/HDMA), `apu.c` (SPC700 + S-DSP).
- `main.c`: SDL2 frontend (video, audio, input, save states, fullscreen) and headless test harness (`--headless`, `--script`, `--hash`, `--interp`, `--click`, ...). `osd.c`: on-screen messages.

**Native mouse UI:**
- `hooks.c`/`hooks.h`: replace the block at one (address, M, X) key with hand-written C; return 1 if handled, 0 to run original code.
- `ui/ui.c`/`ui.h`: clickable rectangle targets.
- `game/*.c`: one module per screen (title, save slots, name entry, text engine, prompts, world map, widget menus, battle menu, icon rows, options). Each hooks the screen's input loop, builds targets from the game's own data, and jumps into the game's own handlers. Named WRAM addresses live in `game/wram.h`.

**Invariants:**
- Recompiled and `--interp` runs must give bit-identical per-frame state hashes (`--hash`).
- Mouse support calls game routines; it never emulates pad presses.
- New source files must be added to `add_executable` in `CMakeLists.txt`.
