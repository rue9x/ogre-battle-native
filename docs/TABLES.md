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

Not exercised by any dynamic scenario: items (names, value, stats), shops, recruit, `class_sprite`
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
| attack_counts, attack_front, attack_back | 03:F50D, F572, F5D7 | 101 each |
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
- recruit ptrs: long `02:89B0` (S/R, not D); `01:C041` abs. recruit lists reached through the pointer (`09:ABC3`).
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
Equipment stat columns have 100 rows (ids 1..100): `03:8228 CPX #$64` guards the stat copy.
Ids 101..200 therefore only have name and value.

| Table | Base | Bytes |
|---|---|---|
| name pointers (word) | 07:BD46 (read as `BD44 + 2*id`) | 400 |
| name text | 07:BED6 .. C478 | 1,442 |
| value (u16) | 07:C612 (read as `C610 + 2*id`) | 400 |
| str, int (s8) | 07:C7A3, C808 | 100 each |
| res_physical, fire, cold, lightning, black, white (s8) | 07:C86D, C8D2, C937, C99C, CA01, CA66 | 100 each |
| shops (5 bytes per stage) | 07:CACA | 145 |

All bank 07; there is no free space (zero runs are table rows).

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
2. Extend to classes after a survey of the raw-id partitions (remap table `03:EAD4`, lord tests, growth guard) and
   of the unit records in SRAM and event/AI scripts, and probably only allow new classes in a defined id range.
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

Table notes: `code` is decimal in the TSV (0x66 = 102). Names are text in the same escape syntax as other text
tables; they cannot grow (the block is exactly the 54 strings), a shorter name pads with NUL. Changing a `code`
changes which attack shows which name; keep the list order tied to the name order. Mod effect (verified game):
`rename-icecloud` (name row 23 = GLACIER) makes the box read GLACIER in the same battle.
