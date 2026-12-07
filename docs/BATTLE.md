# Battle: attacks, spells and abilities (OGRE-51, OGRE-59)

How the battle code turns a class's attack code into targets, damage and an effect animation, and which parts are
table data that mods can change. Grades: **verified (game)** = seen in a run (`ogre.state`, first stage-0 battle,
`--interp`, `--auto-dismiss`, WRAM dump or screenshot, a mod changed the outcome); **verified (code)** = read in the
disassembly (`tools/disasm.py` with M=1, X=0; calls through `JSR $1199` carry a 3-byte inline target), not run; **guess**
= inferred. Addresses are `bank:address`; table offsets are ROM file offsets.

Method: `--watch` in an `-DOGRE_WATCH` build (reads), a temporary write hook in `wr8` (not committed) to find the
writers of the HP words, and WRAM dumps at several frames. Low RAM is mirrored in banks 00-3F, so a write watch on
`$099A` has to match the mirror bank (the code runs with DBR 3: `03:099A`).

## 1. Where an attack code comes from

`classes` columns `attack_front` / `attack_back` hold one code per class (`front_count` / `back_count` hold the attack counts, section 6). `03:8AB1` (verified
game: reads `03:F5EE`, `03:F626` for the Lord and class 24): `$F9AA,slot` is the battlefield position 0..14; position `< 5`
reads `attack_front` (`03:F571 + class`), otherwise `attack_back`. The code is stored in `$7E:F93A`. Attacker slot `$F939`,
class `$F938`, side `$F934` (`$FF` player, `$00` enemy), battle mode `$F92E` (0 in all runs).

Code classes (verified code, `03:8AFF..8BE4`):

| Code | Meaning | Grade |
|---|---|---|
| `0x00..0x1F` | weapon attack, target pattern `target_pattern` rows 1..15 | verified (game): fighters use code 0x10 |
| `0x20..0x5F` | spell or special with a fixed code; targets from `03:90BB` (rows 16..20, all positions); no pick, the code is the spell | verified (code); 0x2C verified (game): the enemy Wizard casts it (damage 33) |
| `0x60..0x9F` | magic with fixed targets (all 10 positions via `03:8CE3`) | verified (game): ICECLOUD 0x66 |
| `0xA0..0xBF`, `0xE0..0xFF` | bit 5 set: low 5 bits < 6 = ability phase (`03:8BE5`, jump table `03:8BF3`: Tarot-like and support effects, own phases `03:A8B9`, `03:AAAB`); = 6 fixed targets; above 6 a normal attack with pattern `03:90BB` | verified (code), meaning of single codes guess |
| `0xC0..0xDF` | spell group: not a spell itself. `03:8EEA` turns it into a concrete code, then the code is run again (`03:8BA5`). By the low 5 bits: 0..3 the element the target resists least; 4..10 a random list (section 7); 11..16 a level list (section 6); 17.. the lists 8 and 9 (section 7) | verified (game): classes 82..98 (`0xC5..0xD4`) draw their spells from the lists, and a mod changing a list changed the codes cast; verified (code) for the rest |

Bits of a code: bit 5 (`0x20`) = magic (uses `$F8A1` magic power, else `$F879` physical power, `03:BD35..BD4E`; verified
code); bits 2-4 = element `$F93B` = `(code >> 2) & 7` (`03:8B1F..8B41`); verified (game): code 0x66 gives `$F93B` = 1, 0x2C
gives 3, 0x10 gives 4. Codes `0xA3..0xB0` set `$F93B` by hand (4, 2 or 3). Bits 0-1 are not read by the damage code
(guess: only the name list and the effect list see them). There is no per-code power or hit-count table; the hit count
is a per-class value (section 6).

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
of `classes` (base - 1, class ids start at 1). Words 13..18 (side `$F934` = 0, the enemy attacking a player unit) are not class columns: `03:C059..C068` sets the
resistance lookup bank `$12` to `$7E` and the index to the player unit id (`$0E81`), so the byte read is
`7E:[word + unit id]`: the per-unit resistance arrays of the player army in WRAM (100 bytes each, filled at unit creation
from the class columns): `F685` fire, `F6E9` cold, `F74D` lightning, `F7B1` black, `F621` physical, `F815` white. Verified
(game): the Lord (unit 0, black 25, fire 32) hit by the enemy Wizard's 0x2C: row 17 (the black word of this side; id 17
in the TSV) set to `F685` changes the Lord's HP 80 -> 47 into 80 -> 50 (damage 33 -> 30: a higher resistance value
means a higher defence term). Words 6..12 are never used: the element is 3 bits, so elements 6 and 7 of the first side
would read words 6 and 7 (`F899`, `F620`; no class uses an element above 5), indices 8..12 can not be reached, and
elements 6 and 7 of the other side would read words 19 and 20, which are the start of the random list pointer table
(section 7). The table export has 19 rows (words 0..18).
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
75 -> 45 (all attacks get +30 in the base). `by_status` is read with `$F901[unit]`:
`03:C13B..C153` takes the unit id `$F93D` (player unit; `$F934` = 0, the enemy attacks) or `$F93E` (`$F934` != 0) and
adds `by_status[$F901[id]]` to the defence term `$04` (4 = 4 less damage, -4 = 4 more). Verified (game): `--hold16`
of `$F901` = 0/1/2/3 for unit 0 (the Lord) gives Lord HP 47, 51, 47, 43 after the enemy Wizard's hit and enemy HP 75, 79, 75,
71, which fits the words 0, 4, 0, -4. `$F901` is one byte per unit id; the value is set at unit creation (`03:EB95`, from
field `$0F` of the unit record, called by `05:826D`, `05:9184`, `05:BF8A`, `04:F810`), from the formation menu (`02:8658`,
`$1271 & $1F`) and cleared at `02:C0D7`. The word table has 4 entries; a value above 3 reads the bytes after it (code).
The other readers are `03:867F` and `03:8932` (the stance of the attacker, copied to `$F92E`, which picks the target: section 10),
`02:CB4C` (`& 3` to `$03AB`) and `04:DBCE` (an OR into `$F9E8`). (The earlier list `03:8075`, `03:BCF3`, `03:BD06`, `03:88AA`,
`03:8DA3` read `$F92B`, `$F925`, `$F92F` and `$F92E`, not `$F901`.) The unit id used as index of an enemy attacker is 25 (setting the
byte of unit 25 to 1 changed which player unit the Wizard hit). States 1 and 3 are target stances, section 10.

### 4.1 The terms `$F8B5` and `$F926` and the whole generic damage line (OGRE-138)

* `$F8B5[slot]` (one byte per battle slot 0..9, `7E:F8B5..F8BE`) is **the unit's alignment** (0..100, the `ali` stat). It is filled for every slot of
  the round list at battle start by the loop `03:820A..82B1` (`STA [$00],Y` through the pointer `$F8B5`, `03:8291`): the roster id `$0E81[unit]`
  below 100 takes `$0C1A[id]` (the Lord's alignment is `$0C1A`, CAMPAIGN.md 4; id 1 reads `$0C1B`, and so on), a roster id from 100 up takes
  `$F412[$07BA[id]]` (the class's alignment column). Verified (game): `--trace-damage`: the Lord shows 72, a poke of `$0C1A` = 10 shows 10.
  Nothing else writes it during a battle (static search of every `$F8B5` operand in the ROM: the loop above and the readers below).
* `$F926` is **the daylight level**, one byte, set once per battle by `05:92B4..92F0` (the battle entry that also stores the terrain `$F925`
  and the two unit ids `$F93D`, `$F93E`): `05:92EA` calls `05:9261` and `05:92ED` stores its result. `05:9261` returns 0 when `$1667`
  is set (a scripted battle); otherwise, with the clock byte `c = $1571` and the stage offset `o = $15FD` (CAMPAIGN.md 3):
  `t = (c + o) & $FF`; `t` >= 128 (signed negative) or < 3: 0; 3..5: 25; 6: 50; 7..9: 75; else `d = (c - o) & $FF`:
  `d` < 15: 100; 15..17: 75; 18: 50; 19..21: 25; 22 or more: 0. Verified (game): clock 4 gives 25 and clock 12 gives 100 in the first battle
  (stage offset 0); the base game's first battle reads 75.
* Both are used the same way, as an alignment mismatch term `|alignment - daylight| / 5` (integer division, `$4204 / 5`), subtracted
  once from the attacker side and once from the target side:
  * attacker base (`03:C201..C21F`): `alignment = $F8B5[attacker slot]`, subtracted from `$02`;
  * target defence (`03:C076..C09C`): `alignment = $F8B5[target slot]`, subtracted from the defence word `$04` (a borrow also decrements the
    word, `03:C09E`: a code quirk, it only matters when the defence is smaller than the term);
  * the other readers are the special attack handlers (`03:BCB6`, `03:BDC4`/`BDDC` (`(alignment >> 1) + power - |alignment - daylight| / 4`),
    `03:D540`, `03:DCB2`/`DCB7`, `03:D2FD`, `03:DD79`, `03:BA05`): `03:BDC4`/`BDDC` is the heal of 4.2; the others are not reached by any hit of the tested codes and are not decoded.
* The generic line for an attack code below `0xA0` (verified: `tools/battle_damage.py` predicts every hit of three battles):
  * code bit 5 clear = physical, power word `$F879[slot]` (strength + a signed offset, `03:8250..8264`); bit 5 set = magic, power word
    `$F8A1[slot]` (intelligence based, `03:827D..828F`); `03:BD42..BD4B` picks the pointer `dp $0D`;
  * attacker base `$F949` (`03:C1D5..C248`): `damage_base.by_mode[$F92E]` (`03:C25D`) `+ (power >> 1) + 2 * speed(class $F938) - |ali - day| / 5
    + rand(8) + 1 (+ 8 when `$F982[attacker] & 4`)`; `speed` is the terrain nibble of section 9 (`03:BCD9` with the terrain `$F925`);
  * per target defence `$04` (`03:C016..C189`): `8 if $F982[target] & 4` `+ (target power >> 1) + 2 * speed(target class $085A[roster id])
    - |ali - day| / 5 + rand(8) + 3`, then `* resistance / 100` (the low byte, or 255 when above 255; the resistance byte is `[dp $10] + class or
    id` of element `$F93B`, `03:C0B7..C0F5`), then `+30%` of it when `$F931 & $40` and `$F934 = 0` or `-30%` (minimum 1) when `$F931 & $20` and
    `$F934 != 0` (`03:C1AA`), then `+ damage_base.by_status[$F901[id]]` (`03:C153`, section 4 above);
  * damage = `base - defence`, 1 when that is 0 or negative (`03:C15D..C169`); code `0x13` = 0, `0xA3` x1.5 (`03:C171..C187`); then
    `03:C27B` subtracts it from the HP.
* `--trace-damage` prints a `dmgbase` line (`03:C24E`) and a `dmghit` line (`03:C27B`, one per target) with every input; the CTest
  `battle_damage` (tests/run_battle_damage_check.py) runs three battles and `tools/battle_damage.py` must match the base, the damage and the
  daylight of every hit, with a physical and a magic attack in each. Hits of codes `0xA0` and up: section 4.2.

### 4.2 Attack codes 0xA0 and up (OGRE-140)

`03:BD19` (state `$CC` = 16, the hits of one attack) copies the code `$F93A` to `$13` and clears `$14`. A code below `0xA0` (`$13 & 0xE0` = 0 or
less than `0xA0`) takes the generic line of 4.1. From `0xA0` on (`03:BD3C`):

| Code | Handler | Effect | Grade |
|---|---|---|---|
| `0xA0`, `0xA2` | `03:BDBE` (jump table `03:BD76` words 0 and 2) | heal (below) | verified (game) |
| `0xA1` | `03:BE1A` | sets `$F982[slot] \|= 4` (the +8 of the generic base and defence); no HP change | verified (code) |
| `0xA3` | `03:BD8C..BD92` | generic line with `$13` = `0x50` (physical), damage x1.5 at `03:C17F` | verified (game) |
| `0xA4` | `03:BE9E` | damage word `$04` = 999 (`0x3E7`) to every target | verified (game) |
| `0xA5` | `03:BEE0` | `RTS`, nothing | verified (code) |
| `0xA6`, `0xA8` | `03:BE26` | sets `$F982` bit 4, `$F93B` = 3, `$F93C` \|= 4 (a status); no damage here | verified (code) |
| `0xA7` | `03:BE6A` | sets `$F982` bit 3, `$F93B` = 3; no damage here | verified (code) |
| `0xA9` | `03:BE7F` | damage `$04` = target HP >> 1 (`$099A + 2 * id`), at least 1 | verified (game) |
| `0xAA` | `03:BEA5` | sets `$F982` bit 5, `$13` = `0x50`, then the generic physical line | verified (game) |
| `0xAB..0xB0` | `03:BD54..BD72`, base change `03:BFC7` | the generic physical line; `$14` = code - `0xAA`; `$13` = `0x50` (`0xAB..0xAD`), `0x4C` (`0xAE`, `0xAF`), `0x48` (`0xB0`) | verified (game) |

Codes `0xB1` and up (and `0xE0..0xFF` that get here) set `$14` = 7 or more, which indexes the table `03:BFD3` past its 6 words (code reads
other bytes as an address): not used by any class and not tested.

* **Heal `0xA0`, `0xA2`** (`03:BDBE..BE0D`, verified: `tools/battle_damage.py`, `dmgheal` lines): per target
  `$04 = ((ali >> 1) + magic power $F8A1[slot] - \|ali - daylight\| / 4 + rand(8)) >> 2` with `ali = $F8B5[attacker]`, daylight `$F926`, the draw from
  `03:E569` with A = 8 (16-bit arithmetic, the shift is logical). `03:C265` sees `$F93C` bit 4 and jumps to `03:C30E`: HP += `$04`, capped at the
  max HP `$0ADA`. The line prints `$04` before the cap.
* **Base change `0xAB..0xB0`**: after the base `$F949` (`03:C1D5`) the code `$14` jumps through `03:BFD3` and changes the base `dp $02` of the hits
  (`$F949` itself stays): `0xAB` x2 (`03:C00C`, 16 bit); `0xAC`, `0xAF`, `0xB0` base + (base low byte * 30) / 100 (`03:BFDF`);
  `0xAD` low byte `+= low byte >> 1` (`03:C006`, x1.5, the high byte is kept); `0xAE` unchanged. Everything after that is the generic line
  (defence, resistance, minimum 1; the element byte `$F93B` is set by hand for these codes, 4.1 and section 3).
* **Recoil `0xAD` and drain `0xAE`**: the state after the attack, `03:C392` (state 23), runs `03:C3FD` when `$F93C` bit 5 is set (codes `0xAD`
  and `0xAE`). `03:C3FD` puts the attacker slot into the target list and calls `03:C265` once more: code `0xAE` heals the attacker by `$F947`
  (the damage the last hit really did, written at `03:C2DC`, so the HP of the target is the limit); every other code of this state (`0xAD`)
  hits the attacker for `$F949 / 3`. `--trace-damage` marks these hits `self=1` (hooks `03:C44D` and `03:C46F`).
* Fields added to the trace: `aali`, `apow` (attacker alignment and `$F8A1` power), `srnd` (the draw of `03:BE02`), `hp` (target HP before the hit), `f947`,
  `f949`, `self`. The CTest `battle_damage` plays nine more battles in which a mod gives unit 1 and / or unit 100 one or two codes (12 codes: `0xA0`, `0xA2`,
  `0xA3`, `0xA4`, `0xA9..0xB0`), and `tools/battle_damage.py` predicts every hit (zero mismatches).
* Still not predicted: the HP cap of the heal (only `$04` before it is checked) and `0xB1` and up (not used, see above). The status flags of
  `0xA1`, `0xA6..0xA8` and `0xAA` are in section 11.

## 5. Effect animation

| Table | Layout | Grade |
|---|---|---|
| `attack_effect` | list `03:954B` (67 codes, FF end), kind `03:958F`, `01:E0E5`, `01:E128`. `03:93B8` scans the list for `$F93A`; entry index X -> `$1CEF`, kind -> `$1CF2` (bit 7 of `E128[X]` adds 1 on the enemy side, `$F934` = 0) | list scan and reads verified (game); `anim_arg` and `anim_flags`: see below |
| `effect_kind` | 91 records x 7 bytes at `03:95D2` (u16 `w0`, u16 `w1`, u8 `b2`, u8 `b3`, u8 `b4`) selected by `kind & 0x7F` (`03:9406..947E`); `b2` x 3 indexes the 3-byte pointer table `00:FC28` (LZ graphics decoded to `7F:0000`), `b4` (low 7 bits, if non-zero) x 3 indexes `00:FCDC` (a second graphics block decoded first). The effect's BG2 tilemap (OGRE-135): `w0` = rectangle size in tiles, low byte width, high byte height (`03:9460..9467` -> `$02`, `00:A18C`); `w1` = offset in `7F` of the tilemap words, used when `b4` is not 0 (`03:9463..9467`, `03:94B8..94C4`); `b3` = BG2 tilemap descriptor in `$2108` format (`03:946B..946E` -> `$79`, read as slot 1 by `00:A18C` via `LDA dpx $78`): bits 2..7 = VRAM base, byte address `(b3 >> 2) * 0x800`, bits 0..1 = screen size. The loader `03:94A1..94FF` decodes the block to `7F:0000`, builds or picks the tilemap (`b4` = 0: `03:E4F7` expands the `w0.lo * w0.hi` bytes at `7F:0000` to words at `7F:2000`, `w1` unused), then writes the `w0` rectangle at position 0,0 with `JSR 00:A18C` (`A` = 1 = BG2) | verified (code): `b2`, `b4` as indexes, the loader flow. Verified (game, CTest `effect_kind`, row 75 = ICECLOUD, VRAM at frame 1600 against the unmodded run): `w0` 0x1016 -> 0x0816 changes tilemap rows 8..15 only (`w0` high byte = height); `b3` 0x40 -> 0x20 moves the whole 22 x 16 rectangle from VRAM `0x8000` to `0x4000` (the `b3` low bits 0x41, 0x43 change no VRAM byte: size bits); `w1` 352 -> 0 changes tilemap entries and no other VRAM byte; `w0` = 0 skips the rectangle: preset `0x1C` of `03:E885` uploads `7F:0000` raw to VRAM from byte `0x6000` (7063 bytes differ). `w0` low byte = width: verified for the row stride of the source (width 22 -> 16 shifts every row), not on its own; `b3` bits 0..1 as the screen size and the `$2108` register itself (the PPU keeps `0x43` through the effect): guess (the 64-wide wrap branch `00:A1E1` reads them) |
| `effect_handler` | 18 codes at `03:AACD` (FF end) -> index `$1D11` -> `JMP (03:AB05,X)`; `01:E16B` flag (0 ends the phase early, `03:AAED`) | verified (game): swapping row 11 (ICECLOUD, code 102, `03:B10A`) for row 2's handler (`03:AC00`) removes the ice animation (screenshots `frame 1100`) |

`anim_arg` (`01:E0E5`) is an effect palette number: `04:D5AC` takes `04:DFAD + 32 * anim_arg` (`pal_effect` row `anim_arg + 1`,
GRAPHICS.md 3.6) and copies the 16 colours to CGRAM colours `0x30..0x3F` (`$1D03` = `0x30`, BG palette 3). Verified (game):
`anim_arg` of row 54 (ICECLOUD) 4 -> 20 changes CGRAM bytes 96..127 and the state hash from frame 957 (the effect handler's own palette
hides it in the screenshots). `anim_flags` (`01:E128`): bit 7 = kind + 1 for an enemy attacker. Verified (game): row 27 (code 44, the Wizard) with flags 128
changes the animation from frame 1886; a player attacker with flags 128 showed no screen change. Bits 0..1 (`& 3`, `03:9532..953B`): 0 none, 1..3 start the
screen warp `n` (`03:A4F9`: 448 bytes of per-line data, the source from the words at `00:FC21`, into `7F:7C80`, flag `$50` bit 2). Verified (game): row 54 flags 1, 2, 3
each warp the ICECLOUD crystals differently (screenshots frame 1050); that the data is an HDMA wobble of a scroll register: guess.

Spell palette: the 7 callers of `03:B2E2` (`03:AC24 ADA8 AE4B B006 B0DF B116 B1C2`) each load a palette number into `A` and
call `04:D5C4` right before; the number is an immediate in the handler, so `pal_effect` (GRAPHICS.md 3.6) is chosen by
the handler, not by a table. A mod that needs another palette per spell should change `effect_handler`. Verified
(code); the palette of each handler was not listed.

Palette selection, decoded (OGRE-108): every load goes through `04:D5C4` (A = number n, X = `04:DFAD + 32 * n`). The anim_arg
path (`04:D5AC`, number from `anim_arg` or the palette script `$1D02`) then sets `$49` = 4 at `04:D5AF` and copies 32 bytes; the
7 handlers call `04:D5C4` through `JSR $1199` and `03:B2E2` reads `04:X` into `7F:76A0`. ICECLOUD loads n = 4 on both paths
(`--trace-call 04:D5C4`, A = 4 from `04:D5AE` and from the handler at `03:B113`). A new attack code with a palette
(`[attacks]`, MODDING.md) serves its own row at `04:D5AF` and `03:B2E2` when n is the `anim_arg` of its `effect_from` row.

Other code lists seen (not exported): `03:AA20` 13 codes (`03:A8B9`) with a byte per code at `03:AA2E` -> `$1D0B`;
`03:A593` code list (`03:A5AD`, handler `03:A671`); `03:937E` list (digits, `S T , - M`: a text/number list for the
FF branch of the name lookup); `01:E3F3[class]` timer (`03:A89F`); `01:E1xx` tables read at `03:93D3`, `03:94F5`.

## 6. Attack counts and spell levels: `front_count`, `back_count`, `spell_level`

`classes` byte `03:F50C + class` (the old raw `attack_counts` column) is split into `front_count` (high nibble) and `back_count` (low nibble). It is the
number of attacks a unit makes in a battle. `03:EF5C` (called from `03:D4FA`, `03:EBFF`, `02:C0AE`, `02:E834`, `04:BC2E` whenever a unit is placed or
created) writes it into the high nibble of `$0DCD,unit` (low nibble = battlefield position `$F9AA`): the front nibble if the position is < 5, else the
back nibble. Verified (game): cold boot, new-game route to the organise screen (frame 9500): `$0DCD` of the units is `18 26 20 24 22` (Lord back 1, fighters
front 2); a mod with front_count 5 (class 1), 3 (class 19) and back_count 6 (class 79) gives `68 36 50 54 52`. At battle start `03:82FE..8333` copies
the nibble to `$F996,slot` (attacks left of the slot) and adds it to `$F941` (total). Each attack of that unit (`03:C9BC`) decrements `$F996,slot`; at 0 it
sets flag `$40` of `$F982,slot` and decrements `$F941` (`03:C9CA..C9EE`, verified code). Verified (game, `ogre.state`, 4000 frames): `--hold16` of the
fighters' `$0DCD` from 0x20.. to 0x10.. gives 7 attack codes instead of 9 and the enemy keeps its 102 HP (35 in the unmodified run); raising two units to
count 3 gives 10 attacks and enemy HP 27. A mod-to-battle run needs a battle from a new game (not reached): the two halves were checked separately.

The count is also the spell level: group codes `0xCB..0xD0` (`03:8F96`) index the six level lists at `03:9055` (pointer table, kept raw) with
`$F996 - 1` of the attacker slot, so a unit's first attack uses its full count and its last attack level 1. `spell_level` (20 rows) holds the lists back to
back at `03:9061..9074`: group 1 (`0xCB`) 5 entries `AD 10 10 10 71`, groups 2..6 3 entries each (`0xCC` `10 10 6E`, `0xCD` `AC 10 10`, `0xCE` `AF 0C 0C`,
`0xCF` `B0 0C 0C`, `0xD0` `6D 0C 0C`). A count above the list length reads the next list's bytes. Verified (game): unit 0 poked to class 88 (back code
`0xCC`) and count 3: first attack code 0x6E; a mod with `spell_level` row 8 (group 2, level 3) = 102 gives 0x66 in the same slot. Codes `0xD3` / `0xD4`: when
`$F996` = 1, `$F931` bit 7 is clear and `$095E | $095F` bit 0 is clear the code becomes `0xAB`, otherwise lists 8 / 9 (verified code, not run).

## 7. Random spell lists: `random_spell_count`, `random_spell`

`03:8F6D`: codes `0xC4..0xCA` (low 5 bits 4..10) index the pointer table at `03:901E` with `low5 - 4`; `0xD1`, `0xD2` index 7 and 8
(`code - 0xCA`), `0xD3`, `0xD4` index 7 and 8 again (`code - 2 - 0xCA`). A list is `count, code, code, ...`; the game picks `list[1 + rand(count)]`
(`03:E569` = `00:8510`) and runs that code. The nine lists are packed at `03:9030..9054` (the pointer table `03:901E` is kept raw):

| List | Code | Entries | Used by (class) |
|---|---|---|---|
| 1 | `0xC4` | `42 A8` | 45 back |
| 2 | `0xC5` | `62 66 68 6E 70 75 90 AE` | 82 WISE MAN |
| 3 | `0xC6` | `42 A3` | 83 DIABLO |
| 4 | `0xC7` | `45 AA` | 84 DIABLO, 86 QUEEN front |
| 5 | `0xC8` | `14 A4` | 85 DIABLO |
| 6 | `0xC9` | `60 64 68 6C 71` | 86 back, 87 front |
| 7 | `0xCA` | `2C 6C 6D` | 88..90, 93, 94 |
| 8 | `0xD1`, `0xD3` | `00 62` | 91 GEMINI |
| 9 | `0xD2`, `0xD4` | `08 90` | 92 GEMINI |

Verified (game, `$085A` poked to class 82 for three fighters): the units cast 0x62 0x6E 0x75 0x75 0x62 (all in list 2); a mod with all of list 2 = 16 makes
them cast only 0x10. Class 83 (list 3): 0x42 is cast; with list 3 = 16 16 it is not, and the enemy's HP after 3000 frames differs (73 with the mod, 65 without). The
count can only shrink (the lists do not move). An entry may be any code, also a group code (the code is run again).

## 8. What is not decoded

* A per-code MP-like cost: none exists in the battle code (no resource is spent).
* The special attack handlers (codes `0xA0` and up) are decoded in 4.2 except the ones listed there; the other readers of `$F8B5` listed in 4.1 (`03:D2FD` ..) are not, the formation-menu use of `$F901` (`02:8658`, `$1271 & $1F`) and the `$F92E` value 4 handler `03:8E71`.
* Status effects: the success roll of section 11.2, the damage of the card handlers other than the fixed values, and what the flag `$08` does
  beyond its two readers (11.3).
* The content of the warp data of `anim_flags` bits 0..1.
* New attack codes: a code the lists do not name has no name (`attack_names` FF branch) and no effect, unless a mod gives it
  both with `[attacks]` (docs/MODDING.md "New attack codes"): its own name and the effect row and effect handler of an existing
  code. A new effect handler, animation or graphics is not possible.

## 9. Turn order: who attacks next (OGRE-134)

A battle runs in **rounds**. Each round builds a list of the battle slots, sorts it once, and lets each slot on the list attack once, from the
front of the list to the end. The next round starts while attacks are left. Grades: **verified (game)** unless noted: `tools/battle_order.py`
predicts the attacker of every pick from the inputs at the round start and matches the run (CTest `turn_order`: three battles, 2 rounds and
10..11 attacks each, with different agility, luck and terrain). Method: `--trace-turns` (README) logs the picker `03:889B` and the round start
`03:8712`; the order is never taken from the log to make a prediction.

**Slots and counters** (WRAM, `7E:`). Slots 0..4 are the player's squad, the enemy slots follow (`03:82B5` is called for each side and ends the list
with `FF`; slot count `n` = 6 for the first battle). Per slot: `$F98C` unit id (>= `$7D` is an enemy), `$F982` flags (high nibble set = cannot act now;
`$40` = the attack count is used up, set at `03:C9D8`; `$30` bits make the picker spend an attack of a unit that cannot act, `03:88D0..88E3`),
`$F996` attacks left (section 6), `$F9AA` battlefield position. Battle-wide: `$F941` attacks left in all (battle ends at 0), `$F977..` the round
list (slot ids, `FF` ends), `$F92F` index of the next pick in the list, `$F939` the slot that is attacking now, `$F936` its unit id, `$F946` a
"stop" flag (set: the battle ends), `$11C6` / `$11C8..$1235` the random pool.

**Routines** (all bank 03, run from the battle state machine `$CB` / `$CC`):

| Address | What it does |
|---|---|
| `03:81A4..8340` | battle start: `$F977` = 0..9, flags 0, `$F941` = 0, fills the slots (`03:82B5`: unit `$F98C`, count `$F996`, position `$F9AA`; a unit with `$08FA` bit 0 set is left out), the key bases `$F8C9`, ends the list with `FF` |
| `03:8712..8825` | round start: list = 0..n-1 again, key per slot, bubble sort, then the state machine moves on to the picks (`$CC` = 0) |
| `03:889B..8947` | the picker (called once per attack and once at the end of a round) |
| `03:C9BC..CA02` | after an attack: `$F996,slot` - 1 (at 0: flag `$40`), `$F941` - 1, `$F92F` + 1 |

**Sort key** (`03:8747..87D4`), 16 bits, for each slot in list order 0..n-1:

* a slot with `$F982 & $F0` set: key 0, no random number drawn.
* otherwise `key = $F8C9 + (luck >> 1) + (rand(7) + 3) * speed`, where
  * `$F8C9` is the slot's word at `$F8C9 + 2*slot`, the unit's agility-like base: `$F2EC` of the roster id `$0E81[unit]` (`03:826B..827B`, copied
    to `$F88D`), then changed by the squad rule below (`03:83DB..84AB`, writes `$F88D` and `$F8C9`);
  * `luck` is `$F490[roster id]` for a player unit and `03:F490[class]` (the `classes` luck column, docs/TABLES.md) for an enemy (unit >= `$7D`);
  * `rand(7)` = `(pool[i] & $FF) * 7 >> 8` (`03:E569` -> `00:8510`; one draw per slot that can act, in slot order);
  * `speed` = `03:BCD9`: the terrain speed nibble of the class: row `01:E194[class] * 10` of the table at `03:F8FF`, nibble `$F925 >> 1`
    (low nibble when `$F925` is even, high nibble when odd); `$F925` = the terrain of the battlefield (`$13` in the first battle).

The sort (`03:87DC..8822`) is a bubble sort, **highest key first**; the swap happens only for `key[a] < key[b]`, so equal keys keep slot order.
Flagged slots (key 0) end up last.

**Random pool** (`00:8470..84A1`, `00:8510`): 55 words at `$11C8`; `$11C6` is the byte index of the last word used. A draw first adds 2 to the
index; at `$6E` the pool is refilled (word `k` < 24: `w[k] - w[k+31]`, else `w[k] - w[k-24]`, in place, each result < 0 gets `+ $4000`) and
the index restarts at 0. The draw reads the low byte of the word at the new index. The pool is the only random input; a given pool and index give the same order.

**Pick** (`03:889B..8947`): starting at `$F977[$F92F]` the picker skips every slot with `$F982 & $F0` set (a slot with `$30` bits and `$F996` > 0
loses one attack count there, at 0 it gets flag `$40`), and attacks with the first other slot: `$F939` = slot, `$F936` = its unit id from `$F98C`,
`$F92E` = `$F901[unit] & 3` (the stance, section 4). At `FF` the round is over: `$F941` > 0 starts the next round (state `$CB` - 1), otherwise the
battle ends. A unit attacks once per round whatever its count; a unit with count 2 attacks in two rounds, and the sort leaves it out afterwards
(flag `$40`, key 0). The first battle: round 1 = slots 0, 4, 2, 5, 1, 3 (keys `7C 7B 7A 77 66 5A`), round 2 = 5, 2, 4, 1, 3 (slot 0 has used its count).

Predictor: `tools/battle_order.py ROM TRACE` (TRACE = stderr of `--interp --trace-turns`, one `round` line per sort and one `turn` line per pick); it
reads the ROM only for the speed table and the enemy luck and prints no ROM data. `--selftest` checks the pool and sort code without a ROM.
**The squad rule: the "+1"** (OGRE-137; verified (game): `tools/battle_order.py` derives `$F8C9` of every slot from it and the base matches the run in all
four CTest battles; the rule was read from `03:83DB..84F4`). At battle start (`03:83DB`, after the slots are filled) every member of a squad has its agility
moved toward the squad leader's: `03:842F` runs for the player's squad (`$F93D`, leader roster id `$F94B`, skipped when `$08FA[leader]` bit 0 is set) and for
the enemy squad (`$F93E`, leader `$F94C`, only when its class `$07BA` is not 0), five units each (`03:8441` finds the slots by roster id `$0E81[unit]`; `03:84EC`
skips the leader itself and a unit with `$08FA` bit 0 set). For a member:

* `diff` = leader's `$F88D` - member's `$F88D`, `dist` = `|03:F63B[leader class] - 03:F63B[member class]|` (class `$085A[roster]`; a one byte "temperament" column
  per class, `03:F63B`, 0..`FF`; the Lord's class `$50` is 53, fighter 50, class `$18` 52, so `dist` is 1..3 in the first battle);
* `A = diff - dist + 30`; step (`03:84AE`): `A < 0` -3; else the first of the cuts `10 20 30 40 50 60 7FFF` (`03:84CC`) that `A` is below picks `-2 -1 0 +1 +2 +3 +4`
  (`03:84DC`); so a member 10 below the leader with `dist` 3 gets `A` = 37, step +1;
* `$F88D = $F8C9 = max(0, member + step)` (`03:849F..84A8`). The same pass moves the words `$F879` and `$F8A1` the same way (two other per-unit stats; what they feed is not decoded and the turn code does not read them).

In the first battle the four fighters (agility `$31 $33 $31 $38`) are 8..10 below the Lord (`$3B`) and get +1; the Lord (the leader) and the enemy leader (no member)
get 0. The `+1` is therefore this step, not a constant: lower the fighters' agility to 23 and it is +4, raise it above the leader's by 28 and it is -3 (CTest `turn_order`,
battle "squad steps": agility 23 / 54 / 80 / 96 give +4 +3 -3 -3 and, without the step, slots 3 and 5 attack in the other order). `--trace-turns` shows the inputs
(`squads=` the squad numbers and leaders, and each slot's `$F2EC` as the last field of the slot).

**Later writers of `$F8C9`** (battle effects, not squad rule; the key base is read from `$F8C9` at each round start): `03:BA89` and `03:D449` set it back to `$F88D`
(the squad value) when a status ends; `03:BE50`, `03:BECF`, `03:D2D1` set it to 0 when a unit is disabled (bits `$10` / `$20` below; the key is 0 anyway while
the bit is set); `03:D4CE` adds `$32` (clamped at 0 when negative; the handler of card 16 at `03:D4BC`, section 11). The predictor uses the squad
value and reports a slot whose `$F8C9` differs while it can act, so a run with such an effect would show up as a mismatch line.

**`$F982` flags** (WRAM `7E:F982 + slot`; written only in bank 03). Two handler tables set them: the attack code table `03:BD76` (index
code - `0xA0`, 4.2) and the Tarot card table `03:D1EC` (index `$F937`, the card id; section 11).

| Bit | Meaning | Set by | Cleared by |
|---|---|---|---|
| `$01` | enemy side slot (`03:83CA` tests it together with `$80`) | `03:82FA` (battle start, when `$F933` is not 0) | never in battle |
| `$04` | status flag, not read by the turn code | `03:BE21` (routine `03:BE1A`) | not seen |
| `$08` | status flag, not read by the turn code | `03:BE71` (`03:BE6A`), `03:D364` (card 5, `03:D2D9`, after a random roll) | `03:D42A` |
| `$10` | cannot act (key 0, picker skips it): the unit is disabled by an effect, its remaining attacks are taken off `$F941`, `$F8C9` = 0 | `03:BE31` (`03:BE26`), `03:D2B2` (card 4, `03:D294`) | `03:BA6B` (`03:BA5F`: attacks back on `$F941`, `$F8C9` = `$F88D`), `03:D42A` |
| `$20` | cannot act, the second kind (same effect on `$F941` and `$F8C9`; with `$10` also set the attacks are not taken off twice) | `03:BEB0` (`03:BEA6`) | `03:D42A` |
| `$40` | the attack count is used up (key 0, section 6 / 9) | `03:C9D8` | `03:D274` (card 3, `03:D26A`: +1 attack count, `$F941` + 1 unless a bit of `$B0` is set) |
| `$80` | the unit is defeated and leaves the battle: `$08FA` bit 0 set, `$F93F` (player) / `$F940` (enemy) + 1 | `03:C2A8` (`$3F` kept, `$80` set), `03:D5B3` (card 20, `03:D590`, for a class `$07BA` below `$52`, `$F931` bit 0) | `03:C66F` finishes it to `$C0` (only if the high bits are `$80`; attack count 0, `$F941` reduced by the unused attacks unless `$30` is set) |

Card 13 (`03:D41B`) clears the three bits `$38` and, for `$10` / `$20`, gives the attacks back and restores `$F8C9` (`03:D449`): a cure. Initial value 0 for all ten
slots (`03:81AF`). Grade: `$04`, `$08`, `$10`, `$20`, `$40` and `$80` are all seen in game (section 11). Only the high nibble (`$F0`) matters for the turn order (sort key and picker); the low nibble bits do not change it.

Predictor: see above.

## 10. Target stance: `$F901` states and unit record field `$0F` (OGRE-136)

`$F901` is one byte per attacking side or squad id (25 bytes, cleared at `00:83D5`; an enemy squad uses index 25, `$F91A`). It is the **target
stance**: it decides which candidate the attacker hits. Grades: **verified (game)** unless noted; CTest `target_stance` plays the first
battle four times with the enemy stance held at 0..3 (`--hold16 600-5000:F91A=n`) and `--trace-turns` logs every pick.

**Where the stance comes from.** `03:867F` (`$F92E` = `$F901[$F93D]`, whole byte) and `03:8932` (`$F901[$F93D or $F93E] & 3`) copy it to the
battle mode `$F92E` before the picker `03:8D9E` runs; `damage_base.by_mode[$F92E]` reads the same value (section 4). The byte is written by
unit creation (`03:EB95`: `LDA $0F`, `STA $7EF901,X`), the formation menu (`02:8658`, `$1271 & $1F`), the battle command bar (`04:DC21`, from
`$1271` when not negative) and cleared at `00:83D6` / `02:C0D7`.

**The picker `03:8D9E`** jumps by `$F92E * 2` through the table at `03:8DB5` and leaves the chosen slot in direct page `$08` (stored in
`$F9C8` at `03:8DAA`). The candidates are the slots in `$F9C8` (`FF` ends it; slot, not unit id). The first candidate is the start value.

| `$F901` | Handler | Target |
|---|---|---|
| 0 | `03:8DBF` | the candidate whose class byte `$F63B[class]` is nearest to the attacker's; equal distances are broken with a random bit (`$51`) (code, not played) |
| 1 | `03:8E1C` | the candidate with the **highest HP** (`$099A`); among equal HP the last one (`CMP` + `BCS`: `cand >= best`) |
| 2 | `03:8EC9` | the first candidate with bit 7 of `$08FA[roster id]` set (the squad leader); none: the stance 0 handler |
| 3 | `03:8E1C` | the candidate with the **lowest HP**; among equal HP the first one (`cand < best`) |

States 1 and 3 share one handler that tests `$F92E == 1`; the damage side of the same states is `damage_base.by_status` (4 for state 1, -4 for state 3: the
target stance and the damage term use the same byte). Verified (game): enemy stance 1 hits slot 4 (HP `$5F`, the highest of 50/52/52/53/5F),
stance 3 and 2 hit slot 0; in every pick of the run stance 1 chose the highest HP, stance 3 the lowest, stance 2 slot 0, and the two differ.
The word names the game gives the stances in the command bar were not read; the names here describe the effect.

**Unit record field `$0F`.** `05:8299` reads an 8-byte record (pointer in `$16/$17/$18`, index `Y`) and stores byte 7 to direct page `$0F`
(`05:82CA`); the record is a `stage_units` row (`05:D9A5`, byte 7) or a `characters` record (`05:E7AD`, column `stance`). The
creation routine `03:EB83` is called through `JSR $1199` from `05:826D`, `05:9184`, `05:BF8A` and `04:F810`; its only reader of `$0F`
is `03:EB95`, which stores it to `$F901` for the new squad. Other `$0F` accesses in banks 03..05 are scratch uses. `--trace-turns`
also prints `target frame N att=SS mode=MM cand=slot:HP,...` at `03:8D9E` and `chosen frame N slot=SS` at `03:8DA8`.

## 11. Status effects: `$F937`, the Tarot cards and the status attack codes (OGRE-141)

**No attack code sets `$F937`.** `$F937` is the **id of a Tarot card** (0..21). The relation runs the other way: the card picks an attack
code (table `03:CF27`) for its name and animation. Attack codes set the target flags `$F982` through their own handlers (11.2).
Grades: **verified (game)** where the CTest `battle_damage` plays it, otherwise **verified (code)**.

**Writers of `$F937`.** The ROM has two store instructions with this operand (static search of banks 00..1F):

| Address | Writes | When |
|---|---|---|
| `03:CDB5` | `$0DBE[$F9C8]`, the chosen card of the hand (index `$1271`, + 7 for the second page, `03:CD77`) | a card is played from the battle command bar; verified (game) |
| `04:F8AE` | a random card 0..21 that is not in the hand (loop `04:F8A6..F8C9`) | a card draw; `04:F29D` then stores it to `$0DBE[$07A2]`; verified (code) |

`$0DBE` is the hand of 15 card ids (`FF` = empty; filled with `FF` at `04:EFB3`, `03:CE76` removes a played card). The value stays in `$F937`
after the battle phase, so a `--trace-damage` line of an ordinary attack shows the last card.

### 11.1 Card -> attack code and effect

`03:CF18` stores `$F93A = 03:CF27[card]`; `03:CF3E` reads the target byte `03:CF8D[card]` to `$0690` (bit 0 the side `$F934`, bit 4 heal, bit 1 the
original leaders, class `$07BA` >= `$52`, are not affected, bit 7 the other side follows). The loop `03:CFD3..D028` then calls
`03:D1EC[card]` for each target; carry set = no effect. A handler may replace `$F93A` (for the damage cards with a generic code).

| Card | Code | Handler | Effect | Game |
|---|---|---|---|---|
| 0 | `63` | `03:D218` | damage, element 0 (card damage routines `03:DD5A`, `03:DC8D`) | seen |
| 1 | `A0` | `03:D250` | heal 50 | seen |
| 2 | `A2` | `03:D25A` | heal 999 | seen |
| 3 | `B8` | `03:D26A` | clears `$40`, attack count + 1 | seen |
| 4 | `B2` | `03:D294` | sets `$10` (no roll), `$F8C9` = 0 | seen |
| 5 | `B3` | `03:D2D9` | sets `$08` when `rand(10) <= limit` (`03:D354`) | seen |
| 6 | `B6` | `03:D36F` | damage, code `50`, element 4 | seen |
| 7 | `B9` | `03:D37A` | `$F931 \|= $40` (the 30% of 4.1) | |
| 8 | `6A` | `03:D386` | damage, code `48`, element 2 | seen |
| 9 | `BA` | `03:D391` | `$F931 \|= $08` and skips two battle states | |
| 10 | `67` | `03:D3CC` | damage, element 1 | seen |
| 11 | `BB` | `03:D3D7` | `$F931 \|= $20` (the 30% of 4.1) | |
| 12 | `A4` | `03:D3ED` | damage 999 when the target HP is at most half of max HP | miss seen |
| 13 | `BC` | `03:D41B` | cure: clears `$08`, `$10`, `$20` | seen |
| 14 | `6F` | `03:D451` | damage, code `4C`, element 3 | seen |
| 15 | `A3` | `03:D45C` | damage x1.5, element 4; some targets are immune (`03:D463..D480`) | seen |
| 16 | `BD` | `03:D4BC` | `$F8C9` + 50 (turn order) | |
| 17 | `BE` | `03:D4D6` | mirrors the target's battlefield position (table `03:D529`) | |
| 18 | `B1` | `03:D533` | damage from the target's alignment, both sides | seen |
| 19 | `B7` | `03:D585` | damage, code `20`, element 5 | seen |
| 20 | `C0` | `03:D590` | target is defeated (`$80`) unless it is a leader (`$08FA` bit 7) or class >= `$52` | miss seen |
| 21 | `BF` | `03:D5C3` | `$F931 \|= $10`: enemy magic below `0xA0` and codes `0xA6..0xA8` miss (`03:B920..B940`) | |

The card names were not read.

### 11.2 Attack code -> status

Before the hits, `03:B725..B97D` filters the target list: a target that fails is dropped, so its handler never runs. Codes `0xA0..0xA2` are
not filtered. Codes `0xA3..0xAA` have their own test: attacker and target scores (`03:BC65`), the difference picks a limit, and the target
is kept when `rand(10) <= limit` (`03:B828..B8CC`); `0xA7` also needs a target class below `$4E` or `$63..$65` (`03:B8EE`), and a player's
`0xA9` / `0xAA` do not take the original leaders (`03:B909`). Then the handler of `03:BD76[code - 0xA0]` runs per target:

| Code | Name | Handler (write) | Flag |
|---|---|---|---|
| `0xA1` | KISS | `03:BE1A` (`03:BE21`) | `$04`: + 8 to the attack base and the defence (4.1) |
| `0xA6` | STUN | `03:BE26` (`03:BE31`) | `$10`: cannot act. A later hit can end it (`03:B9A8..BA6B`, a roll) |
| `0xA7` | CHARM | `03:BE6A` (`03:BE71`) | `$08` |
| `0xA8` | CHARM | `03:BE26` (`03:BE31`) | `$10`, the same handler as STUN |
| `0xAA` | PETRIFY | `03:BEA5` (`03:BEB0`) | `$20`: cannot act; then the generic physical line (4.2). It leaves the loop, so only the first target gets it |

Names are the `attack_names` rows. The other codes of the table set none of these flags.

### 11.3 What the flags do

`$10` and `$20` stop the unit from acting (section 9). `$04` adds 8 in the damage line. `$08` is read at `03:9132` (the three bytes
`$0662..$0664` of the attack's display data are flipped) and `03:91FB` (the strike counts `$F975`, `$F976` are halved).

### 11.4 Trace and predictor

`--trace-damage` adds `card` (`03:CDB5`), `cardcode` (`03:CFA3`) and `status` lines (target slot, `$F982` before and after), and `effect=` /
`card=` fields on the hit lines. `tools/battle_damage.py` predicts the effect id of every line from the card played, the code from
`03:CF27`, every `$F982` change and the fixed damage of cards 1, 2 and 12. The CTest `battle_damage` plays codes `0xA1`, `0xA6`, `0xA7`,
`0xA8`, `0xAA` and cards 1..5, 12, 13 and 20.
