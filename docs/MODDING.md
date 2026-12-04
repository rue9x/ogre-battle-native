# Modding

Mods change the game without recompiling it. A mod is a directory in `<install>/mods/` with a
`mod.ini` file and the data files it lists. The game applies every enabled mod, in load order,
on top of the installed game data each time it starts.

Mods must not contain copyrighted game data. Ship only the values you change, never copies of
the installed tables.

## Quick start

1. Install the game (`ogre-install`). The editable tables are in `<install>/data/base/tables/`.
2. Copy an example from `examples/mods/` into `<install>/mods/`.
3. Start the game. It prints `mod: <name> (<dir>): applied` for each mod.
   `--no-mods` starts without mods.

If a mod has an error, the game does not start. It names the mod, file and line, for example:

```
Mod error: mod 'Tough': mods/tough/classes.tsv:2: column 'hp': 99999 is out of range 0..65535
```

## mod.ini

```ini
[mod]
name = Hardy Fighters   ; shown in the log (default: the directory name)
enabled = true          ; false: the mod is skipped
priority = 0            ; load order, see below

[table]                 ; one section per table file
file = classes.tsv      ; path inside the mod directory
schema = classes        ; which table it changes (see "Tables")

[dialogue]              ; one section per stage dialogue block (see "Stage dialogue")
file = intro.tsv
block = 117             ; 117..152

[stage_map]             ; one section per stage map (see "Stage maps")
file = map.tsv
stage = 0               ; 0..29

[new_stage]             ; adds a stage (see "New stages")
file = stage.ini

[events]                ; the stage event scripts (see "Events"), a full listing or a partial one
file = events.txt

[song]                  ; one section per song (see "Songs")
file = title.txt
song = 0                ; 0..19

[sfx]                   ; all sound effects as text (see "Sound effects")
file = sfx.txt

[sample]                ; one section per instrument sample (see "Samples")
file = horn.wav
name = s02              ; a section name from data/base/audio/samples.ini

[terrain]               ; terrain types per map tile (see "Terrain")
file = terrain.tsv

[endings]               ; which ending plays (see "Ending rules")
file = endings.tsv

[credits]               ; the staff roll text (see "Credits")
file = credits.txt

[bust_palettes]         ; portrait colours (see "Graphics")
file = busts.tsv

[graphics]              ; one section per graphics block (see "Graphics")
file = logo.png
name = intro_mode7_tiles  ; a section name from data/base/graphics/graphics.ini

[sprite_sheet]          ; a new battle sprite sheet (see "New unit art")
file = zola.png
id = 50                 ; 50..65

[map_sprite]            ; a new map sprite (see "New unit art")
file = zola_map.png
slot = 52               ; 52..61

[bust]                  ; a new portrait bust (see "New portrait busts")
file = zola_bust.png
id = 80                 ; 80..127
```

`enabled` accepts `true`/`false`, `yes`/`no` or `1`/`0`. Comments start with `;` or `#`.

### Load order

Mods load by `priority` (lower first), then by directory name. When two mods change the same
cell, the one loaded later wins.

### Checking mods

`./ogre --check-mods` applies every enabled mod in load order without starting the game or opening
a window, and prints:

- the mods in load order (disabled ones are marked and skipped), each with what it changes, one
  line per kind: `table classes: 4 items: id 1 hp, ...`, `dialogue block 117: string 4, ...`,
  `song: song 0`, `events: script S88E4`, `sample`, `graphics`, `sprite_sheet: sheet 50`, `map_sprite: slot 52`, `tilemap: tilemap_019`, `stage_map` and whole-list sections
  such as `endings` and `credits`;
- conflicts: an item written by two or more mods, naming both mods with file and line (the first
  mod and the later one that wins). Items are a table cell (id and column), a dialogue string, a
  song, sample, graphics block, tilemap, new sprite sheet or map sprite slot or stage map, the new stage, an events script or table line. A whole-list section
  (`[endings]`, `[credits]`, `[sfx]`, `[terrain]`, a full events listing) overlaps every other change
  of the same kind. New rows of `items` and `classes` (above the base range) and the new stage are listed as `new id N`.
  A conflict is a warning, not an error: it can be intended (a mod that patches another);
- errors, each with mod, file and line, as the game prints them. A mod stops at its first
  error. The other mods are still checked.

The exit status is 1 when there is an error, otherwise 0 (also with conflicts). Use `--data DIR` for
another install. Fix a conflict by changing the `priority` of one mod or by removing the overlap.

## Table files (TSV)

Tables are tab-separated text: open them in any spreadsheet program and save as TSV.

- The first line is the header: `id` and then column names.
- A mod table is partial: list only the columns and rows you change. Empty cells are left as
  they are.
- Lines starting with `#` are comments.
- Numbers are decimal. Each column has a range (u8: 0..255, s8: -128..127, u16: 0..65535).
- Colours are `#RRGGBB` (hex). The game stores 5 bits per channel, so each channel is rounded
  down to a multiple of 8; exported values always come back unchanged.
- Text cells are ASCII. Other bytes (font symbols, control codes) are written `{XX}` in hex;
  `{` and `}` are written `{7B}` and `{7D}`, and a space at the start or end as `{20}`.
- Names are stored back to back in a fixed block. A longer name only fits if other names in
  the same table get shorter by at least as much. The error message says when the block is full.
- Some columns have fewer entries than the table has rows. Cells beyond them are empty and
  must stay empty.

## Tables

The installed files `data/base/tables/<schema>.tsv` show every current value.

### classes (125 rows, one per class or character)

Rows above 125 are new classes, see "New classes" (after the items table).

| Column | Type | Entries | Meaning |
|---|---|---|---|
| `name` | text | 125 | class name |
| `hp` | u16 | 125 | base HP |
| `hp_per_level` | u8 | 101 | HP gained per level |
| `str`, `agi`, `int` | u8 | 125 | base strength, agility, intelligence |
| `str_per_level`, `agi_per_level`, `int_per_level` | u8 | 101 | gain per level |
| `cha`, `ali`, `luk` | u8 | 125 | base charisma, alignment, luck |
| `front_count`, `back_count` | 0..15 | 101 | attacks per battle in the front row (high nibble of the byte at `03:F50D`) and the back row (low nibble); also the spell level of `spell_level` (BATTLE.md section 6) |
| `attack_front`, `attack_back` | u8 | 101 | attack code used in the front and back row |
| `compatibility` | u8 | 101 | compatibility number |
| `res_physical`, `res_fire`, `res_cold`, `res_lightning`, `res_black`, `res_white` | u8 | 101 | resistances |
| `movement` | u8 | 101 | movement type: 0 high sky, 1 low sky, 2 plains, 3 forest, 4 mountain, 5 snow, 6 marsh, 7 shallows, 8 water, 9 slow |
| `weight` | u8 | 101 | weight |
| `cost` | u16 | 101 | base cost |
| `cost_per_level` | u16 | 101 | extra cost per level |
| `leader` | u8 | 101 | 1 if the class can lead a unit, else 0 |
| `req_level` | u8 | 77 | minimum level to change into this class |
| `req_ali_min`, `req_ali_max` | u8 | 77 | alignment range required to change into this class |
| `req_cha_min` | u8 | 77 | minimum charisma required to change into this class |

### items (200 rows)

| Column | Type | Entries | Meaning |
|---|---|---|---|
| `name` | text | 200 | item name |
| `value` | u16 | 200 | stored value (raw; its relation to shop prices is not verified yet) |
| `str`, `int` | s8 | 100 | strength and intelligence bonus when equipped |
| `res_physical`, `res_fire`, `res_cold`, `res_lightning`, `res_black`, `res_white` | s8 | 100 | resistance bonuses |

#### New classes (ids 126..254)

A mod adds classes by writing rows with ids 126 to 254 in its `classes` TSV (example: `examples/mods/new-class`). A new
class is a template class, like the game's named characters 102..125: it has its own name, base stats and palette, and
everything else (growth per level, resistances, movement, weight, cost, leader flag, compatibility, attacks, class change list, sprite
sheet) is the one of its **base class**, a regular class 1..101. Rules:

- A new row needs `name`, `hp`, `str`, `agi`, `int`, `cha`, `ali`, `luk` (the base values, as for ids 82..125) and the new
  column `base_class` (1..101). A missing or empty value is an error that names the file and line.
- Optional columns: `name_kind` (default 4: the class has its own fixed `name`; 0, 1 or 2 pick a random name from the
  game's pools like classes 1..81, then `name` is not shown), `palette` (a battle palette word: `ramp_a * 1024 +
  ramp_b * 32 + set`, decimal or `0x` hex; without it the unit uses the base class's colours) and `flags` (reserved, only 0).
- Change Class (OGRE-56): `change_from` is a list of class ids (regular 1..101 or new 126..254, separated by spaces, like the lists of
  `class_change`): the Change Class screen of a character of one of those classes offers the new class. It also works the
  other way: a new id can stand in a `class_change` `targets` list (the 174 bytes of lists are shared, see below; not tried in game). The
  class is offered when the character meets the requirement columns of the new row: `req_level`, `req_ali_min`,
  `req_ali_max`, `req_cha_min` (defaults 0, 0, 255, 0: always). After the change the character's raw class is the new id
  (it has the new name, base class tables and own data) and a character leaving a new class for a regular one is a plain
  member of that class again. A character of a new class is offered the `class_change` list of its base class, unless the row has
  `change_to` (OGRE-83): a list of class ids (regular or new, at most 22, space separated) that is the whole list the character is offered,
  in that order, for those whose requirement columns it meets (a regular target uses the game's own requirements). An empty cell keeps
  the base class's list. A `change_from` that names the new class itself still adds to it; one that names its base class does not. A
  new id that is not defined, an id in 102..125 or a list over 22 is an error naming file:line.
- Own data (OGRE-56): `hp_per_level`, `str_per_level`, `agi_per_level`, `int_per_level` (level-up gain; an empty cell keeps
  the base class's) and `res_physical`, `res_fire`, `res_cold`, `res_lightning`, `res_black`, `res_white` (an empty cell
  keeps the base class's; the other five of a class with any own value are copied from the base class). Movement, weight,
  cost, attacks, leader flag and compatibility have their own items below; the class change list is `change_to` above.
- The class name is shown in the class list of Change Class, its confirm text and the class label of the status screen
  (and of the unit list); the name of the unit (name kind 4) is the same text.
- The columns `base_class`, `name_kind`, `palette`, `flags`, `change_from` and `change_to` only exist for new classes. Every other
  class column that is not named above has no value for a new class: a value in it is an error.
  A partial row of an existing new class (empty cells are skipped) from a later mod changes single cells.
- Ids must be consecutive from 126 over all mods (a gap is an error); an id above 254 is an error. `name` is 1..12 bytes
  (the longest name in the game has 9), same `{XX}` escapes as other names.
- Own movement and cost (OGRE-61): `movement` (0..9), `weight` (0..255), `cost` (0..65535) and `cost_per_level` (0..255) are
  optional columns of a new row (an empty cell keeps the base class's value). The map speed of a unit uses the slowest
  member's weight, then its movement type; the unit's cost is `cost + (level - 1) * cost_per_level` and rises by
  `cost_per_level` at each level-up. Slots from 100 up (stage units) have no cost.
- Own leader flag and compatibility (OGRE-81): `leader` (0 or 1) and `compatibility` (0..255) are optional columns of a new row (an
  empty cell keeps the base class's value; a value outside the range is an error that names file, line and column). `leader` 1
  lets a unit of the class be the leader of a unit (the leader choices of the formation screens, Change Class and the check that a
  unit has a leader), 0 forbids it, whatever the base class says. `compatibility` is what the game compares between units (the
  battle target pick, the spread of a unit's members). Not covered: the leader icon of the unit status screen (`02:B98E`,
  `02:D200`) still shows the base class's flag. Example: ZOLA in `examples/mods/new-class`; the in game test is `class_flags`.
- Where the game creates units of a class from a table, the new id is a byte like any other: the creation routine handles
  it. Three tables place a class (OGRE-61):
  - `characters` (18 rows, the records of the `recruit N` event opcode; `class` is the class id byte): a script that runs
    `recruit N` adds a unit of the new class to the army (seen in game: a town script of stage 0 with `recruit 01`).
  - `stage_units` (302 rows, see below): the units a stage creates when it loads, one record per unit; the leader's
    `class` can be a new class (seen in game: stage 0 record 0 gives unit slot 100 the class, its name, stats and hp).
  - `encounters` (30 rows): neutral monsters on the stage map take the id in `class1`..`class3` (checked in the code only:
    the creation routine is the same as for the other two; a new-class enemy fought in a battle poked into the first battle's enemy).
  A mod that adds a script (`script my_scene`, `tables` / `town 0 0 my_scene`) gets room for it: the event regions are
  full in the unchanged game, so what does not fit goes to the overflow area (see "Events", "Overflow area").
- Tested in game: a unit created with the class shows its name and stats and the new palette in battle; Change Class
  offers and applies it (`examples/mods/new-class`); own resistances are in the unit's resistance arrays; own growth
  (hp +30 and str +20 per level in the test mod) shows at a level-up after a battle; own movement type and cost.
- Own attacks, counts and sprites (OGRE-64): `attack_front`, `attack_back` (attack codes, as in `classes`), `front_count`,
  `back_count` (0..15 attacks per battle in the front / back row), `sprite` (battle sprite sheet 0..49, a `battle_sprite_NN`
  index, 37 = the Lord's sheet; 50..65 are the new sheets of `[sprite_sheet]` sections, see "New unit art") and `map_sprite`
  (map sprite 0..49; 52..61 are the new sprites of `[map_sprite]` sections) are optional columns of a new row; an empty cell
  keeps the base class's value. `sprite` and `map_sprite` only exist for new classes. A sheet or map sprite that no mod
  defines is an error that names the class row. Seen in game: a new-class unit casts its own
  attack in battle (the box shows its name) and attacks as often as its count says, as a player unit and as an enemy, with the
  own sprite on the battle screen and on the map (`examples/mods/new-class`, docs/TABLES.md "Class overlay phase 4").
- There is no class label in a battle (the box at the bottom shows the attack name); the unit's own name (name kind 4) is the
  class name on the map screens, in Change Class and on the status screen.

#### New items (ids 201..254)

A mod can add items by writing rows with ids 201 to 254 in its `items` TSV. The base game has 200 items in tables that
cannot grow; the new rows are kept by the game and answered when the item tables are read (docs/TABLES.md "Item
overlay"). Rules:

- A new row needs every column: `name`, `value`, `str`, `int` and the six `res_*`. An optional column `description` (markup text,
  `{NL}` is a new line, up to 160 bytes) is the text the shop list shows with Select; without it the box is empty. An optional column `type` (0..12,
  default 12 = plain item) picks the item type, which selects the type name the game shows. Examples from the game: 0
  SONIC, 1 DRAGON, 5 BLACK..., 11 NUE, 12 FOULTOME; the other values are not named yet. A column or cell that is missing or empty is an error that names the file and line.
- An optional column `like` (an original item id, 1..200) makes the new item behave like that item. Use: chosen from
  the ITEMS menu (map menu, Edit Units), the new item has the effect of its template, for example `166` (HEAL) restores
  HP and is used up. Equip: the new item can be equipped when its template can (ids 1..100); a template that cannot be
  equipped (ids 101..200, such as HEAL) makes the new item "cannot be equipped". Without `like` the item can be equipped (as before) and
  cannot be used. A value that is not a number in 1..200 (0, 201.., text) is an error that names the file and line.
  The base game has no per-class equip rule: any character can equip any equipment item, so `like` has no class part.
  Brand-new effects are only possible through `effect` (below); otherwise pick the original item with the effect you want.
- Optional columns `effect` and `amount` give the new item its own amount for an original use effect (use from the ITEMS
  menu, the item is used up as the original). `effect` is one of `heal_hp` (restores `amount` HP, capped at the maximum, as HEAL),
  `raise_str`, `raise_agi`, `raise_int` (add `amount` to the stat, as STR., AGI., INT.) or `raise_cha`, `raise_ali`, `raise_luk`
  (as CHA., ALI., LUK., capped at 100); `amount` is 1..255 and is needed with `effect`. The kinds `lower_str`, `lower_agi`, `lower_int`, `lower_cha`, `lower_ali`, `lower_luk` (no original item has them) lower the stat by `amount`: STR/AGI/INT stop at 1, CHA/ALI/LUK at 0. A single number is a fixed amount (the originals: HEAL always 100). For the stat kinds (`raise_*`, `lower_*`) `amount` can be a range `A..B`
  (1 <= A <= B <= 255, for example `5..10`, which is what the original stat items give): at each use the game picks `A + random(B - A + 1)` with its own
  random routine `00:8510`, the one the original stat items call (`06:A89E`: `random(6) + 5`). A range on `heal_hp`, `A > B` or a value outside 1..255 is an error that
  names the file and line. `effect` and `like` together, an unknown kind, an amount outside 1..255 or an
  `amount` without `effect` are errors that name the file and line. Both columns exist for new items only. The kinds `hp_up`
  (as HP., raises the maximum HP by the original random value), `cure` (as CURE) and `revive` (as REVIVE) have no amount: the
  original routine decides, and an `amount` with them is an error. The other original use items (class and quest items, ALL
  HEAL, ...) depend on stage state and are not effect kinds: copy them with `like` if their flow works.
- Ids must be consecutive from 201 over all mods (a gap is an error), at most 254. An id above 254 is an error.
- A later mod can change single cells of an existing new item (partial rows, empty cells are skipped), like for the
  original rows.
- The names and descriptions of all new items together, one terminator byte each, fit 845 bytes. A name is 1..32 bytes, with the same `{XX}` escapes as other
  names (names of weapons end with a class glyph such as `{95}` in the game).
- New items can be used with `give_item` / `take_item` in events (the id in hex, 201 = `C9`) and in the `shops`
  table (a shop that lists it shows the name and the price, and buying it adds it to the inventory). Stat bonuses and
  resistances work when the item is equipped.

Example: `examples/mods/new-item`.

### shops (29 rows, one per stage)

| Column | Type | Meaning |
|---|---|---|
| `item1` .. `item5` | u8 | item ids sold in the stage's shops (ids from `items`) |

### encounters (30 rows, one per stage)

Neutral monsters met while moving on the stage map. Three per stage.

| Column | Type | Meaning |
|---|---|---|
| `terrain1` .. `terrain3` | u8 | terrain where it appears: 0 light water, 1 dark water, 2 shoals, 3 plains, 4 snowfield, 5 forest, 6 snowy forest, 7 ruins, 8 marsh, 9 mountain, 10 mountain base, 11 snowy mountain, 12 volcano, 13 cliff, 14 desert, 15 road, 16 snowy road, 17 sky, 18 walls, 19 town |
| `level1` .. `level3` | u8 | level |
| `class1` .. `class3` | u8 | class id (from `classes`) |

### stage_units (302 rows, the units a stage creates)

Per stage a list of 10 records (12 for stage 24) that the stage loader turns into units. Row id n (from 1) is stage s,
record r: n = 10 * s + r + 1 for stages 0..24, n = 10 * s + r + 3 for stages 25..29 (stage 0 record 0 = id 1). An unused
record has `FF` in `class`. The record has the layout of the `characters` records plus three bytes.

| Column | Type | Meaning |
|---|---|---|
| `class` | u8 | class id of the unit's leader (from `classes`, can be a new class); `FF` = unused |
| `b0`, `b2` .. `b10` | u8 | the other bytes of the 11-byte record: `b2`..`b5` member data, `b6` index of a formation template, `b7` flag, `b8`..`b10` stage data (not decoded further, raw) |

Stage 0 has one record: class 108 (`6C`) in unit slot 100. The slot, the name, hp and stats of a new class named there are
made by the same creation routine as for a recruit. See docs/TABLES.md "Class overlay phase 3".

### characters (18 rows, the `recruit N` records)

| Column | Type | Meaning |
|---|---|---|
| `level` | u8 | level of the leader (`b0`); the new unit's `$F148` |
| `class` | u8 | class id of the leader (`b1`), the character the `recruit N` event adds (record N). Can be a new class |
| `level2`, `class2` | u8 | level and class (`b2`, `b3`) of the second unit; class `FF` = none |
| `level3`, `class3` | u8 | level and class (`b4`, `b5`) of the third unit; class `FF` = none |
| `formation` | u8 | index of the 7-byte formation template at `05:E83D` (`b6`): the places of the units in the squad, and which of units 2 and 3 fills the fourth and fifth place |
| `stance` | u8 | stance byte of the new squad (`b7`), stored in `$F901` for the squad (0..3; the battle code reads it, see docs/BATTLE.md `damage_base.by_status`) |

The old names `b0`, `b2` .. `b7` are still accepted for the same columns (a file may not use both names of one column). `b1` is not an
alias; the column was always `class`. Verified in game (test `characters`): a town script with `recruit 01` creates a squad of up to five
units (leader, units 2 and 3, then two copies chosen by the template); a mod changing `level`, `level2`, `class2` and `stance` shows the new values
in `$F148` / `$07BA` / `$F901`, `level3` / `class3` change unit 3 and its copy, `formation` changes the places (`$0DCD`) and which unit fills
them. Readers: `05:8299` (record to working record `$00..$0E`), `03:EB83` (squad creation, per unit `03:EC06`). The record layout is also the first
8 bytes of a `stage_units` record. No byte is left raw.

### cities (332 rows, stage by stage)

Cities can be changed but not added or removed (each stage's list has a fixed length).

| Column | Type | Meaning |
|---|---|---|
| `stage` | read-only | stage the city belongs to |
| `name_ref` | u16 | reference into the city name list (raw) |
| `population` | u16 | population |
| `morale` | u8 | morale |
| `compatibility` | u8 | compatibility number |
| `shop` | u8 | store type per the SFC Development Wiki, 255 = none (its in-game effect is not verified yet) |
| `town_type` | u8 | town type (raw) |
| `base` | u8 | base flag (raw) |

### names (1694 rows)

| Column | Type | Meaning |
|---|---|---|
| `name` | text | character names: the pool random units are named from, and named characters |

### class_change (101 rows, one per current class)

| Column | Type | Meaning |
|---|---|---|
| `targets` | list | classes offered by Change Class. The game offers a target only when the character meets that target's `req_level`, `req_cha_min` and `req_ali_min`..`req_ali_max` in `classes` |

### recruit (104 rows)

| Column | Type | Meaning |
|---|---|---|
| `classes` | list | classes the Recruit screen offers for a new unit when the recruiting unit is of the class of this row (verified in game, see below) |

**Meaning (verified).** The Recruit screen (list builder `02:894E`, reached from `02:880D`) takes the unit that recruits, picks the row of its class and shows the class names of that row's `classes` list; the class the player picks is written to the new unit (`02:88BC..88C5`, `$07BA` and `$085A`) at level recruiter level - 2 (at least 1, `02:8970..897C`). The row is the class id (row N = class N, an empty list offers nothing) for ids 1..101; the raw ids 123..125 (Lords) use rows 102..104 (`id - $15`), and a Witch (class 23 with flag bit 2 of `$08FA`) uses row 104. Other raw ids take the row of their effective class `$085A`. The row is read through the pointer table by long `02:89B0` and the ids copied to `$03A0..`; their names come from the class name table (`11:BA2F`, `02:89DB`). The test `recruit` shows a changed row changes the offered ids and name pointers, and that the other rows keep their list. The `characters` records of the `recruit N` event opcode are a different thing and do not use this table.

A `list` cell holds ids (1..255) as decimal numbers separated by single spaces, for example
`2 4 6 8`. An empty cell is an empty list. All lists of a table share one block of the image, so
making one list longer needs another to get shorter by at least as much (for a new class, `change_from` needs no room).

### class_sprite (101 rows, one per non-unit class)

`sheet`: the battle sprite sheet of the class, as a master block number (0-49 are
`graphics/battle_sprite_NN.png`; `37` is the Lord, who switches between 37 and 38). The palette
still comes from `class_palette`. Example, fighters drawn with sheet 20:

```
id	sheet
1	20
```

Classes 102..125 have no row: their units are remapped to a base class first (`class_remap`).

### class_remap (24 rows, class ids 102..125)

Units of the named classes 102..125 are created with an effective class taken from this table: the game keeps that
class in `$085A,X` and most code (name, sprite palette, movement type, growth, ...) reads it. Row = class id - 101.

| Column | Type | Meaning |
|---|---|---|
| `class_id` | read-only | the class id of the row (102..125) |
| `base_class` | u8 | the regular class the unit uses (1..101) |

Example: `7	1` makes class 108 (Wizard) use class 1 (Fighter) for its palette and stats. Verified: with this change
the enemy Wizard in the first battle is drawn with the Fighter palette and `$085A` of its unit slot is 1. The
column `base_class` is not range-checked by the game: a value over 101 reads past the class tables (guess).

### Battle tables (see [BATTLE.md](BATTLE.md))

An attack code has no power or element column of its own: bit 5 = magic, bits 2-4 = element, and the damage comes
from the attacker's stats. These tables change how the code is turned into damage, targets and an animation. All
numbers are decimal; the meaning of each field and how it was verified is in BATTLE.md.

| Table | Rows | Columns | Effect |
|---|---|---|---|
| `attack_element` | 19 | `column` | pointer (resistance column base minus 1) per element and side; picks which `res_*` column of the target class applies |
| `target_order` | 16 | `position` | list of battlefield positions that target patterns index into |
| `target_pattern` | 20 | `start`, `count` | window into `target_order`; rows 1..15 weapon attacks (3 tries of 5 by attacker column), rows 16..20 the all-enemies pattern used by spell codes 0x20..0x5F |
| `damage_base` | 4 | `by_mode`, `by_status` | signed base damage terms, by battle mode `$F92E` and by `$F901` |
| `attack_effect` | 67 | `code`, `kind`, `anim_arg`, `anim_flags` | attack code to effect record |
| `effect_kind` | 91 | `w0`, `w1`, `b2`, `b3`, `b4` | 7-byte effect records (graphics source, sizes; fields not all decoded) |
| `effect_handler` | 18 | `code`, `handler`, `flag` | attack code to the effect phase routine (bank 03 address); the spell palette is chosen inside the routine |
| `random_spell_count` | 9 | `count` | number of codes in each random spell list (only smaller than the original) |
| `random_spell` | 28 | `list`, `pick`, `code` | the codes of the nine random lists (attack codes `0xC4..0xCA`, `0xD1..0xD4`); a unit of such a class casts one at random (`list`, `pick` are labels) |
| `spell_level` | 20 | `group`, `level`, `code` | the six level lists (attack codes `0xCB..0xD0`): the code a unit casts for its remaining attack count (`front_count` / `back_count`) |

### New attack codes (`[attacks]`)

A code that no original attack uses has no name in the battle name box and no effect animation. `[attacks]` gives it both:

```ini
[attacks]
file = attacks.tsv
```

| Column | Meaning |
|---|---|
| `code` | the new attack code 1..254 (decimal), the `attack_front` / `attack_back` value of a class. It must not be in the `attack_names` list or the `attack_effect` list |
| `name` | the battle name, 1..10 bytes (the width of the box) |
| `effect_from` | an original code of the `attack_effect` list whose effect the new code plays: its effect row (`kind`, `anim_arg`, `anim_flags`) and, if the code has one, its `effect_handler` |
| `palette` | optional: 16 colours `#RRGGBB`, space separated (the colours c0..c15 of a `pal_effect` row, BG2 palette 3). Empty or no column: the effect keeps the palette of `effect_from` |

The first line names the columns; `#` lines and blank lines are skipped. Errors name file and line: a code an original
attack uses, a code defined twice, an `effect_from` that is not in the effect list, a name that is empty or longer than 10
bytes, a palette with other than 16 colours or a value that is not `#RRGGBB`. At most 32 new codes. Damage, element, magic or physical and the targets follow the bits of the code (BATTLE.md
section 1), so pick a code whose bits match `effect_from` (103 for 102). The names are stored behind the 54 originals in
the added area (as for long attack names) and three engine hooks (`03:9273` name scan, `03:93B3` effect scan, `03:AAAB`
handler scan) read them; they are only installed when a mod has `[attacks]`. Example: `examples/mods/new-attack`
(code 103, ICE FANG, plays ICECLOUD in red and orange). The rows of the palettes are stored in a second added block and two
more hooks (`04:D5AF`, `03:B2E2`, only installed when a row has a palette) copy them instead of the `pal_effect` row, only
for a new code with a palette and only when the palette number loaded is the `anim_arg` of the `effect_from` row; the
original code keeps the original row (docs/GRAPHICS.md 3.6). Limit: an effect handler that loads another palette number than
`anim_arg` of its row keeps that colour set. A new effect handler, animation or graphics is not possible.

### attack_names (54 rows)

The attack name box on the battle screen: when the attack in use has a `code` listed here, the `name` of the same row
is shown (the code is the `attack_front` / `attack_back` value of `classes`, in decimal). Example: row 23, code 102
(the Lord's back-row attack), name ICECLOUD. The 54 names share one block of 387 bytes (each name and its end byte).
Names are text as in the other text tables. A name is at most 10 bytes, the width of the box: a longer one is an error that
names the file and line (a longer name would wrap round to the start of the box). While the 54 names fit the 387 bytes
they are written in place, as always. When they do not, the whole list is stored in the added area of the image (the
image grows to 2 MB as for long dialogue) and the engine reads the name from there when the box is drawn, so one name can
get longer without another getting shorter. The names of several mods add up; a later mod that makes the list fit the
block again moves it back in place. Nothing changes without such a mod. Example: `examples/mods/long-attack-names` (in game
`attack_names`).

| Column | Type | Meaning |
|---|---|---|
| `code` | u8 | attack code (decimal); the order ties it to the name order |
| `name` | text | name drawn in the box; no pointer table, strings are packed |

### map_objects (203 rows, the hidden map objects of stages 0..29)

One row per object, stage by stage. Columns: `stage` and `object` (read-only, the object's number within its stage, from 0), `code` (u8): the object code (`docs/CAMPAIGN.md`): `0..127` a town of the stage, `128..191` a hidden item, `192` (`$C0`) and `224` (`$E0`) buried treasure, `193..199` (`$C1..$C7`) a Chaos Gate that sets conditional flag N (`$1741 + N`) when a unit with item 7 reaches it; this lets a mod use a conditional entry of `stage_links` on any stage. Other values 200..253 and 254 are rejected. The lists cannot grow, so there are no extra rows; the position of an object comes from the stage map and is not in the table. Example: `chaos-gate-stage0`.

### terrain_speed (10 rows, one per movement type)

How fast units move over each terrain. Row = movement type + 1 (`id`); the movement type is the
`movement` column of `classes`. Columns `t0`..`t19` are the terrain values 0..19 (terrain values
20 and up count as 19), each a 16-bit speed. A speed of 0 stops the unit, and 256 is what the
game also uses for blocked ground. Movement types: 0 COCKATRIS GRYPHON WYRM WYVERN (large flyers);
1 ANGEL CHERUBIM DEMON DEVIL EAGLEMAN FAERIE GHOST HAWK IMP PHANTOM PIXIE RAVENMAN SERAPHIM SYLYPH
(small flyers); 2 most humans and golems (FIGHTER, KNIGHT, WIZARD, LORD, ...); 3 AMAZON NINJA
VALKYRIE TIGERMAN VAMPYRE PUMPKIN; 4 CERBERUS FIREGIANT HELLHOUND RED dragon ROCKGOLEM SALAMAND
WEREWOLF; 5 ICEGIANT MUSE GOLD, SILVER and PLATINUM dragons; 6 ZOMBIE; 7 MERMAID NIXIE;
8 KRAKEN OCTOPUS; 9 VAMPYRE. The names of the terrain values are in the Terrain section. Example, a slower fighter on terrain 0:

```
id	t0
3	800
```

Names (OGRE-98): a mod may write the row as a movement type name and a column as a terrain name; numbers still work and both
give the same image. Row names: `large_flyer` 1, `small_flyer` 2, `human` 3, `scout` 4, `fire` 5, `ice` 6, `undead` 7, `swimmer` 8,
`sea_monster` 9, `vampyre` 10. Column names for t0..t19: `light_water`, `dark_water`, `shoals`, `plains`, `snowfield`, `forest`,
`snowy_forest`, `ruins`, `marsh`, `mountain`, `mountain_base`, `snowy_mountain`, `volcano`, `cliff`, `desert`, `road`,
`snowy_road`, `sky`, `wall`, `town`. The evidence for each name is in `docs/TABLES.md` (terrain_speed names). The same edit by name:

```
id	light_water
human	800
```

An unknown name is an error naming the file and line. The installer still writes the numeric form.

### locations (31 rows, world-map positions)

Where each stage sits on the world-map scroll: `x` and `y` in picture pixels (the marker is drawn
about 40 pixels left of `x`). Rows 1-29 are stages 0-28 in order; rows 30 and 31 are two extra map
objects. Stage 29 has no location. Example, stage 0 moved up and left:

```
id	x	y
1	120	90
```

### location_labels (31 rows, world-map location names)

The name plaque on the world-map scroll is not text but sprites, so the table holds the list of
pieces. Same rows as `locations`. Column `label`: `@X` (start offset in pixels; it centres the label,
roughly 51 minus half the width), then one piece per space: `tile:advance`, the OBJ tile in hex and
the pixels to the next piece; the last piece has no advance. A piece is one letter or a pair:
`80..8E` A-H, `A0..AE` I-P, `C0..CE` Q-X, `E0..EE` Y Z ' OF CI TY FO RT, `100..10E` SH AR OM 'S KA ST
EN NE, `120..12C` AN SL IA AL SE BI LA, `6C` blank. Advances: 6 for a letter, 13 for a pair, 5 for
I, 4 for the blank. Column `text` is a read-only rendering for orientation and is ignored in a
mod. All labels share one block of 1451 bytes (3 for the start, 5 per piece, 3 for the last), so a
longer name needs shorter ones elsewhere. Example, stage 0 becomes FORT WARREN:

```
id	label
1	@17 EC:13 EE:13 6C:4 CC:6 102:13 C2:6 10C
```

See `docs/CAMPAIGN.md` for how the game draws it and for the sheet (`alphabet_misc_tiles`) that holds the pieces.

### stage_links (40 rows, the stages a cleared stage unlocks)

The raw list the world map reads to decide which stages become selectable. Per stage 0-28, in
order, there is a list of entries: bits 0-5 are the target stage, bit 7 (add 128) marks the last
entry of that stage's list, and bit 6 (add 64) makes a target conditional on one of seven special
flags (it also ends the list). Keep bit 7 on the last entry of every list. Example, clearing stage 0
unlocks stage 2 instead of stage 1 (`130` = 128 + 2):

```
id	entry
1	130
```

See `docs/CAMPAIGN.md` for the decoded list.

### stage_names (30 rows, one per stage)

The stage names, shown on the black scene card when a stage starts once the stage has been
played before (and always for stage 29). One column, `name` (text). The names are packed in a
fixed 523-byte block (including the NUL after each name), so a longer name only fits if other
names are shorter. The label on the world-map scroll is sprites, not this text. Example:

```
id	name
1	The Castle of Rue
```

### scene_titles (30 rows, one per stage)

The title on the scene card ("SCENE n" plus the title) the first time a stage starts, for example
"Beginning" for stage 0. One column, `title` (text), packed in a fixed 355-byte block (same rules
as `stage_names`). Example:

```
id	title
1	A New Dawn
```

### music_menu, scene_music, stage_music_type, music_type_entry (which song plays where)

Songs are named by their upload id (song number + 4, `docs/AUDIO.md`) and a head (the phrase list that plays,
1-based). `music_menu` (24 rows): `upload`, `head` of each line of the MUSIC MODE screen. `scene_music` (26 rows):
`upload`, `head` of the in-game song table; upload 255 keeps the running song and only changes the head.
`stage_music_type` (30 rows, one per stage): the music type 0..6 of the stage. `music_type_entry` (7 rows, one per
type): the `scene_music` row index (0-based) the type plays. Example, stage 0 uses type 2, so it plays song 5:

```
id	type
1	2
```

Upload ids above 36 (the game's table has 37 entries) are an error, except 37 with an added song (see "Songs"); the head the song has is not checked.

### sfx_instruments (66 rows) and sfx_request (37 rows)

`sfx_instruments` is the instrument table of the sound effects (columns as `instruments`; `sample` is the directory slot
minus 64 for slots 64-82, see [AUDIO.md](AUDIO.md) section 5.3). `sfx_request` (`sound`) is the sound each menu event
requests: 1-7F = sound effect id, E0-FE = id 80-9E, 0 = none (rows are the request index + 1). The row id may be a name for the indices whose use was seen: `map_blocked` (2), `confirm` (3), `text_tick` (7); [AUDIO.md](AUDIO.md) 5.5 lists what each sound effect id is used for (`ogre --trace-sfx`).

### instruments (45 rows)

The sound driver's instruments (row = instrument number + 1, the number used by `instrument NN`
in a song): `sample` (directory slot of the sample), `adsr1`, `adsr2`, `gain` (the SNES DSP
envelope registers, decimal) and `pitch` (the tuning of the sample, in 1/256 units; see "Tuning a replacement
sample"). Example, a sharper attack
for instrument 8:

```
id	adsr1
9	255
```

### messages

System messages (shop prompts, item and map event texts, ...), 137 rows, schema `messages`, column
`text`. The game looks them up by id (see [TEXT.md](TEXT.md)).

A cell is text-engine markup: printable ASCII as is, `{NL}` for a new line, other control codes
as `{NAME aa bb}` with hex arguments (for example `{VAR 20}` inserts a string variable,
`{NUMW 80 00}` a money amount), any other byte as `{XX}` (hex), and `{7B}` / `{7D}` for the
braces. A space at either end of a cell is written `{20}`. The terminating END is not shown;
the game adds it. Control code names and argument counts are in [TEXT.md](TEXT.md). Cells never
contain tabs or line breaks (write those as markup). All messages share one block of the image,
so a longer message needs others to get shorter; the original block shares one tail between two
messages and the packer does the same when a message is the end of the previous one. Example:

```
id	text
3	How many do you want?
```

### Palettes

Palette tables hold one palette per row, columns `c0`..`c15` (colour numbers; tables that do not
store colour 0 start at `c1`). Colour 0 of a sprite or tile palette is transparent. Details and
how each was found: [GRAPHICS.md](GRAPHICS.md), section 3.6.

| Schema | Rows | Colours | Used for |
|---|---|---|---|
| `pal_terrain` | 60 | c0..c15 | battle terrain: row = stage * 3 + variant + 1; the matching sheet is `terrain_tiles_stageNN` |
| `pal_battle_ui` | 8 | c0..c15 | battle screen backgrounds, panels and text (CGRAM palettes 0..7) |
| `pal_tarot` | 22 | c1..c15 | tarot card art, row = card + 1 |
| `pal_unit_ramps` | 32 | c1..c5 | dark-to-light ramps that the game combines into unit sprite palettes |
| `pal_unit_sets` | 32 | c1..c3 | 3-colour sets for colours 12-14 of a unit palette |
| `pal_mode7` | 256 | set0..set3 | stage map (Mode 7) colours, row = colour number + 1; the game fades from one set to another (stage 0: set 0 toward set 1) |
| `pal_effect` | 40 | c0..c15 | spell effect palettes (BG2 palette 3), row = n + 1; row 5 is ICECLOUD; the game rotates a colour range every 4th frame |

A unit's battle palette comes from its class: `class_palette` (125 rows, one per class) picks
`ramp_a` (colours 2-6), `ramp_b` (colours 7-11) and `set` (colours 12-14), each a 0-based index
(ramp 0 = row 1 of `pal_unit_ramps`). Colour 1 is always dark grey, colour 15 white. `bit15` is
kept as stored (meaning unknown). Example, pink fighters:

```
id	ramp_a	ramp_b
1	5	9
```

Example: turn the first battle's terrain red.

```
id	c1	c2	c3
58	#F80000	#B80000	#780000
```

Backdrop pictures `backdrop_00..02` (event scripts: pictures 0..11) are replaced as `[graphics]` sheets; the Mode 7 and effect palettes are the
tables above (they are seen when the stage map loads and while a spell effect plays). Battle screen and floor layouts: see "Tilemaps".

The exported PNG of a sheet with a known palette (`palette = rom ...` in `graphics.ini`) shows
the original colours; a palette mod does not change the PNGs.

## New stages

A mod can add up to seven stages, ids 30..36, with a `[new_stage]` section each (example: `examples/mods/new-stage`; why and how it works:
docs/DECISIONS.md D6 and docs/CAMPAIGN.md "Adding a stage"). The stage plays as a copy of a **base stage**: everything the mod
does not replace (towns, shops, encounters, music, scripts, rules, tile set and terrain) is read from the base stage. The section
names a stage file, a small INI file inside the mod directory:

```ini
[mod]
name = New Stage

[new_stage]
file = stage.ini
```

```ini
[stage]
base = 1                  ; required: 0..29, the stage whose tables the new stage reads
name = The Pond Keep      ; stage card after the first visit (up to 40 bytes, {XX} escapes as in tables)
title = Ripples           ; the title on the first visit ("SCENE n" and the title)
unlock_after = 0          ; stages that must be cleared first (numbers 0..29, spaces or commas); none = always selectable
x = 216                   ; world-map position, as in `locations` (0..255; give both)
y = 150
label = @25 C6:6 8E:6 88:6 6C:4 AE:6 AC:6 AA:6 86   ; the plaque, as in `location_labels`
map = map.tsv             ; a stage map file (see "Stage maps"), 64, 96 or 128 cells each way
units = units.tsv         ; the roster, columns as in `stage_units`
dialogue = dialogue.tsv   ; lines for the stage's dialogue block (as in "Stage dialogue"), this stage only
events = events.txt       ; its scripts: opening, boss meeting, after the battle, towns (see below)
towns = towns.tsv         ; its town records (names, people, shops), 2..20 rows
shops = shops.tsv         ; shop rows that differ from the base stage's, this stage only
encounters = enc.tsv      ; its three neutral monsters (terrain, level, class), this stage only
unit_count = 3            ; how many roster records the stage counts (1..10)
slots = slots.tsv         ; its 10 unit slots (x, y), this stage only
music = 9 1               ; its song: upload id (song + 4) and head, as in `scene_music`
tiles_from = 5            ; the map's tile set and terrain table of stage 5 (0..29); default: the base stage's
```

Every key except `base` is optional: a part that is not given is the base stage's. Paths stay inside the mod directory. Errors name
the file and key. `[new_stage]` also takes `id = 30` (the default), `31`, `32`, `33`, `34`, `35` or `36`. Ids are used in order (31 needs 30, and so on), and each id can be defined once
(by all mods together): a duplicate id, an id above 36, a gap or a bad `base` is an error that names `mod.ini:LINE` or the stage file.
The mod check lists the stages as `new id 30`, `new id 31`, `new id 32`, `new id 33`, `new id 34`, `new id 35` and `new id 36`. The second to seventh stage (ids 31..36) take the place that the engine draws as world-map
objects 34..39: its stage file must give `x`, `y` and `label` (at most 128 bytes, about 25 letters), and `label` is not part of the block of
`location_labels`. Everything else (name, title, map, roster, unlock rule, story, rules) works as for stage 30, and each stage has its own
unlock link (`unlock_after`) and clear flag. `examples/mods/new-stage/mod.ini` has the `[new_stage] id = 31` section as a comment; the in-game test `new_stages` plays all five stages.

- **Place on the world map.** The new stage uses the hidden location of stage 29: `x`, `y` and `label` are written into row 30 of
  `locations` and `location_labels` (a mod can also write that row with `[table]`; `new_stage` wins when it loads later). The marker
  is hidden until every stage of `unlock_after` is cleared, then selectable, and drawn as cleared after the new stage was cleared
  (its own clear flag, saved with the game; the base stage's flag is not touched). `label` shares the fixed block of
  `location_labels`, see there. Stage 29 itself can still be reached by the `FIRESEAL` name code.
- **Map.** The file has the format of `maps/stage_NN.tsv` (hex tile numbers, rows top to bottom; comment lines are skipped) and any
  size of 64, 96 or 128 cells each way (not only that of the base stage). The tiles are drawn and walked with the **base stage's**
  tile set and terrain, so start from the base stage's own map file (the example's `gen.py` does that from your install). The
  compressed blocks of all new maps must fit 6 windows of 8 KB; the error says when they do not.
- **Roster.** `units.tsv` has a header with the columns `class`, `b0`, `b2` .. `b10` (as in `stage_units`, an `id` column is ignored)
  and up to 10 rows, one per record; records not listed are unused. `class` can be a new class. A stage that counts a number of
  units in the base stage (`05:D425`) keeps counting that number.
- **Story (OGRE-71).** What the keys below do not replace is the base stage's; nothing is written into the program image and the base
  stage plays unchanged. All files are inside the mod directory and errors name file and line.
  - `dialogue`: a TSV as in "Stage dialogue" (`id`, `text`). It is applied to the **base stage's block** (117 + base) for this stage only,
    after the changes of other mods. Only the ids that exist in the block can be set (the error says how many there are); ids whose
    text is empty in the original and that no script of the base stage shows are free for new lines (stage 1: 90 and 100..107). The
    block must stay under the size limit of "Stage dialogue" and compress into 8 KB.
  - `events`: scripts in the partial form of "Events" (`script NAME`, items and labels as there, no `region`), with a `tables` section
    that names the script of each entry without a stage number: `opening L` (run once when the stage has started and the screen is
    on, like a boss meeting's script; not a table of the game), `stage_start L` (the boss meeting: a unit meets enemy unit 20, before
    the battle), `stage_script2 L` (after that battle round), `town K L` (a unit enters town K; the records are numbered from 0 and
    the first two are the headquarters, so the Lord's first visit is `town 0`) and `list2 K L` (the second visit action). An entry the file
    does not name runs the base stage's script (towns beyond the base stage's count: a script that only ends). Branches stay inside a
    script or between the scripts of the file (they cannot reach the base stage's scripts). The scripts are served from a window of
    bank 07 (at most 8 KB). Event flags are the game's (0..0x216, see "Events"): they are shared with every stage.
  - `towns`: a TSV with a header, then one row per record of `cities` (columns `name` text or `name_ref` raw, `population`, `morale`,
    `compatibility`, `shop`, `town_type`, `base`; `id` and `stage` are ignored). The first two rows are the headquarters (`shop`,
    `town_type` and `base` 255, as in `cities`), `name` is at most 16 bytes and takes `{XX}` escapes as in tables. `shop` is 255 (none) or a
    shop number 0..29, the row of the shop table. At most 20 rows: the stage loader's arrays hold 20 records, more is an error. The records
    are matched with the locations on the map in the order the game's map scan finds them (docs/GRAPHICS.md, tile values 20..25), so a map
    with other towns than the base stage's needs the same number of locations as records. The state of the towns (owners) starts as in a
    new game and is not saved: playing the new stage never changes the base stage's.
  - `shops`: a TSV with `shop` (0..29) and `item1` .. `item5` (item ids). Each row replaces that shop number for this stage only; the
    towns above name the shop number.
  - `tiles_from` (OGRE-90): a stage number 0..29. While the new stage is active the stage loader reads the graphics record index of that stage
    (`00:CFF9`), so the map's tile set (Mode 7 characters) and its terrain table (`7F:C000`, what units walk on) are that stage's; the map file's
    tile numbers must fit it. The base stage keeps its own. The Mode 7 palette is not per stage (4 global sets), so nothing is chosen for it;
    other values than 0..29 or a non-number give `file:line: tiles_from must be a stage number 0..29`.
  - `encounters` (OGRE-89): a TSV with the columns of the `encounters` table (`terrain1`, `level1`, `class1` .. `terrain3`, `level3`, `class3`, each
    0..255; an `id` column is ignored) and exactly one row: the neutral monsters met on this stage's map. `class` can be a new class. The base
    stage's row is not changed. Without the key the base stage's row is used.
  - `unit_count` (OGRE-91): a number 1..10, the roster records the stage counts (the byte at `05:D425`, `$1632`; the loader never makes a unit from a
    record at or past the count). With `units` it must not be more than the units listed (error naming the file and line). Without the key the
    base stage's count is used.
  - `slots` (OGRE-91): a TSV with the columns `x` and `y` (0..65535; an `id` column is ignored) and exactly 10 rows: the unit slots the stage can
    use, the list at `05:D3CB` that the stage loader copies to `$1CC7` / `$1CDB` (`00:BF00` and `00:C271` store them as the position words `$1905` and
    `$192D` of a unit). Without the key the base stage's list is used.
  - `day_limit` (OGRE-92): a number 1..65535, the stage's day limit (the word at `05:D173`, `$1655`; the days left are `$1655` minus the day count `$1657`; stages 0..29 use 3..7). `time_offset`: a number -128..127, the offset the stage adds to the clock byte `$1571` in its time checks (`05:D1AF`, `$15FD`). `rating_terms`: 1..3, how many measures the stage rating `$1CC6` takes the maximum of (`05:D407`, `$1631`). `swap_headquarters`: 0 or 1, 1 swaps the first two locations the map scan finds, the two headquarters (`05:D1CD`). Without a key the base stage's value is used. What each does is in docs/CAMPAIGN.md 7.1 (grades: verified in the code; the player-visible effect of the day limit and the offset is a guess). The base stage's own values do not change. Bad values give an error naming the file and line.
  - `music`: two numbers, the upload id (song number + 4, as in `scene_music`; 255 keeps the running song) and the head. The stage uses
    music type 6, so the stage plays this row instead of the base stage's song (battle music is the game's). A base stage of music type 0
    (stages 16, 25, 26, 27) also loses its HDMA table choice (`00:B9E3` tests type 0), so pick another base for a custom song.
  - The world-map cursor returns to the new stage's own location after the stage.
- **Example.** `examples/mods/new-stage` has an opening (three lines), a boss meeting, a line after the battle, a headquarters visit and a
  town visit, its own seven town records (names, people, shop 1 with other goods) and the song of upload 9. The text is the mod's own.
- **Limits.** Seven new stages (ids 30..36). Its scene number on the card ("SCENE n") is the game's own count. The mod ships map and roster files
  that are derived from the game: generate them from the user's install (see `gen.py` of the example), never store game data.

## Stage dialogue

Story and tutorial text lives in 36 compressed blocks, numbered 117..152 (117 holds the first
stage and the tutorial lines; see [TEXT.md](TEXT.md)). The installer writes each one as
`data/base/dialogue/NNN.tsv` with the columns `id` (1-based string number) and `text` (markup as
for `messages`, without the final END). Copy the lines you want to change into a mod file:

```ini
[dialogue]
file = intro.tsv
block = 117
```

```
id	text
4	Warren:Ready when you are!
```

Only the listed ids change; an empty text cell is skipped. At start the game unpacks the block,
swaps the strings, repacks it and puts it back. If the result fits the space of the original data it is
written in place. Otherwise the image grows to 2 MB and the block moves to the added area
(from `0x180000`, never across a 32 KB bank boundary) and the block table is updated; no
other mod setting is needed. Several mods may edit the same block; later mods see the earlier
changes. Errors name the file and line (bad markup, id outside 1..N, END inside a text).

The limit is the unpacked size: 32764 bytes (one 32 KB bank less the 4-byte header), including the offset
table (2 bytes per string) and one END per string. The error message names the file and says how many bytes are too many. The game unpacks a block into a buffer that
holds 8449 bytes (the largest original block), so a block over that size is not packed: it is stored uncompressed
in the added area and the engine hands the text engine the address of each string in the image. Nothing changes for a
block of 8449 bytes or less. Example: `examples/mods/long-block` (block 148, about 10 KB unpacked; in game `long_block`).
The dialogue of a `[new_stage]` (its `dialogue` file) follows the same rule and the same 32764 byte limit; over 8449 bytes it is stored in the added area and the block pointer of the stage points there (in game `new_stage`). Edit one string's
text only: keep `{VAR xx}`, `{MARK}` and other control codes the original line uses, and keep
lines about 30 characters wide.

## Graphics

The installer exports 172 tile sheets (battle sprites, tarot cards, battle effects, terrain
tilesets, backdrops, portrait busts, fonts, title and intro tiles) as
`data/base/graphics/<name>.png`. `graphics.ini` in the same directory lists each one: pixel
format, size, where it comes from and which palette the PNG shows. See
[GRAPHICS.md](GRAPHICS.md) for the formats and the open questions.

Each PNG is 8-bit indexed. A pixel's palette index is the colour index the game uses (0 is
transparent). The 8x8 tiles appear in the game's own order, 16 tiles per row. Battle sprite sheets use the palette of a class that uses them (`palette = class 1 (FIGHTER)`);
tarot cards, terrain tilesets and some battle screen sheets use their ROM palette; colour 0 shows
as magenta. Other sheets have no known palette, so their PNG uses a fixed viewing palette
(`palette = viewing16` in `graphics.ini`).

To replace a sheet, edit a copy of the PNG and add a section:

```ini
[graphics]
file = logo.png
name = intro_mode7_tiles
```

- Keep the image size of the exported PNG. The game unpacks each block into a fixed buffer, so a
  sheet cannot grow or shrink.
- Indexed PNG: the indices are used as they are. Each must fit the format: 0..3 for 2bpp, 0..15
  for 4bpp, 0..255 for 8-bit and Mode 7. The PNG's own palette is ignored.
- RGB or RGBA PNG: every colour must be one of the colours in the exported PNG's palette. A
  colour outside it is an error that names the pixel.
- To change colours, edit the palette tables (see "Palettes").

At start the game converts the PNG to tile data, packs it and stores it. A block from the master
table (`source = master N`) moves to the 2 MB area when the packed data no longer fits, as for
dialogue. A block found from code (`source = offset 0x...`) must stay in place. If its packed data
does not fit in the original space, the game stops with an error that names the file. Simple
edits usually pack smaller than the original; noisy ones may not.

### Tilemaps (battle layouts and other screen maps)

The installer also exports the game's tilemap and layout blocks as `data/base/tilemaps/tilemap_NNN.tsv` (82 files) and
`tilemaps.ini` (size, cell count and source of each). A cell is one 16-bit word as 4 hex digits: for a BG map the SNES entry
`vhopppcc cccccccc` (flip bits, palette, tile number). Rows have 32 cells; the layout of the file does not matter when you
edit, only the order of the cells. Replace one with:

```ini
[tilemap]
file = floor.tsv
name = tilemap_019
```

- The file must have exactly the number of cells in `tilemaps.ini` (blank lines and lines starting with `#` are skipped). A bad cell, a missing
  cell or too many cells are errors that name the file, the line and the column.
- `tilemap_019` is the battle floor of stage 19 (the first battle), `tilemap_000..018` are never read in the traced states (the stage 29 battle also reads `tilemap_019`), `tilemap_021` is the 32 x 32 layout of the whole battle screen (desk backdrop, panels, text boxes).
  [GRAPHICS.md](GRAPHICS.md) 3.12 says, per block, which screen reads it (traced with `ogre --trace-lz`): `tilemap_027..081` are battle effect animations, `tilemap_020`, `tilemap_024` and `tilemap_025` are new-game and world-map screens, and the blocks no traced state reads are marked as such.
- Blocks with `source = master N` move to the 2 MB area when they pack bigger; `source = offset` blocks must pack into the original space.
- The tile numbers and palette bits refer to the tile sheets and palettes the screen loads: new patterns of the game's own tiles
  need no other change; new art is a [graphics] sheet (for the scene pictures `backdrop_00..02`) and a palette table.
- `--check-mods` lists `tilemap: tilemap_019`. Example: `examples/mods/own-backdrop`.

### New unit art

A new class (see "New classes") can have a battle sprite sheet and a map sprite of its own, so it does not have to borrow
the art of an original class (example: `examples/mods/new-class-art`, whose `gen.py` draws both from shapes).

```ini
[sprite_sheet]
id = 50                 ; the new sheet's number: 50..65 (0..49 are the game's own sheets)
file = sheet.png

[map_sprite]
slot = 52               ; the new map sprite's value: 52..61
file = map.png
```

```
id	name	hp	str	agi	int	cha	ali	luk	base_class	palette	sprite	map_sprite
126	ADEPT	200	80	80	80	80	50	50	1	0x43E8	50	52
```

- `[sprite_sheet]`: an indexed or RGB PNG, 128 pixels wide and 64..168 high (a multiple of 8), tiles in the game's order
  (16 per row), like the exported `graphics/battle_sprite_NN.png`. The pixel values 0..15 are colour indices of the unit's
  battle palette (0 is transparent). The sheet is packed and stored in the 2 MB area like a moved graphics block, and the
  loaders find it by its number. The ids are shared by all mods: two mods that define the same id are a conflict that
  `--check-mods` lists (the later mod wins), so pick ids by agreement as for class ids. A mod that defines an id again with
  the same file name replaces it.
- A sheet has the layout of the sheets of the game: a unit is drawn from 16x16 pieces, and a frame of a standing unit is four
  pieces side by side in the sheet (lower left, upper left, lower right, upper right of a 32x32 picture). Export
  `battle_sprite_00.png` (the Fighter) and draw over it to get the layout; `examples/mods/new-class-art/gen.py` writes
  eight such frames. The size must cover the frames the base class's battle animations draw (the sheet of the base class is a
  safe size: 128x64 for a Fighter).
- `[map_sprite]`: a 16x16 PNG, drawn with the colour indices of the map palette of the class's unit. The game's map sprites
  are 50 pictures, value 1..50 in `01:E068` (the `map_sprite` cell holds that value); the values 52..61 are rows of the
  sprite sheet that the original leaves empty, so the PNG is written into the program image there (no pointer changes).
  The values 50 and 51 are used by the game and refused.
- The palette of a new class's battle sprite is its `palette` column (`ramp_a * 1024 + ramp_b * 32 + set`, see "Palettes"):
  colours 2..6 from the first ramp, 7..11 from the second, 12..14 from the set, 1 and 15 fixed. A sheet has no palette of
  its own because the game builds a unit's palette from its class.
- Portrait busts have their own section, `[bust]` (see "New portrait busts").
- Errors name the file: a PNG of the wrong size, an index above 15, an id outside 50..65, or a class row that names a sheet or
  map sprite no mod defines (`classes.tsv:2: sprite 53 is not defined`).

### New portrait busts

A mod can add portrait busts (the pictures above the text box in scenes) next to the game's own. The example is
`examples/mods/new-class-art` (its `gen.py` draws `bust.png` from shapes, and its `events.txt` shows it).

```ini
[bust]
id = 80                 ; the new bust's id: 80..127 (0..76 are the game's own pictures)
file = bust.png         ; 64x64, indexed PNG, at most 16 colours
```

- The PNG is 64x64 pixels, an indexed PNG with at most 16 colours. Its own palette (`PLTE`) is the bust's palette: entry 0 is
  the transparent colour of the picture, entries 1..15 are its colours. There is no separate palette file. Other sizes, RGB
  PNGs, or more than 16 colours are an error.
- A bust is shown by the picture opcodes of event scripts (`show_picture`, `picture_left`, ... in "Events"), which take the id in
  hex: bust 80 is `50`, bust 127 is `7F`. These opcodes are the only place where the game reads a bust id: no table of the
  game (classes, characters, units) holds one, and the status, unit list and recruit screens show no portrait of their own.
  A recruit scene or a dialogue shows a new class's bust by a `[events]` script that uses the id, like any other bust.
- Four busts share a sheet in the game (the id divided by 4), so the ids 80..83 are one added graphics block of 8192 bytes in
  the 2 MB area, 84..87 the next, and so on. A mod can define any of the 48 ids; the game's own busts and their palettes are
  not touched. The palette is written into the portrait palette block of the running game, rows 80..127, where the original
  code copies it from.
- The game draws the left, centre and right slots mirrored and the framed slot (`show_picture_framed`) not mirrored. A PNG is
  the picture as stored (what `graphics/busts/bust_NN.png` shows for the game's own busts); `gen.py` mirrors its drawing so
  that it looks as drawn in the centre slot.
- Two pictures can be on screen at once (the game keeps two slots); showing a third replaces one.
- Ids are shared by all mods: two mods that define the same id are a conflict that `--check-mods` lists (the later mod wins).
  `--check-mods` also lists each bust (`bust: bust 80`).
- Errors name `mod.ini` and the line of the section: an id outside 80..127 (`mod.ini:29: unknown bust id 200`), a PNG that is not
  64x64, not indexed, or has more than 16 colours.

### Portrait colours

`data/base/graphics/bust_palettes.tsv` holds the 77 portrait palettes (row = portrait number + 1,
columns `c0`..`c15`, `#RRGGBB`); portrait N uses row N + 1. `graphics/busts/bust_NN.png` shows
each portrait in its own colours (for reference; to change the pictures edit the
`bust_sheet_NN.png` sheets). A mod lists the cells it changes:

```ini
[bust_palettes]
file = busts.tsv
```

```
id	c1	c2	c3
48	#F80000	#B00000	#700000
```

Row 48 is portrait 47 (`2F`), Warren. The palettes are stored packed; if the packed block grows it
is moved to the 2 MB area automatically.

## Stage maps

The installer exports the map of each of the 30 stages as `data/base/maps/stage_NN.tsv` and a
preview `stage_NN.png` (`maps.ini` lists the sizes). A map is 64 to 128 tiles wide and high; each
cell is a Mode 7 tile number in hex, rows top to bottom. The preview draws the tiles with a fixed
viewing palette, not the game's colours. Copy a file, change cells and add:

```ini
[stage_map]
file = map.tsv
stage = 0
```

The file must have the same width and height as the exported one. Tile numbers are the game's
graphics for that stage (see the preview to pick one). Movement follows the terrain of the tile
you put in a cell (see Terrain). Example: `examples/mods/pond` cuts a pond into stage 0; its
`gen.py` writes the complete map from your own install.

### Terrain

Movement terrain follows the Mode 7 tile under a map cell. The game reads a terrain byte for each
of the four 4x4 quarters of every 8x8 tile, from a table of 768 pool tiles. The installer exports
it as `data/base/maps/terrain.tsv`: row = pool tile number + 1 (`id`), columns `q0`..`q3`, decimal
0..255. The export starts with comment lines naming the values 0..26 (0 light water, 1 dark water,
2 shoals, 3 plains, 4 snowfield, 5 forest, 6 snowy forest, 7 ruins, 8 marsh, 9 mountain, 10 mountain
base, 11 snowy mountain, 12 volcano, 13 cliff, 14 desert, 15 road, 16 snowy road, 17 sky = impassable
for walkers, 18 wall = blocked, 19 town, 20-26 buildings and location markers: leave those alone);
docs/GRAPHICS.md 3.9 grades each name. Values 0..19 are what `terrain_speed` reads. The pool tile of a map cell is its tile number looked up through the
stage's record, so pool tiles 384..399 are the first 16 tiles of stage 0. A mod lists the cells it
changes:

```ini
[terrain]
file = terrain.tsv
```

```
id	q0	q1	q2	q3
385	7	7	7	7
```

The table is stored packed; if it grows it is moved to the 2 MB area automatically.

## Events

Stage events (stage openings, town visits and other scenes) are small scripts that the game runs.
The installer exports all of them as one listing, `data/base/events/events.txt`; see
[EVENTS.md](EVENTS.md) for the opcodes. A mod copies the whole file, edits it and adds:

```ini
[events]
file = events.txt
```

- `region A` / `region B`: the scripts, in storage order. `S88E4:` is a label. Items: `say N`
  (show string N of the stage's dialogue file, `dialogue/NNN.tsv`), `set_flag N`, `if_flag N L`,
  `if_not_flag N L`, `if_stage_flag L`, `show_picture N` (bust or picture above the text; also `_left`, `_right`, `_framed`), `say_ext N`, `jump L`,
  `add_goth N`, `give_item N` / `take_item N`, `recruit N`, `if_has_item N L`, `if_char_in_army N L`, `end`, and `op_XX` with hex
  arguments (every opcode has a name now; `op_XX` still imports). All names are in [EVENTS.md](EVENTS.md), with the
  rest of the vocabulary: `add_alignment`, `add_chaos_frame`, `ask`, `if_choice_zero`, `if_can_recruit`, `begin_battle` and more. Event flags go from 0 to 0x216.
- `tables`: which script runs when. `stage_start 0 S88E4` is the opening of stage 0; `town 3 2 L`
  is the script of town 2 of stage 3. Every entry must stay; point it at any label.
- Scripts may grow as long as each region still fits its original size; the error says how many
  bytes are too many. A full listing can also place scripts in a `region C` (the overflow area, see "Overflow area" below). Branches reach at most 127 bytes forward or 128 back.

Example: the first stage opens with a different line by changing the first `say 1` under `S88E4:`
to `say 5`.

When scripts run: `stage_start` is not a stage start. Its script runs when a unit meets enemy unit `$14` (before that battle),
`town` scripts run when a unit enters a town (EVENTS.md, "When each script runs"). The opening `S88E4` also needs event flag
214. `tests/run_event_check.py` shows the route to see an edited `S88E4` in game.

### Partial form

A mod that changes only a few scripts does not need the whole listing (which is derived from the game),
and two such mods can be combined. A file with `script NAME` sections and no `region` lines is partial:

```
script S88E4            ; replaces the script at S88E4 of the exported listing
    show_picture 10
    say 5
    end

script my_scene B       ; a new script (any name that is not S<hex>); `B` picks region B, default A
    say 6
    end

tables                  ; optional: entries to point at other scripts
town 0 0 my_scene
```

- A file may also hold only `tables` lines, to point entries at existing scripts.
- `script S<addr>` replaces the script that starts at that address in the exported listing (a script runs
  from its label up to the next label that a table names). Other names add a script. A name of the form
  `S<hex>` that does not exist is an error.
- Labels inside a script are local to the file, and branches may target scripts that already exist.
- Lines under `tables` use the same syntax as in the full listing and replace that entry.
- All other scripts and entries are taken from the current image, so later mods win per script.
- Scripts are written back into region A and B. If every changed script fits the space of the old one it
  stays where it was (the rest is padded with `00`), so the `S<addr>` names of the other scripts stay valid
  for the next mod. Otherwise the regions are packed and later scripts move; a mod that names scripts by their old
  address must load before it (lower `priority`). Zero fill at the end of a region counts as
  free space.
- A script that no table entry or branch reaches any more is dropped; a new script needs a table line.
- When the changed scripts do not fit the regions even packed, the new scripts and the ones that grew past their old space move
  to the overflow area (below); every other script stays where it is, and the old space of a script that moved is padded
  with `00`. A script that moves cannot be the target of a branch from another script (a branch reaches 128 bytes at most;
  the error names the label), and it must end by itself: it does not fall through into the next script.
- Errors give `file:line` of the partial file.

`examples/mods/opening-scene` is a partial mod; `examples/mods/more-events` adds a script that does not fit the regions.

#### Overflow area

Regions A and B are full in the unchanged game. Scripts that do not fit them live in **region C**, an overflow area of 7168 bytes
at `07:4400..5FFF` (an address range that is not mapped on the cartridge). It is never part of the image: the engine serves reads
of it while a mod needs it, and the script pointer tables point there, so the script interpreter runs the scripts unchanged. The
`ogre` log says `events: N of 7168 bytes of the overflow area ...` when a mod uses it; without such a mod nothing changes
(no read is answered and the output hash is the unchanged game's). The partial form fills it by itself. A full listing may
carry a `region C` section after `region B` (the listing of a game with overflow scripts has one); it holds labels and items like the
others. More than 7168 bytes is the true limit: the error says how many bytes are too many. Dialogue past block size and a second new
stage are separate limits.

## Ending rules

The game picks the ending (a number 0..12, the n-th entry of the table `special` of the events listing) when the
last story stage is cleared. It scores `key items held + Lord alignment + Chaos Frame` (an 8-bit sum) and then tests
the score, a few classes in the army, the Lord's charisma and sprite flag (docs/CAMPAIGN.md section 4.2). A mod
replaces those tests with an ordered rule list: the first rule whose conditions all hold gives the ending. The
installer exports the original list as `data/base/campaign/endings.tsv`; copy it into your mod and edit it.

```ini
[endings]
file = endings.tsv
```

```
# comments start with #
keys	186,187,188,189,190,191,192,193,194,195,196,197,198,199,7
ending	stage	score_min	score_max	items	classes	sprite	cha_min	cha_max
12	29
0		125		186,187,188,189,190,191,192,193,194,195,196,197,198,199,7	103,99
6		125
8		50
11
```

- `keys` (optional, before the header): the item ids that count 1 each in the score; default is the 15 key items (186
  GRAIL, 187 ARMBAND, 188..199 the twelve gems, 7 BRUNHILD). Up to 32 ids.
- The header names the columns; only `ending` is required and the order is free. An empty cell, or one left out at
  the end of a line, means no condition.
- `ending`: result 0..21. Which scene it shows is the table `special` (`[events]`, `special n LABEL`); numbers
  0..4 use dialogue block 149 and 5 and up block 150.
- `stage`: the stage `$15FC` must equal this (the original uses 29, the last stage, for ending 12).
- `score_min`, `score_max`: inclusive score range, 0..255. `cha_min`, `cha_max`: range of the Lord's charisma.
- `items`: every listed item must be held (in the item slots or carried by a unit), up to 16 ids.
- `classes`: a unit of every listed class id must be in the army, up to 16 ids (class ids, 1..254).
- `sprite`: 0 = the Lord's sprite-sheet flag is 0, 1 = it is not 0.
- The last rule must have no conditions, so that one rule always matches. At most 64 rules.

The file replaces the whole list (rules are evaluated top to bottom, so order matters). A later mod's `[endings]`
replaces an earlier one. Without `[endings]` the original code runs and nothing changes; with it, a native hook
replaces the selector. The unmodified list gives the original result in all 13 cases of `tests/run_ending_check.py`.
An error names the file and line.

## Credits

The staff roll after the ending is text on 32-tile-wide rows; each line of text is two rows (a tile and the tile
$10 higher below it). The installer exports every line it can express as `data/base/campaign/credits.txt`, one line
per pair of rows: row, column, text, separated by tabs.

```ini
[credits]
file = credits.txt
```

```
# row <TAB> col <TAB> text
0	7	OGRE BATTLE REMIX
10	10	THE MOD CREW
```

- `row` is the upper row of the pair (even, as exported). `col` is 1..31 (column 0 holds the page marker).
- Text: letters A-Z (lower case is turned into upper case), space, `'` and `.`. `{HHHH}` is a raw tile word (the
  tile above; the tile below is that plus $10), used by the export for the rare other glyph.
- A listed row is replaced whole; rows the mod does not list keep their text. A blank pair can take a new line
  (rows 154 and up are the logo; pairs the export marks "not text" are graphics and Japanese lines and are refused).
- The text must fit the 32 columns. The scroll speed and page breaks are not changed. If the new text compresses
  worse than the old, the block is moved to the 2 MB area automatically.

## Songs

The installer exports the 20 songs as `data/base/audio/songs/song_NN.txt`, a text listing of the
game's sequence data (Nintendo's N-SPC format; details in [AUDIO.md](AUDIO.md)). Song 0 is the
title music, song 4 the first stage map, song 12 the first battle. Copy a file into a mod, edit it
and add:

```ini
[song]
file = title.txt
song = 0
```

The listing has one item per line, in the order they are stored:

- `base 3400` (keep it), `lists L3403 ...`: the phrase lists the game can start (it picks one).
- `L3403:` a label. Labels are names for positions; rename them or add new ones freely.
- Phrase list: `pattern L340B` plays a pattern, `repeat NN L...` / `jump FF L...` loop, `end`.
- `tracks L341B L3464 ... -`: a pattern, the tracks of the 8 channels (`-` = silent).
- Track: `len 30` sets the note length in ticks (hex), `len 30 7D` also the quantize/velocity byte;
  `note c4` (`c`, `c+`, `d`, ... `b`, octave 1..6), `tie`, `rest`, `perc N`, commands such as
  `instrument 05`, `volume B4`, `pan 0A`, `tempo 25`, `transpose 00`, `call L359E 01` (play a
  subroutine track N times) and `end`. Arguments are hex.
- `db 00 00`: bytes no item uses; keep them where they are.

Exported files assemble back to the original bytes. A song may grow up to 7168 bytes; if it no
longer fits in its old place it is moved to the 2 MB area automatically. Instrument numbers refer
to the `instruments` table.

**Added songs.** `song = 33`..`36` adds a song instead of replacing one: up to four, added in order (33 first; `song` 20..32 and
above 36 are errors). They have the upload ids 37..40, the first free ids after the game's 37 (song number + 4). The listing format and
the size limit are the same; the block goes to the 2 MB area and the game's loader serves them for ids 37..40 (a native hook, only
present when a mod adds a song). `scene_music` and `music_menu` rows (`upload` 37..40), and a new stage's `music = 37 <head>`,
play them; all original songs play as before. An upload id above 36 is an error naming the file and line unless the same mod
(any section order) has `[song]` sections up to that song; the added songs must come from the same mod as the rows that name
them. Each must fit before the sound RAM a placed sample uses (see AUDIO.md 2b). Example: `new-song`.

### Sound effects

The installer exports every sound effect as one file, `data/base/audio/sfx.txt`, in the song listing format
(see [AUDIO.md](AUDIO.md) section 5): `sfx 68 L2B98` says that effect 68 is the record at `L2B98`, `record L2B9C ...`
lists the up to 4 tracks (one per voice) of an effect, and the tracks use the song commands (`instrument NN` picks a
`sfx_instruments` row). `flag_call` and `pan_flag` are the two commands that depend on the request flag. Copy the file
into a mod, edit it and add `[sfx]` / `file = sfx.txt`. The text must stay within the original 5383 bytes (the sound
driver's data block cannot grow); ids you leave out are silent. Use a cold start to hear a change (a save state keeps the old
driver data).

## Samples

The installer exports the 49 instrument samples as `data/base/audio/samples/<name>.wav` (16-bit
mono, 32000 Hz) and lists them in `data/base/audio/samples.ini`: where each is stored, its size
(`bytes`, `samples`), its loop start in samples (`loop`, or `none` for a one-shot sound) and the
directory slots (instruments) that use it. `s00`..`s82` are always loaded; `swap0`..`swap6` are
alternatives the game loads into slot 60. See [AUDIO.md](AUDIO.md).

```ini
[sample]
file = horn.wav
name = s02
loop = 512      ; optional: loop start in samples, a multiple of 16
```

- The WAV may be 8- or 16-bit PCM, mono or stereo (mixed to mono). It is not resampled: the game
  plays it at the pitch of the original sample, so use the exported WAV's rate and pitch as a guide.
- A replacement up to `samples` in `samples.ini` (rounded up to 16) is written over the original. A
  shorter one is fine. A longer one is placed in free sound RAM and the directory entries of the
  sample point there: sound RAM has 984 spare bytes in four ranges, the largest 588 bytes (65
  BRR blocks, 1040 samples, about 33 ms), so a sample can grow by at most that much and all growing
  samples of all mods share it (docs/AUDIO.md 2b). When it fits nowhere the error names the
  `mod.ini` line, the file and how many bytes are free. A second mod that replaces the same sample
  can use the length the first left, or move it again. The slot 60 samples `swap0`..`swap6` cannot
  grow (they are uploaded with their own directory entry), and a song mod that is long enough to
  reach a placed sample is refused.
- Without `loop`, a looping sample keeps its loop start and a one-shot stays a one-shot.
- At start the WAV is converted to the SNES sample format (BRR) and written in place.

### Tuning a replacement sample

The game plays every instrument sample at a rate set by the note and the instrument's `pitch` (tables `instruments` and
`sfx_instruments`, see [AUDIO.md](AUDIO.md) 2a): the DSP plays `raw >> (5 - octave)` / 4096 times the stored rate, with
`raw = semitone word * pitch / 256`. Double `pitch` and every note sounds an octave higher; the notes of a song keep their
spacing. So the pitch byte is a property of the sample's own tone. To keep a replacement in tune with the song, scale the
record's pitch by the ratio of the tones (the frequency one loop cycle has in the 32000 Hz WAV):

```
new pitch = old pitch * old tone Hz / new tone Hz
```

Example: the exported sample of an instrument loops over one cycle of 128 samples, 32000 / 128 = 250 Hz, and the instrument has
`pitch` 976. Your new WAV holds one cycle of 100 samples, 32000 / 100 = 320 Hz. New pitch = 976 * 250 / 320 = 762.5, so 763.
Put it in a table mod, row = instrument number + 1:

```
id	pitch
9	763
```

`tools/pitch.py tune 976 250 320` prints 763, and `tools/pitch.py note c6 763` the DSP value of a note. Keep the result
below 65536 (a u16), and note that the DSP value of the highest notes must stay under 16383 (`$3FFF`) or the sound is clipped.

## Examples

`examples/mods/` in the source tree:

- `hardy-fighters`: raises base HP and HP growth of classes 1 and 2.
- `bargain-potions`: lowers the stored value of items 165 and 166.
- `tutorial-chat`: rewrites two tutorial lines of dialogue block 117 (own text).
- `fort-warren`: relabels the first world-map location as FORT WARREN.
- `opening-scene`: partial events file that replaces the opening script of stage 0.
- `ending-rules`: the top ending band needs score 200 (`[endings]`) and two credits lines change (`[credits]`).
- `ending-twist`: new title and closing line in ending block 150, and `special 8` (the "hero is killed" ending) runs the "hero leaves" script (docs/CAMPAIGN.md section 4).
- `recolor-fighters`: pink Fighter with another sprite sheet (`class_palette`, `class_sprite`, `pal_unit_ramps`).
- `new-attack`: a new attack code 103 with its own name that plays the effect of ICECLOUD (`[attacks]`).
- `long-attack-names`: names longer than the original block holds, kept in the added area (`attack_names`).
- `rename-icecloud`: the Lord's ICECLOUD shows as GLACIER in the battle name box (`attack_names`).
- `weak-physical`: physical attacks use the fire resistance column (`attack_element`).
- `focus-fire`: spell pattern targets only position 4 (`target_pattern`).
- `heavy-hands`: +30 base damage in the normal battle mode (`damage_base`).
- `plain-icecloud`: ICECLOUD without its ice animation (`effect_handler`).
- `wizard-as-fighter`: class 108 uses Fighter's palette and class data (`class_remap`).
- `new-class`: adds class 126, ZOLA, with its own stats and palette on the Fighter's data (`classes`).
- `new-class-art`: adds class 126, ADEPT, with its own battle sprite sheet, map sprite and portrait bust (`[sprite_sheet]`, `[map_sprite]`, `[bust]`; `gen.py` draws them from shapes; its script shows the bust).
- `triple-strike`: Fighters attack three times in the front row (`classes` front_count).
- `plain-wise-man`: the Wise Man casts only the plain attack (`random_spell`).
- `stage-song`: stage 0 plays the music of type 2 stages (`stage_music_type`).
- `chaos-gate-stage0`: object 0 of stage 0 becomes a Chaos Gate with code `$C3` (`map_objects`).
- `slow-marsh`: movement type 2 is slow on terrain 0 and 1 (`terrain_speed`).
- `blocked-shore`: stage 0's meadow and coast tiles get terrain 17 (`[terrain]`); the Lord cannot be sent onto them.
- `pond`: a pond on stage 0's map (`[stage_map]`); `gen.py` reads your install and writes the complete map file.
- `sharp-attack`: instrument 8 gets a sharper attack (`instruments`).
- `palette-tweaks`: small changes in `pal_terrain`, `pal_battle_ui`, `pal_tarot`, `pal_unit_sets`, `pal_mode7`, `pal_effect` and `[bust_palettes]`.
- `synth-horn`: `[sample]` replacement; `gen.py` synthesizes the WAV.
- `own-backdrop`: `[tilemap]` replacement of the battle screen layout (`tilemap_021`) and the first battle's floor (`tilemap_019`); `gen.py` writes the cells.
- `own-intro-tiles`: `[graphics]` replacement at the block's size; `gen.py` draws the PNG.
- `little-tune`: `[song]` with an original tune in the listing format.
- `new-song`: `[song]` 33 and 34 add songs with upload ids 37 and 38; `scene_music` row 2 plays the first at the title screen.

- `sfx-retune`: `[sfx]` with effect 68 (menu confirm) a fifth higher; `gen.py` reads your install's `sfx.txt`.

Every example has a `README.md` saying what it changes and how to see it. All are written from scratch and
contain no game data. Mods with `gen.py` need `python3 gen.py <file>` run once (see the README).
`tests/run_example_mods.py` (CTest `example_mods`) checks them all; with `OGRE_TEST_INSTALL` set it applies
each one and runs 300 frames headless.

## Limits

**Saves.** The game's own save (`user/ogre.srm`) keeps the original layout, so it stays compatible with emulator saves. The state a mod adds that must survive a save (so far the clear flags of the new stages and the number of the stage being played) goes into a sidecar file next to it, `user/ogre.srm.mods` (OGRE-129): a text file, first line `ogre-mods 1`, then lines `slot N name value` (N = 0..2 is the game's save slot, `name` for example `new_stage.30.cleared`). It is written when the game saves a slot and read when the game loads it. Without mods nothing is written; an `.srm` from an emulator loads as it is. Copy the `.mods` file together with the `.srm`: a save loaded without it has no new-stage progress. The file is keyed by slot only, so an `.srm` taken from elsewhere next to an old `.mods` file shows the old progress. A save made before the sidecar existed (progress inside the `.srm`) loads with the same progress; the next save moves it into the sidecar. The number of saved bits no longer limits how many stages a mod can add.

Tables have the sizes of the original game. Items (ids 201..254, see "New items"), template classes (ids 126..254, see "New classes") and seven stages (ids 30 to 36, see "New stages") can be added.
Every event opcode has a name (see EVENTS.md). Songs, instruments and instrument samples are. Only the palettes listed under "Palettes" can be edited. Stage dialogue can be edited, but not
added to beyond the size limit above. Graphics can be replaced but keep their size, except that new battle sprite sheets (16) and map sprites (10) can be added for new classes (see "New unit art") and 48 portrait busts (see "New portrait busts"). Both are tracked in
[ROADMAP.md](ROADMAP.md) (Milestone 4).
