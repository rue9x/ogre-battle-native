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
| Map object codes of each original stage (`map_objects`, 203 bytes at 05:F8A2) as a `[table]` mod, so a mod can place a conditional-flag object | done; lists cannot grow, positions come from the stage map (`docs/TABLES.md`, OGRE-126) |
| Map movement speed per movement type and terrain (`terrain_speed`, 10 x 20 u16 at 07:D661) as a `[table]` mod | done; terrain values and movement types named, mods may use the names (`docs/TABLES.md`, OGRE-98) |
| Song selection tables (`music_menu`, `scene_music`, `stage_music_type`, `music_type_entry`) as `[table]` mods | done; `docs/AUDIO.md` 3a-3c (OGRE-76) |
| Item table (names, value, bonuses) as TSV | done |
| Shops, promotion requirements, neutral encounters | done |
| City data | done |
| Promotion targets, recruit data | done (recruit lists verified in game: classes the Recruit screen offers per recruiter class, OGRE-96; the 8 bytes of the `characters` recruit records decoded: levels, classes, formation, stance, OGRE-100) |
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
| Text encoding and dialogue / stage scripts | system messages (`messages.tsv`) and stage dialogue (`dialogue/NNN.tsv`, `[dialogue]` mod section, LZ recompression, relocation to a 2 MB image) done (CTest `test_text`, `test_dialogue`, `example_mods`); story scripts and event tables are the Events row below |
| Graphics decompression (stage maps, sprites, portraits) to PNG | 172 tile sheets exported at install (`data/base/graphics/`, indexed PNG + `graphics.ini`) done; real palettes for tarot, terrain, battle UI, battle unit (per class) and portrait sheets; stage maps (`maps/stage_NN.tsv` + preview, `[stage_map]` mod section) done; which screen reads each of the 82 tilemap blocks traced (`docs/GRAPHICS.md` 3.12): all read or settled: the last 8 are player-side effect blocks (6) or have no caller in the ROM (`tilemap_072`, `081`; static scan `tools/tilemap_callers.py`, OGRE-131; `tilemap_023` found in the idle title attract demo, OGRE-130); terrain types per pool tile (`maps/terrain.tsv`, `[terrain]` mod section, relocatable) done; tilemaps (82 blocks: battle floors, battle screen layout, other layouts) exported as `tilemaps/*.tsv` and replaceable with `[tilemap]`; backdrop sheets (`backdrop_00..02`, pictures 0..11) replaceable and seen in game (OGRE-73); the battle desk and book art is the already exported sheet `menu_panel_tiles` (replaceable, seen in game, OGRE-77), and which screen reads each tilemap block is traced (`--trace-lz`, GRAPHICS.md 3.12, OGRE-97, OGRE-99, OGRE-131); the OBJ palette slot of each battle unit (rows 8-14, GRAPHICS.md 3.13) and its colour source are decoded (OGRE-103) |
| Graphics recompression for mod replacements | `[graphics]` mod section (PNG to tiles, LZ recompression, in place or relocated) done; palette tables as `[table]` mods (`pal_terrain`, `pal_battle_ui`, `pal_tarot`, `pal_unit_ramps`) done; `class_palette` / `pal_unit_sets` (unit colours per class) done; portrait palettes (`[bust_palettes]`, relocatable) and new portrait busts (`[bust]`, ids 80..127) done; Mode 7 palette (`pal_mode7`) and effect palettes (`pal_effect`) done and seen in game (OGRE-73) |
| Music / samples | upload protocol and layout documented (`docs/AUDIO.md`); instrument samples exported as WAV, `[sample]` mod section (BRR encoding, in place; a longer sample goes to free sound RAM, docs/AUDIO.md 2b) done; 20 songs exported as text (N-SPC listing), `[song]` mod section (assemble, recompress, relocate) done, one added song with its own upload id 37 (`[song]` 33, OGRE-113) done; `instruments` table (verified against the DSP) done; sound effects exported as text (`[sfx]` mod section, `sfx_instruments` and `sfx_request` tables, docs/AUDIO.md section 5) done; scene mapping: title, attract demo, scripted battle, Rest in Peace, ending and all 24 MUSIC MODE lines verified in game (`music_scenes` test); liberation (stage clear), Morning Star, Brief Respite verified in game, Festival Drums unreachable (no caller in the ROM): the BGM scene mapping is complete (docs/AUDIO.md 3c) |
| Table relocation so mods can add classes and items | done by overlay, not by moving the tables: the engine keeps the new rows and answers reads of the original tables (docs/TABLES.md "Item overlay", "Class overlay" phases 1..4). Items 201..254 (`test_itemext`, `test_itemov`, in game `item_like`, `docs/MODDING.md` "New items"); template classes 126..254 with own name, stats, growth, resistances, movement, cost, attacks, sprites, Change Class entry and roster placement (`test_classext`, `test_classov`, in game `class_rosters`, `class_battle`, `class_art`, "New classes"). A new class has its own leader flag and compatibility (OGRE-81, `class_flags`); its own class-change targets and leader icon (OGRE-83, `class_change`), and a new item cannot have an effect of its own (see Open gaps) |
| New stages (ids 30 and 31) as a mod: map, roster, name, title, world-map place and unlock rule (`[new_stage]`, `docs/CAMPAIGN.md` section 7) | done; three stages (OGRE-86, OGRE-109), tile set and terrain from any stage with `tiles_from` (OGRE-90); rules (day limit, clock offset, rating terms, headquarters order), towns, shops, scripts, music and encounters can be its own (OGRE-68, OGRE-71, OGRE-89, OGRE-91, OGRE-92) |
| Event scripts and campaigns | event script interpreter and tables decoded (`docs/EVENTS.md`), all 1713 scripts exported as a listing, `[events]` mod section done; every opcode 00-5A is named and verified (`docs/EVENTS.md` "Opcode meanings", CTest `test_events`, in game `event_scripts`, `event_screens_mouse`); campaign structure (stage numbers, world map, unlocks, endings, credits, new stage) is `docs/CAMPAIGN.md` (CTest `test_endrules`, `test_credits`, `test_stageext`, in game `ending_selection`, `new_stage`); regions A and B of the original scripts are full, so scripts a mod adds to a base stage or grows past their slot live in an overflow area at `07:4400` served by the engine (`docs/EVENTS.md`, example `more-events`, in game `event_scripts`) |

### Open gaps (Milestone 4)

- A mod can add six new stages, ids 30..35 (OGRE-86, OGRE-109, OGRE-110, OGRE-124, OGRE-127; the places of 31..35 are world-map objects 34..38, `place34`). A seventh needs another world-map object and a clear-flag byte (OGRE-128). The save-bit limit is gone (OGRE-129): the flags are written to the sidecar `ogre.srm.mods`, not to the slot, so a seventh stage only needs a home for its flag while the game runs (the nine bytes `7E:8F1F..8F27` are all in use; `8F28` on is the palette mirror), not a saved bit (docs/CAMPAIGN.md 7.2, "Flag homes").
- A dialogue block a mod grows can be up to 32764 bytes unpacked (OGRE-84, `long_block`); the dialogue a mod gives the new stage (`[new_stage]`) can grow the same way (OGRE-88, in game `new_stage`).
- Attack names in the battle name box can total more than the original 387 byte block (OGRE-93, `attack_names`, `test_attackname`); one name is at most 10 letters, the width of the box.
- A mod can give an attack code that no original attack uses its own name and the effect animation and handler of an existing code (OGRE-95, `[attacks]`, `test_attackext`, in game `new_attacks`); its own effect palette (`palette` column, OGRE-108); not a new animation or handler.
- A mod can give a new item its own amount for the original effect kinds (heal HP, raise a stat: `effect` + `amount`, in game `item_effect`); plus the amount-less kinds hp_up, cure, revive; the lower_str..lower_luk kinds that lower a stat (no original item has them); `amount = A..B` for the stat kinds gives a random value like the original stat items, from the game's routine `00:8510` (OGRE-111); other effect kinds that no original item has are not possible (docs/MODDING.md "New items").

## Milestone 5: platforms and release

| Item | Status |
|---|---|
| Linux build | done |
| Windows build (MinGW cross or MSYS2) verified | done (llvm-mingw cross build, run under wine: `tools/wine_smoke.sh`) |
| Linux packaging (`package` target tarball, `tools/check_package.py`, `docs/GETTING_STARTED.md`) | done |
| Windows packaging and install instructions | done (`tools/build_win_package.sh` builds and checks the zip; wine-verified; docs/GETTING_STARTED.md) |

## Data references

Table offsets come from the SFC Development Wiki Ogre Battle page
(<https://wiki.superfamicom.org/ogre-battle>), verified against the ROM before use.
