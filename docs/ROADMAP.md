# Roadmap and status

Status key: **done**, **partial**, **todo**.

## Milestone 1: installer / game split

| Item | Status |
|---|---|
| Separate `ogre-install` and `ogre` executables | done |
| ROM validation (size, header, CRC32) | done |
| Resource pack format and manifest | done |
| Game builds program image from pack, never reads ROM | done |
| Saves, save states and screenshots under `user/` | done |
| Interpreter-only distributable build; recompilation optional | done |
| Source tree split into core / video / audio / res / ui / game / platform (`mod/` is added in Milestone 2) | done |

## Milestone 2: data-driven tables and mods

| Item | Status |
|---|---|
| Class table (stats, growth, resistances, movement, cost, attacks) as TSV | done |
| World-map location positions (`locations`) and stage unlock links (`stage_links`) as `[table]` mods | done; `docs/CAMPAIGN.md`; endings: selection rules (`[endings]`) and credits text (`[credits]`) as mod data (OGRE-60). Location labels (sprite text, `location_labels`) done |
| Map movement speed per movement type and terrain (`terrain_speed`, 10 x 20 u16 at 07:D661) as a `[table]` mod | done; terrain value names not mapped yet |
| Song selection tables (`music_menu`, `scene_music`, `stage_music_type`, `music_type_entry`) as `[table]` mods | done; `docs/AUDIO.md` 3a-3c (OGRE-76) |
| Item table (names, value, bonuses) as TSV | done |
| Shops, promotion requirements, neutral encounters | done |
| City data | done |
| Promotion targets, recruit data | done (recruit meaning not verified) |
| Mod loader (`mods/*/mod.ini`, load order, table overlays) | done |
| Example mods and MODDING.md | done |
| Tests: pack round-trip, table encode/decode, mod overlay | done |

## Milestone 3: native mouse interface coverage

Done screens are listed in the README "Mouse" table; the screen-by-screen audit with gaps is in [UI.md](UI.md).

| Screen | Status |
|---|---|
| Title, save slots, name entry, text windows, prompts | done |
| World map, widget menus, battle command bar, stage menus, options | done |
| Shops (opened from the unit command bar on a town with a shop; item list via the `00:E8C7` choice hook, middle click = item info; amount prompt `00:DD22` with wheel) | done |
| Formation / unit organize screens (formation, status, remove, change class incl. class list, change leader, items) | done |
| Status pages (VIEW STATUS: unit panel pick, character pick) | done |
| World-map scroll stage select, tarot card pick, new-game speech, name-confirm Yes/No (OGRE-58) | done |
| Inventory / item use (map menu by right click, ITEMS bar, item list, unit and character pick; tested with HEAL: same result as the keyboard path) | done |

## Milestone 4: content decoding for mods

| Item | Status |
|---|---|
| Text encoding and dialogue / stage scripts | system messages (`messages.tsv`) and stage dialogue (`dialogue/NNN.tsv`, `[dialogue]` mod section, LZ recompression, relocation to a 2 MB image) done; story scripts / event tables todo |
| Graphics decompression (stage maps, sprites, portraits) to PNG | 172 tile sheets exported at install (`data/base/graphics/`, indexed PNG + `graphics.ini`) done; real palettes for tarot, terrain, battle UI, battle unit (per class) and portrait sheets; stage maps (`maps/stage_NN.tsv` + preview, `[stage_map]` mod section) done; terrain types per pool tile (`maps/terrain.tsv`, `[terrain]` mod section, relocatable) done; tilemaps (82 blocks: battle floors, battle screen layout, other layouts) exported as `tilemaps/*.tsv` and replaceable with `[tilemap]`; backdrop sheets (`backdrop_00..02`, pictures 0..11) replaceable and seen in game (OGRE-73); the battle desk and book art is the already exported sheet `menu_panel_tiles` (replaceable, seen in game, OGRE-77), and which screens read most tilemaps is unverified |
| Graphics recompression for mod replacements | `[graphics]` mod section (PNG to tiles, LZ recompression, in place or relocated) done; palette tables as `[table]` mods (`pal_terrain`, `pal_battle_ui`, `pal_tarot`, `pal_unit_ramps`) done; `class_palette` / `pal_unit_sets` (unit colours per class) done; portrait palettes (`[bust_palettes]`, relocatable) and new portrait busts (`[bust]`, ids 80..127) done; Mode 7 palette (`pal_mode7`) and effect palettes (`pal_effect`) done and seen in game (OGRE-73) |
| Music / samples | upload protocol and layout documented (`docs/AUDIO.md`); instrument samples exported as WAV, `[sample]` mod section (BRR encoding, in place) done; 20 songs exported as text (N-SPC listing), `[song]` mod section (assemble, recompress, relocate) done; `instruments` table (verified against the DSP) done; sound effects exported as text (`[sfx]` mod section, `sfx_instruments` and `sfx_request` tables, docs/AUDIO.md section 5) done; scene mapping: title, attract demo, scripted battle, Rest in Peace, ending and all 24 MUSIC MODE lines verified in game (`music_scenes` test); liberation (stage clear), Morning Star, Brief Respite verified in game, Festival Drums unreachable (no caller in the ROM): the BGM scene mapping is complete (docs/AUDIO.md 3c) |
| Table relocation so mods can add classes and items | todo (survey and plan for classes: docs/TABLES.md, OGRE-49) |
| New stage (id 30) as a mod: map, roster, name, title, world-map place and unlock rule (`[new_stage]`, `docs/CAMPAIGN.md` section 7) | done; one stage, reads the base stage's towns, scripts and music (OGRE-68) |
| Event scripts and campaigns | event script interpreter and tables decoded (`docs/EVENTS.md`), all 1713 scripts exported as a listing, `[events]` mod section done; most opcode meanings, campaign structure todo |

## Milestone 5: platforms and release

| Item | Status |
|---|---|
| Linux build | done |
| Windows build (MinGW cross or MSYS2) verified | done (llvm-mingw cross build, run under wine: `tools/wine_smoke.sh`) |
| Linux packaging (`package` target tarball, `tools/check_package.py`, `docs/GETTING_STARTED.md`) | done |
| Windows packaging and install instructions | on hold (Windows build deferred by owner) |

## Data references

Table offsets come from the SFC Development Wiki Ogre Battle page
(<https://wiki.superfamicom.org/ogre-battle>), verified against the ROM before use.
