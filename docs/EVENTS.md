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
condition tests is not decoded (examples: `$10` compares `$157C` with its byte argument).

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
| `18 r` / `19 r` | `op_18` / `op_19` | branch when `$1271` is zero / non-zero (`18` does the same as `if_choice_0`) | code read |
| `1C r` / `1D r` | `op_1C` / `op_1D` | branch when `$1630` is zero / non-zero | code read |
| `32 r` / `33 r` | `op_32` / `op_33` | branch on `$7E:F620` (the flag that picks the Lord's sprite sheet 37/38) | code read |
| `09 b` | `add_chaos_frame N` | adds signed N to `$157C`, clamped to 0..100 (`05:872F`); `$157C` is 53 in `ogre.state`, so it is taken to be the Chaos Frame (reputation) | code read, name inferred |
| `10 b r` / `11 b r` | `if_chaos_frame_below N L` / `if_chaos_frame_at_least N L` | branch when `$157C` < N / >= N | code read, name inferred |
| `1A b r` / `1B b r` | `if_in_army N L` / `if_not_in_army N L` | branch when character N is / is not found by `05:BA49`, which searches the 62 army slots at `$157E` and the 100-entry list at `7E:F5BC` | code read, name inferred |
| `3D b` .. `40 b` | `op_3D` .. `op_40` | act on the picture in slot 0 / 2 / 4 / 6 (`05:BDC1`); `3E` first plays sound `0A` through `05:AAC3` (sound table `05:AB5A`, SPC command `0C:8157`) | code read |
| `31` | `op_31` | calls an `RTS`: no effect | verified (code) |
| `5A` | `end_flag` | end of script, sets bit 0 of `$2C` | verified (code) |
| `5B-5F` | `nop XX` | no effect | verified (code) |
| `60-FF` | `say N` | show string N = op - `$5F` of the stage's dialogue block | verified (game) |
| others | `op_XX` | not decoded | |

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

## Next steps (for a mod format)

Export all scripts of `$88E4-$B94F` and `$B97C-$BD43` as one labelled listing per region. Reassembling it into the same
region and rewriting the pointer tables from labels lets scripts grow as long as the region total fits. Name opcodes
as their meaning is verified.
