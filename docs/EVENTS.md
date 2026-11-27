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

Event flags are bytes at `7E:8D08 + n` (n = 0..0x2FF); a set flag is 1.

| Opcode | Listing name | Meaning | Status |
|---|---|---|---|
| `00` | `end` | end of script | verified |
| `01 r` | `jump L` | relative jump | verified |
| `02 b` / `58 b` / `59 b` | `set_flag N` | flag `b`, `$100 + b`, `$200 + b` = 1 (`05:C232`, `C22E`, `C22A`) | verified (code) |
| `0A w w` | `add_goth N` | adds a 32-bit amount (low word, high word) to the player's Goth at `$1578` (30000 in `ogre.state`) | verified (code, WRAM) |
| `1E w r` | `if_flag N L` | branch when flag N is set (`05:C3E2`) | verified (code) |
| `1F w r` | `if_not_flag N L` | branch when flag N is clear (`05:C3F4`) | verified (code) |
| `20 r` | `if_stage_flag L` | branch when `$1723 + stage` is non-zero (`05:C406`) | verified (code) |
| `03 b` | `say_ext N` | show string N (hex) through the same routine as `say` (`05:BF93`); reaches strings above 160 | verified (code) |
| `41 b` / `42 b` / `43 b` / `44 b` | `show_picture_left` / `show_picture` / `show_picture_right` / `show_picture_framed` | picture / bust N above the text box: left, centre, right, centre with side frames (`05:BB24`: slot `$1662`, positions `05:BCB9`, loader `05:BC3E`) | verified (game: 2F = Warren in the stage-0 opening, 05 = a town picture) |
| `0C b` .. `0F b` | `picture_left` / `picture_center` / `picture_right` / `picture_framed` | the same four positions through the same routine; how they differ from `41-44` is not known. `picture_framed` (699 uses, N = 0..0B) comes right before most town lines | positions verified (game) |
| `21 r` | `if_not_stage_flag L` | branch when `$1723 + stage` is zero (`05:C41A`) | verified (code) |
| `26` / `27` / `28` / `29` | `hide_left` / `hide_center` / `hide_right` / `hide_framed` | remove the picture of slot 0 / 2 / 4 / 6 (the slots of `picture_left` .. `picture_framed`; `05:BD7D`); `4F` / `50` do the same for slots 8 / A | verified (code; the opening hides Warren with `hide_center` before showing picture 40) |
| `12 w w r` / `13 w w r` | `if_goth_below LO HI L` / `if_goth_at_least LO HI L` | branch when the 32-bit Goth (`$1578`) is below / at least the 32-bit value (low word, high word, hex) | code read |
| `2E r` / `2F r` / `30 r` | `if_choice_0` / `if_choice_1` / `if_choice_2` | branch when `$1271` is 0 / 1 / 2; `$1271` is written by the text engine (`00:E719`..`00:E96E`), taken to be the answer picked in a dialogue choice | code read, name inferred |
| `09 b` | `add_chaos_frame N` | adds signed N to `$157C`, clamped to 0..100 (`05:872F`); `$157C` is 53 in `ogre.state`, so it is taken to be the Chaos Frame (reputation) | code read, name inferred |
| `10 b r` / `11 b r` | `if_chaos_frame_below N L` / `if_chaos_frame_at_least N L` | branch when `$157C` < N / >= N | code read, name inferred |
| `05 b` / `06 b` | `take_item N` / `give_item N` | `take_item` removes one item N: it lowers the count byte of the first `$157E` slot holding N (a slot is item id, count; 62 slots), else clears N from the 100-entry list at `7E:F5BC` (`05:BA72`). `give_item` adds one item N to the first free `$157E` slot or stack (`05:BAAC` -> `02:8EF1`, sound `$21`, popup set up by `05:C113`). Item ids in the scripts run `$6F-$B8`; ids `$C9`-`$FE` (201..254) are the new items of the item overlay (docs/MODDING.md) (quest items, e.g. `$BC-$C7` are all taken at once at `SB2A7`) | verified (game: `give_item 6A` twice then `take_item 6A` leaves `$157E` = `6A 01`) |
| `54 b` | `give_item_99 N` | the same routine as `give_item` with count 99 (`05:BAB1`); one use, after twelve `take_item` | code read |
| `1A b r` / `1B b r` | `if_has_item N L` / `if_not_has_item N L` | branch when item N is / is not in `$157E` or in the `7E:F5BC` list (`05:BA49`). Formerly named `if_in_army` / `if_not_in_army`; those names still import | verified (game: true after `give_item`) |
| `07 b` | `recruit N` | adds the character record N (8 bytes at `05:E7AD + 8*(N-1)`, read by `05:8299`) to the army through `03:EB83` and plays sound `$23` (`05:BF84`). Always followed by `add_chaos_frame 03` in the scripts | verified (game: `recruit 01` puts character `6A` in `$07BA[10]` and unit slot `0A` in `$0E81`; a new class id in the record works too, see TABLES.md "Class overlay phase 3". The stage-0 opening `S88E4` is not run at a stage start: `05:B881` needs a unit entering town index 20, so test `recruit` from a town script) |
| `2A b r` / `2B b r` | `if_char_in_unit N L` / `if_char_not_in_unit N L` | branch when character id N is / is not one of the 5 members of unit `$20` (`$0E81 + 5 * $19CD[$20]`, ids from `$07BA`, `05:BA1A`) | verified (game) |
| `2C b r` / `2D b r` | `if_char_in_army N L` / `if_char_not_in_army N L` | branch when character id N is / is not among the 100 characters of `$07BA` (`05:BA05`); the id is the unit's class id (row id of `classes.tsv`, e.g. `6A` = 106 KNIGHT) | verified (game) |
| `16 b r` / `17 b r` | `if_unit_leader N L` / `if_not_unit_leader N L` | branch when the character id of the first member of unit `$20` (`05:BF30`) equals / differs from N | verified (game: `$07BA[0]` = `50` in `ogre.state`) |
| `14 r` / `15 r` | `op_14` / `op_15` | branch when `$20` is zero / non-zero; `$20` is the unit the event runs for | verified (game: `$20` = 0 in `ogre.state`) |
| `18 r` / `19 r` | `if_choice_zero L` / `if_choice_nonzero L` | branch when `$1271` is zero / non-zero (`18` does the same as `if_choice_0`); the answer of the last `op_04` / `op_25` prompt | verified (game: `19` branched with `$1271` = 1) |
| `1C r` / `1D r` | `op_1C` / `op_1D` | branch when `$1630` is non-zero / zero (read at `05:C3C6`); not named, `$1630` is not understood | verified (game, branch sense) |
| `22 b r` / `23 b r` | `if_stage_flag_of N L` / `if_not_stage_flag_of N L` | like `20` / `21` for stage N (hex): branch when `$1723 + N` is non-zero / zero | verified (game: poke `$1724` = 1) |
| `32 r` / `33 r` | `op_32` / `op_33` | branch when `$7E:F620` is zero / non-zero (`F620` picks the Lord's sprite sheet 37/38) | verified (game, branch sense) |
| `0B b` | `op_0B` | adds signed N to `$0C1A`, clamped to 0..100, like `09` but without the refresh call; used in pairs with `add_chaos_frame` of opposite sign, so `$0C1A` is the second reputation-like value, not identified | verified (game: `$0C1A` 72 -> 77) |
| `39 b r` / `3A b r` | `op_39` / `op_3A` | branch when `$0C1A` < N / >= N | verified (game) |
| `3D b` .. `40 b` | `fade_palette_left` / `_center` / `_right` / `_framed` | fade the picture in slot 0 / 2 / 4 / 6 to the palette N over 32 frames (`05:BDC1`; bit 7 of N adds `$48`); `3E` first plays sound `$0A` through `05:AAC3` | verified (game: `fade_palette_center 05` recolours picture `2F`) |
| `45 b b` .. `48 b b` | `picture_left_pal` / `_center_pal` / `_right_pal` / `_framed_pal` | picture N (first byte) with palette P (second byte) in the slot of `0C`..`0F` (`05:BACB`..) | verified (game: `46 2F 05` shows Warren in palette 5) |
| `49 b b` .. `4C b b` | `show_picture_left_pal` / `show_picture_pal` / `show_picture_right_pal` / `show_picture_framed_pal` | the same for the slots of `41`..`44` (`05:BB01`..) | verified (game: `4A 2F 05`) |
| `4D w` / `4E w` | `show_wide_picture` / `show_wide_picture_b` | wide picture in slot 8 / A made of two pictures: the low byte of the word is the first, the high byte the second (`05:BAEE`, `05:BAF7`; slots 8 and A are 16 tiles wide) | verified (game: `4D 470E`) |
| `4F` / `50` | `hide_wide_picture` / `hide_wide_picture_b` | remove the picture of slot 8 / A (`05:BD8D`, `05:BD91`) | verified (game: `4F`) |
| `53` | `play_scene_song` | start the scene song (`05:AA52`): song 10 (`scene_music` 12) when `$1667` is set, else the song of the stage type; see AUDIO.md 3a | verified (code); the stage song itself verified (game) |
| `04 b` / `25 b` | `op_04` / `op_25` | open a prompt (`05:C005`: calls `00:DC40`, `05:9E85` with X = N and the stage in A, `00:DC79`); the answer lands in `$1271`. `op_04` is followed by `op_18` / `op_19`, `op_25` repeats `op_04` until `$1270` is not negative and is followed by `if_choice_N` | code read |
| `08` / `3C` / `38` | `op_08` / `op_3C` / `op_38` | end of script, bit 0 of `$2C` set, plus an action on the unit `$20`: `08` and `3C` call `05:BF4F` / `05:BF3F` (clear its sprite/palette slots, `05:9565`); `38` clears `$19A6`, `$1A45` and sets `$1905` = `$7FFF` for it. Always last in a script | code read |
| `24` | `op_24` | random item find: `05:C065` rolls 0..9 against a threshold from the level byte `7E:F490`; on success it picks item `8 + rand(92)` and gives it like `give_item` (`05:C01E`). Always follows `op_31` | code read |
| `31` | `op_31` | calls an `RTS`: no effect | verified (code) |
| `34 b r` / `35 b r` | `op_34` / `op_35` | call `05:BF5F` (record N as for `recruit`, check `03:EB33`) and branch when the carry result is set / clear. In the tests `35` branched for N = 1, 2, 8 before the recruit | code read |
| `36 b r` / `37 b r` | `op_36` / `op_37` | branch when `$14C8` >= 2 / < 2 (`$14C8` = 0 in `ogre.state`; stored as `min($14C8, 2)` in `7E:F927`) | code read |
| `3B` | `op_3B` | clears the picture area: fills `7F:0000..` through `00:A0EC` and `00:8510` (`05:BEB6`) | code read |
| `51 b` | `op_51` | sets up a unit sprite: palette from `05:95A8` for `$19E1`, graphics `N + 8` through `05:8241` and `00:DEBE` (`05:C672`) | code read |
| `52` | `op_52` | increments `$1667`, stops the music (`05:AA7F`), plays sound `$1E`, then runs `00:B194`, `06:9F07`, `00:DC6C`, `00:A6D1`, `05:9FED`; comes right before a battle starts in the scripts | code read |
| `55` / `56` / `57` | `op_55` / `op_56` / `op_57` | scene setup (`05:C6DF`: `00:DC6C`, `00:A6D1`, `00:DDD6`, sets `$2D` = 1) and scene teardown (`05:C6FE` / `05:C702`); `56` and `57` always come as a pair at the end. Only the 13 ending scripts use them: `56` runs the credits (`05:C832`, ending song `scene_music` 23); see CAMPAIGN.md section 4 | verified (game: credits shown) |
| `5A` | `end_flag` | end of script, sets bit 0 of `$2C` | verified (code) |
| `5B-5F` | `nop XX` | no effect | verified (code) |
| `60-FF` | `say N` | show string N = op - `$5F` of the stage's dialogue block | verified (game) |
| others | `op_XX` | listed above without a name: effect read from the code, name not clear enough | |

The stage-0 opening (`$88E4`): `if_not_flag 214`, `if_flag 215`, `set_flag 215`, `show_picture 2F`, `say 1`, `say 2`, `hide_center`,
`picture_center 40`, `say 3`, `hide_center`, `show_picture 2F`, `say 4`, `end`.

## Entry tables (bank `$07`, 30 stages, index `$15FC`)

| Table | Contents | Used by |
|---|---|---|
| `07:84AE` | per stage: list of script pointers, one per town (lengths = the town counts of the `cities` table) | `05:B820` (Y = town) |
| `07:87FA` | per stage: second list of script pointers | `05:B860` (Y = `$26`) |
| `07:8782` | per stage: one script | `05:B889` |
| `07:87BE` | per stage: one script | `05:B8AE` |
| `07:B950` | 22 scripts (index from `05:B932`), at `$B97C-$BD43` | `05:B8D6` |

The scripts of the first four tables occupy `$88E4-$B94F` (5 bytes unused). The first stage's opening dialogue is the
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

## Next steps (for a mod format)

Export all scripts of `$88E4-$B94F` and `$B97C-$BD43` as one labelled listing per region. Reassembling it into the same
region and rewriting the pointer tables from labels lets scripts grow as long as the region total fits. Name opcodes
as their meaning is verified.
