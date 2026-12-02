# Event scripts: research notes

Found with `--trace-call` (README) and `tools/evtscan.py` (reference walker; run it with the ROM next to the tool).

## Interpreter - verified

`05:C132` (X = script address, bank `$07`): it pushes the old state, sets the pointer `$28-$2A` = X / `$07`, and loops:
`$C733` reads one byte and `$C73C` reads a word.

- Opcodes `>= $60` show stage-dialogue string `op - $5F` (`05:BF93`: the string id comes from `05:C0FF`, the
  dialogue block from `$15FC`, loaded by `05:9E85`).
- `$5B-$5F` are one-byte no-ops.
- `$00-$5A` dispatch through the word table at `05:C16A`.
- `$00` ends the script (`INC $2B`).
- `$5A` ends it and sets bit 0 of `$2C`.
- `$01` is a relative jump.
- Conditional opcodes read their arguments, then a signed byte offset relative to the byte after it (`05:C748`), and
  jump when the condition holds.

Argument layout per opcode (`b` byte, `w` word, `r` branch offset; from the handlers, no handler reads script bytes in
callees): see `SPEC` in `tools/evtscan.py`. Walking every script from the entry tables below with this layout reaches
1663 + 50 scripts with no jump into the middle of an instruction, so the lengths are taken as verified. What each
condition tests is in the table below.

## Opcode meanings

Event flags are bytes at `7E:8D08 + n`; a set flag is 1. The scripts use n = 0..0x216. Flags above that overlap other WRAM data (the bytes from `7E:8F28` on are a palette mirror), so keep to 0..0x216 (0x217..0x21D belong to the new-stage overlay, docs/CAMPAIGN.md 7).

| Opcode | Listing name | Meaning | Status |
|---|---|---|---|
| `00` | `end` | end of script | verified |
| `01 r` | `jump L` | relative jump | verified |
| `02 b` / `58 b` / `59 b` | `set_flag N` | flag `b`, `$100 + b`, `$200 + b` = 1 (`05:C232`, `C22E`, `C22A`) | verified (game: `set_flag 5`, `105`, `205` set the bytes `8D0D`, `8E0D`, `8F0D`; `if_flag` / `if_not_flag` read them back) |
| `0A w w` | `add_goth N` | adds a 32-bit amount (low word, high word) to the player's Goth at `$1578` (30000 in `ogre.state`) | verified (code, WRAM) |
| `1E w r` | `if_flag N L` | branch when flag N is set (`05:C3E2`) | verified (game) |
| `1F w r` | `if_not_flag N L` | branch when flag N is clear (`05:C3F4`) | verified (game) |
| `20 r` | `if_stage_flag L` | branch when `$1723 + stage` is non-zero (`05:C406`) | verified (game: poke `$1723` = 1) |
| `03 b` | `say_ext N` | show string N (hex) through the same routine as `say` (`05:BF93`); reaches strings above 160 | verified (game: `say_ext 10` calls `05:BF93` with A = `$10`) |
| `41 b` / `42 b` / `43 b` / `44 b` | `show_picture_left` / `show_picture` / `show_picture_right` / `show_picture_framed` | picture / bust N above the text box: left, centre, right, centre with side frames (`05:BB24`: slot `$1662`, positions `05:BCB9`, loader `05:BC3E`) | verified (game: 2F = Warren in the stage-0 opening, 05 = a town picture) |
| `0C b` .. `0F b` | `picture_left` / `picture_center` / `picture_right` / `picture_framed` | the same four positions through the same routine (`05:BB24`) as `41-44`, with bit 8 of the slot parameter clear. `picture_framed` (699 uses, N = 0..0B) comes right before most town lines | verified (game: `picture_center 2F` and `show_picture 2F` show the same picture in the same slot; the `41-44` form sets bit 8 of the slot parameter (`$0100`, `05:BB04`) and the picture fades in differently for the first ~30 frames, then the screens are identical) |
| `21 r` | `if_not_stage_flag L` | branch when `$1723 + stage` is zero (`05:C41A`) | verified (game) |
| `26` / `27` / `28` / `29` | `hide_left` / `hide_center` / `hide_right` / `hide_framed` | remove the picture of slot 0 / 2 / 4 / 6 (the slots of `picture_left` .. `picture_framed`; `05:BD7D`); `4F` / `50` do the same for slots 8 / A | verified (game: after `hide_center` the picture of the opening is gone) |
| `12 w w r` / `13 w w r` | `if_goth_below LO HI L` / `if_goth_at_least LO HI L` | branch when the 32-bit Goth (`$1578`) is below / at least the 32-bit value (low word, high word, hex) | verified (game: Goth 30000 is below 8000 hex and at least 6000 hex) |
| `2E r` / `2F r` / `30 r` | `if_choice_0` / `if_choice_1` / `if_choice_2` | branch when `$1271` is 0 / 1 / 2; `$1271` is written by the text engine (`00:E719`..`00:E96E`), taken to be the answer picked in a dialogue choice | verified (game: `$1271` poked to 1 takes `if_choice_1` only) |
| `09 b` | `add_chaos_frame N` | adds signed N to `$157C`, clamped to 0..100 (`05:872F`); `$157C` is 53 in `ogre.state`, so it is taken to be the Chaos Frame (reputation) | verified (game: `$157C` 53 -> 58, `add_chaos_frame F0` -> 37; the ending score reads it, CAMPAIGN.md section 4) |
| `10 b r` / `11 b r` | `if_chaos_frame_below N L` / `if_chaos_frame_at_least N L` | branch when `$157C` < N / >= N | verified (game: 53 is below 36 hex and at least 30 hex) |
| `05 b` / `06 b` | `take_item N` / `give_item N` | `take_item` removes one item N: it lowers the count byte of the first `$157E` slot holding N (a slot is item id, count; 62 slots), else clears N from the 100-entry list at `7E:F5BC` (`05:BA72`). `give_item` adds one item N to the first free `$157E` slot or stack (`05:BAAC` -> `02:8EF1`, sound `$21`, popup set up by `05:C113`). Item ids in the scripts run `$6F-$B8`; ids `$C9`-`$FE` (201..254) are the new items of the item overlay (docs/MODDING.md) (quest items, e.g. `$BC-$C7` are all taken at once at `SB2A7`) | verified (game: `give_item 6A` twice then `take_item 6A` leaves `$157E` = `6A 01`) |
| `54 b` | `give_item_99 N` | the same routine as `give_item` with count 99 (`05:BAB1`); one use, after twelve `take_item` | verified (game: `give_item_99 6A` puts `6A 63` in `$157E`) |
| `1A b r` / `1B b r` | `if_has_item N L` / `if_not_has_item N L` | branch when item N is / is not in `$157E` or in the `7E:F5BC` list (`05:BA49`). Formerly named `if_in_army` / `if_not_in_army`; those names still import | verified (game: true after `give_item`) |
| `07 b` | `recruit N` | adds the character record N (8 bytes at `05:E7AD + 8*(N-1)`, read by `05:8299`) to the army through `03:EB83` and plays sound `$23` (`05:BF84`). Always followed by `add_chaos_frame 03` in the scripts | verified (game: `recruit 01` puts character `6A` in `$07BA[10]` and unit slot `0A` in `$0E81`; a new class id in the record works too, see TABLES.md "Class overlay phase 3". The stage-0 opening `S88E4` is not run at a stage start: `05:B881` runs it when a unit meets enemy unit `$14` (`$22` = `$14`), before that battle, and only with flag 214 set; see "When each script runs". A `recruit` can also be tested from a town script) |
| `2A b r` / `2B b r` | `if_char_in_unit N L` / `if_char_not_in_unit N L` | branch when character id N is / is not one of the 5 members of unit `$20` (`$0E81 + 5 * $19CD[$20]`, ids from `$07BA`, `05:BA1A`) | verified (game) |
| `2C b r` / `2D b r` | `if_char_in_army N L` / `if_char_not_in_army N L` | branch when character id N is / is not among the 100 characters of `$07BA` (`05:BA05`); the id is the unit's class id (row id of `classes.tsv`, e.g. `6A` = 106 KNIGHT) | verified (game) |
| `16 b r` / `17 b r` | `if_unit_leader N L` / `if_not_unit_leader N L` | branch when the character id of the first member of unit `$20` (`05:BF30`) equals / differs from N | verified (game: `$07BA[0]` = `50` in `ogre.state`) |
| `14 r` / `15 r` | `if_lord_unit L` / `if_not_lord_unit L` | branch when `$20` is zero / non-zero; `$20` is the unit the event runs for and unit slot 0 is the Lord's unit (CAMPAIGN.md section 4) | verified (game: `$20` = 0 in `ogre.state`; `op_14` / `op_15` still import) |
| `18 r` / `19 r` | `if_choice_zero L` / `if_choice_nonzero L` | branch when `$1271` is zero / non-zero (`18` does the same as `if_choice_0`); the answer of the last `op_04` / `op_25` prompt | verified (game: `19` branched with `$1271` = 1) |
| `1C r` / `1D r` | `if_boss_fought L` / `if_boss_not_fought L` | branch when `$1630` is non-zero / zero. `05:9030` stores 1 after a battle whose other unit (`$22`) is `$14`; `05:81B9` clears it when a stage starts. The `stage_start` scripts of stage 2 and up begin with `if_boss_fought`, so the boss talk is not repeated; `02:D3E5` and `05:CF49` read it too | verified (code); branch sense verified (game) |
| `22 b r` / `23 b r` | `if_stage_flag_of N L` / `if_not_stage_flag_of N L` | like `20` / `21` for stage N (hex): branch when `$1723 + N` is non-zero / zero | verified (game: poke `$1724` = 1) |
| `32 r` / `33 r` | `if_lord_sprite_zero L` / `if_lord_sprite_nonzero L` | branch when `7E:F620` is zero / non-zero. `F620` is the answer of the choice at `04:EF9A` (new game) and picks the Lord's sprite sheet 37/38; the ending rules test it as `sprite` | verified (game, branch sense); name from code |
| `0B b` | `add_alignment N` | adds signed N to `$0C1A`, clamped to 0..100, like `09` but without the refresh call. `$0C1A` is the alignment of the Lord (the `ali` stat, 72 in `ogre.state`; CAMPAIGN.md section 4). It is used in pairs with `add_chaos_frame` of opposite sign | verified (game: 72 -> 77, clamps at 100) |
| `39 b r` / `3A b r` | `if_alignment_below N L` / `if_alignment_at_least N L` | branch when `$0C1A` < N / >= N | verified (game) |
| `3D b` .. `40 b` | `fade_palette_left` / `_center` / `_right` / `_framed` | fade the picture in slot 0 / 2 / 4 / 6 to the palette N over 32 frames (`05:BDC1`; bit 7 of N adds `$48`); `3E` first plays sound `$0A` through `05:AAC3` | verified (game: `fade_palette_center 05` recolours picture `2F`) |
| `45 b b` .. `48 b b` | `picture_left_pal` / `_center_pal` / `_right_pal` / `_framed_pal` | picture N (first byte) with palette P (second byte) in the slot of `0C`..`0F` (`05:BACB`..) | verified (game: `46 2F 05` shows Warren in palette 5) |
| `49 b b` .. `4C b b` | `show_picture_left_pal` / `show_picture_pal` / `show_picture_right_pal` / `show_picture_framed_pal` | the same for the slots of `41`..`44` (`05:BB01`..) | verified (game: `4A 2F 05`) |
| `4D w` / `4E w` | `show_wide_picture` / `show_wide_picture_b` | wide picture in slot 8 / A made of two pictures: the low byte of the word is the first, the high byte the second (`05:BAEE`, `05:BAF7`; slots 8 and A are 16 tiles wide) | verified (game: `4D 470E`) |
| `4F` / `50` | `hide_wide_picture` / `hide_wide_picture_b` | remove the picture of slot 8 / A (`05:BD8D`, `05:BD91`) | verified (game: `4F`) |
| `53` | `play_scene_song` | start the scene song (`05:AA52`): song 10 (`scene_music` 12) when `$1667` is set, else the song of the stage type; see AUDIO.md 3a | verified (code); the stage song itself verified (game) |
| `04 b` / `25 b` | `ask N` / `ask_retry N` | open a prompt: string N of the stage dialogue block is the question and a choice box is shown (`05:C005`: `00:DC40`, `05:9E85`, `00:DC79`). N = `0C` is "Shall I repeat that?" with YES (answer 0) and NO (answer 1). The answer lands in `$1271`; `ask` is followed by `if_choice_zero` / `if_choice_nonzero`, `ask_retry` repeats `ask` until `$1270` is not negative and is followed by `if_choice_N`. Formerly `op_04` / `op_25` | verified (game: screenshot of `ask 0C` with the boxes YES / NO; the auto-dismiss A picks YES and `if_choice_zero` branches) |
| `08` / `3C` / `38` | `end_hide_unit` / `end_hide_unit_b` / `end_remove_unit` | end of script, bit 0 of `$2C` set, plus an action on the unit `$20`: `08` and `3C` clear the unit's map sprite and palette slot (`05:BF4F` / `05:BF3F`, then `05:9565`), `38` also clears `$19A6`, `$1A45` and sets `$1905` = `$7FFF` for it. In the scripts they follow a refused offer and a negative `add_chaos_frame` (the unit leaves, the Lord loses reputation). Always last in a script. Formerly `op_08` / `op_3C` / `op_38` | verified (code) |
| `24` | `find_random_item` | random item find: `05:C065` rolls 0..9 against a threshold from the level byte `7E:F490`; on success it picks item `8 + rand(92)` and gives it like `give_item` (`05:C01E`). Always follows `nop_31`. Formerly `op_24` | verified (code) |
| `31` | `nop_31` | calls an `RTS`: no effect. Formerly `op_31` | verified (code) |
| `34 b r` / `35 b r` | `if_cannot_recruit N L` / `if_can_recruit N L` | call `05:BF5F` (record N as for `recruit`, check `03:EB33`) which returns 1 when the recruit would be refused (carry set: no room in the army or the class limit), and branch when it is 1 / 0. Formerly `op_34` / `op_35` | verified (game: with room in the army `if_can_recruit 01` branches and `if_cannot_recruit 01` does not) |
| `36 b r` / `37 b r` | `if_dark L` / `if_not_dark L` | branch when `$14C8` >= 2 / < 2. `$14C8` is the day-night shading step 0..3 (a 4-step cycle written at `00:B02D`, reset to 0 at `00:B1A9`, drives the colour gradient set up at `00:B0A1`); `7E:F927` keeps `min($14C8, 2)`. Formerly `op_36` / `op_37` | verified (game, branch sense: `$14C8` poked to 3); the step names are from code |
| `3B` | `clear_picture_area` | clears the picture area: fills `7F:0000..` through `00:A0EC` and `00:8510` (`05:BEB6`); the scripts use it after a refused prompt to remove the bust. Formerly `op_3B` | verified (code) |
| `51 b` | `set_unit_sprite N` | sets up a unit sprite for the unit `$20`: palette from `05:95A8` for `$19E1`, graphics `N + 8` through `05:8241` and `00:DEBE` (`05:C672`); two uses at the end of the stage-21 scenes. Formerly `op_51` | verified (code) |
| `52` | `begin_battle` | increments `$1667`, stops the music (`05:AA7F`), plays sound `$1E`, then runs `00:B194` (resets `$14C8`), `06:9F07`, `00:DC6C`, `00:A6D1`, `05:9FED`; comes right before a battle starts in the scripts (SB102 then `set_unit_sprite 03`). Formerly `op_52` | verified (code) |
| `55` / `56` / `57` | `scene_begin` / `credits` / `scene_end` | scene setup (`05:C6DF`: `00:DC6C`, `00:A6D1`, `00:DDD6`, sets `$2D` = 1), the credits (`05:C832`, ending song `scene_music` 23) and scene teardown (`05:C702`). `credits` and `scene_end` always come as a pair at the end. Only the 13 ending scripts use them; see CAMPAIGN.md section 4. Formerly `op_55` / `op_56` / `op_57` | verified (game: credits shown) |
| `5A` | `end_flag` | end of script, sets bit 0 of `$2C` | verified (code) |
| `5B-5F` | `nop XX` | no effect | verified (code) |
| `60-FF` | `say N` | show string N = op - `$5F` of the stage's dialogue block | verified (game) |
| none | | every opcode `00-5A` has a name above; `op_XX` still imports and gives the same byte | |

The stage-0 opening (`$88E4`): `if_not_flag 214`, `if_flag 215`, `set_flag 215`, `show_picture 2F`, `say 1`, `say 2`, `hide_center`,
`picture_center 40`, `say 3`, `hide_center`, `show_picture 2F`, `say 4`, `end`.

## When each script runs

The table names in the listing (`stage_start`, `stage_script2`, `town`, `list2`, `special`) are older guesses. What the
callers do (all in bank `$05`):

| Table | Name | Caller | When |
|---|---|---|---|
| `07:8782` | `stage_start` | `05:B881` (from `05:8FDE`) | a unit meets enemy unit `$14` (`$22` = `$14`): the boss-meeting script, run before that battle. Not a stage start |
| `07:87BE` | `stage_script2` | `05:B8A6` (from `05:9084`) | after the battle round, for the same unit `$14`, when `05:9598` is non-zero |
| `07:84AE` | `town` | `05:B801` (from `05:8961`, `05:8A8E`) | a unit enters town `$26` of the stage (Y = town index) |
| `07:87FA` | `list2` | `05:B841` (from `05:8B16`) | a second visit action on town `$26` |
| `07:B950` | `special` | `05:B8D6` (from `05:C78E`) | the ending, number from `05:B932` |

The opening script of stage 0 (`S88E4`) is the `07:8782` entry. It is why an edit of it showed nothing when the game
was started from `stage0-start.state` or `worldmap.state`: those only reach the stage map, and the script needs the
unit to meet enemy unit `$14`. The same applies to every `stage_start` script. It also skips everything unless event
flag 214 is set (the player visited town 3, `S8993`, which sets 214 and recruits character 01).

Route to see an edit (verified, `tests/run_event_check.py`): load `ogre.state` (stage 0 just before the first battle),
poke the flag byte `7E:8F1C` to 1 (`--poke16 1:8F1C=1`; flag 214 = `7E:8D08 + 0x214`, flag 215 stays clear) and run with
`--auto-dismiss`. The "has met with the enemy" box closes and about 100 frames later `05:C132` runs `S88E4` (`--trace-call
05:C132`, X = `88E4`) and the lines show (`say 1`..`4` unchanged). From a fresh stage start the way is: visit town 3 with
a unit, then attack the enemy leader. A mod that replaces `S88E4` with `show_picture 10`, `say 5`, `end` shows another
picture and string 5 ("The Walled City of Zeltenia ...") at the same place. A mod can also reach its own script through
the `town` table (`town 0 0 NAME`); the regions are full, so a new script needs room taken from another one.

## Entry tables (bank `$07`, 30 stages, index `$15FC`)

| Table | Contents | Used by |
|---|---|---|
| `07:84AE` | per stage: list of script pointers, one per town (lengths = the town counts of the `cities` table) | `05:B820` (Y = town) |
| `07:87FA` | per stage: second list of script pointers | `05:B860` (Y = `$26`) |
| `07:8782` | per stage: one script | `05:B889` |
| `07:87BE` | per stage: one script | `05:B8AE` |
| `07:B950` | 22 scripts (index from `05:B932`), at `$B97C-$BD43` | `05:B8D6` |

The scripts of the first four tables occupy `$88E4-$B94F` (5 bytes unused). The first stage's boss-meeting dialogue is the
`07:8782` script of stage 0 (`$88E4`), which shows strings 1-4 of dialogue block 117.

## Campaign: stage names and titles (bank `$11`)

Stage names are the `stage_names` mod table (30 NUL-terminated ASCII strings at file `0x8EBB6-0x8EDC0`, 523 bytes,
pointer table at `0x8EB7A`, first pointer `$EBB6`; "The Castle of Warren" first, "Dragon's Haven" last). The scene card
routine `05:B4FD` shows one of them when a stage starts if the flag `$1723+stage` is set (or the stage is 29).

Just before them are the scene titles, the `scene_titles` mod table (30 strings at file `0x8EA17-0x8EB79`, 355 bytes,
pointer table `0x8E9DB`, first pointer `$EA17`). The scene card shows "SCENE n " plus the title while the stage flag is
clear. They are scene-card texts, not ending titles. The world-map scroll label is sprites, not text (see CAMPAIGN.md).

| # | Title | # | Title | # | Title |
|---|---|---|---|---|---|
| 0 | Beginning | 10 | Snow Fields | 20 | Separation |
| 1 | Rally | 11 | Thunderstorm | 21 | Grail |
| 2 | Revolution | 12 | The Wizard | 22 | The End Nears |
| 3 | Advance | 13 | The Prince | 23 | Ogre Battle |
| 4 | Full Moon | 14 | White Nights | 24 | The Black God |
| 5 | Glass Pumpkin | 15 | Imprisonment | 25 | The Paladin |
| 6 | Days Long Gone | 16 | The Cloud City | 26 | The Lost Knight |
| 7 | The Black Knight | 17 | The Empire | 27 | The Dragon Rider |
| 8 | Legend | 18 | The Assassin | 28 | Angel |
| 9 | Crimes | 19 | Final Paradise | 29 | Dragon's Haven |

## Scripts of a stage added by a mod (OGRE-71)

A stage added with `[new_stage]` (docs/MODDING.md "New stages") has scripts of its own, served by the engine and never written into the
regions A and B. The stage file's `events` key names a file in the partial form (`script NAME` sections) whose `tables` section has no stage
number: `opening L`, `stage_start L`, `stage_script2 L`, `town K L`, `list2 K L`. The loader assembles the scripts with the item parser of the
partial form (every opcode of this document, errors as `file:line`) to start at `07:6000`, in a window of bank 07 that is unmapped on the
cartridge; byte `07:6000` is a script that only ends. While the stage is played the engine answers the reads of the table rows of the
base stage with addresses in that window:

| Entry | Table row served | Runs when |
|---|---|---|
| `stage_start` | `07:8782 + 2 * base` | a unit meets enemy unit `$14`, before the battle (the boss meeting; the table name is an old guess, see above) |
| `stage_script2` | `07:87BE + 2 * base` | after that battle round |
| `town K` | list at `07:84AE + 2 * base`, built by the loader: entry K = the mod's script, else the base stage's, else `07:6000` | a unit enters town K |
| `list2 K` | list at `07:87FA + 2 * base`, built the same way | a second visit action on town K |
| `opening` | none: a native hook at `00:AC21` (the top of the stage's main loop) | once per visit when the screen is on |

The `opening` script runs the way a boss meeting runs its script (`05:B881`): `05:B9FE`, the interpreter `05:C132` with X = the script address,
`05:BE93`. Everything above is verified (game): `--trace-call 05:C132` shows X = 6001 for the opening and X = 600B for the first town visit of the
example, and `--trace-call 05:BF93` the string ids; a boss meeting with a mod script was run from `ogre.state` (`tests/run_new_stage_check.py`).
The dialogue strings come from the stage's dialogue block, which for a new stage is the base stage's block with the mod's lines
(`dialogue` key). Branches cannot reach the scripts of the original regions. The lists have one entry per town record of the new stage (up to 20).

## Overflow area for scripts of base stages (OGRE-82)

Regions A and B are full, so scripts that a mod adds to a base stage or grows past their slot do not fit them. Such scripts live in
**region C**: `07:4400..5FFF` (7168 bytes), pages 4 and 5 of bank 07 above the hardware registers (`$4400..$5FFF` has none), which
are unmapped on the cartridge. The listing assembler writes them into `g_events_overflow` (`src/res/events.h`), not into the image,
and `mmio_read` (`src/core/snes.c`) answers reads of `07:4400 + k`, `k < len`, from it; the interpreter reads the script bytes with the
same long-indirect read as for the ROM, and the table entries (`07:8782`, `07:87BE`, `07:84AE` lists, `07:87FA` lists, `07:B950`)
hold the `44xx` address, so nothing in the game code changes. Without overflow scripts `len` is 0 and no read is intercepted. The
overflow area is separate from the window `07:6000..7FFF` of a stage added by a mod (above), so both can be used together. The
partial form puts a script there only when the packed regions cannot hold the changes (the earlier layout is tried first, so a mod
that fits keeps working as before); `events_to_text` lists `region C` when it has scripts, so a later mod's partial file sees them.
Verified in game (`tests/run_event_check.py`, pass 4): `--trace-call 05:C132` shows X = 4400 for a new script and for `S88E4` grown by
120 bytes, with their dialogue and flag effect.

## Status of the mod format

Done: all scripts of `$88E4-$B94F` and `$B97C-$BD43` are exported as one labelled listing (`events.txt`), reassembled into the same
regions with the pointer tables rewritten from labels (scripts may grow as long as the region total fits), and every opcode is named
(`docs/MODDING.md` "Events"; CTest `test_events`, in game `event_scripts`). Open: the regions are full, so a mod that adds a script to a
base stage goes to the overflow area (above; stages added by a mod have their own window, see above).
