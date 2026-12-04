# Per-class and per-item tables: feasibility of adding rows (OGRE-41)

Research only. Question: can a mod add classes (today 125) and items (today 200)? Short
answer: not by growing the tables in place; see "Recommendation".

All addresses are `bank:address` (LoROM; file offset = bank * 0x8000 + (address - 0x8000)).
Table bases come from `src/res/schemas.c`. The ROM is 0x180000 bytes (banks 00-2F).

## How references were found

| Tag | Method | Strength |
|---|---|---|
| S | Static: aligned disassembly (`tools/ops65816.py`) of ~31,400 instructions, swept linearly from every block start in `coverage/coverage.txt` (with M/X tracking), matching abs / abs,X / abs,Y / long / long,X operands and 16-bit immediates against each table range (-6 .. +size+2) | Aligned, but coverage only holds block entries that were recompiled, so code never recorded is missed |
| R | Raw byte pattern: `opcode lo hi` (abs) and `opcode lo hi bank` (long) searched at every byte offset of the code banks (00-07, 09, 0C, 10), operand within base-3..base+3 (long: anywhere in the table) | Catches code the sweep missed, but may be data that looks like code. Bank 0C hits are mostly noise and are not listed. A bank-0 `abs` match cannot be tied to a table without knowing DBR |
| D | Dynamic: `OGRE_WATCH` build, `--watch BBAAAA-BBAAAA`, run with `--interp` from `ogre.state`, `stage0-start.state`, `worldmap.state` plus 8 fuzz-script seeds x 14,000 frames (`tools/fuzzscript.py`), logging the PC of every read | Proves a read happens and which code does it, also for computed pointers |

How tables are indexed: ids are 1-based, so code addresses `base - 1 + id` (byte tables) or
`base - 2 + 2*id` (word tables). Many "base-1" hits are therefore the end of the previous
table, not a separate reference. Wherever a word says "reads the first byte of a table" it
means base - 1.

A reference is **abs** (16-bit operand, bank comes from DBR; table must stay in the code's
bank, normally the same bank), **long** (24-bit operand; the table can move to any bank by
patching 3 bytes in place) or **computed** (a pointer built in direct page or read from a
pointer table; only D finds those).

Not exercised by any dynamic scenario: items (names, value, stats), shops, `class_sprite`
second table. Those entries are S/R only. Fuzzing reached stat creation, class change, battle
and the unit screens.

## Free space

Runs of `00`/`FF` of at least 40 bytes, per bank (`tools/` scratch scan, not committed):

| Bank | Result |
|---|---|
| 01 | one 42-byte run (`E4F9`) |
| 02 | two ~42-byte runs (`FE99`, `FF62`) |
| 03 | none above 40 bytes (26 bytes total) |
| 04 | none above 40 bytes |
| 07 | seven runs of 42-85 bytes, mostly inside the item stat columns (`C84D`, `C8D1`, `C934`, ...): zero rows of the tables, not free |
| 09 | 2,763 bytes in 29 runs; of the 17 runs of 40+ bytes, 15 were read in the fuzz runs (data tables, not free). Only `B8EE` (192) and `BAEB` (195) were never read (see note) |
| 0A, 0B, 10 | many zero runs; the 0A and most 0B ones were read under the fuzz runs (data windows); bank 10 was not tested. `0B:8C3B`, `0B:8C9F`, `0B:9BFD`, `0B:9CFF` were not read |
| 11 and up | none |

Note: "never read" in about 14,000 frames of fuzzing is not proof; it is only a place to
start. In total, at most a few hundred bytes of plausible free space exist outside banks
that need it. The class stat block alone is 2.3 KB and the item stat block 1.1 KB. **No table
can grow in place in its bank.** Moving a table to another bank needs the 2 MB image (the
mod system already relocates dialogue, graphics and songs into one) and either long-addressed
readers or a patch per abs reader.

## Class tables (125 ids; growth columns 101 rows)

Class ids are bytes. Per-level columns have 101 rows because class ids >= 102 have no
level-up growth. At unit creation (`03:ECA9`) a class id >= `$66` is remapped through a
24-byte byte table at `03:EAD4` (`CMP #$66 / SBC #$66 / TAY / LDA $EAD4,Y`) to the class
whose stats are used (value kept in WRAM `$085A,X`). It is exposed as `class_remap` (OGRE-45), see
"Remap table 03:EAD4" below. Ids >= `$7B` (123..125) are the Lord classes (guess; the table sends 123 and 124 to
class 101 DRAGOON and 125 to class 70 DEVIL, so the label is doubtful).

### Group 1: bank 03 stat block, `03:EF91 .. 03:F8FF`

Contiguous, back to back, no padding. The hp column is `u16` (250 bytes); the rest are bytes.

| Table (schema column) | Base | Bytes |
|---|---|---|
| hp | 03:EF91 | 250 |
| hp_per_level | 03:F08B | 101 |
| str / str_per_level | 03:F0F0 / F16D | 125 / 101 |
| agi / agi_per_level | 03:F1D2 / F24F | 125 / 101 |
| int / int_per_level | 03:F2B4 / F331 | 125 / 101 |
| cha, ali, luk | 03:F396, F413, F490 | 125 each |
| attack counts (`front_count` / `back_count`, one byte), attack_front, attack_back | 03:F50D, F572, F5D7 | 101 each |
| compatibility | 03:F63C | 101 |
| res_physical, fire, cold, lightning, black, white | 03:F6A1, F706, F76B, F7D0, F835, F89A | 101 each |

References (code-address of the instruction; instruction start):

- abs,Y into bank 03 (all D-confirmed): the unit creation routine `03:ECE8..EF66`
  (cha `ECE8`, ali `ECEF`, luk `ECF6`, res `ECFD/ED04/ED0B/ED12/ED19/ED20`, hp `ED9F`, `EE1F`,
  hp_lv `EE07`, str `ED69/EDBF`, str_lv `EDB6`, agi `ED70/EDDA`, agi_lv `EDD1`, int `ED77/EDF5`,
  int_lv `EDEC`, cha/ali/luk again `ED82/ED89/ED90`, atk_counts `EF66`). Also `03:82A5` (ali),
  `03:878E` (luk), `03:B9EC/B9F3` (luk/ali), `03:BC33/BC97` (luk), `03:DA2C` (cha), `03:8DCB/8DDA/8DFA`
  (compat; D for `8DCB`), `03:DA31/DA65` (compat; S).
- abs,Y / abs,X from other banks that look like readers of the same data (S/R, D for `04:BB8C..BBAF`):
  `04:BACA..BB2F` (level-up), `04:BB8C..BBAF` (res_*), `01:83F3` (hp_lv).
  Bank-4 `EOR absx $F412` repeated at `04:9077 .. 04:A63A` (10 sites) also matches `ali-1`;
  the pattern is regular (looks like per-stage code or a data table that mimics code), not D-confirmed.
- long,X: `06:BFB3/BFCB/BFE3/BFFB/C013/C02B` (str, agi, int, cha, ali, luk, bank-06 stat copy loop,
  one `CPY #123` guard), `06:A69A` (cha), `03:EE20` (long STA), `03:879E`, `04:D64B`, `05:9132`,
  `02:B9A5/D217` (atk_counts; D `02:B9A5`), `00:8107`, `03:8510/8516`, `05:8762`,
  `06:862C/8640/A6A2/A6B1` (compat; D for `03:8510`, `05:8762`, `06:862C/8640`), `04:BC8F..BCB2`
  and `06:836C..83A8` (res_*; D for the `06:` reads of compat/res via pointers).
- computed: `03:8AE9` `LDA ($0A),Y` (atk_front/back, D), `03:C0DC` and `03:DD3E` (`LDA [dp],Y`, D hits on res tables), `03:8F92` (D). The pointers are
  probably set up by the `06:836C..83A8` loads; not traced.

Count: ~45 abs sites (mostly bank 03) plus ~35 long sites; the 10 bank-4 `EOR` sites are doubtful.

### Group 2: bank 02, `02:FD35 .. 02:FFF7`

| Table | Base | Bytes |
|---|---|---|
| movement | 02:FD35 | 101 |
| weight | 02:FD9A | 101 |
| cost (u16) | 02:FDFF | 202 |
| cost_per_level (u16) | 02:FEC9 | 202 |
| leader | 02:FF93 | 101 |

- movement: long `02:B974`, `02:D1E6`, `05:CFAE`, `05:CFBA` (D). weight: long `05:CF9F` (D).
- cost: long `03:ED4E` (D); cost_per_level: long `03:ED38` (D), `04:BAE8`. `00:9045 ..`, `09:BAD9`, `09:C1EE` are
  abs matches of `$FE00/$FE01` whose bank is not tied to bank 02 (likely not table reads).
- leader: abs in bank 02 `02:957C 9A12 A282 A484 A58D B98E BFC6 D200 DE4C E2CD`
  (D: `A282`, `B98E`) and long `09:949B 94E8 96EB` (D). 10 abs + 3 long.
- Free space around: 113 bytes in bank 02 (`FE99+42`, `FF62+43`).

### Group 3: bank 09, promotion / recruit data

| Table | Base | Bytes |
|---|---|---|
| req_level | 09:AED4 | 77 |
| req_ali_min / req_ali_max | 09:AF21 / AF6E | 77 each |
| req_cha_min | 09:AFBB | 77 |
| class_change pointer table | 09:AD4C | 202 (word per class) |
| class_change lists | 09:AE16 .. AED3 | 174 |
| recruit pointer table | 09:ABC2 | 208 (word per row) |
| recruit lists | 09:AC92 .. AD4B | 186 |

All readers are long except two abs sites in bank 09 (`09:AE11/AE13` inside the lists block):

- req_*: long `02:998F/999F/99A5/9997`, `02:DDBD/DDCD/DDD3/DDC5`, `09:9620/9630/9636/9628` (D: `09:9620..963A`,
  3,000+ reads). 5 abs `req_cha_min` matches (`00:BCC9`, `02:85A3`, `03:DB01`, `05:B812/B852`) are unverified (DBR unknown, no dynamic hit); probably other data.
- class_change ptrs: long `02:996A`, `02:DD97`, `09:95FD` (D); lists are read through the 16-bit pointer, so
  they must stay in the same bank as the reader's DBR (D: `09:9608`, `02:997A`).
- recruit ptrs: long `02:89B0` (S/R, not D). The `01:C041` abs match is data (ROM bytes there are not code), not a reader. Recruit lists reached through the pointer (`09:ABC3`).
  Meaning (verified in game, OGRE-96): row = class of the recruiting unit (ids 1..101 row = id, Lords 123..125 rows 102..104, Witch row 104); the list is the class ids the Recruit screen (`02:880D`, list builder `02:894E`) offers for the new unit, whose level is the recruiter's - 2 (min 1). Test `recruit`.
- Bank 09 has no confirmed free space beside the two unread runs.

### Group 4: bank 01, palette and sprite

| Table | Base | Bytes |
|---|---|---|
| class_palette (u16 per class) | 01:E523 | 250 |
| class_sprite (byte per class) | 01:E358 (read as `E357 + id`) | 125 |
| attack_names code list | 01:E3BD | 54 bytes + FF terminator, see "Attack name list 01:E3BD" below (OGRE-45) |

- class_palette: long `01:F68A`, `03:85AF` (D). 2 sites, both long.
- class_sprite: long `01:F2E8`, `01:F5B9`, `03:8957`, `03:DFE1` (D: `03:8957`, `03:DFE1`) and `03:9273`
  (`$E3BD`, D). `0C:A313` abs is probably noise. 4-5 sites, all long.
- `class_sprite` covers 101 rows (ids 1..101). `01:E357 + id` for id >= 102 lands on the `01:E3BD` list, not on sheets
  (verified code: the list starts exactly at `E357 + 0x66`; verified game: no read of `01:E3BD..E3D4` by the sheet
  loaders `03:8957` / `01:F2E8` in about 30,000 fuzzed frames from three states). Earlier text about sheets above 49
  for classes 117+ was this overlap. Sheet loaders reach only ids < 102 (the unit's effective class is `$085A,X`).
- Which sheet a class gets (values 0..49 = `battle_sprite_NN`) also depends on sheets in the graphics master table:
  a new class with a new look needs a new sheet (`[graphics]` mod section handles relocation).

### Group 5: class names, bank 11

Pointer table `11:BA2F` (250 bytes, 16-bit pointers), text `11:BB29 .. 11:BECC` (932 bytes). Readers:
10 long sites for the pointer table (`01:F592`, `02:8731 87ED 89E1 99EA B95E D1B7 DE10`, `06:9D71 A810`; D: `02:B95E`) and the
text is read through the pointer by `00:E15C`, `00:E254`, `00:F46F` (D) with the last byte bound `$BECC`
checked at `03:C6C6`, `03:EE5A` (long, S/R). Pointers are 16-bit, so the **text must stay in bank 11**; the
pointer table itself can move. Bank 11 holds the character-name table (`names`, `11:8000`) just before it;
there are no free runs.

## Item tables (200 ids; stat columns 100 rows)

Item ids are bytes in the unit record (`$157E,X`, `$FF` means none), so up to 254 ids fit a byte.
Equipment stat columns have 100 rows (ids 1..100), so ids 101..200 only have name and value. The "equipment" test is
`06:8D6F` and `09:9822`: `CMP #$65 / BCC` on the item id of the slot (verified game: item 201 gives "This item cannot
be equipped." until the overlay lifts it). `03:8228 CPX #$64` is **not** an item guard: it bounds the unit slot index
(`$0E81,X`), found out in OGRE-48; the stat copy (`03:8233`, `03:8241`) then reads `07:C7A2 + id` for any id.

| Table | Base | Bytes |
|---|---|---|
| name pointers (word) | 07:BD46 (read as `BD44 + 2*id`) | 400 |
| name text | 07:BED6 .. C478 | 1,442 |
| value (u16) | 07:C612 (read as `C610 + 2*id`) | 400 |
| str, int (s8) | 07:C7A3, C808 | 100 each |
| res_physical, fire, cold, lightning, black, white (s8) | 07:C86D, C8D2, C937, C99C, CA01, CA66 | 100 each |
| shops (5 bytes per stage) | 07:CACA | 145 |

All bank 07; there is no free space (zero runs are table rows).

- Not in the schema: `07:C518`, one byte per id (item type, 0..12: weapon, armor, ... 12 = plain item), read as
  `C518 + id` by `02:8BD6`, `05:9C69` and `06:877E`; the value indexes a name list through `06:806B`. Exposed to mods
  only for new items (column `type`).
- name pointers: long `02:8BBA 8F2A 8F5F 8F83 8FC9 8FFE`, `05:8C01 9C81 C030 C0E0`, `06:8768 8F7E 8F92`,
  `09:9B54 9B68` (15 long sites, S/R); abs `05:BCF6 BCFA BCFE BD02` (4 abs sites, `05:BD08` D-nearby). `02:8BAF`
  shows the item byte test (`CMP #$FF`) before the lookup. Pointers are 16-bit: text must stay in bank 07.
  `05:8A3E/8B60/8ED1` read the end of the name text (`C479`).
- value: long `05:9D24`, `05:9D9C`, `06:8FED`; abs `09:9A2C`. (S/R)
- str, int: long `03:8233 / 8241` and `06:87B5 / 87D7` (S/R, not D).
- res_*: long `06:8F17 .. 8F35` (loads all six at once into direct page; S/R, not D).
- shops: long `05:9C56` (1 site, S/R). Shop item bytes are item ids (no bound found).
- No explicit "id < 201" bound was found. The only compares seen are the `CPX #$64` stat guard, `CMP #$FF` empty
  slot checks, and `CMP #100` at `03:BC41` (name-pointer neighbourhood).

## Class overlay (OGRE-52): classes 126..254, phase 1 (template classes)

Done as planned in "Plan: adding classes" (block hooks, no address overlay). Without new classes no hook is registered
and no read is special: the image and the per-frame hash are the same as before (checked: `--hash` over 600 frames,
`--no-mods`, in `--interp` and recompiled). A new class has its own name, base stats and optional palette; all else comes
from `base_class` (1..101) through `$085A`, like the templates 102..125.

- `src/res/classext.c` holds the rows (`g_classext`). `mod.c` splits the `classes` TSV of a mod: rows above 125 go to it
  (every other row is encoded as before, the columns `base_class`, `name_kind`, `palette`, `flags` are cut out). Ids must
  be consecutive from 126. Other class columns have no value for a new class; a value in one is an error.
- `src/core/classov.c` hooks (all on block entries that exist in the recompiled build and in `--interp`; a hook checks the
  unit's raw class `$07BA,X` and returns 0 for anything else, so the original block runs):

| Hook | What the original does | What the hook does for a new class |
|---|---|---|
| `03:ECA9` (m1 x1) | `CMP #$66`, remap through the 24-byte table `03:EAD4` | `$085A,X` = `base_class` (continue at `03:ECB4`). The 8-bit `SBC #$66 / TAY` would index past the table |
| `03:ECDB` (m1 x1) and `03:ED60` (m1 x1) | slots below 100 run `03:ECDB..ED5E` (effective-class cha/ali/luk and resistances) and fall through into `ED60` with no block entry; slots from 100 jump to `ED60`. `ED60..EDA8`: base stats of ids >= 82 by raw id (tables abut growth columns) | `ECDB` runs the original straight-line code through the interpreter up to `ED60`, then both write str/agi/int (`7E:F24C F2EC F38C`), cha/ali/luk (`7E:F42C`, `0C1A`, `7E:F490`, slots < 100 only), hp (`0ADA/099A`) from the row and continue at `03:EE2F` with M=0 X=0 |
| `03:EE41` (m0 x0) | name routine after its random call; `11:BECC + id` is the name kind (< 3 random pool, 3 `$07A4`, > 3 row `id - $52 + $672` of the 1694 names) | for a new class runs the restores up to `EE55`, then goes to `EE82` (kind 0..2) or `EE6C` (kind 4; the original computes row `1568 + id`) |
| `03:EE8C` (m0 x0) | `LDA long 11:8000,X` (pointer word of the row) | rows 1694..1822 (ids 126..254): A = pointer into the name text window, continue at `EE94` |
| `02:897C` (m1 x0) | recruit list row: raw id >= `$7B` gives row `id - $15`, so ids >= 126 read past the 208-byte pointer table | the row of `base_class`; the block's `STA $03A6` is done, continue at `02:89AB` |
| `03:85A7` (m1 x0) | battle unit palette: `LDA long 01:E523,X` (index `2 * (class - 1)`, 8-bit `DEC/ASL`) | only for the caller `03:857C` (return address `857E` on the stack, X = unit slot) and a class with a palette: A = the palette word, continue at `85B3`. Other callers pass fixed classes |

- **Name text**: the game prints names through a bank 11 pointer. Bank 11 is full (no free run of 32 bytes), but
  `11:6000..7FFF` (and `91:`) is unmapped on the cartridge, so `mmio_read` serves the names of the new classes there
  (`classov_text_try`, up to 8 KB; names are 1..12 bytes). A name pointer is `6000 + offset`; it lives in `$0C7E,X` and
  save states like any other name pointer. The unit's name is the `name` column; the class label shown next to it
  (status screen: ZOLA / FIGHTER) is the base class's name.
- Name dedupe at `04:DC77` (units in slots < 100 with the same name pointer fail the name routine, as for the templates
  102..125 whose pointer is fixed): two units of one new class in the army are the same case as two units of a template.
- `$085A,X` is below 102, so growth, resistances, movement, weight, cost, leader, attacks, change list, sprite sheet and
  map sprite are the base class's. A new class's level-up uses the base class's growth.
- Test hooks: `--force-class SLOT=CLASS` (platform) sets the class at unit creation (`03:EC5F`, class in the high byte of A).
- **In game** (stage 0 of a new game, slot 0 forced to class 126 with `examples/mods/new-class`): the status screen shows
  the new name and base stats (hp, str, agi, int, cha, ali, luk; they are shifted a little by the tarot answers of the
  new game); in a battle a unit with the palette word shows the new colours.

## Class overlay phase 2 (OGRE-56): menus, Change Class, own data

All hooks are in `src/core/classov.c`; with no new class none is registered. A hook that has to run part of a block first
uses `interp_one()` (same code in the recompiled build and in `--interp`), so both give the same hashes (checked over 700
frames of a Change Class session, mod active: interp build, `--interp` of the recompiled build and the recompiled build all
equal; `--no-mods` hash unchanged). Block entries do not have to be in the recompiled set: the interpreter splits blocks at
the same terminators.

| Where | What the original does | What the hook does for a new class |
|---|---|---|
| name pointer readers `02:872B`, `02:87E7`, `02:89DB` (routines, A = id), `02:99DB`, `02:DE01` (Change Class list line and confirm text), `06:9D68`, `06:A803` | `DEC / ASL / TAX / REP #$20 / LDA long 11:BA2F,X`: 8-bit `ASL`, so ids from 129 wrap | run to the `DEC`, then A = the name pointer in the name window (`11:6000`), X and carry as the 8-bit ASL would leave them, continue after the `LDA` |
| `02:B93E`, `02:D198` (status label, unit list line) | label from `$085A,X` | the label of the raw class `$07BA,X` when that is a new class |
| `02:9988`, `02:DDB6`, `09:9619` (candidate check, A = id from a list) | reads `req_*` rows `09:AED4 + id - 1` | the mod's `req_*` row; add the id to `$0390,Y`; return (RTS) |
| `02:9982`, `02:DDAF`, `09:9610` (end of the candidate list) | store the 0 terminator | first add the new classes whose `change_from` has the unit's `$085A`, if they meet the requirements, not yet listed (the list has 22 places) |
| `02:9A0C`, `02:DE46` | `$FF93,X` byte per class (X = chosen id - 1) | the byte of `base_class` |
| `02:9A5C`, `02:DE6F` (commit) | `$085A,X = $038B` | `$085A = base_class`, `$07BA = id` for a new class; a unit that leaves a new class gets `$085A = $07BA = id` |
| `04:BAC9`, `04:BB08`, `04:BB1B`, `04:BB2E` (level-up, after the random call) | `ADC` of hp / str / agi / int growth `03:F08A,Y` etc. | the own growth value from the mod row (only for a class with that column) |
| `04:BB80`, `04:BB88` (per-slot resistance copy), and `03:ECDB` (creation) | 6 columns `03:F6A0..F899` by `$085A` to `7E:F621 + 100 * kind + slot` | the own values for a class with any `res_*`, else the base class's |

- Source: `src/res/classext.c` reads `change_from`, `req_*`, growth and resistance columns of new rows (they are the
  names of the regular columns, so a regular row's cells are passed on to `table_encode` as before).
- Class check `$FF93` and the other readers by raw id are not touched. Name dedupe `04:DC77` (two units of one new class
  have the same name pointer) is the case of the templates 102..125 and was not changed.
- A new schema `characters` (`05:E7AD`, 18 records x 8 bytes, columns `level class level2 class2 level3 class3 formation stance`, OGRE-100)
  lets a mod name a new class in a `recruit N` record; all 8 bytes are decoded (see "characters record" below). Events: a partial events file replacing `S88E4` with `recruit 01` did not run from
  `stage0-start.state`; the cause is in the OGRE-61 section below (the opening is not a script of the stage start).
- In game (new game, army organise screen, slot 2 Fighter, `examples/mods/new-class`): the Change Class list shows ZOLA
  (level 2 unit; Knight and others need a higher level), the confirm box says "This character will become a ZOLA. Is that
  OK?", after YES `$07BA` = 126 and `$085A` = 1, the status screen shows ZOLA as the class label. With `--force-class
  0=126` at creation the fire resistance array (`7E:F685`) of slot 0 is 90 (own value) and physical is 44 (Fighter).
  Own growth was seen in game in OGRE-61 (below).
- Not covered by phase 2: movement, cost, weight (phase 3 below), attacks of a new class (base class), the class viewer
  scene (`01:F4D0`, below), graphics of a new look.

## characters record (OGRE-100)

The 8-byte record of `recruit N` (`05:E7AD`, 18 records) is read by `05:8299` with Y = record. It makes a working record of five
(class, level, position) triples at `$00..$0E` and `03:EB83` creates the squad from it (`03:EC06` per unit).

| Byte | Column | Meaning | Grade |
|---|---|---|---|
| 0 | `level` | level of the leader, `$00..$02` triple 1 (level byte `$01`), stored at `$F148,slot` | verified (game: level 9 gives `$F148` 9) |
| 1 | `class` | class id of the leader (`$00`), `$07BA,slot` | verified (game) |
| 2 | `level2` | level of unit 2 (`$04`) | verified (game: 7 gives `$F148` 7) |
| 3 | `class2` | class of unit 2 (`$03`); `FF` makes the class 0, no unit | verified (game: class 5 in slots 6 and 8) |
| 4, 5 | `level3`, `class3` | level and class of unit 3 (`$07`, `$06`) | verified (game: class 7 level 8 in slots 7 and 9) |
| 6 | `formation` | index of the 7-byte template at `05:E83D` (`7 * b6`): bytes 0, 1, 4 = places of units 1..3; byte 2 = place of unit 4 and byte 3 = place of unit 5; a byte >= 0 makes the unit a copy of unit 2, a negative byte makes it a copy of unit 3 with the place from byte 6 (unit 4) or 5 (unit 5) | verified (game: template 3 gives places 2 0 6 4 8 and copies of unit 2 and 3; template 0 gives 8 6 0 4 2 and three units 3) |
| 7 | `stance` | stored in `$F901` for the squad (`03:EB95`); read by the formation menu (`02:8658`), the battle damage term `damage_base.by_status` (`03:C14D`) and `04:DBCE` | verified (game: 2 gives `$F901` 2 for the new squad) |

The squad index `$13` is the first free squad (`03:EEB9`); the unit slots are the first free `$07BA` entries (`03:EF19`). The test
`characters` runs `recruit 01` from a town script of stage 0 (the same way as in the OGRE-61 section) and reads the units from `$07BA`,
`$F148`, `$0DCD` and `$F901`. The four stance values are target stances (docs/BATTLE.md 10): 0 nearest class byte, 1 highest HP, 2 leader, 3 lowest HP. `stage_units` uses
the same 8 bytes; its columns keep the raw names, the meaning is the same.

## Class overlay phase 3 (OGRE-61): rosters, recruits, own movement and cost

**Stage rosters** (`stage_units`, 302 rows x 11 bytes at `05:D9A5`, pointer table `05:D353`, 30 words, found with
`--trace-call 05:8299` and `--trace-call 03:EB83` from `stage0-start.state`). Per stage a list of 10 records (12 for
stage 24) in the same 8-byte layout as the `characters` records of `recruit N`, plus 3 bytes:

| Byte | Meaning | Grade |
|---|---|---|
| 0 (`b0`) | level of the leader (see "characters record") | verified (game, OGRE-100, recruit path) |
| 1 (`class`) | class id of the unit leader; `FF` = empty record | verified (game): stage 0 record 0 is `6C` (108) and is created in unit slot 100 by `03:EC5F`; a mod that names class 126 there gives slot 100 `$07BA` = 126, `$085A` = base class, own hp and str |
| 2..5 | two (level, class) pairs of units 2 and 3 (`FF` class = none); the second pair is used when the template flag is negative | verified (game, OGRE-100, recruit path) |
| 6 | index of a 7-byte template at `05:E83D` (formation positions 0..9) | verified (game, OGRE-100, recruit path) |
| 7 | stance byte copied to `$0F` and stored in `7E:F901,squad` | verified (game, OGRE-100, recruit path) |
| 8, 9, 10 | `$1E`, `$1F` and the unit's index in the stage data | raw |

- The loader is `05:81E1` (unit index X 0..9, or 10 / 11 in stage 24; `$1626,X` is a counter): `05:8241` computes
  `$15FE + 11 * index` (`$15FE` = the stage's list), copies bytes 8 and 9 to `$1E`, `$1F` and calls `05:8299`, which turns bytes
  0..7 into the working record at `$00..$0E` and calls the unit creation `03:EB83`. A byte in the class position goes to
  `03:EC5F` like every other creation (that is why a new id works with the hooks of phase 1).
- Row n of `stage_units` is stage s, record r: n = 10 * s + r for s <= 24, 10 * s + 2 + r for s >= 25 (ids in the mod
  TSV start at 1, so stage 0 record 0 is id 1). Stages other than 0 were not reached from the available save states;
  their records are read the same way, but no new class was placed in them in game.
- The `recruit N` opcode (`05:BF84`) reads the same 8-byte layout at `05:E7AD` (`characters`). The old test did not fail
  because of the recruit: the opening script (`07:8782`, `S88E4`) runs through `05:B881`, which runs when a unit meets
  enemy unit `$14` (`$22` = `$14`, called from `05:8FDE`), before that battle, and only with event flag 214 set (docs/EVENTS.md,
  "When each script runs"); it is not a stage start, so the stage-start states never reach it.
  Verified (game): a new script in a town table (`town 0 0 my_scene` with `recruit 01`, the opening replaced by `end` to
  free room in region A) runs when a unit enters that town in stage 0 (`05:B820` -> `05:C132`), and the army gets a unit of
  raw class 126 in a free slot (`$07BA`: slot 5, again slot 10 on the next visit), `$085A` = base class.
- The event regions are full (A 12396 of 12396 bytes, B 968 of 968): a script a mod adds or grows past its slot goes to an
  overflow area at `07:4400` served by the engine (docs/EVENTS.md "Overflow area"), like the item and class overlays.

**Own movement and weight** (`movement`, `weight` columns of a new row). The speed of a map unit is computed by `05:CF72`
(the slowest member decides; called from `05:CFC7`, which stores the unit's movement type in `$19A5,unit`). Per member
`05:CF95` (A = unit slot) reads the weight `02:FD9A + class - 1` and `05:CFAE` / `05:CFB8` the movement `02:FD35 + class
- 1` (Y - 1 indexes `$0E81` for the member). Hooks give a new class its own value (the `X = $20` path of the original,
used when bit 0 of `$08FA,slot` is set, keeps the table). Verified (game, `ogre.state`, first battle): slot 1 made class
126 with movement 7 and weight 250 gives `$19A5` = 7 for its unit (class 24 gives 2).

**Own cost** (`cost`, `cost_per_level`): unit cost = cost + (level - 1) * cost_per_level (low byte) at creation
(`03:ED38`, `03:ED4E`, stored in `7E:F4F4 + 2 * slot`; units in slots >= 100 skip it) and + cost_per_level at a level-up
(`04:BAE8`). The creation hook rewrites the value after the original code, the level-up hook replaces the read. Verified
(game): the cost of the leveled unit rises 260 -> 310 with cost_per_level 50.

**Own growth** seen in game: slot 1 made class 126 (base 24, hp_per_level 30, str_per_level 20) with its exp held at 100
(`7E:F1E8 + slot`, checked after a battle by the loop at `04:BA03`, level-up routine `04:BA82`): hp 95 -> 126, str 43 -> 65,
agi 56 -> 59, int 56 -> 61; the same unit as a plain class 24 gains hp 5, str 4.

**Battle label.** There is no class label in a battle: the box at the bottom right shows the attack name (ICECLOUD, BOLT)
and the unit's own name is only printed on the map screens (the new class's name is its unit name, kind 4). The
reader `01:F592` named in OGRE-56 belongs to a scene (`$CA` = 8, dispatched at `07:E815` -> `01:F4A7`) that is not reached in
a normal game: a class viewer, a state machine (`$CB`) that shows the sprite and name of class `$CC` and steps it with the
pad between 1 and 125 (`01:F85C..F887`, `CMP #$7D`; classes above 101 are mapped through `03:EA6E`). New classes are not in it.
Attack columns (`attack_front`, `attack_back`, `attack_counts`) are read at many sites by the battle code and are still
the base class's.

## Item overlay (OGRE-48): items 201..254

Approach B above, for items. Without new items nothing is active: no page is special, the image and the per-frame
hash are the same as before.

- `src/res/itemext.c` holds the rows (`g_itemext`): `mod.c` splits the `items` TSV of a mod, rows with id above 200
  go to it, the rest is encoded into the image as before. Up to 54 rows, consecutive from 201.
- `src/core/itemov.c`: the pages `07:B000-CFFF` (and the `87` mirror) get a NULL data-read pointer
  (`g_rptr`); instruction fetch and the overlay's own ROM reads use `g_fptr`. Data reads reach `mmio_read` ->
  `itemov_try`.
- **Which table a read belongs to cannot come from the address**: the tables are back to back, so the value of id 201
  is at the address of the str column. The reader is recognised by its instruction. Every reader is `LDA long,X`
  (opcode `xF`, bank 07) with the table base as operand; at the time of the read `cpu.pb:cpu.pc` is the address after
  that instruction (the interpreter has just fetched its operand; `tools/recomp.py` stores it before such an
  instruction in recompiled blocks). The operand picks the table: `BD44` name pointer (word, index 2 * id), `C610`
  value (word), `C518` type, `C7A2` str, `C807` int, `C86C C8D1 C936 C99B CA00 CA65` the six resistances (index = id).
  A read for id 201.. of such a reader is answered from `g_itemext`; every other read is the ROM byte.
- The window `07:C7A2..CB5B` (the stat columns from id 201 on and the shop table) is only read by the sited readers, so
  for every other read the overlay serves its own bytes there (OGRE-53): first the **values** of the new ids at
  `C610 + 2 * id` = `C7A2 ..` (the shop list prints a price through a pointer into the value table, not through
  `LDA long,X`; before this the price read garbage), then from `07:C80E` the **text** of the new items (845 bytes):
  name and description of each item, one END byte each (the name pointers point into it; an item without description
  has a single END byte). The shop table reader `05:9C56` (operand `CACA`) and the town kind text reader (operand
  `C479`, a pointer table of town kinds, not an item table) are recognised as sited readers that always get the ROM byte.
- Descriptions: the shop list shows a description with Select (`05:9C26`: `LDA #$1F` / `JSR 05:9E85`, block 148, string
  = item id; 148 has 200 strings and no room for more, the largest block the game takes). `05:9E85` is hooked
  (`item_desc`, key `05:9E85` m1x0): for A = `$1F` and an id of 201 or more it returns X = the text window address and
  sets the bank byte `$49` = 07, so the text engine reads the string from the window. This is the only caller that asks
  block 148 for an item (checked: the only `JSR 05:9E85` with `$1F`).
- The two equipment tests (`06:8D67`, `09:981D`, 5 instructions up to the compare) are hooks (`item_equip_check`) that
  run the instructions with `interp_one` and clear the carry for new ids so that `BCC` is taken. They are registered
  only when items were added.
- Checked (verified game, `stage0-start.state`, item 201 poked into `$157E`): the item list shows the new name, the
  unit screen of the owner adds the item's str (+11) and int (-3) when it is in the `7E:F5BC` list; recompiled and
  `--interp` runs give the same per-frame hashes.
- Checked in OGRE-53 (verified game): a shop that lists 201 (`shops` table; shop index word table `$1C25`, owner
  `$1C4D`, see the headless notes) shows NEW SWORD with its price (value x 10) and the description with Select; buying it
  puts `C9 01` in `$157E` and takes the Goth; `give_item C9` from a partial `[events]` script adds the item; the equipment
  screen reads the six resistances (`06:8F17`) of an item of the `7E:F5BC` list (`dp $06,$08,$0A,$0C,$0E,$10` = 5,6,7,8,9,10 for a
  test item). Recompiled and `--interp` runs give the same hashes with the mod on; without mods the hashes are those of
  before.
- Limits: names and descriptions share 845 bytes (a description is up to 160 bytes). The kind text of an item is its
  `type` (the type name list `07:C5F6`, ROM); the table at `07:C479` is the town kind text, not an item one. If the
  engine ever recompiles `03:822E-8248`, `06:87B5`,
  `06:87D7`, `06:8F17-8F35`, `05:9D24`, `05:9D9C`, `06:8FED`, `02:8BBA` etc. these sites already get their pc set.

### Use effect and equip rule of new items: `like` (OGRE-75)

Optional column `like` (original item id 1..200) in the `items` TSV of a new row; `itemext_like` (`src/res/itemext.c`).
Survey (disassembly; checked in game, `stage0-start.state`, item 166 HEAL poked into `$157E`, HP words `$099A+2n` set low):

- Use: the ITEMS menu (map menu and Edit Units share it, `06:8BE0`) reads the item id of the chosen slot
  (`$157E` indexed by `$03AC`) and stores it at `$03AE` (`06:8BED STA $03AE`), then range-checks it (`06:8BF0 CMP #$97`,
  `06:8BF7 CMP #$B8`: usable items are ids 151..183, else "Nothing happened", `06:8CF5`) and compares it with the ids of the item kinds
  (`06:8BFE..8C33`, `06:8C4C`, `06:8C6C..8C85`). The effect is a compare chain on `$03AE` in bank 09 (`09:9998 LDA $03AE`,
  `CMP #$9D..#$A7`, each branch a `JSR $1199` call; HEAL `06:9AF5`, helper `06:9B08` sets `$03A4` = 100 and caps HP at the maximum
  `$0ADA+2n`; the current HP is `$099A+2n`). The slot count is lowered through the slot index `$03AC`, not through the id.
  Other `STA $03AE` sites (`06:8E05`, `06:8FCA`, `09:97D3`, `09:982C`, `09:9A98`) store the equipped item or an item of another list.
  Hook `item_use` (`06:8BED`, m1x0 and m1x1): A = the id; for a new item with `like` it is replaced by the template, so the original
  code stores and tests the template id. Without `like` nothing changes (an id of 201.. fails the range check: not usable).
- Equip: the only test is the equipment check `CMP #$65 / BCC` (`06:8D6F`, `09:9822`, hooks `item_equip_check`). The code that
  puts an item in `$F5BC,X` (`06:8DB9..8E16`, stat sums `06:8E7F`, `06:8EC7`, `03:822E`) has **no class test**: every class equips every
  equipment item (the glyph at the end of a weapon name is text only). The message "cannot be equipped" (message 79, `06:8E73`) is
  shown for ids above 100 only. So the hook lifts the check for a new item without `like` or with a template of 1..100, and leaves it
  for a template above 100 (HEAL: cannot be equipped).
- Checked in game (`tests/run_item_like_check.py`, CTest `item_like`): NEW HEAL (`like` 166) gives the same army list and HP words as HEAL;
  without `like` it is not used; NEW SWORD (`like` 1) and SONIC are equipped in the same slot and used up; NEW HEAL cannot be equipped.
  Recompiled and `--interp` runs give the same per-frame hashes with the mod on through the use and equip flows up to frame 4387 of the
  test run; the same two runs without any mod differ at that frame too (not caused by this change).
- Limits: only ids the code knows as use items (151..183) work as a use template; a template with no use effect gives "Nothing
  happened". The new item keeps its own stat columns (`str` etc.); only the use effect and the equip rule are copied.

### Own use effect and amount of new items: `effect`, `amount` (OGRE-85)

Optional columns of a new row (`itemext_effect`, `src/res/itemext.c`); kinds `heal_hp` (template HEAL 166), `raise_str`
(159), `raise_agi` (160), `raise_int` (161), `raise_cha` (162), `raise_ali` (163), `raise_luk` (164), amount 1..255.
Survey (disassembly): the ITEMS menu dispatches on the id in `$03AE` through a word table at `06:8D22` (index id - 151, target
in bank 06: HEAL `06:9AF5`, STR. `06:99BB`, AGI. `06:99E5`, INT. `06:9A0F`, CHA. `06:9A39`, ALI. `06:9A63`, LUK. `06:9A8B`).
- HEAL calls the helper `06:9B08`, which sets `$03A4` from `LDA #$64` at `06:9B14` (the 100 HP) and caps at the maximum.
- STR./AGI./INT. call `06:A891`, CHA./ALI./LUK. `06:A882` (cap 100); both add the result of `06:A89E` (random 0..5 + 5) to the stat byte
  (`7E:F24C` strength, ...).
- Hooks (only registered when items were added): `item_use` stores the template id of the effect in `$03AE` (like `like`) and
  remembers kind and amount; `item_heal_amount` (`06:9B14`) loads the amount instead of 100 for heal_hp; `item_stat_amount`
  (`06:A89E`) returns the amount instead of the random value for raise_*; `item_menu_loop` (`06:8BA5`, the ITEMS menu loop
  entry after a use or a cancel) drops the pending effect. The original routines do the rest (message, target pick, use up).
- Checked in game (`tests/run_item_effect_check.py`, CTest `item_effect`, `stage0-start.state`): HEAL restores 100 to one character,
  item 203 (heal_hp 37) exactly 37, STR. raises one strength byte by 5..10, item 204 (raise_str 7) by exactly 7; both used up.
- `lower_str..lower_luk` (OGRE-94, kinds 11..16, templates as raise_*): `item_lower_main` (`06:A891`) and `item_lower_aux` (`06:A882`) return A - amount (not below 1 for STR/AGI/INT, 0 for CHA/ALI/LUK) with RTS; the caller stores it and uses the item up.
- Limits: HP. (158) has a random amount of its own routine, see below.
- Range amount (OGRE-111): `amount = A..B` for the raise_* and lower_* kinds (`ItemExt.amount_max`). Original: `06:A89E` is `LDA #$06 / JSR $B5D8 / CLC / ADC #$05`;
  `B5D8` is `JSR $1199` plus an inline long pointer to `00:8510`, the game's random routine: A = n, returns A = 0..n-1 as the high byte of
  (byte from the table at `00:11C8`, index `00:11C6`, step 2) * n. A range gives `A + 8510(B - A + 1)`: `stat_amount` (`itemov.c`) runs `00:8510` as a
  subroutine on the game's stack with `interp_one` (the same in the recompiled build) and restores the registers; `item_stat_amount` and the lower hooks use the result. No host-side RNG.
  Checked in game (`item_effect`): items 210 (raise_str 5..10) and 211 (lower_str 2..6) over eight values of `00:11C6`.

### Amount-less effect kinds: `hp_up`, `cure`, `revive` (OGRE-87)

Kinds 8..10 of `effect` (`ITEMEXT_FIRST_PLAIN`): `item_use` stores the template id (HP. 158 `06:9970`, CURE 165 `06:9AB5`, REVIVE 167
`06:9BD5`) and nothing else; the amount hooks do not act on them (`hook_stat_amount` only for kinds 2..7). `amount` with them is an error.
- Checked in game (`item_effect`, `stage0-start.state`, characters 1..4 set dead for REVIVE): the same run with the original item and
  with the new item gives equal unit and army state (`$0700..$14FF`), the item is used up, and the state differs from no use.
- Limits: HP. keeps its random amount. ALL HEAL (169, `06:A424`) goes through the flow of `06:8C35` and reads battle/stage state
  (`$04EE`, `$0422`); the original item did not complete in the test state either, so it is not a kind. The remaining use ids (150s,
  170..183: class change, quest and summon items) depend on stage state; use `like` for them.

## Id bounds seen in code (class)

- Unit slot index `CPX #$64` (100 units, not a class bound) at `03:ECD4`, `02:A45A`-region and many loops.
- Class remap threshold `CMP #$66` (`03:ECA9`) and 24-entry table `03:EAD4`.
- Lord thresholds `CMP #$7D` / `#$7C` / `#$7B` against raw ids at `03:875C`, `04:D62C`, `03:C6AA`, `06:BFB3` etc.
- Fixed ids: `CMP #$56` (`03:C6B6`), `CMP #$25` (Lord sprite choice, `03:895B`, `03:DFE5`), `CMP #$65/#$66`.
- Counts of candidate class compares (`CMP/CPX/CPY #125/#123/#104/#101/#100` within 60 bytes of a table site): about
  60. Not read one by one; they are an upper bound of sites to review.

## Effort and risk

Two ways to add rows:

**A. Relocate in the ROM image and patch every reader.** Long readers can be repointed in place (3-byte
edit). abs readers (bank 03 stat block, bank 02 leader, ~60 sites) cannot: a 16-bit operand has to stay inside the
code's bank, and `LDA abs,Y` has no room for a bank byte. They need rewriting to long (4 bytes, so code has to move
or be wrapped in a stub placed in new space) or the code bank has to gain space. Bank 03 has 26 free bytes.
Estimate: 3-4 weeks, **high risk** (each patch can break battle maths silently; many sites untested dynamically;
the interpreter / recompiled bit-identical invariant needs every new path covered).

**B. Bus-level table overlay in the engine (no patching of readers).** A row count and a per-table extension
live in the pack. Pages that hold tables are flagged "special read" in `src/core/snes.c`; instruction fetch keeps
using the page pointer (code on those pages is untouched), data reads of the table ranges are answered from a
relocated, larger buffer. Interpreter and recompiled blocks share `rd8`, so the invariant holds. The ids still have
to be valid for the code: raw id >= `$66` goes through `03:EAD4`, lords test `>= $7B`, growth needs `< 102`.
Cost: the overlay (~2-3 days), schema/loader changes for row counts (~2 days), review of ~60 class bound sites and
~20 item sites (~1 week), the stats-in-save and event/AI id references (not studied: AI team tables, event
scripts naming classes, SRAM unit records; ~1 week to survey). Estimate: **2-3 weeks, medium risk**.
Hardest part is semantic: the id ranges 1..101 (growth), 102..122 (named characters), 123..125 (lords) are baked
into code, so new regular classes can only go through the remap table or need bounds changes.
Items are simpler: byte ids up to 254, only the 100-row stat guard and the pointer/text bank limits apply.

**Items first, classes later.** Items have no id partitions (apart from the 100-row stat guard), all
readers are long or in few places, and the name text is the only bank-bound piece.

## Recommendation

Do not grow tables in place; there is no room and a bank switch needs patching abs readers. Do not do approach A.

1. Build the engine overlay (approach B) for **items** first: new rows 201..254, extended name, value, stat
   columns past 100 (and lift the `CPX #$64` guard at `03:8228` with a 1-site hook), keep name text in bank 07 or
   use a bank-aware pointer hook. This is self-contained and testable with shops and the item list.
2. Extend to classes: surveyed in OGRE-49 (see "Class id bounds survey" and "Plan: adding classes" below); address overlay does not work for classes, use block hooks.
3. Before starting, run a dynamic pass for the S/R-only entries (item readers, shops, recruit) with a state that
   opens shop and item screens (needs a save state with a town shop open; not available in the three given states).
4. Done (OGRE-45): `class_remap` (`03:EAD4`) and `attack_names` (`01:E3BD` + names) are in `schemas.c`.

Open questions: whether any hidden bank-0 abs hits are really table reads (DBR assumptions); WRAM unit arrays
are 100 slots deep (stride `$64`) and do not depend on the class count; SRAM layout was not examined.

## Remap table 03:EAD4 and attack name list 01:E3BD (OGRE-45)

### Remap table 03:EAD4 (`class_remap`, 24 rows)

File offset `0x1EAD4`, 24 bytes, row = class id - 101 (ids 102..125). Code `03:ECA9..ECB4`: `CMP #$66 / BCC / SBC #$66 /
TAY / LDA $EAD4,Y`, then `STA $085A,X` (verified code). `$085A,X` is the unit's effective class: about 60
`LDA $085A,X` sites in banks 02-09 read it (verified static byte search), e.g. `03:ECE4` for the stat copy. The
only read of the table range in the dynamic runs is `03:ECB4` (verified game: `--watch 03EAD4-03EAEB` in
`stage0-start.state`, one read, entry 108 = row 7). The 24 values (verified ROM): 102 KNIGHT->2 KNIGHT, 103
VALKYRIE->12 MUSE (looks odd, not checked in game), 104 PRIEST->25 SHAMAN, 105 MAGE->20 MAGE, 106 KNIGHT->2,
107 BEASTMAN->13, 108 WIZARD->19 WIZARD, 109 EAGLEMAN->63, 110 CHERUBIM->66, 111 WILD MAN->4, 112 BEASTMAN->13,
113 MAGE->20, 114 WEREWOLF->29, 115 WITCH->23, 116 NIXIE->28, 117 SHAMAN->25, 118 RAVENMAN->64, 119 MASTER->18,
120 SERAPHIM->67, 121 SORCERER->21, 122 MASTER->9, 123 PALADIN->101 DRAGOON, 124 MUSE->101 DRAGOON, 125 DEVIL->70.
So ids 102..125 are named unit templates (their own hp/str/agi/int base rows exist in the 125-row `classes`
columns) that borrow a regular class for everything read through `$085A`: the name, sprite palette, movement type,
growth, cost, and for unit slots below 100 (`CPX #$64`, `03:ECD4`) charisma, alignment, luck and the six
resistances (copied from `F395/F412/F48F/F6A0..F899` + remapped id; verified code). Slots 100 and up skip that copy
(`03:ED7E`). Which of the listed effects each `$085A` reader really uses was not traced one by one (guess).

Effect test (verified game): mod `wizard-as-fighter` (row 7 = 1) in `stage0-start.state`, A pressed, 900 frames,
`--interp`: a WRAM diff against the unchanged install has exactly two bytes, `$08BE` (= `$085A` + 100) 19 -> 1 and
`$0E4A` 0x27 -> 0x17 (what `$0E4A` is: not identified). In the first battle (`ogre.state`, fuzz script seed 2, frame
1500) the enemy Wizard is drawn with the Fighter palette (white -> green): the class palette comes from the
remapped class.

### Attack name list 01:E3BD (`attack_names`, 54 rows)

File offset `0xE3BD`: 54 attack codes (ascending, with `0x35, 0x77` appended) and an `FF` terminator; the name block
`11:BF4A..C0CC` (file `0x8BF4A..0x8C0CC`) holds the 54 NUL-terminated names in the same order, without any pointer
table. `03:9273` scans the list for the current attack code `$7E:F93A` (skipped when `$F93A & $E0` is non zero);
on a match at position n it calls `03:E0E5` (skip n strings from `11:BF4A`) and draws the name in the box on the
battle screen (verified code, `03:9256..92F0`). Verified game: in `ogre.state` the Lord (`$F938` = 80) has attack code
102 (`0x66`, `attack_back` of class 80) and the box shows ICECLOUD, list position 23 (names row 23). The Lord's code
102 is the only code checked in game. The other codes are the attack codes of `classes` (`attack_front`,
`attack_back`) that name spells and specials; 17 of the 54 listed codes are not used by any of the 101 non-unit classes
(they may belong to unit classes 102..125 or be unused: guess). What happens for codes without an entry (the `FF`
branch jumps to `03:9359`, which checks a second list at `03:937E`) was not followed up.

The list is NOT part of `class_sprite`: `01:E357 + 0x66 = 01:E3BD`.

Lookup in detail (OGRE-93, verified code and game): at the match, position n in X, `03:9287` runs `TXY / LDX #$BF4A / LDA #$11 /
JSR $E0E5` (skip Y strings, X = the string) and then `LDA #$11 / PHA / PHX` at `03:9290`; `03:E55B` pops bank and address and draws the
string in the box (window entry 5 of `03:E885`). The box takes 10 tiles: a name of 11 or 12 letters wraps round and covers its
own first letters (verified game). A mod whose names total more than the 387 byte block (`11:BF4A..C0CC`) keeps them in the added
area (`src/res/attackname.c`, uncompressed block, 4 byte header, inside one bank) and the hook `atkov.c` on block `03:9287`
(M 1, X 0) skips n strings there and does the pushes with the added bank. It is only registered then. The original block stays as it is.

Table notes: `code` is decimal in the TSV (0x66 = 102). Names are text in the same escape syntax as other text
tables; they can grow past the block (stored in the added area, at most 10 bytes each), a shorter name pads with NUL. Changing a `code`
changes which attack shows which name; keep the list order tied to the name order. Mod effect (verified game):
`rename-icecloud` (name row 23 = GLACIER) makes the box read GLACIER in the same battle.

## Battle tables (OGRE-51)

`attack_element`, `target_order`, `target_pattern`, `damage_base`, `attack_effect`, `effect_kind`, `effect_handler`, `random_spell_count`, `random_spell` and `spell_level` (OGRE-59: file offsets `0x19030..0x19054` and `0x19061..0x19074`; the pointer tables `03:901E` and `03:9055` stay raw) are documented in [BATTLE.md](BATTLE.md) (layout, readers, grades).

`effect_kind` columns (OGRE-135, BATTLE.md section 5): `w0` = size of the effect's BG2 tilemap rectangle in tiles (low byte width, high byte height; 0 = no rectangle, the block is uploaded raw), `w1` = offset in `7F` of the tilemap words (used when `b4` is not 0), `b2` = graphics block index (`00:FC28`), `b3` = BG2 tilemap descriptor, VRAM base `(b3 >> 2) * 0x800` and screen size in bits 0..1, `b4` = second graphics block index (`00:FCDC`, 0 = none). Example: id 75 (ICECLOUD) `w0` 4118 = 22 x 16 tiles, `b3` 64 = base `0x8000`.

## Class id bounds survey (OGRE-49)

Goal: how a new class id 126..254 behaves today, and what has to change so a mod can add classes. Method:
recursive-descent disassembly of every block in `coverage/coverage.txt` (55,715 instructions, `tools/ops65816.py`
with M/X tracking), all `CMP/CPX/CPY #imm` with 0x65..0x7F (38 hits), every reader of the per-unit class arrays,
hand reading of each hit, and `OGRE_WATCH` runs (`--interp`, script `A` at frame 5, 1800 frames) from
`stage0-start.state`. Grades: **verified (game)** = seen in a run; **verified (code)** = read in the disassembly,
not run; **guess** = inferred, not traced. Addresses are code addresses of the instruction.

### Id model (what "class id" means in code)

| Array | Meaning | Grade |
|---|---|---|
| `$07BA,X` | per unit slot: template id 1..125 (classes 1..101, named templates 102..125 incl. Lords 123..125); 0 = empty; set at `03:EC63` | verified (game) (read at `03:ED61` in the first battle) |
| `$085A,X` | per slot: **effective class**, always < 102: `$07BA` for ids < 102, else `03:EAD4[id-102]` (`03:ECA9..ECB4`) | verified (game) (`03:ECB4`) |
| `$08FA,X` | per slot flags; bits 5/6 set from id ranges (B3) | verified (code) |
| `$F98C,X`, `$F936` | battle: unit **slot**, not class (B11) | verified (code) |

Invariant that makes the remap work: all 101-row per-class tables, `leader`, `class_change`, `class_sprite`,
`class_palette` and the `01:E068` table are indexed by `$085A` (always < 102). Only a few sites read the raw `$07BA`;
those are the sites a new id must pass.

Three global facts:

1. **Id 0 is empty, `$FF` is "none"**, so usable new ids are **126..254**. Unit arrays are bytes. No site that reads
   bit 7 of a class byte as a flag was found (guess: only the sites below were checked).
2. **8-bit doubling limit at 128.** Word tables indexed by id are read with `DEC / ASL / TAX` in 8-bit A
   (`02:89AB..89AD`, `01:F685..F687` (`$CC`), the `11:BA2F` readers). The carry of `ASL` is lost for
   `id-1 >= 128`, so ids >= 129 wrap even if a table were long enough (verified code). A reader that must serve an
   id > 128 needs a hook. Ids 126..128 would only hit the table-size problem.
3. **No class table can be extended by address.** Every one abuts its neighbour or other data (collision column
   below), so an address-range overlay cannot answer "row 130 of table X": that address belongs to another table.
   Extra rows must be served by id-aware hooks or by repointing long operands (verified code).

### Reviewed id bounds (code)

"Today" = what a raw id in 126..254 does with the code unchanged.

| # | Address | What | Today for 126..254 | Change needed | Grade |
|---|---|---|---|---|---|
| B1 | `03:EC63` | creation: stores template id to `$07BA,X` | stored as is | none | verified (code) |
| B2 | `03:ECA9..ECB4` | `CMP #$66 / SBC #$66 / TAY / LDA $EAD4,Y`, result to `$085A` | index 24..152 reads past the 24-byte table into `03:EAEC..` (another byte list, `03 07 09 10 ...`); effective class becomes garbage and every `$085A` table is indexed by it | extend the remap to rows 102..254 (153 rows); hook block `03:ECA9` (abs read, cannot be repointed) | verified (code) |
| B2b | `01:F4D3..F4D8` | `CMP #$66 / TAX / LDA $03EA6E,X` (same table, long; for `$07A2`, the sprite sheet) | same overrun (`EA6E + id`) | repoint the long operand to the extended remap, or hook block `01:F4D0` | verified (code) |
| B3 | `03:EC69..EC99` | flag ranges into `$08FA`: bit 5 for 0x3A..0x3D; bit 6 for 0x25..0x39, 0x4A..0x4D, 0x52..0x54, 0x5B..0x5C | ids >= 0x5D get no flag, like ids 93..125 | none for the default; optional `flags` column | verified (code); meaning of bit 6 (read at `03:DF58`) guess |
| B4 | `03:ED64` | `CMP #$52 / BCC`: ids < 82 take the growth path (`EDAB`, uses the `$085A` row), ids >= 82 the fixed path (`ED68..EDA8`) | fixed path: `LDA F0EF,Y` (str), `F1D1` (agi), `F2B3` (int), `F395/F412/F48F` (cha/ali/luk, slots < 100 only, `03:ED7E`), `EF8F,Y*2` (hp), all by raw id. Row 130 of `str` is `03:F171`, inside `str_per_level`; hp row 130 is inside `hp_per_level` | hook block `03:ED60`: for id >= 126 take base stats from the pack, write the unit stat arrays (`7E:F24C,F2EC,F38C,F42C,F490`, `0C1A`, `0ADA/099A`), continue at `03:EE2F`. Ids 82..125 already use this path, so a new class behaves like a named template | verified (game) for id 108 (reads `03:ED6C/ED73/ED7A`, first battle); rest verified (code) |
| B5 | `04:BACA..BB2F`, `04:BB88..BBDE` | level-up growth | indexed by `$085A` (`04:BB88`, `04:BBDE`): a new class levels like its remap base class | none for "template + own base stats"; own growth needs hooks (about 10 sites, abs/long mixed) | index source verified (code); individual sites guess |
| B6 | `03:EE56..EE5E`, `03:C6C6` | name kind byte `11:BECC + id` (126 bytes, ids 0..125; the attack name text starts at `11:BF4A`) | reads attack name text: kind garbage | extended kind column; hook both long reads | `03:EE5E` verified (game) (one read in stage 0); `03:C6C6` verified (code) |
| B7 | `03:EE72..EE90` | kind > 3: name = `names` row `id - 82 + 0x672`, pointer at `11:8000 + 2*row`; `names` has 1694 rows, so id 125 is row 1693 (the last) | row 1695+ reads the first text bytes after the pointer table as a pointer | give new ids a name: hook block `03:EE6C` (pointer table abuts the text, so rows can only be appended by relocation) | verified (code) |
| B8 | `02:8982` | recruit row: raw id >= 0x7B -> row `id - 0x15` (Lords 123..125 -> 102..104); 0x63..0x65 -> row `id`; else `$085A` (witch case at `02:899B`) | ids >= 126 -> row 105+: `09:ABC2 + 2*row` is past the 208-byte pointer table, inside the recruit lists | hook block `02:897F`: for ids >= 126 use the base class row (or an own list) | verified (code) |
| B9 | `03:B8FB..B907`, `03:B91C`, `03:CFF0`, `03:D5A4` | raw id range tests: 0x4E..0x62 / 0x63..0x65 / >= 0x66; `>= 0x52` | new ids fall in the top group (like 102..125) | none; document that new classes act as named templates | verified (code) |
| B10 | `03:C6AF` | `CMP #$7C` on `$07BA` (Lord check), then `$085A == 0x56` | differs from 0x7C; goes on to the `11:BECC` kind test (B6) | none (B6) | verified (code) |
| B11 | `03:875C`, `88FD`, `8925`, `B64D`, `DF61`, `E152`, `E265`, `E28B`, `E3AA`, `E3BE`, `02:A458`, `A52C`, `D83C`, `E78B`, `CBA9`, `06:85E2`, `B482..B4F0`, `09:8E52`, `02:8BA9` | `CPX/CMP #$7D/#$7E` | **not class bounds**: `$F98C`/`$F936` and dp `$E` are unit slots (`03:E378..E392` passes dp `$E` through `03:907A`, slot to class); the others step a 5-byte or 2-byte record array | none | verified (code) |
| B12 | `04:ABBE`, `06:8D6F`, `09:9825`, `03:8228` | `CMP/CPX #$64/#$65` on item ids (`$157E,X`, `$0441`) | item guard (OGRE-41), not classes | see the item overlay | verified (code) |
| B13 | `00:9C35, 9C76, F5D8, F7BC`, `02:ECA3`, `05:B947`, `02:DA83` | `CMP #$7F/#$7D/#$65` | not class (map/tile values, percentage clamp) | none | guess (context read only) |
| B14 | `03:ECD4`, `03:ED7E` | `CPX #$64`: slots >= 100 skip cha/ali/luk and resistances | unit slot bound, not class | none | verified (code) |

### Writers of the class arrays

| Address | What | Today for 126..254 | Change | Grade |
|---|---|---|---|---|
| `03:ECB4` | `$085A` from the remap | B2 | hook B2 | verified (game) |
| `02:9A64`, `02:DE77` | Change Class: `$085A` from `$038B` (chosen class) | a new id would go unmapped into `$085A` and break every table indexed by it | write remap(id) to `$085A`, raw id to `$07BA` | store verified (code); where `$07BA` is set for the change not traced (guess) |
| `02:88C2/88C5`, `02:E12E/E131`, `02:9EB2`, `02:9F65`, `02:DCAD/DCB0`, `03:DEBB`, `04:BC13`, `04:EC15`, `04:FB36/FB41`, `05:95C0` | recruit / dismiss / clear slot / fixed ids 0x1D, 0x1E | recruit ids come from the `05:E7AD` character records (byte ids); the rest clear or set fixed ids | none | clears verified (code); recruit record format guess |

### Per-class tables: index source, new id behaviour, collisions

| Table | Indexed by | Today for 126..254 | Collides with | Grade |
|---|---|---|---|---|
| `classes` base block `03:EF91..F8FF` (hp, str, agi, int, cha, ali, luk, 125 rows) | raw `$07BA` (fixed path B4) | B4 | contiguous with growth and resistance columns | verified (game) for id 108 |
| growth, attack, compat, res columns (101 rows) | `$085A` | never reached | n/a | verified (code) |
| `movement/weight/cost/cost_per_level/leader` `02:FD35..FFF7` | `$085A` (`02:957C`, `02:A27D..A282`) | never reached | n/a | verified (code) |
| `class_change` `09:AD4C` + lists | `$085A` (`02:995A..996A`) | never reached; list entries are bytes, any id <= 254 fits | n/a | verified (code) |
| `req_*` (77 rows, `09:AED4..AFFF`) | target class id - 1 (`02:9988..99A3`, long) | a new class as Change Class **target** reads the next column: wrong requirements | repoint the 3 routines (`02:998F..99A5`, `02:DDBD..DDD3`, `09:9620..9636`, 12 long operands) or hook | verified (code) |
| `recruit` `09:ABC2` (104 rows) | `$07BA` via B8 | B8 | lists start right after | verified (code) |
| `class_palette` `01:E523` (125 rows) | `$CC` (effective class on the battle path), 8-bit `DEC/ASL` (`01:F683..F68A`, `03:85AF`) | a new unit gets its base class palette; own palette needs a hook | other data right after `01:E61D` | verified (code); effective index verified (game) in OGRE-45 |
| `class_sprite` `01:E357` (101 rows) | `$07A2` / `F938` (effective) | never reached | `01:E3BD` attack list | verified (code) |
| class name pointers `11:BA2F` (125 rows) + text `11:BB29..BECC` | class lists / `$085A` / `$07BA` (10 long sites, 8-bit `DEC/ASL`) | row 126+ reads the name text as a pointer | text right after the pointers | verified (code); no read in the three states; which site uses which array is a guess |
| name kind `11:BECC` (126 bytes) | `$07BA` (B6) | B6 | `11:BF4A` text | verified (game) |
| **`01:E068` (101 rows, byte 0..0x31): unit map sprite per class** | `$085A` (`02:9594..9599`, `02:C280`, `02:F9CC`, `05:CF5F`, `03:E392`) | never reached | `01:E0CD` next table | verified (game) (58 reads from `05:CF63` in stage 0). **Not in `schemas.c`; candidate table `class_map_sprite`** |
| `01:E0E5`, `01:E128`, `01:E16B`, `01:E194`, `01:E3F3` | long reads at `03:94F5, 93CF/9532, AAED, BCE7, A89F` | index source not traced | adjacent | guess (probably attack/spell tables, not per class) |
| remap `03:EAD4` (24 rows), alias `03:EA6E` | raw id - 102 | B2 | `03:EAEC` list | verified (game) |

### Not surveyed (gaps)

- **Stage enemy rosters, AI team tables, event scripts that name classes.** `docs/EVENTS.md`: `recruit N` takes
  character record N (8 bytes at `05:E7AD`) and `$07BA` ids are set from it (verified game). Enemies go through the
  same creation routine (`03:ECA9` hit in stage 0). Where stage rosters live and whether they hold the byte id or a
  record index was not traced. Byte ids 126..254 pass untouched (guess); fixed-size record tables are not class-bound.
- SRAM / save layout of unit records: byte arrays copied as WRAM blocks (guess), not verified.
- Sites that read `$07BA` only to test for zero (`02:885A`, `05:8474`, `04:BBCF`, `09:8E6B`, `03:EF20`): no class
  bound (verified code).
- `02:F498` (`LDA $07BA` then compares with 0x5B/0x5C) decodes inside other code; probably not real (guess).

## Plan: adding classes (ids 126..254)

Alignment with the item overlay (OGRE-48, branch `ogre-48-item-overlay`, no commits when this was written; so only
its general idea is assumed: the pack carries row counts and extended buffers per table, mod TSVs may have rows
beyond the ROM count, the engine answers reads of extended ranges). For classes the address-range part cannot work
(see the collision column). Reuse its loader / schema / pack part, and serve class rows through block hooks
(`src/core/hooks.h`; they behave the same in `--interp` and recompiled runs, so the hash invariant holds).

**Design: template classes.** A new class is the 126+ counterpart of the named templates 102..125: own name, base
stats and palette; everything read through `$085A` (growth, resistances, movement, weight, cost, leader, attacks,
change list, sprite sheet, map sprite) is inherited from a `base_class` through the extended `class_remap`. That
needs only B2, B4, B6, B7, B8 and the Change Class writers. Own growth/resistances/movement are phase 3.

**Mod format.** `classes.tsv` rows 126..N allowed (id = row). Columns: `name`, `hp`, `str`, `agi`, `int`, `cha`,
`ali`, `luk` (base stats as rows 82..125) plus new `base_class` (1..101, the remap value), `name_kind` (the
`11:BECC` byte, default 4 = named template), optional `palette` (u16 like `class_palette`) and `flags`. Other
columns of the 101-row group are ignored for rows >= 126 with a warning. Validation: ids <= 254, `base_class` <= 101.

**Hooks (block entries; check each is a block entry with the right M/X key).**

1. `03:ECA9` remap and `01:F4D0` (B2, B2b): native lookup in the extended remap.
2. `03:ED60` (B4): native fixed-base path for id >= 126, return to `03:EE2F`.
3. `03:EE56` / `03:C6C6` (B6) and `03:EE6C` (B7): name kind and name row for new ids.
4. `02:897F` (B8): recruit row = base class row.
5. `02:9A64`, `02:DE77`: remap on the Change Class write.
6. Phase 2: requirement rows for new classes as targets (`02:9988`, `02:DD9x`, `09:95F0..`, 12 long operands) and class
   names in lists (`11:BA2F` readers, about 10 long sites, plus text readers `00:E15C/E254/F46F`); `01:F683` palette.

**Name text.** Class name text sits in bank 11 behind 16-bit pointers and cannot grow (no free space). Phase 1: new
names use the `names` path (B7). Rows beyond 1694 come from a relocated pointer table in the pack read by a hook at
`03:EE90`; the hook may return a native string rather than a bank-11 pointer. Decision for the next item: native
pointer table in the hook (recommended) versus relocating bank 11 text (needs every reader patched).

**Effort (one developer, days).**

| Step | Days |
|---|---|
| Pack/loader/schema: rows 126+ in `classes`, `base_class`, `name_kind`, extended `class_remap`, validation, TSV round trip (shared with OGRE-48) | 2 |
| Phase 1 hooks 1-4 (remap, base stats, name, recruit row) | 3 |
| Phase 2: Change Class write + requirement rows + class-list names + palette override | 3-4 |
| Tests (CTest mod adds class 126: headless creation, name, Change Class; interp vs recompiled hash), docs, example mod | 2 |
| Review and slack | 1-2 |
| **Total** | about 11-13 days; phase 1 alone about 7. Risk medium: hooks 2 and 3 replace routine tails natively; the name path is verified in one read only |

**Open questions.** (a) stage roster / AI id storage; (b) which `11:BA2F` reader indexes by `$07BA` and which by
`$085A`; (c) a save state with the unit screens open, to `--watch` `11:BA2F`, `01:E523`, `09:ABC2` (not reached by
the three states); (d) bit 6 of `$08FA` and the tables at `01:E0E5..E194`.

## Class overlay phase 4 (OGRE-64): own attacks, hit counts and sprites

A new class can set `attack_front`, `attack_back` (attack codes, 0..255), `front_count`, `back_count` (0..15), `sprite` (battle sprite
sheet, 0..49; 50..65 are new sheets added by mods, OGRE-69) and `map_sprite` (map sprite, 0..49; 52..61 are new sprites added by mods)
in its `classes` row; an empty cell keeps the base class's value. `sprite` and
`map_sprite` exist only for new classes (`class_sprite` has no rows above 101 and `01:E068` is not a table of the schema yet).
The new sheets and map sprites are in docs/GRAPHICS.md "New unit art".

Readers found by sweeping the code (`tools/disasm.py`, a recursive scan of the coverage blocks for the operands `F571`, `F5D6`,
`F50C`, `E357`, `E067`, `E068`) and `OGRE_WATCH` runs of the first battle. All of them index by the effective class (`$085A`), so the
hooks read the raw class (`$07BA`) of the same unit and replace the value in A after the original read:

| Data | Reader | Unit | Hook (block entry, M1 X0) |
|---|---|---|---|
| attack code `03:F571 + class` (front, position < 5) / `03:F5D6 + class` (back) | `03:8AE9 LDA ($0A),Y` (`03:8ACA` loads the base) | `$0E81[$F936]` | `03:8AD1`, `03:8AD4` (two entries of the same code) |
| count byte `03:F50C + class` | `03:EF66` in `03:EF5C` (a unit is placed: organise, level-up, creation) | `$0E81[X]` | `03:EF5C` (M1 X0 and X1) |
| count copy at battle start | `03:8300 LDA $0DCD,Y` (high nibble to `$F996`, low nibble = position) | `$0E81[Y]` | `03:82F4`, `03:82FE`; a position < 5 takes the front count, else the back count |
| battle sprite sheet `01:E357 + class` | `03:8957` | `$0E81[$F936]` | `03:8948` |
| same, second loader | `03:DFE1` (reached through `03:DFCC` or `03:DFDC`) | the unit of `03:DF3D` (X at `03:DF53`, kept for these two) | `03:DF3D`, `03:DFCC`, `03:DFDC` |
| map sprite `01:E068 + class - 1` | `02:9599`, `02:C280`, `02:F9CC`, `05:CF5F` (X = unit) and `03:E392` (`01:E067`) | X, or `$0E81[dp $0E]` | `02:9594`, `02:C275`, `02:F9C7`, `05:CF5D`, `03:E391` |

`01:F2E8` and `01:F5B9` also read `01:E357` but are in no block reached by the saved states (not hooked). Each hook runs the block with
`interp_one()` up to the read, lets it read, replaces A and runs the rest, so flags and the Lord special case (sheet 0x25, map sprite
0x26 chosen by `$F620`) stay as in the original. The attack code is also an attack name (`attack_names`, `01:E3BD`) and effect.

Verified (game, `ogre.state`, first battle, `--auto-dismiss`, 2500 frames; script `tests/run_class_battle_check.py`):
- Player: fighter slot 1 poked to class 126 (base 1) with attack 102 and counts 5 / 6: `$F93A` = 102 (16 without the columns), the
  box shows ICECLOUD, `$F996` of the unit is 5 (1 without), `$F941` 9 (4 without); sheet 12 shows another sprite.
- Enemy: unit 100 (the Wizard) poked to class 126 (base 19), attack 66 and count 3: `$F93A` = 0x42 (0x2C without), `$F996` of the enemy 2 (1
  without; 3 minus one used attack) and sheet 1 draws a fighter sprite; the enemy fights normally. A creation from a `stage_units`
  record is the same path as the roster test (OGRE-61); no battle was started from stage 0.
- Map: the Lord of stage 0 poked to a class with map sprite 13 (base 78) is drawn with another sprite on the stage map.
- Recompiled and `--interp` runs give the same per-frame hash with the mod, and the no-mod hash is unchanged.

Gaps: a unit placed only by the organise screen was not run (the unit's `$0DCD` byte is checked at battle start instead; `03:EF5C`
itself was not seen running in game: the new-game party is not made through `03:EC5F`, so `--force-class` cannot reach it); the unit list / status screens' use of `02:9594`, `02:C275`, `02:F9C7`
was seen in game in OGRE-70 (the own map sprite is drawn on the status screen and in the organise screen's formation box, docs/GRAPHICS.md 3.10); an `encounters` battle was not started (the enemy was tested
by poking the class into an enemy unit, creation from `encounters` / `stage_units` was tested in OGRE-61).

## Stage overlay (OGRE-68): a stage added by a mod

The per-stage tables cannot grow (docs/CAMPAIGN.md 7.1 lists all of them with their readers: the 12 pointer tables of the stage loader
`05:8000`, `05:D443`, the map record `00:D2B7`, the graphics record index `00:CFF9`, the name and title pointers, `cities`, `shops`,
`encounters`, `stage_units`, the flags `$1723..` and the unlock state `7F:7000..`). Like items and classes, the new stage is therefore kept
by the engine and answered when the original tables are read. It is not a table of its own: `[new_stage]` (docs/MODDING.md "New stages")
points at a small INI file. The rows it touches:

| Table | Row | New stage |
|---|---|---|
| `locations` | 30 (object 32, the hidden location of stage 29) | `x`, `y` of the stage file; the original row is (232,88) |
| `location_labels` | 30 | `label` of the stage file; the original is "DRAGON'S HAVEN" |
| `stage_names`, `scene_titles` | base stage's row | not written: the engine serves the name and the title (text window `11:7C00`) while the stage is played |
| `stage_units` | base stage's rows | not written: the engine serves the roster (window `05:6000`) |
| `stage_links` | | not changed: the unlock rule is the stage file's `unlock_after` (the 40 bytes list stages 0..28 only) |
| dialogue block | base stage's pointer `00:FEB3 + 3 * base` | OGRE-71: the block with the mod's lines, compressed, in a window |
| script pointers and lists | base stage's rows of `07:8782`, `07:87BE`, `07:84AE`, `07:87FA` | OGRE-71: the mod's scripts (window `07:6000`) |
| `cities` | base stage's list pointer `05:D227 + 2 * base` | OGRE-71: the mod's records (window `05:6000`, names in `09:6000`), up to 20 |
| `shops` | the rows the mod names | OGRE-71: shadow rows of `07:CACA` |
| `stage_music_type`, `scene_music` | base stage's row, row 25 | OGRE-71: type 6 and the mod's upload and head |

Tested: `tests/test_stageext.c` (parsing, windows, shadows, unlock rule, errors), `tests/run_new_stage_check.py` (in game).

## Class overlay phase 6 (OGRE-81): own leader flag and compatibility

Both tables are read through the effective class (`$085A,X`, the base class): `LDA $085A,X / DEC / TAX / LDA table,X` with the unit slot in X. Per site a hook runs the block up to the `LDA $085A,X` (slot), then to the table read, lets it read, and replaces A with the own value of the unit's raw class (`$07BA`) when it has one (`classov.c`, `Site` list). A read by a fixed unit 0 (`00:8107`) uses slot 0.

| Table | Sites (block entry, read) |
|---|---|
| leader `02:FF93` (0/1; the Change Class check `02:9A12`, `02:DE4C` reads by the chosen class) | `02:9575/957C`, `02:A268/A282`, `02:A47D/A484`, `02:A56F/A58D`, `02:BFBB/BFC6`, `02:E2C6/E2CD`, `09:9495/949B`, `09:94E3/94E8`, `09:96E6/96EB` |
| compatibility `03:F63C` | `00:80FE` and `00:8101` / `8107`, `03:8DCA/8DCB`, `03:8DD9/8DDA`, `03:8DF9/8DFA`, `03:DA16/DA31`, `03:DA49` and `DA4B` / `DA65` (an `SBC`, done by hand), `05:875D/8762`, `06:8612/862C` and `8640` |

The leader icon of the unit status screen (`02:B98E`, `02:D200`) is served since OGRE-83, see phase 7. Verified (game): leader through `02:955A` (carry), compatibility through `03:8DBF` (the target pick), both run with `--call` in `tests/run_class_flags_check.py`; the other sites are the same shape, checked in the code only.

## Class overlay phase 7 (OGRE-83): own Change Class targets and leader icon

The Change Class list builders (`02:9946` and `02:DD73`, after the JSR that precedes them, and `09:95DF`) fill `$0390,Y` for the unit slot in `$038A`: level `$14`, alignment `$16`, charisma `$18` are stored from `7E:F148`, `0C1A`, `7E:F42C`, then the pointer `09:AD4C + 2 * ($085A - 1)` leads to a byte list (0-terminated, in bank 09) whose ids are checked one by one by `02:9988` / `02:DDB6` / `09:9619` against the rows `09:AED4` (level), `AF21` / `AF6E` (alignment min / max), `AFBB` (charisma). The list holds at most 22 ids. Rule: a target is offered when level, charisma and alignment meet its row; nothing else (no class-change formula beyond the table).

For a unit whose raw class (`$07BA`) is a new class with `change_to`, a hook at the three entries runs the code to the stores of `$14/$16/$18` (`02:9961`, `02:DD8E`, `09:95F4`), then writes the list itself: each `change_to` id that meets its requirements (a new id from the mod row, a regular id from the game's rows `09:AED4..`), the new classes whose `change_from` names the raw class, the 0 terminator, and continues at the end of the routine (`02:9987` RTS, `02:DDE3`, `09:9615`). Other units are unchanged (`change_from` of the base class still goes through the list-end hooks `02:9982`, `DDAF`, `09:9610`; `change_from` may now name new ids, matched against the raw class).

Leader icon: `02:B98E` and `02:D200` read `LDA $FF93,X` (X = effective class - 1) in the block that follows `JSR $D9D1` (return `02:B972`, `02:D1E3`) of the label routines `02:B93E` / `02:D198`. The label hook remembers the slot; hooks at the return addresses run to the read and replace A with the own leader flag of the slot's raw class when it has one.

Tested in game: `tests/run_class_change_check.py` (CTest `class_change`: `--call 09:95DF`, the list at `$0390`; `$12CB` after `02:B93E` and `02:D198`).

## terrain_speed names (OGRE-98)

`terrain_speed` (10 movement types x 20 terrain values, u16 at `07:D661`) accepts names in a mod: a row id may be a movement type
name, a column header a terrain name (`res/schemas.c`, `col_alias` / `row_alias`); the numbers `t0`..`t19` and 1..10 still work, and
the installer exports the numeric form. In game, `tests/run_terrain_speed_check.py` reads the speed through `00:D4CB` (the lookup of
`00:D4BD` after the position shift; the harness enters with 8-bit A, which would cut the shift) for the movement types 0, 2, 3, 5,
7, 8 and 9 on cells of the terrain values 0, 1, 3 and 15 of `ogre.state` (value from `00:D32F`) and the result equals the table
entry; a mod using names and a mod using numbers read the same new speed and give identical per-frame hashes.

Movement types (row = type + 1; the type is the `movement` column of `classes`). The name comes from the classes that use the
type; the speed rows agree (evidence = the row of `terrain_speed`).

| Type | Row | Name | Classes | Evidence |
|---|---|---|---|---|
| 0 | 1 | `large_flyer` | GRYPHON COCKATRIS WYRM WYVERN | nearly flat row, 1440-1504, no 0 or 256 |
| 1 | 2 | `small_flyer` | GHOST PHANTOM HAWK MAN EAGLEMAN RAVENMAN ANGEL CHERUBIM SERAPHIM IMP DEMON DEVIL FAERIE PIXIE SYLYPH | row like type 0, wall 896 |
| 2 | 3 | `human` | FIGHTER KNIGHT PALADIN ... LORD, GENERAL, golems, giants | walkers: water 896, plains 1440, sky 0, wall 256 |
| 3 | 4 | `scout` | NINJA AMAZON VALKYRIE TIGERMAN VAMPYRE PUMPKIN | walker row, faster in forest and mountains than type 2; name is a guess from the classes |
| 4 | 5 | `fire` | WEREWOLF ROCKGOLEM FIREGIANT HELLHOUND CERBERUS RED dragon SALAMAND | fastest on volcano (1440, others 896) |
| 5 | 6 | `ice` | MUSE ICEGIANT SILVER GOLD PLATINUM dragons | fastest on snowfield, snowy forest and snowy road (1472-1504), slow desert (896) |
| 6 | 7 | `undead` | ZOMBIE | fastest on marsh (1472) while walkers read 896 |
| 7 | 8 | `swimmer` | MERMAID NIXIE | fastest on light water (1504), 896 on most land |
| 8 | 9 | `sea_monster` | OCTOPUS KRAKEN | fastest on dark water (1504), 896 on most land |
| 9 | 10 | `vampyre` | VAMPYRE | 896 almost everywhere (only road 1152, town 1216); the one class with this type |

Terrain values 0..19 (the table columns; 20 and up are clamped to 19 by `00:D4BD`). Names and evidence are the OGRE-47 table in
`docs/GRAPHICS.md` 3.9, one name per value, same grades; no value is unused. Name in the mod = the name with `_` for space.

| Value | Name | Grade (see GRAPHICS.md 3.9) | Evidence |
|---|---|---|---|
| 0 | `light_water` | verified (game) | swimmer type 7 fastest (1504), walkers 896 |
| 1 | `dark_water` | verified (game) | the sea of stage 0 (cell 1,1 of `ogre.state` reads it); sea_monster type 8 fastest (1504) |
| 2 | `shoals` | verified (visual) | sand in water; only undead is faster than on water |
| 3 | `plains` | verified (visual) | grass; walkers 1408-1440; in-game check cell 235,172 |
| 4 | `snowfield` | verified (game) | ice type 5 fastest (1472) |
| 5 | `forest` | verified (game) | tree tiles; walkers 1408-1472 |
| 6 | `snowy_forest` | verified (game) | ice type fast (1440) |
| 7 | `ruins` | verified (game) | WRAITH, ZOMBIE, ROCKGOLEM encounters |
| 8 | `marsh` | verified (game) | undead fastest (1472), walkers 896 |
| 9 | `mountain` | verified (game) | humans slow (1152), fire fast (1440) |
| 10 | `mountain_base` | verified (visual) | "base" is a guess |
| 11 | `snowy_mountain` | verified (game) | ice type fast (1440) |
| 12 | `volcano` | verified (game) | fire type 1440, others 896 |
| 13 | `cliff` | verified (visual) | walkers 896 |
| 14 | `desert` | verified (visual) | ice type 896 |
| 15 | `road` | verified (game) | best ground speed for walkers; in-game check cell 199,244 |
| 16 | `snowy_road` | verified (game) | ice type 1504 |
| 17 | `sky` | verified (game) | walkers read 0 (impassable), flyers fly |
| 18 | `wall` | verified (game) | walkers read 256 (blocked), small flyers 896 |
| 19 | `town` | verified (visual) | houses |

Values 20..26 exist on the map (headquarters, walled sites) but are not columns: the speed lookup clamps them to 19.

## map_objects (OGRE-126)

The codes of the hidden map objects of stages 0..29. Layout (verified, code `05:8050`, `05:810C`, game): the word at `05:D1EB + 2 * stage` points into bank 05 to a list of one code byte per object, ended by `FE`; the loader copies it to `$1C9D + 2 * k` (`$1C9E + 2 * k` belongs to the town list). The 30 lists are packed from `05:F8A2` (file `0x2F8A2`), each followed by `FE FF`, 203 objects in all. The table has one row per object in that order (row = objects of the earlier stages + object + 1) with the read-only columns `stage` and `object` (0-based, the index `k`) and the column `code`.

Codes (handler `05:8B35`, `docs/CAMPAIGN.md`): `$00..$7F` an object of the town list (the low 5 bits index `$1C26`), `$80..$BF` a hidden item (message 7), `$C0` and `$E0` buried treasure, `$C1..$C7` Chaos Gates that set `$1741 + (code - $C1)`. A mod may write `0..199` and `224`: `$C8..$DF` and `$E1..` would write past the flags `$1741..$1747`, and `254` (`$FE`) would end the list. The list cannot grow or shrink: the pointers, the `FE FF` bytes and the count `$1605` stay as they are, so a row that is not in the table is rejected (id out of range). The position of object `k` is not in the list: the map scan fills `$1AE5` / `$1B5D` from the stage map (`docs/GRAPHICS.md` 3.9), so a mod chooses the object by its index, not by a position.

Verified: unit test `test_table` (203 rows, byte-exact export and re-import, bad code with file and line); in game `tests/run_map_objects_check.py` (CTest `map_objects`): the stage loader `05:8000` loads stage 0, a visit (`--call 05:8B26`) of object 0 with the example mod `chaos-gate-stage0` (code `$C3`) sets exactly `$1743`; without the mod it sets none.
