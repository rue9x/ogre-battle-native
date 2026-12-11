# Goal

Create a complete, faithful reimplementation of the original SNES game for Windows and Linux.

The goal is to reproduce the original game's gameplay, mechanics, units, classes, items, maps, battles, campaign, story, graphics, and audio as accurately as possible while modernizing the interface and supporting mods.

## Requirements

### 1. Original Game Fidelity

- Reproduce the original game as faithfully as possible, including gameplay formulas, mechanics, balance, AI, progression, events, and campaign content.
- The original game is the authority for gameplay behavior.
- Do not simplify or replace original mechanics with approximations.

### 2. Native Mouse Interface

- The entire game must be playable from start to finish using only a mouse: every screen, menu, prompt, battle and the campaign, with no keyboard or controller input needed.
- Implement a genuine mouse-driven UI, NOT mouse-to-D-pad emulation.
- All menus must have actual clickable text options and buttons.
- Maps, units, inventory, formations, and gameplay screens must support mouse interaction.
- Provide intuitive PC controls while retaining keyboard/controller support.

### 3. Mod Support

Build mod support into the architecture from the beginning. Users must be able to create custom:

- Units, characters, classes, and abilities.
- Items, equipment, and spells.
- Maps, missions, and campaigns.
- Stories, dialogue, and events.
- Graphics, music, and sound effects.
- Gameplay rules and balance changes.

Make content data-driven wherever practical. Provide documented formats and examples. Creating content mods should not require recompiling the engine.

### 4. ROM-Based Installation

Users must provide their own legally obtained copy of the original game as `ogre.sfc`.

- The installer must validate the ROM before proceeding.
- Extract and convert required resources locally during installation.
- The installed game must not require the ROM afterward.
- Never download or distribute the ROM or extracted copyrighted assets.
- Never commit original game assets to GitHub.

### 5. Separate Executables

Create two independent executables:

- **Installer:** Validates `ogre.sfc`, extracts/converts resources, and prepares the installation.
- **Game:** Runs the completed game using installed resources.

Both must be independently buildable and distributable.

### 6. Cross-Platform

Support Windows 10/11 and modern Linux distributions. Provide build and installation instructions for both.

### 7. Code Quality

- Write clean, readable, maintainable code.
- Separate gameplay, rendering, UI, audio, resource management, and mod systems.
- Avoid monolithic files and unnecessary complexity.
- Document important systems and complicated mechanics.
- Include automated tests for important gameplay functionality.

### 8. Development Approach

First inspect the project and research the original game's technical requirements. Establish an appropriate architecture before implementation.

Develop incrementally, keeping the project buildable and playable throughout. Do not substitute placeholder interfaces for working functionality. Track incomplete features and document important decisions.

## Definition of Done

- Complete playable game, start to finish.
- Faithful original gameplay and content.
- Fully functional native mouse interface.
- Keyboard/controller support.
- Working save/load system.
- User-created mods and campaigns.
- Independent installer and game executables.
- Successful Windows and Linux builds.
- No copyrighted original game data in the GitHub repository.

## Feature complete (owner decision, 2026-12-07)

The only feature work left is mouse control of the whole game: every screen, menu, prompt, battle and the
campaign playable start to finish with only a mouse (section 2). Every other item above counts as met.
After that, only bug fixes. Do not plan new mod, decoding or other feature items.

Campaign coverage (owner decision, 2026-12-10): mouse-only routes through stages 0-8 cover every common
screen. Do not plan more full per-stage routes. What remains is the Recruit command, one audit of stages
9-29 for screens that stages 0-8 never showed (checked from save states, not full routes), and the
remaining "Not covered" lines in docs/UI.md. When those are done, the game is feature complete.

## Priorities

Mouse-only play of the whole game first, then bug fixes. Within those: original game accuracy, native PC usability, and readable code.
