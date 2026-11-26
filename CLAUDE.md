# Project rules

1. Keep responses concise unless asked otherwise. Use caveman mode (`/caveman`).
2. Opus is the decision maker, planner, and lead developer. Delegate coding tasks to Sonnet subagents (`model: sonnet`) where possible to reduce usage. Opus reviews their output.
3. Never commit ROM or save files (`*.sfc`, `*.smc`, `*.srm`, `*.state`). Never commit API keys, secrets, or personal information.
4. Follow the goal the user set (`GOAL.md`). Ask questions only when necessary.
5. Never add `Co-Authored-By` or other attribution lines to commits or PRs.

# Repository

GitHub: http://github.com/rue9x/ogre/ (set up; default branch `main`).

# Jira workflow

Project key `OGRE`, reached through the Atlassian MCP.

- A Haiku subagent (`model: haiku`) writes Jira items.
- Title: `OGRE: Area: Subarea: Description of work`. Every item includes acceptance criteria.
- Assign every item to the project owner (the Atlassian account the MCP is signed in as; get its accountId from `atlassianUserInfo`). Set it as `{"assignee": {"accountId": "<id>"}}`; a bare id string is silently ignored.
- Statuses: Backlog -> Selected for Development -> In Progress -> Code Review -> Complete.
- New items go to Backlog.
- Move an item to Selected for Development when it is picked for upcoming work.
- Move it to In Progress when work starts.
- Move it to Code Review when it is ready for review.
- If review finds problems, send it back to In Progress for fixes.
- If work cannot continue, move it from In Progress to Blocked. Every move to Blocked must come with a comment explaining why. Move it back to In Progress when unblocked.
- Move it to Complete only after review passes and the change is merged to `main`.
- Transition names differ from status names: `Backlog to Workload` (to Selected for Development), `Starting Work` (to In Progress), `Work Finished Need Review` (to Code Review), `Revise Work` (Code Review back to In Progress), `Reviewed-To-Complete` (to Complete). `In Progress to Blocked` (to Blocked); look up the way back with `listJiraIssueTransitions`.
- The global `Complete` transition (available from any status) is only for discarding items that will not be done.

# Architecture

Native build of *Ogre Battle USA* (SNES, 65816): two programs. `ogre-install` (`src/installer/`) validates the user's ROM and writes a resource pack to `<install>/data/base/`; `ogre` (`src/platform/`) builds the program image from that pack and runs the original 65816 code through a generated interpreter (`tools/gen_interp.py`). Optional `-DOGRE_RECOMP=ON` also links recompiled blocks (`tools/recomp.py`, needs local ROM; never distribute). The game never reads the ROM. No ROM data or generated code is in the repo.

Full design: `docs/ARCHITECTURE.md`, `docs/DECISIONS.md`, `docs/ROADMAP.md`. Build, controls, test flags: `README.md`.

**Layout (`src/`):** `core/` (CPU helpers, dispatcher, memory map, DMA, hooks), `video/ppu.c`, `audio/apu.c`, `res/` (pack, ROM check, INI, CRC; no SDL), `ui/` + `game/` (native mouse UI hooks; WRAM names in `game/wram.h`), `platform/` (SDL frontend, headless harness, paths, save states), `installer/`, `tests/` (CTest). Include path is `src` + `src/core`.

**Invariants:**
- Recompiled and `--interp` runs must give bit-identical per-frame state hashes (`--hash`).
- Mouse support calls game routines; it never emulates pad presses.
- New source files must be added to the matching target in `CMakeLists.txt` (`ogre_res`, `ogre_engine`, `ogre`, `ogre-install`).
