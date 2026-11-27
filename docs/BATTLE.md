# Battle: attacks, spells and abilities (OGRE-51)

How the battle code turns a class's attack code into targets, damage and an effect animation, and which parts are
table data that mods can change. Grades: **verified (game)** = seen in a run (`ogre.state`, first stage-0 battle,
`--interp`, `--auto-dismiss`, WRAM dump or screenshot, a mod changed the outcome); **verified (code)** = read in the
disassembly (`tools/disasm.py` with M=1, X=0; calls through `JSR $1199` carry a 3-byte inline target), not run; **guess**
= inferred. Addresses are `bank:address`; table offsets are ROM file offsets.

Method: `--watch` in an `-DOGRE_WATCH` build (reads), a temporary write hook in `wr8` (not committed) to find the
writers of the HP words, and WRAM dumps at several frames. Low RAM is mirrored in banks 00-3F, so a write watch on
`$099A` has to match the mirror bank (the code runs with DBR 3: `03:099A`).

## 1. Where an attack code comes from

`classes` columns `attack_front` / `attack_back` hold one code per class (`attack_counts` is kept raw). `03:8AB1` (verified
game: reads `03:F5EE`, `03:F626` for the Lord and class 24): `$F9AA,slot` is the battlefield position 0..14; position `< 5`
reads `attack_front` (`03:F571 + class`), otherwise `attack_back`. The code is stored in `$7E:F93A`. Attacker slot `$F939`,
class `$F938`, side `$F934` (`$FF` player, `$00` enemy), battle mode `$F92E` (0 in all runs).

Code classes (verified code, `03:8AFF..8BE4`):

| Code | Meaning | Grade |
|---|---|---|
| `0x00..0x1F` | weapon attack, target pattern `target_pattern` rows 1..15 | verified (game): fighters use code 0x10 |
| `0x20..0x3F` | magic; `code & 0x1F` < 4: picks the element the target resists least (`03:8EEA..8F5A`); 4..10: random pick from the lists at `03:901E`; 11..16: list at `03:9055` indexed by `$F996` | verified (code); 0x2C verified (game): the enemy Wizard casts it (damage 33) |
| `0x40..0x5F` | physical-type special, pattern `03:90BB` | verified (code) |
| `0x60..0x9F` | magic with fixed targets (all 10 positions via `03:8CE3`) | verified (game): ICECLOUD 0x66 |
| `0xA0..0xC0` | abilities: Tarot-like and support effects, own phases (`03:A8B9`, `03:AAAB`) | verified (code), meaning of single codes guess |

Bits of a code: bit 5 (`0x20`) = magic (uses `$F8A1` magic power, else `$F879` physical power, `03:BD35..BD4E`; verified
code); bits 2-4 = element `$F93B` = `(code >> 2) & 7` (`03:8B1F..8B41`); verified (game): code 0x66 gives `$F93B` = 1, 0x2C
gives 3, 0x10 gives 4. Codes `0xA3..0xB0` set `$F93B` by hand (4, 2 or 3). Bits 0-1 (level) are not read by the damage code
(guess: only the name list and the effect list see them). There is no per-code power or hit-count table.

## 2. Targets: `target_order`, `target_pattern`

`03:8D7A` takes a (start, count) pair from `[Y + 2 * column]`; `03:8BA8` looks for an opposing, living unit whose position
`$F9AA` equals one of `target_order[start .. start+count-1]`, in list order. If none is found it moves 10 bytes on
(`03:8D91`: the next try) and repeats, so the 20 rows are 4 tries of 5. Weapon codes start at row 1 (`03:909D`, column =
position % 5); spell codes 0x20..0x5F start at `03:90BB` (rows 16..20, all `(3, 10)` = every position). `target_order`
(`03:908D`) holds 7 8 9 0 1 2 3 4 5 6 7 8 9 5 0 4 (position numbers; verified ROM). Verified (game): setting rows 16..20 to
(7, 1) made the enemy Wizard's 0x2C hit the fighter at position 4 (slot 3, HP 83 -> 51) and spared the Lord (HP 80). Rows
1..15 set to a window without enemies only fell through to rows 16..20 (enemy still hit): verified (game).
Codes 0x60..0x9F use fixed `03:8CE3` (start 3, count 10) in code, not the table (verified code).

## 3. Element and resistance: `attack_element`

`03:C0D3`: `X = [03:8FF8 + 2 * element]` when `$F934 != 0`, `+ 0x1A` bytes when `$F934` = 0 (`03:C0BA..C0D3`), then the byte
`[X + class]` is the target's resistance and multiplies the damage (`03:C0DE..C0F2`, percent). Words 0..5 (side
`$F934 != 0`): `03:F705 03:F76A 03:F7CF 03:F834 03:F6A0 03:F899` = fire, cold, lightning, black, physical, white columns
of `classes` (base - 1, class ids start at 1). Words 13..18 (the other side) are the same columns shifted
(`03:F685 F6E9 F74D F7B1 F621 F815`, i.e. column base minus 0x1C..0x20): their use was not traced (guess: columns with
an extra offset for the other side's class ids). Words 6..12 (`F899 F620 F684 F6E8 F74C F7B0 F814`): unused in the runs.
Verified (game): row 5 (physical, the fighters' code 0x10) changed to fire (`F705`): enemy Wizard (physical 20, fire 32)
HP after the round 75 -> 80; to `F769` 83. ICECLOUD itself did no HP change in this battle (no write to the HP words), so
cold was not demonstrated.

## 4. Damage: `damage_base` and the HP words

HP is a u16 per unit id at `$099A` (player ids 0..99) and `$0A62` (enemy ids 100+); max HP `$0ADA` (guess); `03:C27B`
subtracts the damage word `$04` and writes `03:C290` (verified game: write watch, Lord 80 -> 47).
Flow (verified code, `03:BD19..C27B`): `03:C1D5` base `$02 = damage_base.by_mode[$F92E] + (power >> 1)` where power is
`$F879` or `$F8A1` of the attacker slot (set at battle start by `03:8712..87D6` from stats and luck); then a terrain term
(`03:BCD9`, `01:E194` by movement type), minus `|$F8B5 - $F926| / 5`, plus `rand(8)+1`; per target `03:C06A..C189`: minus the
target's defence terms, times the element resistance, `+ damage_base.by_status[$F901[unit]]` (`03:C153`), minimum 1,
code 0x13 = 0, 0xA3 x1.5, then applied. Verified (game): `damage_base` row 1 (`by_mode[0]`) = 30: Lord HP 47 -> 17, enemy
75 -> 45 (all attacks get +30 in the base). `by_status` was not changed in a run (grade: verified code).

## 5. Effect animation

| Table | Layout | Grade |
|---|---|---|
| `attack_effect` | list `03:954B` (67 codes, FF end), kind `03:958F`, `01:E0E5`, `01:E128`. `03:93B8` scans the list for `$F93A`; entry index X -> `$1CEF`, kind -> `$1CF2` (bit 7 of `E128[X]` adds 1 on the player side) | list scan and reads verified (game); meaning of `anim_arg` (`E0E5`, passed to `04:D5AC` with Y=0x30, a sound or sprite parameter) and `anim_flags` low bits: guess |
| `effect_kind` | 91 records x 7 bytes at `03:95D2` (u16, u16, u8, u8, u8) selected by `kind & 0x7F` (`03:9406..947E`); `b2` x 3 indexes the 3-byte pointer table `00:FC28`, `w1` etc. go to the graphics loader | verified (code); field meanings guess; extent 91 (max kind 0x5A) |
| `effect_handler` | 18 codes at `03:AACD` (FF end) -> index `$1D11` -> `JMP (03:AB05,X)`; `01:E16B` flag (0 ends the phase early, `03:AAED`) | verified (game): swapping row 11 (ICECLOUD, code 102, `03:B10A`) for row 2's handler (`03:AC00`) removes the ice animation (screenshots `frame 1100`) |

Spell palette: the 7 callers of `03:B2E2` (`03:AC24 ADA8 AE4B B006 B0DF B116 B1C2`) each load a palette number into `A` and
call `04:D5C4` right before; the number is an immediate in the handler, so `pal_effect` (GRAPHICS.md 3.6) is chosen by
the handler, not by a table. A mod that needs another palette per spell should change `effect_handler`. Verified
(code); the palette of each handler was not listed.

Other code lists seen (not exported): `03:AA20` 13 codes (`03:A8B9`) with a byte per code at `03:AA2E` -> `$1D0B`;
`03:A593` code list (`03:A5AD`, handler `03:A671`); `03:937E` list (digits, `S T , - M`: a text/number list for the
FF branch of the name lookup); `01:E3F3[class]` timer (`03:A89F`); `01:E1xx` tables read at `03:93D3`, `03:94F5`.

## 6. What is not decoded

* A per-code spell level, hit count and MP-like cost: none found; `attack_counts` (packed) was not decoded.
* The side-B words of `attack_element`, `by_status` semantics (`$F901`), `$F8B5`/`$F926`, `anim_arg`, `effect_kind` fields.
* Banks of lists at `03:901E` / `03:9055` (random spell groups): documented above, not exported.
* New attack codes: a code the lists do not name has no name (`attack_names` FF branch) and no effect.
