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
| Item table (names, value, bonuses) as TSV | done |
| Shops, promotion requirements, neutral encounters | done |
| City data | done |
| Promotion targets, recruit data | todo |
| Mod loader (`mods/*/mod.ini`, load order, table overlays) | done |
| Example mods and MODDING.md | done |
| Tests: pack round-trip, table encode/decode, mod overlay | done |

## Milestone 3: native mouse interface coverage

Done screens are listed in the README "Mouse" table.

| Screen | Status |
|---|---|
| Title, save slots, name entry, text windows, prompts | done |
| World map, widget menus, battle command bar, stage menus, options | done |
| Shops (list built at `05:9C40` from the `shops` table into the text-engine choice table at `$12B3`, run as a script command from `05:9BC0`; check whether the `00:E8C7` choice hook already covers it, then hook buy/sell) | todo |
| Formation / unit organize screens (formation, status, remove, change class incl. class list, change leader, items) | done |
| Status pages (VIEW STATUS: unit panel pick, character pick) | done |
| Inventory / item use (X menu ITEMS bar and the item list work through the widget and text-choice hooks; using an actual item not tested: the test save has no items) | partial |

## Milestone 4: content decoding for mods

| Item | Status |
|---|---|
| Text encoding and dialogue / stage scripts | todo |
| Graphics decompression (stage maps, sprites, portraits) to PNG | todo |
| Graphics recompression for mod replacements | todo |
| Music / samples | todo |
| Table relocation so mods can add classes and items | todo |
| Event scripts and campaigns | todo |

## Milestone 5: platforms and release

| Item | Status |
|---|---|
| Linux build | done |
| Windows build (MinGW cross or MSYS2) verified | todo |
| Packaging and install instructions for both | todo |

## Data references

Table offsets come from the SFC Development Wiki Ogre Battle page
(<https://wiki.superfamicom.org/ogre-battle>), verified against the ROM before use.
