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
- The scene number `n` is a count, see 2.1.

So the "title" strings are not ending titles. The titles of stages 23-28 ("Ogre Battle", "The Black God", "The Paladin",
"The Lost Knight", "The Dragon Rider", "Angel") are the scene titles of the late-game and secret stages. - verified (code) for the use, unverified for the story meaning.

### 2.1 Where the scene number comes from (OGRE-114)

- Writer: `05:B548` (`STY $1F00`), inside the card routine `05:B4FD`, run after the pointer is chosen and before the text is printed; text variable 0 (`$13B3` = `$1F00`) is what "SCENE {NUM 00}" prints. - verified (game): with a watch on every write, `$1F00` changes only in the block at `05:B547`; no other routine touches it on the way to the card.
- Source: `05:B539` calls `00:83E1`, which counts the non-zero bytes of `$1723..$173F` (29 flags, stages 0..28) and returns the count; `INY` adds 1 and `STY $1F00` stores it. - verified (code), and verified (game) by `tests/run_scene_number_check.py`.
- Rule: scene number = 1 + the number of stage flags already set. It is a count of stages played, not the stage number and not a table, so the same stage shows a different number when it is reached in a different order. - verified (game): stage 0 shows 1 with no flag, 4 with stages 2, 5, 9 set; stages 3, 12 and 20 with the same two flags all show 3; a flag value of 2 counts like 1; bytes `$1740+` (stages 29 and up) are not counted.
- The number is written for every stage, also when the card then shows the stage name (flag set, or stage 29); it only matters on a first visit. - verified (code).
- The rule is not a table, so there is no `[table]` to export.
- New stages 30..35: the game sees the base stage (`$15FC` = base) and the flag counted is `$1723 + base`; the clear flags of new stages live at `7E:8F20..8F27`, outside the counted range. So a new stage's card shows 1 + the count of base stage flags set, and clearing a new stage does not raise the number of later cards. If the base stage was played before, the card shows the name and no number. - verified (code); not played in game here. Changing this is a follow-up item.

## 3. World map (scroll): locations and unlocks

The scroll picture (parchment, "The Zeteginea Age") is block `0xC3C54` (overview map) plus the system font. The world map runs from
the scene scripts in bank 07 and the object code in bank 04.

### Location positions - verified (game)

`04:838F` fills the object arrays: for object X = 3..33 it reads two bytes at `04:83BE + 2*X` (file `0x203C4`, stride 2). 31 pairs; the first
29 are stages 0..28 in order, the last two (`232,88` and `240,40`) are two extra map objects. Stage 29 has no location.
Table `locations` (`x`, `y`, row = stage + 1).

- verified (game): stage 0 = (240,104). A mod that moves it to (120,90) moves the location marker on the scroll (screenshot, section 6). The marker is drawn at screen x = x - 40, y about y + 5; the cursor still starts at its old place.
- `$0441,Y` = `$20` is the initial screen x (rewritten by the scroll loop). The object slots are decoded in 3.1.

### 3.1 The object slots and objects 34, 35 and 36 (OGRE-105, OGRE-109, OGRE-110)

The scroll's objects live in arrays indexed by object number, 48 slots (0..47) each: byte arrays of 48 entries at `$0320 + 0x30 * k`, word
arrays at `$0440` and `$04A0` (96 bytes each). Grade: verified (game, a dump of the world map) unless marked code.

| Array | Meaning |
|---|---|
| `$0320` type | 0 = not drawn and not selectable, `$42` = map object (all of 3..33 when on the screen) |
| `$0350` | animation flags (`$80` = a cleared marker, `$03` the debug marker of a hidden stage) |
| `$0380` | `$3C` for the label (object 2), else 0 |
| `$03B0` | bit 0 = bit 8 of the object's x (objects 0..2 only) |
| `$0410` frame | 0 = not drawn; marker 6 (selectable); object 2 (the label) holds the label frame, object 0 the cursor |
| `$0440 + 2n` / `+1` | x, then the screen x (`x - $80`, the scroll word at `$80`) |
| `$04A0 + 2n` / `+1` | y offset, then the screen y |
| `$0650` | 0, or 2 on the boxed markers (code: `04:B64D..B667` turn it into 2 / 1) |
| `$0680`, `$06B0` | marker animation phase (stage `& 7`) and speed (2) of cleared markers (code) |
| `$0770` | draw order: object numbers for draw index 1..`$2F`; the world map leaves it as the identity (0, 1, 2 ..), read by `01:8129` which draws slot `$0770 + i` when its type is non-zero |

The three fixed-bound loops, with X = object, Y = 2 * object:

- `04:838F..83B6` set-up, objects 3..33 (`CPX #$22`): type `$42`, frame 0, `$0440,Y` = x byte from `04:83BE + 2 * X`, `$0441,Y` = `$20`, `$04A1,Y` = y byte.
- `04:B50D..B555` selection, objects 3..32 (`CPX #$21`): when type and frame are non-zero and the cursor (`$0441`, `$04A1`) is within 6 pixels of the object
  (x: cursor - 2, y: cursor - 4, as unsigned bytes) the label frame `$0412` is set to object + 8. Object 33 (the SAVE plaque) is not tested.
- `04:B55A..B58A` scroll, objects 3..32: screen x = (`$03B0,X` bit 0, `$0440,Y`) minus the scroll word `$80`; type = `$42` when it is in `$28..$D7`, else 0 (hidden).
- `04:B620..B67A` markers (not an object loop but the same shape): per stage 28..0 the state `7F:7000 + stage` (0 hidden, 1 selectable, 2 cleared) sets frame, `$0350` etc. of object stage + 3.

**Object 34** is the 35th object: slot 34 is unused on the map (all arrays are 0 there). **Object 35** (OGRE-109) is the same with slot 35, label frame `$81`, state byte `7F:7020` and label window `01:6080`; **object 36** (OGRE-110) with slot 36, frame `$82`, state byte `7F:7021` and window `01:6100`: the hooks loop over the places (`g_place[PLACE_MAX]`, place i = object 34 + i). It is served by native hooks (`src/core/place34.c`, `Place34` in
`src/core/snes.h`; nothing is written to the image; with no place enabled no hook is registered and the map is the original). The hooks run
right after each loop and do for each place what the loop does for the others (the table names object 34; object 35 is the same with its own slot):

| Hook | Does |
|---|---|
| `04:83B8` (after the set-up loop) | clears slot 34 of the 12 byte arrays, type `$42`, x, `$0441` = `$20`, y |
| `04:B557` (after the selection loop) | the same test as the loop (6 pixels); a hit sets `$0412` to `PLACE_FRAME` + i = `$80` (object 34), `$81` (object 35), `$82` (object 36) |
| `04:B58C` (after the scroll loop) | screen x and visibility like the loop; rebuilds the marker when the state changed, so the marker follows the flag live |
| `04:B67D` (after the marker loop) | `7F:701F` / `7020` / `7021` = state (stages 31..33 of the array, never read by the original) and the marker like `04:B622..B67A` |
| `04:AC14` (A on a label frame) | `PLACE_FRAME` + i: counts the selection and returns (RTS, like "no label"); other frames go to the earlier hook or the original |
| `01:81BD` (an object is drawn) | a label frame `$80` + i: reads the list pointer from the place's own list in a window at `01:6000` + `$80` * i instead of the frame table (the table has frames 1..52; frames 42..44 and 50..52 are used by the original, so the new frame is far above them) |

The draw order needs no entry: `$0770` already holds 0..`$2F`, so slot 34 is drawn like the others. The slot arrays other than the ones above
are not touched for object 34. The label list format is the one of section 4 (`00 X Y`, pieces `89 tile16 dx dy`, last piece `09 tile16`).
Test: in game `place34` (`tests/run_place34_check.py`, option `--test-place34 X,Y,STATE,SELECT`: object 34 at (X, Y), label "LAKE", marker state from
the WRAM byte STATE, selections counted in SELECT): hidden at state 0, marker and label at 1 (screenshot), A counted without starting a stage,
cleared marker at 2, off-screen hidden, no option = empty slot, recompiled and interpreted hashes equal. The second to sixth new stages use it (OGRE-86, OGRE-109, OGRE-110, OGRE-124, OGRE-127, section 7).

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
- The seven flags have one writer, `05:8C44` (`STA $001741,X`, X = object code - `$C1`), in the map-object handler `05:8B35` (entered from `05:8B26`, which finds the object under a unit through `00:BB18`). The handler reads the object code `$1C9D,X` (per stage a byte list, pointer word at `05:D1EB + 2 * stage`, ended by `FE`, one byte per hidden map object; the `map_objects` table, `docs/TABLES.md`). Codes `$C1..$C7` are **Chaos Gates**: when a unit reaches the object, the flag `$1741 + (code - $C1)` is set to 1, the object is marked found (`$1C76`) and message 115 ("You found a Chaos Gate.") is shown, but only if item 7 (BRUNHILD) is in the army (`$157E` slots or the `7E:F5BC` list, `05:BA49` with `A = 7`); without it the handler leaves silently, and the gate can be tried again. Cleared at new game by `05:8397`; saved with the clear flags (section 6, Save data). A code of `$E1` or more would write past `$1747` (none exists). Codes `$C0` and `$E0` are other hidden objects (message 8, "buried treasure"), not flags.

| Flag | Writer | Condition | Meaning | Gated link row | Evidence |
|---|---|---|---|---|---|
| `$1741` | `05:8C44` | code `$C1`, item 7 | Chaos Gate of stage 10 (object 0) found | 10 -> 26 | handler and link: game; object place: code read (`05:D1EB` list) |
| `$1742` | `05:8C44` | code `$C2`, item 7 | Chaos Gate of stage 11 (object 2) | 11 -> 25 | same |
| `$1743` | `05:8C44` | code `$C3`, item 7 | Chaos Gate of stage 12 (object 1) | 12 -> 26 | same |
| `$1744` | `05:8C44` | code `$C4`, item 7 | Chaos Gate of stage 15 (object 0) | 15 -> 28 | same |
| `$1745` | `05:8C44` | code `$C5`, item 7 | Chaos Gate of stage 17 (object 9) | 17 -> 27 | same |
| `$1746` | `05:8C44` | code `$C6`, item 7 | Chaos Gate of stage 25 (object 4) | 25 -> 26 | same |
| `$1747` | `05:8C44` | code `$C7`, item 7 | Chaos Gate of stage 26 (object 5) | 26 -> 25 | same |

  So the conditional links are the way to the secret stages 25..28: each is open only after the Chaos Gate of the source stage was found with BRUNHILD. The link row's source stage must also be cleared (`$1723 + stage`).
- verified (game, `tests/run_cond_flags_check.py`, CTest `cond_flags`): with object 0 of the stage-0 state set to each code `$C1..$C7`, a visit (`--call 05:8B26` with the object's position) sets exactly that flag with item 7 in `$157E` or in the `7E:F5BC` list, sets nothing without it, and a plain town code sets nothing; with the source stage's flag set, `04:B5AA` makes the conditional target 1 (hidden, 0, when the flag is clear). Which stage holds each gate object is a code read (the lists at `05:D1EB`); the test does not load those stages.
- A mod that edits `stage_links` can use a conditional entry only if some object of a source stage carries the matching code `$C1 + N` (a mod sets the codes with the `map_objects` table, `docs/TABLES.md`, OGRE-126; so it can put a code `$C1 + N` on any object of a source stage); the flags cannot be set by events (the event opcodes 20-23 only read the stage flags).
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

## 4. Endings (OGRE-55)

An ending is one of 13 numbered scenes (script + dialogue block). Which one plays depends on the stage cleared, a
score and a few units and items. Grades: **verified (game)** = seen running (headless, forced state, section 4.6),
**verified (code)** = read in the disassembly, **guess**. `JSR $1199` calls carry a 3-byte inline target, so
`tools/disasm.py` prints the bytes after them as bogus code; use the target.

### 4.1 Trigger and flow

1. The stage-clear test `05:9E4A` (called from the per-unit loop at `05:9087`) calls `05:9E27`: the stage is not over when
   `$0EFE` is not `$FF` and `$095E & $81 == $80`, or `$0EFF` is not `$FF` and `$095F & $81 == $80`. Otherwise
   `05:A4D5` runs. verified (code). Forced with `$0EFE/$0EFF = $FF`: `05:A4D5` ran. verified (game).
   `$0EFE` / `$0EFF` are entries 30 and 31 of a byte array at `$0EE0` (`$0EE0 + 30`, `+ 31`: derived from the addresses, the array base is not seen in code; the same index 30 / 31 reaches
   `$081E` / `$081F` and `$095E` / `$095F`, `05:9E27`, `03:8FD0`, `03:C918`): they hold the unit slot of the two boss
   entities (`$FF` = no such entity). In stage 0 `$0EFE` = `$64` (unit slot 100) and `$0EFF` = `$FF`. verified (game, WRAM dump
   at frame 20000 of the cold-boot route). The flag byte of each entity is `$095E` / `$095F`: bit 7 set and bit 0 clear =
   in play (the stage goes on), bit 0 set = gone (`03:8FD0` ORs the two bytes and skips on bit 0; `03:C918` tests bit 0 of
   `$095E`). The stage is over when no present entity is in play: all 16 combinations of (present, in play) for the two
   entities verified (game), `--call 05:9E27` (CTest `ending_slots`). Writer of `$0EFE`: the entity-list builder `03:EBBC`
   stores the unit slot (`03:EBE2`, `STA $000E81,X` in 5-byte rows) and `03:EEE9..EF10` reads the rows (the five bytes ANDed,
   `$FF` = free row); the boss slots are read by `05:9E27` and `05:B8C3` (the second call of the flow, before `05:B8D6`).
   verified (code). What the bytes mean beyond "boss entity slot / state flag" (who sets bit 0, which entity is 30 or 31 in
   other stages) is not traced.
2. `05:A4D5` sets the stage flag `$1723 + stage` and shows the results (army figures, Goth). At `05:A524` the stage `$15FC`
   is tested: **24 (`$18`) or 29 (`$1D`)** set `$76 = $62` and call `05:C776`; every other stage goes on to the world map.
   verified (code); verified (game) for stage 24 (`05:C776` entered) and for 29 (number 12 below).
3. `05:C776` runs `05:993B`, then: stage 29 goes straight to `05:B8D6`; stage 24 first plays the special scene `05:C792`
   (stage forced to 6, song 22, see `docs/AUDIO.md` 3a), restores `$15FC` and calls `05:A15A`, then `05:B8D6`. verified (code)
4. `05:B8D6` (the "special scripts"): `05:B9FE`, then the selector `05:B932` returns the ending number n (0..12), kept in
   `$1668`. The script is the word at `07:B950 + 2n` (table `special` of the events listing, 22 entries). `$15FC` is saved and
   set to `$20` for n < 5 or `$21` for n >= 5 (compare `CPY #$0A` on `2n`), `05:C132` runs the script and `$15FC` is
   restored. The text engine loads dialogue block `117 + $15FC`: **block 149 for n = 0..4, block 150 for n = 5..12**.
   verified (code); verified (game): n = 0 loaded `$20`, n = 6 loaded `$21` (`--trace-call 05:9E85`). The 9 entries
   `special 13..21` all point at the empty script `SBD43`; `05:B932` never returns above 12. verified (code)
5. Each script starts with `say 1` (the title card, "The New Kingdom of Zenobia"), shows the epilogue pages for the
   recruited units, then `scene_begin` (`05:C6DF`, scene set-up) ... `credits` (`05:C6FE`, ends in `05:C832`) `scene_end`. verified (code).
   Scripts 0..12 are the only users of `scene_begin` / `credits` / `scene_end` (`55/56/57`) (13 of each in the listing). verified (code, listing)

### 4.2 The selector `05:B932` (all 13 results verified (game))

Inputs, all in WRAM unless noted:

| Input | Where | Meaning |
|---|---|---|
| stage | `$15FC` | 29 gives number 12 at once (`05:B935`) |
| key items | 15 ids: `$BA` `$BB` (186 GRAIL, 187 ARMBAND), `$BC..$C7` (188..199 the twelve gems GARNET..TURQUOISE), `$07` (BRUNHILD) | counted by `05:B90D` through `05:BA49` (an item in the 62 slots at `$157E` or in the 100-entry list `7E:F5BC`); item 200 ("ALL GEM") is not counted |
| `$157C` | Chaos Frame (reputation), 0..100 | see `docs/EVENTS.md` opcode 09 |
| `$0C1A` | alignment of the Lord (unit slot 0), 0..100 | written with the unit stats at `03:ECDB..` (cha `7E:F42C`, ali `$0C1A`, luk `7E:F490`) and changed by event opcode `0B`; the name is a code read |
| `$F42C` | charisma of the Lord (slot 0) | the `>= $32` test at `05:B9C3`; the name is a code read |
| `$F620` | the Lord's sex, chosen at the tarot question "Please tell me your sex" (Male = 0, Female = 1): picks the Lord's sprite sheet (class sprite `$26` -> `$27` when non-zero; event opcodes `32/33`) | writer `04:EFAC` (`STA $7EF620` from the menu result `$1271`; first answer gives 0 verified (game)); readers `02:95A1`, `02:F9D4` (sprite sheet), `05:B974`, `05:B980` (the selector), `05:C50A`, `05:C519`, `05:CF68`, `03:8367`, `03:8573`, `03:895F`, `03:C6BF`, `03:DFE9`, `03:E39D`, `02:C288` (by the `LDA $7EF620` scan; the last group is not read one by one). The second answer (Female = 1) is read from the menu code, not run |
| class ids | `$07BA`, 100 unit slots; `05:BA05` finds a unit whose **class id** is X | the "characters" of the event opcodes `2C/2D` are class ids (the named units are the classes 102..122, row ids of `classes.tsv`) |

`score = (number of the 15 key items held) + $0C1A + $157C`, an 8-bit add (`CLC / ADC`, no clamp).

| n | Condition (tested in this order) | Script | Block | Scene |
|---|---|---|---|---|
| 12 | stage 29 | `SBD3B` | 150 | "Dragon's Haven was protected by you ... To live in the Light, or to live in the dark. Only you may decide!" |
| 0 | score >= 125, all 15 key items, class `$67` (103 VALKYRIE, Rauny by the text) and class `$63` (99 GENERAL, Tristan by the text) in the army | `SB97C` | 149 | the full epilogue: toast, then one page per surviving pair (Lans/Warren `$6A/$6C`, Gilbert/Canopus `$6D/$70`, Yushis/Fogel `$6E/$65`, Slust/Fenril `$7B/$7C`, Debonair group), Tristan and Rauny crowned, the hero leaves for Rodisti |
| 1 | score >= 125, not n = 0, items `$BA` `$BB` `$07` all held, `$F620 == 0` | `SBA7D` | 149 | Tristan king, Rauny queen; the hero speaks to the people |
| 2 | same, `$F620 != 0` | `SBB1E` | 149 | the same epilogue as 1 (variant with `if_lord_sprite_zero` text) |
| 3 | score >= 125, the three items not all held, `$F620 == 0`, class `$67` present | `SBBBF` | 149 | Rauny takes the throne; the hero and Rauny (Tristan leaves with Lans for Rodisti) |
| 4 | same but `$F620 != 0`, class `$63` present | `SBBEB` | 149 | Tristan and Rauny's wedding; the hero stays at Tristan's side |
| 5 | `$F620 == 0`, class `$67` absent | `SBC12` | 150 | "hero leaves" (Tristan offers the throne; the hero leaves for other lands) |
| 6 | `$F620 != 0`, class `$63` absent | `SBC48` | 150 | the same "hero leaves" scene with different pictures |
| 7 | 50 <= score < 125, class `$63` present | `SBC7E` | 150 | the hero becomes general of Tristan's army |
| 8 | 50 <= score < 125, class `$63` absent | `SBC9C` | 150 | Tristan has the hero killed ("Forgive me") |
| 9 | score < 50, class `$7D` (125 DEVIL, the Lord's dark class) present | `SBCCD` | 150 | Galf takes the hero's body: "the horror of the Ogre Battle" |
| 10 | score < 50, no `$7D`, `$F42C >= 50` | `SBCFF` | 150 | the hero declares the "Black Empire" |
| 11 | score < 50, no `$7D`, `$F42C < 50` | `SBD24` | 150 | Tristan's liberation army destroys the hero's empire a year later |

The all-items test is `05:B9CD` (items `$BC..$C7`, then `05:B9E0`: `$BA`, `$BB`, `$07`); the score route is `05:B947-B94F`:
`>= $7D` (125) high, `>= $32` (50) middle, else low. The ids and thresholds are immediates at `05:B90F-B9F2` (`$BA`, `$C8`,
`$07`, `$7D`, `$32`, `$67`, `$63`, `$7D`, `$32`, `$BC`). The class names of `$63`, `$67`, `$7D` are verified (rows of
`classes.tsv`); that they are Tristan, Rauny and the dark Lord is a guess from the dialogue.
Scenes by number: verified (code, the scripts in the listing). Reaching each number with a forced state (4.6): all 13
verified (game); the pages of number 6 seen in screenshots.

### 4.3 What an ending shows

- Title card `say 1`, then the pages of the script on the night-blue map backdrop, busts through the usual picture opcodes.
  `{VAR 00}` is the Lord's name. verified (game, number 6).
- After `scene_begin` (`05:C6DF`) the backdrop changes (sunset castle in the shots) and the closing lines ("And thus a new kingdom was
  born ...") are shown. `05:C75D` (called only from `05:C6F3`, inside the script opcode `scene_begin` at `05:C6DF`) reads the ending number `$1668` and
  returns a variant: 0 for n < 7, 1 for 7, 8, 12, 2 for 9, 10, 11. verified (game, all 13 numbers with `--call 05:C75D`, CTest
  `ending_slots`). `scene_begin` passes it to `05:C984`, which stores it in `$08` and at `05:C9FF` picks a 96-byte block of
  colours at `0A:FE8F + 96 * variant` (3 blocks, `ASL` x5 plus x6 of the variant) for the epilogue picture, so the variant
  is a palette choice. verified (code); that the three blocks are palettes is a guess from the size and the call that
  follows (`00:A0EC`).
- `credits` (`56`) calls `05:C832`: a test of `00:FFF0` (`$FE` would restart through `00:8000`; the ROM has `$FF`), then the credits
  scene: `05:AA7F` with A = `$17` (= `scene_music` 23 = upload 24, the ending song, `docs/AUDIO.md` 3a; the call is verified
  (game), that the song plays is a guess), LZ blocks `2F:8C74` (512 bytes, a palette) to `7F:0000`, `2F:8D84` (11648 bytes) to
  `7F:4000`, `2F:840E` (8192 bytes) to `7F:0000` then VRAM `$3000`, and the credits loop `05:C897..C91F` (lines end with `$F0`).
  The staff roll over the castle picture shows e.g. "OGRE BATTLE 'THE MARCH OF THE BLACK QUEEN'" and "CHARACTER AND TAROT CARD
  DESIGNED BY ACKY YOSHIDA". verified (game, screenshots). The credits text is not ASCII in the ROM: the LZ block `2F:8D84`
  (file `0x178D84`, 11648 bytes) holds 182 rows of 32 tile words, the picture of `7F:4000`. Each text line is two rows:
  the glyph tile (word `$20xx`) above and tile + `$10` below. Letters: tiles `$01..$0F` = B..P, `$20..$2A` = Q..Z then A
  (verified in the rolls "OGRE BATTLE", "ACKY YOSHIDA"); the apostrophe is `$203F` in the upper row only, the period
  `$203F` in the lower row only (guess from the rolls "S.TETSUKA"); a word `$00F0` in column 0 of an upper row
  ends a page. Background words are `$1400` (castle part) or 0. Rows that are not letter pairs (Japanese staff names, the
  Quest/Imagineer logo at rows 154+) are graphics; the block is loaded by the inline pointer at `05:C873`
  (file `0x2C873`), so a bigger block can move. verified (code, block dump).
- After the credits and a copyright screen ("(c)1994 QUEST AND IMAGINEER ...") the game shows a last screen ("Chaos Frame 55 pt.", "Conquest 1 days", the Tarot card) and waits forever; no pad button or click leaves it. verified (game). The whole run is reproducible from a cold boot with `tools/late_states.py` (name `FIRESEAL`, `docs/UI.md`). Scenes and credits run by a timer and take no input.

### 4.4 Data and what mods can change

| Data | Where | Exposed |
|---|---|---|
| ending scripts (13 used) and the table `special` (n -> script) | region B `07:B97C-BD43`, table `07:B950` | `data/base/events/events.txt` (`special n LABEL`); a mod may point any `special n` at any script (`tables` partial form) |
| ending text, blocks 149 and 150 | dialogue blocks 149 / 150 | `data/base/dialogue/149.tsv`, `150.tsv` (`[dialogue] block = 150`) |
| selector thresholds, ids, results (`05:B90D..B9F2`) | code immediates | `[endings]` mod section (OGRE-60): a native hook on `05:B932` walks the rule list `data/base/campaign/endings.tsv` (docs/MODDING.md "Ending rules"). The default list is the flattened form of 4.2 (13 rules, first match wins); with no `[endings]` the original code runs |
| credits text | LZ block `2F:8D84` (rows of tile words) | `data/base/campaign/credits.txt`, `[credits]` mod section (docs/MODDING.md "Credits"); applied to the image, no hook. The palette block `2F:8C74` and the picture block `2F:840E` are not exposed |

Example mod `examples/mods/ending-rules`: the top band needs score 200 (so the test state, 125, shows number 8 instead
of 6) and the credits lines "OGRE BATTLE REMIX" and "THE MOD CREW" (screenshots in the OGRE-60 report).

Example mod `examples/mods/ending-twist`: new title and closing line for block 150, and `special 8 SBC48` (the "hero is killed"
result shows the "hero leaves" scene). No export changed, so an unchanged install stays byte-identical.

### 4.5 Open

- The Japanese staff lines and the logo of the credits (tile graphics, not exported as text); how the game leaves the credits.
- Whether stage 24 (title "The Black God") is the normal last story stage: it is the stage whose clear starts the ending.

### 4.6 How it was checked

`ogre.state` (stage 0 map, army and items of the new game) with `--auto-dismiss` and `--hold16` (README) pokes:
`--hold16 0-6500:EFE=65535 --hold16 0-1800:15FC=24` forces the end of stage 24 (the `$15FC` hold stops before `05:B8D6`, so
the script runs with its own `$20/$21`); items are written into `$157E`, class ids into `$07BA` slots 90.., and `$157C`, `$0C1A`,
`$F42C`, `$F620` are held. `tests/run_ending_check.py` runs the 13 cases and compares the script `05:C132` runs
(`--trace-call`), three times: the original selector, the exported default rules as a mod (the native hook), and a mod
with the top band at score 250 (the first case, score 125, gives number 8 instead of 6); CTest registers it when `OGRE_TEST_INSTALL` and `OGRE_TEST_STATE` are set. `tests/run_ending_slots_check.py` (CTest `ending_slots`, OGRE-116) checks `$0EFE/$0EFF` / `05:9E27`, `05:C75D` and the cold-boot values of `$F620` and the stage-0 boss slot. Screenshots (scratch only): title
card and bust pages of number 6, the sunset epilogue, the credits, and the same pages with `ending-twist` (title "A Kingdom
at Peace", closing line "And so the kingdom was born, and the hero walked away.", number 8 showing the number-6 scene).

## 5. Open items

1. (done, section 3) The seven flags `$1741..$1747`: Chaos Gates found with item 7 (BRUNHILD).
2. (done, section 2.1) Scene number source ("SCENE n").
3. (done, section 4) Ending selector and the endings' scripts. Open: the credits text; of `$0EFE/$0EFF` only who sets bit 0 of `$095E/$095F` and which entity is 30 / 31 in other stages (section 4.1).
4. (done) The per-location label sprites: table `location_labels`. Open: the labels of frames 42-44 and 50-52, and a way to add glyphs.
5. The event opcodes 20/21/22/23 use the same `$1723 + stage` flags (see `docs/EVENTS.md`).

## 6. Checks made

- Screenshots (scratch only, not committed): `SCENE 1 Beginning` card, `The Castle of Warren` card after poking the flag, scroll with a moved location, scroll with a changed link.
- Mods: `[table] schema = locations`, `schema = stage_links` and `schema = location_labels` (`docs/MODDING.md`). An unchanged install keeps `data/base` byte-identical to what the installer wrote before (the tables only add TSV exports; the program image is built from the same ROM bytes).

## 7. Adding a stage (OGRE-68)

A mod can add up to six stages, ids 30..35, with the `[new_stage]` section (docs/MODDING.md "New stages", example
`examples/mods/new-stage`). Why this way and not by growing the tables: docs/DECISIONS.md D6. Grades as above.

### 7.1 Survey: where the stage number is used

Stages are numbered 0..29 in `$15FC`. Everything below is indexed by it.

| What | Where | Count / stride | Grade |
|---|---|---|---|---|
| Stage loader (sets up one stage) | `05:8000`, stage `$15FC`, X = 2 * stage | 12 tables, below | verified (game): `--trace-call 05:8000` at the stage start |
| `05:D173` word -> `$1655`: the day limit. `$1657` counts the days (`05:B318` increments it at the day change, `05:843C` starts it at 0); `05:A754`, `05:A7D9` use `$1655 - $1657` as the days left, `05:B331` compares them | bank 05 | one word per stage (3..7 in the base game) | verified (code); what the game does at the limit: guess |
| `05:D1AF` signed byte -> `$15FD` (0, -2, 2, 3, -3 in the base game): an offset for the clock byte `$1571`: `05:926C` adds it, `05:9295` subtracts it, `00:AFD5` adds it, each followed by a threshold test on the result | bank 05 | 1 byte per stage | verified (code); that it shifts the day and night is a guess |
| `05:D407` byte -> `$1631` (1..3): the number of measures of `05:96DE`: it stores the maximum of the first, of a second (`05:972B`, from the town counts) when `$1631` >= 2 and of a third (`05:9765`) when `$1631` >= 3 in `$1CC6` (a row index in the table at `05:990A`; `05:CC24` shows it plus 1) | bank 05 | 1 byte per stage | verified (code); the name of what it rates: guess |
| `05:D1CD` byte (non-zero: `05:8147` swaps the first two towns of the arrays `$1A95`, `$1B0D`, which the map scan fills with the two headquarters, so it chooses which of them is location 0) | bank 05 | 1 byte per stage | verified (code) |
| `05:D425` byte -> `$1632` (unit count compared at `05:81D8`); `05:D38F` word -> `$1600` | bank 05 | 1 or 2 bytes per stage | verified (code); meanings guess |
| `05:D3CB` word -> list of 10 x 2 words -> `$1CC7`, `$1CDB`; `05:D29F` -> 16 bytes -> `$1606`; `05:D2DB` and `05:D317` -> 8 bytes each -> `$1616`, `$161E`; `05:D263` and `05:D1EB` -> byte lists ended by `FE` -> `$1C4E` (count `$1604`), `$1C9D` (count `$1605`) | bank 05 | one word per stage | verified (code) |
| `05:D227` word -> the town list: 9-byte records (the `cities` table) ended by `FFFE`; fills `$1B85`, `$1BAD`, `$1BFD`, `$1BFE`, `$1C25`, `$1C26`, `$1C9E` | bank 05 | one word per stage | verified (game: stage 0..2 lists match `cities`) |
| `05:D353` word -> roster (`stage_units`: 10 records of 11 bytes, 12 for stage 24) -> `$15FE`, read as `$15FE + 11 * n` by `05:81E1` / `05:8241` | bank 05 | one word per stage | verified (game) |
| town state `7E:8600 + 40 * stage` copied to `$1C4D..` and `$1C76..` by `05:83A8` | WRAM, filled at new game | 40 bytes per stage | verified (code) |
| HDMA table choice `05:D443` (read at `00:B9DC`, `05:AA5C`) | bank 05 | 1 byte per stage | verified (code) |
| Map: `00:D2B7` record of 4 bytes (width, height, address of the block pointers) and `00:CFF9` graphics record index, read by `00:CF3A` / `00:D6A1` with A = stage | bank 00 | 4 and 1 bytes per stage | verified (game); GRAPHICS.md 3.9 |
| Names and titles `11:EB7A`, `11:E9DB` (sections 1 and 2); shops (5 bytes), encounters (3 x 3), music type (`stage_music_type`), dialogue block `117 + stage` (docs/TEXT.md), event tables `stage_start` / `town` (docs/EVENTS.md) | banks 05, 07, 11 | 30 entries each | verified (code) |
| Clear flags `$1723 + stage` | WRAM `$1723..$1740` | 30 bytes, directly followed by the seven conditional flags `$1741..$1747`, then `$1748` (used by `05:96AE`): the array cannot grow | verified (code) |
| Unlock state `7F:7000 + stage` (0 hidden, 1 selectable, 2 cleared) | `04:B5AA` loop `CPX #$1D` (stages 0..28), `04:B620` loop X = 28..0 | 29 bytes | verified (game) |
| World-map objects 3..33: positions `04:83BE`, labels (frames 11..41) | `04:838F` (3..33), `04:B50D` selection (3..32), `04:B55A` scroll (3..32): object 33 is the SAVE plaque, object 32 is stage 29's location | 31 objects | verified (game) |
| Save data | per slot 2734 bytes (`7E` unit arrays etc.); the clear flags and event flags are bit-packed: event flags (`7E:8D08 + n`, n up to at least 0x21F) end at slot + `0xA5C`, `$1723 + n` (30 flags) and `$1741..` follow at slot + `0xA5D`; checksum at slot + `0xAA9` | 3 slots x `0xAAE` | verified (game: pokes change those bits) |
| Stage numbers named in code | 0 (`00:AD4D` first-stage tutorial, `02:80DE`), 6 (`05:96AC`, `05:A9D5`), 17 (`05:9AB0`), 24 (`05:81F5`, `05:9AB7`, `05:A524`: two-part last story stage), 29 (`04:AB8C`, `05:B50F`, `05:A524`, ending 12), `>= 32` (`05:BFE4`: the ending scenes use `$20` / `$21`) | | verified (code) |

Consequences: no table is indexed by a stage count that can be raised, and the flag array is full. A real stage number 30 would need a
hook at each of the loader's 12 reads, the map and graphics records, the title card, 12 flag sites and the save packing.

**Seven stages (OGRE-86, OGRE-109, OGRE-110, OGRE-124, OGRE-127, OGRE-128).** The overlay is per stage: `g_stageext[0]` is id 30, `g_stageext[1]` id 31 and `g_stageext[2]` id 32 and `g_stageext[3]` id 33 and `g_stageext[4]` id 34 and `g_stageext[5]` id 35 and `g_stageext[6]` id 36, each with its own shadow rows,
windows, flags and unlock rule. `[new_stage]` takes `id = 30` (default), `31`, `32`, `33`, `34`, `35` or `36`; ids are used in order (31 needs 30, and so on), a duplicate id,
an id above 36 or a bad `base` is an error naming the file and line. The base stages may be the same. What differs per stage:

| | id 30 | id 31 | id 32 | id 33 | id 34 | id 35 | id 36 |
|---|---|---|---|---|---|---|---|
| place on the world map | object 32 (the hidden location of stage 29), rows 30 of `locations` / `location_labels` | object 34 (`place34`): `x`, `y` and `label` are required in the stage file; the label list is served at `01:6000` | object 35 (`place34`), same rules, label at `01:6080` | object 36 (`place34`), same rules, label at `01:6100` |  object 37 (`place34`), same rules, label at `01:6180` | object 38 (`place34`), same rules, label at `01:6200` | object 39 (`place34`), same rules, label at `01:6280` |
| label frame | 40 | `$80` (`PLACE_FRAME`), A starts stage 31 (the hook of `stageov.c` at `04:AC14` handles it before `place34`'s) | `$81`, A starts stage 32 | `$82`, A starts stage 33 | `$83`, A starts stage 34 | `$84`, A starts stage 35 | `$85`, A starts stage 36 |
| `$15FC` for the cursor routine `04:ABAC` | 29 | 31 (object 34 = stage 31 + 3) | 32 (object 35) | 33 (object 36) | 34 (object 37) | 35 (object 38) | 36 (object 39) |
| clear flag of the stage | `7E:8F20` | `7E:8F24` (event flag `0x21C`) | `7E:8F26` (event flag `0x21E`) | `7E:8F25` (event flag `0x21D`) | `7E:8F22` (event flag `0x21A`) | `7E:8F21` (event flag `0x219`) | `7E:8F27` (event flag `0x21F`) |
| marker state | `7F:701D` | `7F:701F` (written by the original marker loop for 30; for 31 by `place34` from the same byte) | `7F:7020` (by `place34`) | `7F:7021` (by `place34`) | `7F:7022` (by `place34`) | `7F:7023` (by `place34`) | `7F:7024` (by `place34`) |
| played stage number (index + 1) in `7E:8F1F` while played | 1 | 2 | 3 | 4 | 5 | 6 | 7 |

The played stage number, the saved base flag (see below), the opening mark and the cursor hint are shared: only one new stage is played at a time (the
cursor hint is a C variable holding the index + 1 of the stage the cursor goes to). The played stage is the byte `7E:8F1F` (0 = none, else index + 1; OGRE-128; from OGRE-124 to OGRE-127 it was a 3 bit number in bit 0 of `8F1F`, `8F27`, `8F23`, because the game saved only bit 0 of a flag byte). The opening mark (the opening script ran in this visit) is bit 1 of `7E:8F23`. Windows (`6000..7FFF`) are served from the active stage's data.
**Flag bytes (OGRE-109, OGRE-110).** Each stage keeps one saved byte, its clear flag: `7E:8F20` (30), `8F24` (31), `8F26` (32), `8F25` (33), `8F22` (34, OGRE-124), `8F21` (35, OGRE-127). They are bytes of the event flags `0x217..0x21F`, which the game does not use (its scripts use 0..0x216) and which the game saves with the other event flags; the next byte, `7E:8F28`, starts the palette mirror, which the test checks is unchanged. Evidence that the bytes are free and saved: the Data Save packs the event flags bit by bit from `7E:8D08` (flag `0x218` is bit 0 of slot + `0xA5B`, flag `0x21D` bit 5; the packed flags end at slot + `0xA5C`, so the byte for `0x220..0x227`, which overlay the palette mirror, is saved too but cannot be used), and the in-game test `new_stages` reads bit 5 of `0xA5B` in a Data Save after stage 33 was cleared, and the same stage cleared after Continue. The marker states of the places are not saved: `hk_states` recomputes them from the clear flag and the unlock rule at each map build, so they live in the state array `7F:7000 + stage` (stages 31..33), which freed `8F25` and `8F27` (OGRE-110).  **The Data Save keeps bit 0 of each flag byte** (found with OGRE-110: stage 33 failed the save test). The game saves after the stage clear and before the world map takes the stage out (the Data Save screen comes first), so the save holds the active flag and the stage's clear flag in `$1723 + base`. The active value used to be index + 1, so for stages 31 and 33 (2 and 4, bit 0 clear) Continue lost the active flag and the clear. The active flag is now always 1 and the index sits in two more saved bytes (`8F27`, `8F23`; the cursor hint that used `8F23` is a C variable now). Test: `new_stages` clears stage 33, Data Save, Continue: `8F25` = 1, marker 2, `$1724` = 0. All bytes `8F1F..8F27` are used now, nine saved bits: the played stage number (3) and six clear flags (6).
**The sixth flag (OGRE-127).** The ninth byte came from the base stage's saved flag, formerly `8F21`. While a new stage is played its own clear flag is in `$1723 + base` and its own flag byte (`8F20`, `8F24`, ...) is idle (stale: written back when the map opens, read by nothing in between: `place_state` runs at the map build, after that), so `start_stage` puts the base stage's flag into that byte and `hk_scroll` takes it back and writes the stage's flag there again. The save needs no extra bit: a Data Save during play keeps both. Evidence: the places that read the clear flag bytes (`stageov.c` `place_state`, `hk_scroll`, `start_stage`, the unit test and in-game test) and the Data Save packing above (A5B holds `0x218..0x21F`, A5A bit 7 `0x217`); `8F28..` is the palette mirror, `$1741..$1748` are the game's own flags, so no other free saved byte exists. A seventh stage would need the three played bits packed differently or another home while the game runs (the save no longer limits it, see Flag homes). A save made before OGRE-127 with `8F21` set while no new stage is played (the old saved base flag was left behind) would show stage 35 cleared once a mod defines it.
**The seventh flag (OGRE-128).** Since OGRE-129 the nine bytes are not saved in the slot, so a byte may hold more than one bit. The played number is now a whole byte, `8F1F` (0 none, else index + 1, 1..7); that frees `8F27` (its second bit) and bit 0 of `8F23` (its third bit; bit 1 of `8F23` is still the opening mark). Id 36 keeps its clear flag in `8F27` (event flag `0x21F`) and goes through the same swap as the others (`start_stage`, `hk_scroll`), written to the sidecar entry `new_stage.36.cleared` on a save and read back on a load. A first try with a byte of `7F` (`7F:7040`) failed in game: the stage clear was lost when the world map opened, so that range is not free. A slot made before the sidecar has the old 3 bit number in bit 0 of `8F1F`, `8F27`, `8F23`: `hk_load_end` rebuilds the number from them and zeroes `8F27`, so stage 36 does not start as cleared. There is no slot bit for stage 36, so a save made before the sidecar cannot carry it. A further stage would need another world-map object, label frame and window (`place34`) and a flag home.
**Flag homes (OGRE-129).** The nine bytes above are the homes of the state while the game runs; they are no longer saved into the slot. The game's save routine packs them into the slot (`00:8146` saves slot A, copying the WRAM ranges listed at `00:82C0` to the slot in SRAM; `00:8202` loads it), so the engine takes them out for the length of that copy: hook `00:8146` writes the played number (`new_stage.played`, 0 = none, else index + 1) and the clear flags (`new_stage.30.cleared` .. `new_stage.36.cleared`) of slot A to the sidecar entries of `user/ogre.srm.mods` (`src/res/modsave.c`, format in docs/MODDING.md "Limits") and zeroes the nine bytes, hook `00:81D2` (end of the copy, before the game's checksum) puts them back. On a load the hooks `00:8202` (remember the slot) and `00:827A` (end of the load) set the bytes from the slot's entries; a slot with no entries keeps what the load gave, which is how a save made before the sidecar (flags packed in the slot: flag `n` is bit `7 - (n & 7)` of the byte at `hdr + 0xA17 + (n >> 3)` in `ogre.srm` (the packer `00:819D` rotates each flag in from the right, so the first of eight ends in bit 7; the earlier "flag `0x218` is bit 0 of slot + `0xA5B`" counted from the wrong end and one byte short), where `hdr` = 2, `0xAAC`, `0x1556` is the slot's header word `0x0AA7`; the checksum word at `hdr + 0xAA7` is the sum of the bytes `hdr + 2 ..`, checked by `00:827D`) loads with the same progress, and is moved into the sidecar by its next save. So the slot's flag bits `0x217..0x21F` are the original's zeros again, the checksum stays valid, and the number of stages is no longer limited by saved bits. Test: `new_stages` (Data Save: no flag bit in the slot, the entries in the sidecar; Continue with the sidecar, with a hand-made old-style slot, and with neither), unit `modsave`.
Test: in game `new_stages` (`tests/run_new_stages_check.py`: seven stages unlock, are selected, load and are cleared; stages 33..36 survive Data Save and Continue), unit `stageext` (ids, duplicates, gap, id 37 rejected, label).

### 7.2 What a new stage is

A new stage (id 30..35) is a **copy of a base stage** (`base`, 0..29): while it is played `$15FC` is the base stage, so the stage loader,
the towns, music, scripts, rules and the clear test all read the base stage's tables. A mod replaces:

| Part | How | Grade |
|---|---|---|
| name (stage card after the first visit), title (the first visit: "SCENE n" and the title) | shadow of the base row of `11:EB7A` / `11:E9DB`, text window `11:7C00` | verified (game): the card shows "SCENE 2 Ripples" |
| map | shadow of the base row of `00:D2B7` (width, height, block pointer address `00:6000`), block pointers and the LZ blocks in the windows (banks 00, 05..0A at `6000`); tile numbers use the base stage's graphics record and terrain (so the base must have the tile set the map needs) | verified (game): the pond cells are in the map copy `7F:8000` |
| roster | shadow of the base row of `05:D353` -> window `05:6000`, 10 records of 11 bytes | verified (game): the unit creation routine reads `Y = 6000`, unit slot 100 has the mod's class |
| place and plaque on the world map | rows 30 of `locations` and `location_labels` (object 32), written by the mod loader | verified (game) |
| unlock rule | native: the marker is selectable when every stage of `unlock_after` has its flag `$1723 + s` set; hidden before | verified (game) |
| dialogue (OGRE-71) | the base stage's dialogue block (117 + base) with the mod's lines, compressed into a window (over 8449 bytes unpacked, up to 32764: stored uncompressed in the added area of the image and served by the hook on `05:9E85`, OGRE-88; the shadowed pointer then holds that image address); shadow of the block pointer `00:FEB3 + 3 * base` (lo, hi, bank). The block cache `$1666` is emptied when the stage starts and when the world map opens | verified (game): the buffer `7E:D028` holds the mod's lines |
| scripts (OGRE-71) | assembled by the mod loader into bank 07 at `6000`; shadows of `07:8782` (the boss meeting), `07:87BE` (after the battle) and the lists `07:84AE`, `07:87FA` (one entry per town, the base stage's script where the mod gives none, a script that only ends beyond it) | verified (game): `--trace-call 05:C132` shows X = 6001 .. |
| opening (OGRE-71) | native: once per visit, when the screen is on, the top of the stage's main loop (`00:AC21`) runs the `opening` script like a boss meeting runs its script | verified (game) |
| music (OGRE-71) | shadow of the music type `05:D443 + base` (type 6) and of row 25 of `scene_music` (`05:AB26 + 50`: upload, head) | verified (game): `--trace-call 0C:8062` shows the upload |
| towns (OGRE-71) | shadow of the town list pointer `05:D227 + 2 * base` -> records in `05:6000..`, names as a word in bank 09 (`09:6000..`) that points at the string; the stage loader's arrays hold 20 records | verified (game): `$1603`, `$1B85`, `$1BAD` hold the mod's records |
| shops (OGRE-71) | shadow of the rows of the shop table `07:CACA` (5 item ids per shop number 0..29) that the mod replaces; a town's `shop` column is the row | verified (unit test: shadow rows); the shop screen was not opened in a run |
| encounters (OGRE-89) | shadow of the 9 bytes of the base stage's row of `encounters` at `05:E69F + 9 * base` (3 records of terrain, level, class; the stage loader reads the row pointer `05:D38F` into `$1600`, `05:91E8` picks a record and creates the unit through `05:916D`). Without the key the base stage's row is read | verified (game): `05:916D` gets the mod's classes on the new stage and the base stage's own afterwards; unit test: parsing, errors and the shadow row |
| unit count (OGRE-91) | shadow of the byte `05:D425 + base`: the stage loader `05:8000` copies it to `$1632`; `05:81CF` returns "no unit" (X = FFFF) for a record index at or past it, otherwise takes the roster record `$15FE + 11 * n`. Without the key the base stage's count is read | verified (game): `$1632` is the mod's count on the new stage and the base stage's afterwards |
| unit slots (OGRE-91) | shadow of the pointer `05:D3CB + 2 * base` -> list of 10 x (word, word) in the window of bank 05 (after the roster); the loader copies the first words to `$1CC7 + 2 * i` and the second to `$1CDB + 2 * i`; `00:BF00` and `00:C271` pick slot `5 * f + k` (`$1CC5` offset) and `00:BC0E` / `00:BC22` store the words as the position `$1905` / `$192D` of the unit. Without the key the base list is read | verified (game): `$1CC7`, `$1CDB` hold the mod's list on the new stage and the base stage's afterwards |
| stage rules (OGRE-92) | shadows of `05:D173 + 2 * base` (day limit), `05:D1AF + base` (clock offset), `05:D407 + base` (rating terms) and `05:D1CD + base` (headquarters swap), one each when the stage file has the key; the loader copies them to `$1655`, `$15FD`, `$1631`, and `05:8147` swaps the towns | verified (unit test: shadows); in game: the `new_stage` test reads `$1655`, `$15FD`, `$1631` and the order of `$1A95` on stage 30 and on the base stage afterwards |
| state of the towns | native: `05:83A8` loads and `05:83EF` saves the 40 + 20 bytes of `7E:8600 + 40 * stage` / `7E:8AB0 + 20 * stage`; while the stage is active the first starts from the state of a new game and the second does nothing, so the base stage's own state is never touched | verified (code) |
| world-map cursor | native: `04:ABAC` puts the cursor on the location of stage `$15FC`; after the new stage `$15FC` is 29 for that routine (object 32, the new stage's own location) and the base stage again at its RTS `04:ABEE` | verified (game): label frame 40 after the clear |

| tile set and terrain (OGRE-90) | `tiles_from`: shadow of the byte `00:CFF9 + base` (the graphics record index), answered with the byte of `00:CFF9 + tiles_from` read from the image (`stageext_redirect`). `00:CF3A` reads that one byte once and uses the same 32-byte record `00:D017 + 32 * rec` for both the Mode 7 characters (VRAM) and the terrain table `7F:C000`; the Mode 7 palette (`00:B0A1`, 4 global sets) is not read per stage, and the battle tile sets are picked by `$7E:F925`, not by this byte | verified (game): the terrain table `7F:C000` of a new stage with `tiles_from = 5` equals that of a new stage whose base is 5 (stage 1 has record 1, stage 5 record 2) and the base stage keeps its own |

Not replaceable (the base stage's are used): rules. Towns: a map with more towns than the base stage needs town tiles of its own
(GRAPHICS.md, values 22..25); the records follow the order of the locations the map scan finds (OGRE-71 gives up to 20 records, the
size of the stage loader's arrays, and a clear error beyond that).

### 7.3 Native parts (`src/core/stageov.c`)

| Block | Does |
|---|---|
| `04:AC14` (A = label frame of the location under the cursor) | frame 40 (object 32, "stage 29"): start the new stage: save the base stage's clear flag in the new stage's own clear flag byte (idle while it is played, OGRE-127), put the new stage's own flag in `$1723 + base`, set `7E:8F1F` = 1, `$15FC` = base, go on at `04:AC1A` |
| `04:B5AA` (the world map opens) | when `7E:8F1F` is set: new stage's flag = `$1723 + base`, give the base stage its own flag back, clear `7E:8F1F` |
| `04:B620` (marker loop `LDX #$1C`) | set `7F:701D` (0, 1 or 2) and start the original loop at X = 29, so object 32 gets the markers of the other stages |
| `04:ABAC` / `04:ABEE` (the world map places the cursor / that routine's RTS) | after the new stage: `$15FC` = 29 inside the routine, so the cursor goes to object 32 (OGRE-71) |
| `00:AC21` (top of the stage's main loop) | once per visit, with the screen on, run the stage file's `opening` script (OGRE-71) |
| `05:83A8` / `05:83EF` (load / save the state of the towns) | while the stage is active: load the state of a new game, save nothing (OGRE-71) |

The event flags of the first stage are `0x217` (active), `0x218` (new stage cleared), `0x219` (saved base flag), `0x21A` (the opening ran in this visit)
and `0x21B` (the stage index, bit 1; OGRE-110, before: the cursor goes to the new stage), bytes `7E:8F1F..8F23`; the game does not use them (its scripts use 0..0x216) and saves them with
the other event flags (checked: the Data Save has bit 0 of slot + `0xA5B` and `0xC0` at slot + `0xA5D` after the new stage, and Continue gives
the cleared stage).

The opening script runs in bank 05 (PB and DB 5) through three pseudo return addresses at `05:7FF0..7FF4`, which no code reaches
(the unmapped part of the bank), with the registers kept on the game's stack: a save state taken in the middle of it loads and finishes
the script. The chain is the one of a boss meeting (`05:B881`): `05:B9FE`, the script through `05:C132` (X = its address in bank 07), `05:BE93`.
An earlier attempt to run it at the scene song call `05:AA52` showed a black screen (the call comes while the stage is still loading), so it waits
for INIDISP bit 7 to clear.

A save in the middle of the stage
(the game only saves after a stage, on the world map; a save state works anywhere) keeps the swap: loading it plays on and the clear
restores both flags.

### 7.4 Evidence

`tests/run_new_stage_check.py` (CTest `new_stage`, needs an install): cold boot, the example mod, no save state. Stage 0 not cleared:
`7F:701D` = 0; cleared (`$1723` poked at frame 7250): 1 and the plaque "THE POND" under the cursor (label frame 40); started: `$15FC` = 1,
`$15FE` = `6000`, slot 100 has class 24, the pond is in the map copy, the card shows "SCENE 2 Ripples"; cleared (the boss slots `$0EFE/$0EFF`
held at `$FF`): `05:A4D5` runs, then `7F:701D` = 2, `$1724` = 0 again, `7E:8F20` = 1; Data Save then Continue: the same; a save state during the
stage, loaded in a new run: the same clear. The per-frame state hashes of a recompiled build and `--interp` are identical (10,500 frames in the test: start of
the stage, the opening, a town visit; 21,000 frames checked by hand: start, clear, Data Save, world map). Without mods the hash is unchanged (no hook is registered, no page is touched).

OGRE-71 adds to the same test: the opening script (`--trace-call 05:C132` shows X = 6001, `05:BF93` the lines 100, 101, 102 and the
buffer `7E:D028` holds the mod's block), the song (`--trace-call 0C:8062`: upload 9 against 8 in the base stage), the town records
(`$1603` = 5, `$1BAD` = 9100, the name pointers in the window), a town visit (A pressed on the Lord at the headquarters: X = 600B), the world-map cursor
after the clear (label frame 40), the base stage played normally with the mod installed (its own scripts, records, song, dialogue) and a boss
meeting (`ogre.state`, a test mod with `base = 0`, the overlay switched on by a poke of `7E:8F1F`: X = 6001 and the mod's lines).
Not run in game: a unit entering a town with the mod's own shop (the shop screen needs a unit on a town of the player; the rows are checked by the
unit test `test_stageext`) and a map with more than the base stage's towns.
