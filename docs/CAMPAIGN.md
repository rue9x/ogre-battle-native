# Campaign: stage order, unlocks, world-map locations, titles, endings

Research notes (OGRE-40). Every item is marked **verified (game)** (seen running, headless), **verified (code)**
(read in the disassembly and consistent with a run), or **unverified**. Addresses are `bank:addr`; file offsets
are headerless image offsets. Found with `tools/disasm.py`, an `-DOGRE_WATCH` build (`--watch`), `--trace-call`,
`--poke16`, `--dump-wram` and the world-map scroll reached from the new-game route (`START`, then `A` until the
army-organise screen, then `B` twice).

## 1. Stage numbers

- The stage index is the byte at `$15FC` (0..29, 30 stages); `7E:F925` is also said to hold it (not checked here). Stage 0 = "The Castle of Warren". verified (game): `$15FC` = 0 at the stage-0 start.
- Stage names: 30 words at `11:EB7A` (file `0x8EB7A`) pointing to strings `0x8EBB6..0x8EDC1`; titles: 30 words at
  `11:E9DB` (file `0x8E9DB`) pointing to strings `0x8EA17..0x8EB79`. Both are indexed by stage. - verified (code, game: section 4)

| Stage | Name | Title | Stage | Name | Title |
|---|---|---|---|---|---|
| 0 | The Castle of Warren | Beginning | 15 | The Continent of Antalia | Imprisonment |
| 1 | The Borders of Sharom | Rally | 16 | The Shrine of Shangrila | The Cloud City |
| 2 | The Sharom District | Revolution | 17 | Fort Allamoot | The Empire |
| 3 | The Pogrom Forest | Advance | 18 | The Dalmuhd Desert | The Assassin |
| 4 | Lake Jansenia | Full Moon | 19 | The Ryhan Sea | Final Paradise |
| 5 | Deneb's Garden | Glass Pumpkin | 20 | The Shulamana Garrison | Separation |
| 6 | The Slums of Zenobia | Days Long Gone | 21 | The Shrine of Kulyn | Grail |
| 7 | The Island Avalon | The Black Knight | 22 | The City of Xanadu | The End Nears |
| 8 | The Kastolatian Sea | Legend | 23 | Zetegina | Ogre Battle |
| 9 | Diaspola | Crimes | 24 | The Temple of Shalina | The Black God |
| 10 | The Kalbian Peninsula | Snow Fields | 25 | Muspelm | The Paladin |
| 11 | The Valley of Kastro | Thunderstorm | 26 | Organa | The Lost Knight |
| 12 | The Balmorian Ruins | The Wizard | 27 | The Ruined City Shiguld | The Dragon Rider |
| 13 | The City of Malano | The Prince | 28 | Antanjyl | Angel |
| 14 | The Tundra | White Nights | 29 | Dragon's Haven | Dragon's Haven |

The stage-to-name pairing is by table index; the stage-0 pair is verified (game), the others are code-read only.

## 2. The title strings are scene titles, shown before a stage

Reader: `05:B4FD` (entered through the `$1199` call trampoline; `--trace-call 05:B4FD` fires once when stage 0 starts, X=`$0018`).
At `05:B50F`:

```
LDA $1723,Y          ; Y = stage ($15FC)
BNE  name            ; stage flag set  -> stage name
CPX  #$003A          ; X = stage * 2; 0x3A = stage 29
BEQ  name            ; the last stage always shows its name
LDA  11:E9DB,X       ; flag clear      -> title
LDY  #$B5D1          ; text "SCENE {NUM 00}" + position + {VAR 00}
...
name: LDA 11:EB7A,X ; LDY #$B5E2 ; text: position + {VAR 00} (no "SCENE")
```

The chosen pointer is stored in `$12B3` with bank 11 (text variable 0) and the card is printed through the text engine (`00:E15C`, `00:F594`).

- First visit (stage flag `$1723+stage` = 0): "SCENE n" and the title. - verified (game): stage 0 from `worldmap.state` shows "SCENE 1 Beginning" (`$1F00` = 1, the number).
- Stage flag set (stage played before): the stage name only. - verified (game): after `--poke16 5:1723=1`, stage 0 shows "The Castle of Warren".
- Stage 29 always uses the name. - verified (code).
- Where the scene number `n` comes from for later stages (stage order, or a count of cleared stages): unverified.

So the "title" strings are not ending titles. The titles of stages 23-28 ("Ogre Battle", "The Black God", "The Paladin",
"The Lost Knight", "The Dragon Rider", "Angel") are the scene titles of the late-game and secret stages. - verified (code) for the use, unverified for the story meaning.

## 3. World map (scroll): locations and unlocks

The scroll picture (parchment, "The Zeteginea Age") is block `0xC3C54` (overview map) plus the system font. The world map runs from
the scene scripts in bank 07 and the object code in bank 04.

### Location positions - verified (game)

`04:838F` fills the object arrays: for object X = 3..33 it reads two bytes at `04:83BE + 2*X` (file `0x203C4`, stride 2). 31 pairs; the first
29 are stages 0..28 in order, the last two (`232,88` and `240,40`) are two extra map objects. Stage 29 has no location.
Table `locations` (`x`, `y`, row = stage + 1).

- verified (game): stage 0 = (240,104). A mod that moves it to (120,90) moves the location marker on the scroll (screenshot, section 6). The marker is drawn at screen x = x - 40, y about y + 5; the cursor still starts at its old place.
- Not covered: a third byte per object (`$0441,Y` = `$20`, fixed) and the object slots at `$0320`/`$0410`/`$0650`.

### Stage link table (what clearing a stage makes selectable) - verified (game)

`04:B5AA` (run when the scroll opens; the loop reads the table at `04:B691`, file `0x23691`, 40 bytes) builds a state byte per stage at `7F:7000 + stage`
(0 = hidden, 1 = selectable, 2 = cleared), for stages 0..28. A stage counts as cleared when the flag byte `$1723 + stage` is non-zero.
Entry format (per stage a list, in stage order):

- bits 0-5: target stage; the target gets state 1 unless it is already 2 (cleared);
- bit 7: last entry of this stage's list;
- bit 6: conditional target. It ends the list and is taken only when the next of the seven flags at `$1741..$1747` is set (the flags are numbered in order of appearance; `05:8397` clears them at new game).

Decoded (stage: targets): 0:1, 1:2, 2:3 4, 3:6, 4:5 6, 5:6, 6:7, 7:8 9, 8:11 12, 9:10, 10:14 15 +c0:26, 11:13 +c1:25, 12:13 +c2:26, 13:16,
14:15 16, 15:c3:28, 16:17, 17:18 19 +c4:27, 18:20, 19:21, 20:22, 21:22, 22:23, 23:24, 24:24, 25:c5:26, 26:c6:25, 27:27, 28:28.
(`cN` = conditional on flag N.) Stages 24, 27 and 28 point at themselves (no further stage).

- verified (game): with `$1723` = 1 (stage 0 cleared) `7F:7000` = `02 01 00 ...`; changing entry 1 of the table to `0x82` gives `02 00 01 ...`, and the scroll shows the stage-2 marker instead of the stage-1 marker (screenshots).
- Which flags `$1741..$1747` are set by: one writer found, `05:8C44` (`STA $001741,X` with X from `A - $C1`) after `05:BA49` finds a unit in the army (`LDA #7`); it sits in the town-event code. The real trigger (a town event, a recruit, an item) is unverified. These are most likely the unlock of the secret stages 25-28.
- Table `stage_links` exposes the 40 raw bytes (`entry`). Keep bit 7 on the last entry of each list.

### The stage flag `$1723 + stage` - code read

- Cleared at new game: `05:838E` (30 bytes, `STZ $1723,X`). verified (code)
- Set to 1: `05:A4DF` (after `05:993B`, X = `$15FC`); also `05:CBD9` (value = result of a choice read from `$1271`, EORed with 1) inside the results routine that also prints the army figures and `$157C` (`05:CC2E`). Neither was seen running (no stage was finished in the headless runs). The first looks like "stage cleared".
- Read by: `04:B5BC` (unlock), `05:B510` (title card), the event opcodes 20/21 (`05:C406/C41A`), `05:8182` (a per-stage loop over `$1723`), `00:AA27`, `05:AA6E`, `05:B33C`, `05:B3C8`, `04:99D6`.

### Selecting a stage

On the scroll the cursor must rest on a location (within 6 pixels in both directions, objects at `$0441/$04A1`, `04:B524-B547`); confirm (A) starts it (stage 0 verified (game)). The location name plaque is blank otherwise.

### The location label - not from the stage-name table

The uppercase label ("CASTLE OF WARREN", and "EDIT UNITS" in the menu) does not come from `11:EB7A` or any other bank-11 text:
- **verified (game)**: no read of `11:8000-FFFF` (full bank watch) from opening the scroll (from the army-organise screen) until the label shows, and none of `11:E9DB-EDC1` over a whole new-game run to the scroll;
- the text engine (`00:E12B`) is not called while the scroll opens (`--trace-call`), and a WRAM search for the text finds nothing;
- the label is 12 OBJ sprites (OAM 49..60, shadow at `7E:01C4..01F3`, tiles `$84 $80 $10A $A6 $88 $6C $E6 $6C $CC $102 $C2 $10C`, attribute `$3C/$3D`, y = `$BD`). With the cursor off a location the same sprites are hidden by y = `$E0`; VRAM is identical in both cases.
- So the strings are pre-built sprite pieces, drawn by the generic object-sprite routine (see below).

#### Where the label lists live - verified (game, code)

- The scroll's objects are drawn by `01:8129` (object slots at `$0320..`: type `$0320`, frame `$0410`, position `$0441`/`$04A1`). All the map objects are type 66 (`$42`); the type's frame table is found through `01:85A6 + 2 * type` = `01:D149` (u16 pointers, one per frame). The label is object slot 2, positioned at x `$4D`, y `$BD`.
- Setting the frame: `04:B507..B54D` (the same loop as the selection test above, `04:B524-B547`): when the cursor is within 6 pixels of location object X (3..33), `STA $0412` writes X + 8. So the label of the location in `locations` row k (object k + 2) is frame k + 10, i.e. the list whose pointer is at `01:D149 + 2 * (k + 10)` = `01:D15F + 2 * (k - 1)` (file offsets equal the bank-1 addresses). Frame 0 (nothing) hides the label.
- **Frames 11..41 are the 31 location labels**: the lists at `01:D27F..D82A`, stored back to back but not in id order (rows 16/17 and rows 21/22 are swapped). Frames 42..44 and 50..52 are other short labels of the same kind (not exposed); frames 1..10 and 45..49 are cursor and plaque pieces.
- The list format (parsed by `01:81CC..831E`; it writes the OAM shadow `7E:01C4+` with `STA abs,Y` at `01:820D/8210/8225`): `00 X Y` = start offset (signed bytes added to the label position; X centres the label, about 51 - width / 2, hand-tuned), then per piece `89 tile16 dx dy` = a sprite with OBJ tile `tile16` (added to the base word `$3C00`: palette 6, priority 3; bit 8 of the tile is the name-table bit), followed by an offset (dx, dy) to the next piece; the last piece is `09 tile16` (no offset). All 31 labels have dy = 0; there are 253 `89` pieces and 31 `09` pieces.
- Each piece is a 16x16 OBJ tile holding **one letter or a letter pair**, drawn overlapping (the advance dx is the glyph width: 6 for a letter, 13 for a pair, 5 for I, 4 for the blank piece, a few hand-tuned 8 and 12). They come from the sheet **`alphabet_misc_tiles`** (file `0xCA5C4`, 16384 bytes, 4bpp; exported as `graphics/alphabet_misc_tiles.png`); OBJ tile n is sheet tile n + `$10`, and the label font is in tile rows 9-18. Glyph table (OBJ tile -> text; the same table fills the `text` column of `location_labels`):

| tiles | glyphs |
|---|---|
| `$80..$8E` step 2 | A B C D E F G H |
| `$A0..$AE` | I J K L M N O P |
| `$C0..$CE` | Q R S T U V W X |
| `$E0..$EE` | Y Z ' (apostrophe) OF CI TY FO RT |
| `$100..$10E` | SH AR OM 'S KA ST EN NE |
| `$120..$12C` | AN SL IA AL SE BI LA |
| `$6C` | blank (word gap, advance 4) |

  "CASTLE OF WARREN" is `$84 $80 $10A $A6 $88 $6C $E6 $6C $CC $102 $C2 $10C` = C A ST L E _ OF _ W AR R EN. There are no glyphs for digits or most other pairs, so only names that can be built from these pieces are possible unless the sheet PNG is edited too.
- Exposed as table `location_labels` (31 rows, the same rows as `locations`): column `label` is the raw list (`@X tile:dx tile:dx ... tile`, tiles hex, advances decimal); column `text` is a read-only rendering ("CASTLE OF WARREN"). The 31 lists share a fixed block of 0x5AB bytes (`01:D27F..D82A`), so a longer name must be paid for by shorter ones; the pointers (`01:D15F`) stay in the raw image and the encoder keeps the stored order. Example mod: `examples/mods/fort-warren` ("FORT WARREN"). An unchanged install is byte-identical (verified: the rebuilt image equals the ROM, and 120 frames from `worldmap.state` give identical state hashes before and after).

## 4. Endings

Unverified; nothing here was seen running. What the code and data say:

- The text blocks 149 and 150 (`The New Kingdom of Zenobia ...`, `docs/TEXT.md`) are ending texts, so there are several. Loader `05:9E85` (A = block - 117, i.e. 32 and 33); the callers that name those blocks were not found (the loader is also entered through the `$1199` trampoline).
- Inputs named by the task and event opcodes: the Chaos Frame `$157C` (0-100; added by event opcode `09`, tested by `10/11`, `05:C2CD`, `05:C2E2`), alignment, and recruited characters (`if_in_army`, `05:BA49`). The results routine near `05:CBF7` and `05:CC2E` prints `$157C` among the army figures.
- The late stages 24-28 are only reached through the conditional links above; these are the likely ending branches. Their reading (stage-clear -> ending) is unverified.
- To verify: a state at the end of stage 23/24/29 and `--trace-call 05:9E85`, or a ROM watch of `00:FF13` / `00:FF16` (the pointers of blocks 149 / 150, `00:FEB3 + 3*(block-117)`).

## 5. Open items

1. Who writes the seven flags `$1741..$1747` and what each means.
2. Scene number source ("SCENE n").
3. Ending selector and the endings' scripts.
4. (done) The per-location label sprites: table `location_labels`. Open: the labels of frames 42-44 and 50-52, and a way to add glyphs.
5. The event opcodes 20/21/22/23 use the same `$1723 + stage` flags (see `docs/EVENTS.md`).

## 6. Checks made

- Screenshots (scratch only, not committed): `SCENE 1 Beginning` card, `The Castle of Warren` card after poking the flag, scroll with a moved location, scroll with a changed link.
- Mods: `[table] schema = locations`, `schema = stage_links` and `schema = location_labels` (`docs/MODDING.md`). An unchanged install keeps `data/base` byte-identical to what the installer wrote before (the tables only add TSV exports; the program image is built from the same ROM bytes).
