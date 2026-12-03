# Graphics data: inventory and formats

Research notes for a graphics mod pipeline (export to PNG at install, import PNG, recompress, place).
Tool: `tools/gfxdump.py` (stdlib only; needs the user's own ROM, nothing here is distributed).
Offsets are ROM file offsets (headerless LoROM: `file = (bank & 0x7F) * 0x8000 + (addr - 0x8000)`).
Bank numbers below are the ones the game itself uses in `$49` (for example `2E:B328`, no `$80` mirror).

Status words: **verified** = traced in code or seen in the emulator (DMA trace / screenshot of decoded data);
**visual** = decoded image looks right but no loader traced; **guess** = inferred only.

## 1. Compressed block format and where the blocks are

Block (decoder `00:9893`, see `docs/TEXT.md`): `u16 size`, `u16 csize`, LZ data. `csize` counts the bytes after the
4-byte header; `csize == 0` means stored (raw `size` bytes follow). `tools/gfxdump.py` `lz_block()` implements it.

An exact-fit scan (decode at every offset; accept when the decoded length equals `size` and the stream ends exactly at
`offset + 4 + csize`) finds **431 compressed blocks plus 4 stored blocks = 435 blocks** (verified: the scan is
`gfxdump.py --list`). They sit in contiguous runs:

| File range | Blocks | Contents |
|---|---|---|
| `0x0EDD9` | 1 | small sprites |
| `0x2105E .. 0x22ABD` | 20 | u16 tilemaps, 694-758 bytes each |
| `0x5A220`, `0x5A67B` | 2 | tarot frame tiles and tilemap |
| `0x70000 .. 0x7C88F` | 21 | audio data (music sequences, guess) |
| `0x90000 .. 0xE2E95` | 102 | battle sprites, system font, UI sheets, terrain/common tiles |
| `0xE3599 .. 0xE53B5` | 20 | tilemaps |
| `0xE54FD .. 0x17CED8` | 265 | everything else (terrain tilesets, stage maps, busts, text, title, Mode 7, ...) |

`0x17CED8` is the end of the compressed area (the next bytes are not a valid block). Other bytes in the gaps are
uncompressed data (section 5).

### Pointer tables

Verified by decoding every pointer and matching against the scan.

* **Master table `00:FB50`** (file `0x7B50`): **325 entries**, 3-byte LoROM long pointers (`lo hi bank`, bank without
  `$80`), ends at file `0x7F1E`. The `00:FD54` table of `docs/TEXT.md` is just the tail of it: master entry
  `172 + n` = table index `n` (n = 0..152).
* 4 master entries point at stored blocks (82, 88, 95, 105); the other 321 are LZ blocks.
* Blocks not in the master table (110) are referenced by immediates in code (`LDX #addr`, `LDA #bank`, `STA $49`),
  for example the title/intro blocks `2F:BD10`, `2F:CBDB`, `2F:CD62` (see 3.8) or the terrain common block `1A:BC92`.
  Some tables exist next to them (e.g. `0C:81A3` for audio), not fully mapped.

### Master table layout

| Master idx | Table idx | Count | Size each | Kind | Status |
|---|---|---|---|---|---|
| 0-49 | | 50 | 4096-11008 | battle sprite sheets, 4bpp | verified |
| 50-71 | | 22 | 2688 | tarot cards: 84 tiles 4bpp (layout via tilemap, unresolved, 3.3) | partly |
| 72-126 | | 55 | 128-12288 | tilemap / layout data (u8 or u16 entries), 4 stored | visual |
| 127-154 | | 28 | 1024-8192 | battle effect graphics, 4bpp | visual |
| 155-171 | | 17 | 4096 | terrain tilesets (128 tiles 4bpp) | verified |
| 172-174 | 0-2 | 3 | 4096 | terrain tilesets | verified |
| 175-270 | 3-98 | 96 | 4096 | 64x64 u8 terrain maps (per stage, several per stage) | visual |
| 271-273 | 99-101 | 3 | 8192 | scene backdrops (4bpp) | verified |
| 274-288 | 102-116 | 15 | 8192 | bust portrait sheets, 4 busts each (4bpp) | verified |
| 289-324 | 117-152 | 36 | 78-8449 | stage dialogue text | verified (TEXT.md) |

Blocks outside the master table that were identified (all visual unless noted; full list: `gfxdump.py --list`,
kind column):

| File offset | Size | Kind | Fmt |
|---|---|---|---|
| `0x90000` (`12:8000`) | 4096 | system font: ASCII, kana, labels (loaded to `7F:0000` by many screens) | **2bpp**, 256 tiles, 16 per row |
| `0xBDF18` | 2048 | digits, HUD | 4bpp |
| `0xBE1DA` | 21632 | battle UI / effects | 4bpp |
| `0xC0BFF` | 15360 | menu book / panel | 4bpp |
| `0xC3C54` | 32768 | overview map / title art | 4bpp |
| `0xCA5C4` | 16384 | alphabet and misc tiles | 4bpp |
| `0xCBD35` | 17936 | characters, monsters | 4bpp |
| `0xCE3F4` | 8192 | command icons | 4bpp |
| `0xCFF3B` | 18432 | stained glass, gradients | 4bpp |
| `0xD3C92` (`1A:BC92`) | 19968 | common isometric terrain tiles (stage loader, 3.5) | 4bpp, verified |
| `0xD6EF7` | 7680 | foliage / misc | 4bpp |
| `0x1022D5` | 49152 | Mode 7 overworld tiles, 768 tiles | **8bpp linear (Mode 7)** |
| `0x10846B`, `0x109045`, `0x10A72C`, `0x1096BB` | 8192/2048/8192/8192 | speech bursts, name frame, digits/icons, "You completed this map" | 4bpp |
| `0x14C227`, `0x14D4DF`, `0x14E66A` | 8192 | item/command icons, sparkles, alphabet and stat labels | 4bpp |
| `0x14EEE7`, `0x1538AA` | 8192/16384 | font-like sheets (contain 2bpp font data) | 2bpp/4bpp mixed |
| `0x14FD42` | 16384 | cloud backdrop | 4bpp |
| `0x170B33`, `0x172093`, `0x1726C0` | | fireworks, game over text, ornate letters | 4bpp |
| `0x173745` | 24576 | title screen tiles and logo | 4bpp |
| `0x175FC4`, `0x176FC5` | | light rays, lightning/trees | 4bpp |
| `0x17840E` | 8192 | Quest / Enix logo, alphabet | 4bpp |
| `0x1797EA`, `0x17A2A6` | 4096 | castle, town backdrops | 4bpp |
| `0x17BD10` (`2F:BD10`) | 8192 | intro art | **Mode 7 8bpp**, verified (3.8) |
| unclassified (37 blocks) | | probably tilemaps/data, listed `unclassified` by `--list` | |

## 2. Pixel formats (verified by decoding and looking at the PNGs)

* **4bpp SNES planar**, 32 bytes per 8x8 tile: bytes 0-15 hold bit planes 0 and 1 interleaved per row, bytes 16-31
  planes 2 and 3. Used by sprites, terrain, busts, tarot, effects, UI. A 4096-byte block is 128 tiles, 8192 is 256.
  Sheet layout in the PNG: 16 tiles per row (the SNES OBJ / VRAM order); for sprites and busts this order matters.
* **2bpp planar**, 16 bytes per tile: the system font at `0x90000`. Decoding it as 4bpp shows pairs of glyphs merged,
  which is how this was told apart.
* **Mode 7 8bpp linear**, 64 bytes per tile, one byte per pixel, row-major: `0x1022D5` (49152 = 3 x 16384) and
  `0x17BD10`. In the VRAM trace these are written with `$2119` only (`VMAIN = $A0`, high bytes), the Mode 7 character
  layout.
* **u8 maps**: 4096 bytes = 64x64, one byte per cell (rows of 64): master 175-270. Renders as coherent islands.
* **u16 tilemaps**: SNES BG entry `vhopppcc cccccccc` stored little endian: `0x5A67B`, `0x2105E` family.
* No palette is stored with a block. Colour 0 of every sprite/BG palette is transparent.

## 3. Loaders, VRAM destinations, palettes

### 3.1 DMA queue and helpers (bank 00)

* `00:9893` LZ decoder. `$48` dest bank, `$49` source bank, X source address, Y dest address. Always decodes into
  WRAM (`7F:xxxx` for graphics).
* `00:A0EC` queues a DMA and spins until it is accepted (wrapper over `00:A024`, which keeps a queue of 8-byte entries
  at `$0F99 + 8n`, budgeted per frame by `$57`). Calling convention seen at every call site:
  `A` = type (`$00` VRAM, `$20` CGRAM, inferred), `X` = source address, `$49` = source bank, `Y` = destination (VRAM
  word address, or CGRAM colour index), `$00` = byte count. `00:A0E3` waits for the queue to drain.
  Source can be ROM, so uncompressed ROM graphics are queued the same way.
* `00:A18C` copies a rectangle of tilemap entries into a BG map (`X` = source, `$00/$02` = position/size). Used for the
  tarot frame (16x8, from `7F:2000`).
* The code calls these through the long-call trampoline `JSR $1199` + 3-byte target (WRAM stub); all 54 call sites of
  `00:9893` are `JSR $9893` x 7 and trampoline x 47.

### 3.2 Battle sprite sheets (master 0-49) - verified in code, VRAM address verified

`01:F2FA` multiplies a sprite index by 3 and reads `00:FB50 + 3 * idx` (`03:8974`, `03:DFFE` and `01:F5D1` use the same base for other sprite loads, not traced). Routine `01:F2D5`: LZ block
to `7F:0000`, then `00:A0EC` queues 4096 bytes to **VRAM word `$4000`** (OBJ characters), then a second 1024-byte piece
(pointer table `01:F49D`) to VRAM `$4800`. The sheet is therefore the OBJ tile image in 16-tile rows; sprite
sizes/arrangement are in OAM setup code (not decoded). Blocks bigger than 4096 (up to 11008) contain further
frames (additional uploads use the same table, not traced).

### 3.3 Tarot cards (master 50-71) - tile format verified, arrangement not

Routine `04:F8D8..F9CC`. Card `i` (0..21): palette 30 bytes at `0B:AA63 + 30*i` (file `0x5AA63`; 15 colours,
colour 0 implied) queued to CGRAM index `$51` (BG palette 5, colours 1-15); the 160-byte frame tile block `0B:A220`
to `7F:0000`; the card block (master `50 + i`) to `7F:0200`; then `0xD80` bytes from `7F:0000` to **VRAM word `$2000`**
(108 tiles, so card tile `k` has BG character number `0x10 + k`); the frame tilemap (`0B:A67B` -> `7F:2000`, 16x8
u16, attributes `$34`/`$74`/`$B4`/`$F4` = palette 5) is copied to the BG map with `00:A18C`. The 84 card tiles show a
recognisable face and name text when decoded as 4bpp, but directly applying the tilemap (id - 0x10) does not give a
coherent picture. The tilemap ids walk a 16-wide grid in two interleaved 6-tile strips, so the art tile order is not
a plain 12x6 raster. Not resolved; importing tarot art needs this decoded first.

### 3.4 Bust portraits and backdrops (master 271-288) - verified

`05:BC3C`: `A` = bust id; block = master `271 + (id >> 2)` (= `00:FE7D + 3*(id>>2)`), LZ to `7F:0000`; bust `id & 3`
selects a quadrant via offsets `{0x0000, 0x0100, 0x1000, 0x1100}` at `05:BCB9` (8 tiles wide, 8 rows tall in the 16-wide
sheet), uploaded row by row (256 bytes each) to VRAM near `$5000`. Each bust is 8x8 tiles = 64x64 px, 2048 bytes.
Backdrops (271-273) are 128x64 px (2 per block).

### 3.5 Terrain tilesets and stage loader (master 155-174) - verified

`04:86B0..`: reads stage number `$7E:F925` (< 0x14 = 20 stages), common block `1A:BC92`
(file `0xD3C92`, 19968 bytes) to `7F:0000`, then the stage tileset = master `155 + stage` (`00:FD21 + 3*stage`) to
`7F:3C00` (overwrites part of the common data), then `0x6000` bytes from `7F:0000` to **VRAM `$0000`** (768 tiles).
Further stage-dependent blocks come from `1A:E742` / `18:AEF9` (0xD6742 and 0xC2EF9, tilemaps) and palette pieces from
bank 04 (`04:8B16` 32 bytes). The 96 u8 maps (175-270) are not loaded here; their loader is not found.

### 3.6 Palettes

How these were found: `ogre --headless N --dump-ppu F:file` writes VRAM, CGRAM, OAM and the PPU registers;
`tools/palmap.py ROM dumps...` matches VRAM tiles against every sheet in `src/res/gfx.c`, reads which palette the BG
tilemaps and OAM draw them with, and searches the ROM for that CGRAM row. Dumps used: overworld map with bust
portraits, and the first battle (stage `$F925` = 19).

Per sheet (the exported PNG uses the palette marked "export"):

| Sheets | Palette | Status |
|---|---|---|
| Tarot cards (master 50-71) | `0B:AA63 + 30*card`, colours 1-15, to CGRAM `$51`. 22 palettes. Export. | verified |
| Terrain tilesets (master 155-174) | `01:E659 + 0x60*stage + 0x20*variant`, 16 colours each (colour 0 = `0x3800`), 60 palettes. `04:8655` computes it from `$7E:F925` (stage, the same variable that picks the tileset) and `$7E:F927` (variant 0-2) and copies 32 bytes to CGRAM palette 4. Export: variant 0. | verified (code, battle dump) |
| Battle screen BG | `04:8C56`, 256 bytes = 8 palettes of 16, copied to CGRAM 0 by `04:85B7`. `menu_panel_tiles` is drawn with palette 1 (export) and 2; `font_2bpp` with 2bpp palettes 0 (export), 1 and 3; `cloud_backdrop`, `terrain_common_tiles`, `character_sprites` with several. | verified (code, battle dump) |
| Battle unit sprites (master 0-49) | Per class, built by `01:F680` (the battle runs the same code at `03:85A7`, slots in 3.13): descriptor = `01:E523 + 2*(class-1)` (u16): bits 10-14 = ramp for colours 2-6, bits 5-9 = ramp for colours 7-11 (ramps: `04:DDAD + 10*n`, 32 ramps), bits 0-4 = 3-colour set for colours 12-14 (`04:DEED + 6*n`, 32 sets); colour 1 = `0x0842`, colour 15 = `0x7FFF`; staged at `7F:769C`. `$CC` = class id. Reproduces all six OBJ palettes of the first battle exactly (Lord 78, Fighter 1 x3, Ice Giant/Cleric, Wizard 108). Sheet per class: `01:E357[class]` = master index (`$25` = Lord: 37 or 38 by `$7E:F620`, `03:8957`). Export: palette of the lowest class using the sheet. | verified (code, battle dump) |
| Bust portraits (master 274-288) | LZ block at file `0x131ED7` (bank `$26`, not in the master table; decoded to `7F:4000` from `05:DF13`): 77 palettes of 16 colours. Bust N uses palette N: `05:BB8E` copies 32 bytes from `7F:4000 + 32*N` to CGRAM `$B0` (palette 11) or `$C0` (palette 12, second slot). Verified: bust `$2F` (Warren) = CGRAM palette 11 on the map. Busts 0-59 are on the 15 bust sheets; palettes 60-76 belong to other pictures. | verified (code, map dump) |
| Mode 7 stage map (`mode7_overworld_tiles`, stage map previews) | 4 sets of 256 colours at `0A:E000 + 0x200 * n` (file `0x56000`), the 8bpp pixel value is the colour number. `00:B0A1` picks two sets (`00:B154` turns a set number into `0A:E000 + 0x200 * n`; `$FF` means the WRAM palette itself), `00:CC4C` computes per-channel 16-bit steps from the first to the second (accumulators `7E:3A40`, steps `7E:4040`, 6 bytes per colour) and `00:CD00` adds one step per call and writes the BGR555 result to `7E:4640` (256 colours; `7E:4740..` is the animated half, fade at `00:CD00` too). `00:9DE0`/`00:A0E1` DMA `7E:4640` to CGRAM `00..AF` and `D0..FF` (`B0..CF` hold bust palettes). Stage 0 fades from set 0 toward set 1. Export: set 0 (stage map previews use it). Colours 0-3 of a stage map are mostly water and grass ramps. | verified (code, trace, stage 0 dump); which set each stage starts from and what sets 2-3 are used for: unverified |
| Mode 7 sky gradient | Not a palette run: HDMA (mode 3 on `$2121`, i.e. CGRAM colour 0 per scanline) from a table at `00:BA1A` on the map; the data at `0A:E800..0A:EEFF` (file `0x56800..`) are more gradient tables (`0000 cccc` pairs). | seen in trace; table contents not decoded |
| Battle effects (spells), BG2 palette 3 = CGRAM `30..3F` | A 16-colour palette at `04:DFAD + 32 * n` (file `0x25FAD`). `03:B2E2` copies it to `7F:76A0` (the staging area of the unit palettes), then every 4th frame `03:B341` rotates a colour range one step (colour cycling; stage ICECLOUD: palette `04:E02D` = n 4, range colours 1..12), and `00:9DE0` uploads `7F:76A0` to CGRAM `30`. So the per-frame change is a rotation of stored colours, not a computed colour. `03:B2FD` rotates the other way. | verified for ICECLOUD (trace + mod screenshot); table extent (40 rows assumed), the rotation range per spell and the n for other spells: unverified |

Other palette sources seen:

* 16-colour palettes at `04:DFAD` (+ index * 32), used for `04:D5C4`.
* CGRAM DMAs from ROM seen at runtime (all 32 bytes = 16 colours): `06:817F` (213 uploads, UI palette,
  file `0x3017F`), `04:E0CD` (`0x260CD`), `04:E02D` (`0x2602D`), `10:997B` (`0x8197B`), `07:83EE` (`0x383EE`).
  Other palettes are built in WRAM (`7E:4640..4840`, 7F:76A0) and uploaded from there.
* `01:E1FA`, `01:E23A`, `01:E27A`, `01:E29A`, `01:E2BA`: more battle palettes loaded next to the terrain one (`04:8614`
  ..`04:8652`, `04:85FD` for scene `$F93E` = `$23`); not mapped to sheets.

Not found: palettes for backdrops and title art.

Palettes that mods can edit (TSV tables, see MODDING.md): `pal_battle_ui`, `pal_terrain`, `pal_tarot`,
`pal_unit_ramps`, `pal_unit_sets`, `pal_mode7` (4 sets of 256), `pal_effect` (spell palettes).

Tracing: `ogre --interp --headless N --load-state S --trace-cgram` logs every CGRAM write and DMA (frame, PC, source, colour
index range) and one line per HDMA channel that writes CGRAM. Writes made by HDMA are not logged one by one. With the
`-DOGRE_WATCH` build, `--watch` (reads) plus a temporary write hook found the writers of `7E:4640` and `7F:76A0`.

### 3.7 System font (`12:8000`)

Block `12:8000` (file `0x90000`) is loaded to `7F:0000` by the title/menu loaders (`04:816F`, `02:8EE2`, `02:BBDE`,
`07:8034` ...). 2bpp, 256 tiles. Rows 2-5 hold ASCII-like glyphs (`0-9`, `A-Z`, stat labels `Str. Agi. Int. Cha. Ali.
Luk.`, TAROT/UNIT/ITEM plates), rows 6+ hiragana/katakana. The dialogue and message strings reference these tile
numbers (see `docs/TEXT.md`).

### 3.8 Title / intro (traced from a cold boot)

* `2F:CD62` (file `0x17CD62`, 512 bytes) to `7F:4000`.
* `2F:BD10` (file `0x17BD10`, 8192 bytes) to `7F:0000`, then DMA of 8192 bytes using `$2119` only with
  `VMAIN = $A0` to VRAM `$0000`: Mode 7 characters (the Enix/Quest sphere logo decodes in `mode7`).
* `2F:CBDB` (file `0x17CBDB`, 4096 bytes) to `7F:2000`, then 64-byte DMAs (2 tiles each) to VRAM `$0180 ..`: object
  tiles assembled from pieces.

## 3.9 Stage maps (master 175-270) - verified

Loader `00:D6E9` (found with an `-DOGRE_WATCH` build reading `21:B56E`, the first map block). Stage table: 30 records of
4 bytes at `00:D2B7` (file `0x52B7`): width and height in 32-tile units, then the address of the stage's first master
table entry. The map is a grid of `((w+1)/2) x ((h+1)/2)` consecutive master blocks, x first; each block is 64x64 Mode 7
tile numbers, decoded to `7F:0000` and placed at tile `(64*bx, 64*by)`; the map is `32w x 32h` tiles (64-128). Stages use
1, 2 or 4 blocks, which accounts for all 96 blocks. Stage 0 = master 175 (VRAM check: 4092 of 4096 cells; the other 4
are a 2x2 town graphic patched at runtime).

Mode 7 characters per stage: 30-byte index table at `00:CFF9` (file `0x4FF9`, stage -> record), 32-byte records at
`00:D017` (file `0x5017`); VRAM tile t = tile `rec[t/8]*8 + t%8` of the 768-tile pool `0x1022D5`. Reproduces all 256
characters of stage 0.

Terrain: `00:D330` (X, Y = map position) reads the tile number from the map copy at `7F:8000` (128 bytes per row) and
returns `7F:C000[tile*4 + quarter]` (quarter = which 4x4 part of the 8x8 tile). `7F:C000` (256 tiles x 4) is assembled
per stage from the pool terrain table, LZ block `0x10811F` (3072 bytes = 768 pool tiles x 4), with the same half-row
records as the characters (verified: stage 0's `7F:C000` = pool rows `rec[]` of that block). Loaded by `00:CFA3`
(`LDX #$811F` / `LDA #$21`: word at file `0x4FA4`, bank at `0x4FA7`). Terrain values: 0-26, all used (named in the table below). So movement follows the tile numbers in a stage map.

Terrain value table (OGRE-47). Evidence: `tools/terrain_sheet.py ROM out.png` writes a contact sheet from your own ROM, one row per
value with the most used pool tiles that carry it (Mode 7 palette set 0, the 4x4 quarter that has the value outlined in
red, the number of map cells over the 30 stages, the stage it is used on most); `--overlay STAGE` draws one stage map next to
the same map coloured by terrain value. The picture is made at run time and is not committed. Grades: **verified (game)** =
a game table agrees with the name (the `terrain_speed` rows of the movement types in 3.9 / MODDING.md, the `encounters`
table, or the code that reads the value); **verified (visual)** = the tiles show it and nothing in the game data contradicts
it; **guess** = neither settles it. Names follow the `encounters` list in MODDING.md for 0-19.

| Value | Name | Grade | Evidence |
|---|---|---|---|
| 0 | light water | verified (game) | blue water near coasts; MERMAID/NIXIE (type 7) are fastest here (1504), walkers slow (896) |
| 1 | dark water | verified (game) | the open sea (2957 of the 4096 cells of stage 0); OCTOPUS, KRAKEN and MERMAID encounters; KRAKEN type 8 fastest (1504) |
| 2 | shoals | verified (visual) | sand and rock showing in the water; same speed as water for walkers, faster than water only for ZOMBIE (1472) |
| 3 | plains | verified (visual) | grass; walkers 1408-1440, close to the best ground speed |
| 4 | snowfield | verified (game) | white ground; type 5 (ICEGIANT, MUSE, metal dragons) is fastest here (1472) |
| 5 | forest | verified (game) | trees; GHOST, FAERIE, PIXIE, dragon encounters; walkers fast (1408-1472) |
| 6 | snowy forest | verified (game) | trees with snow; ICEGIANT and GOLD dragon encounters; type 5 fast (1440) |
| 7 | ruins | verified (game) | broken stone on grass; WRAITH, ZOMBIE, ROCKGOLEM encounters |
| 8 | marsh | verified (game) | grass with pools; ZOMBIE (type 6) fastest (1472) while walkers are slow (896); WRAITH, PHANTOM encounters |
| 9 | mountain | verified (game) | brown peaks; RED dragon, CERBERUS, HELLHOUND encounters; humans slow (1152), fire types (type 4) fast (1440) |
| 10 | mountain base | verified (visual) | grey rocky slopes at the foot of peaks; the name "base" is a guess, the tiles look like foothills |
| 11 | snowy mountain | verified (game) | dark slate peaks with snow; ICEGIANT, SILVER dragon encounters; type 5 fast (1440) |
| 12 | volcano | verified (game) | red and orange crater tiles (stages 7, 8, 20, 25 only); fire types (type 4) are fast (1440, others 896); FIREGIANT and SALAMAND encounters |
| 13 | cliff | verified (visual) | dark ridge lines and grey rock edges; walkers slow (896) |
| 14 | desert | verified (visual) | sand; type 5 (ice) slow (896), fire types 1216 |
| 15 | road | verified (game) | tracks; the best or near-best ground speed for the walking types (humans 1472, others 1152-1472 against 896-1440 elsewhere) |
| 16 | snowy road | verified (game) | tracks in snow; type 5 fastest (1504) |
| 17 | sky (no ground) | verified (game) | black cells outside the island (palette colour 0); walkers read 0 (impassable); only flyers appear on it as encounters (WYRM, GRYPHON, EAGLEMAN, CHERUBIM) |
| 18 | wall | verified (game) | fences, castle walls and gates; every walker reads 256 (blocked, 00:D49C), flyers type 1 read 896 |
| 19 | town | verified (visual) | houses on grass or snow (up to 1076 quarters on one stage) |
| 20 | headquarters | verified (visual) | the large grey castle, two per stage |
| 21 | headquarters gate | verified (game) | one quarter at the castle door; `00:DA2E` (the location scan) lists the first positions of value 21 as locations 0 and 1: the two headquarters (matches the two `cities` rows per stage with `town_type` and `base` both 255) |
| 22 | walled town (pink roofs) | guess | small walled castle with pink roofs; 15 quarters per building, in every stage |
| 23 | walled town gate | verified (game) | one quarter at the door of a value-22 building; the scan lists these as locations after the headquarters (index + 2, array `$1A95/$1B0D`) |
| 24 | walled site (orange roofs) | guess | small walled place with orange roofs; absent on stages 15, 16, 28 |
| 25 | walled site gate | verified (game) | the door of a value-24 building; the scan lists these in a third array (`$1ABD/$1B35`, count `$1604`) |
| 26 | site area | guess | plain ground in 4x4-quarter blocks (stage 0: three, on lone islands); the scan `00:DAC7` finds the corners of each block and stores a rectangle (`$1AE5..`), the block is where a location graphic is patched at run time (the 2x2 town graphic noted above) |

Two things that look like terrain but are not driven by this table: the box that shows the terrain name under the Lord ("PLAINS")
on the stage map reads a text index from `$19A5` per unit group through `02:853A` (names at `06:8000`: HIGH SKY, LOW SKY,
PLAINS, FOREST, MOUNTAIN, SNOW, MARSH, SHALLOW, WATER, SLOW), and it did not change when every value-3 quarter was retyped
(OGRE-47 test). Values 20-25 are not terrain a unit moves over in the usual way: `00:D4BD` clamps 20 and up to 19, so
walkers treat them like towns. Which set of cells a move order accepts does follow this table: with the plains quarters
of stage 0 retyped to 17 the order "MOVE" answers "Sorry! This unit cannot move there." (example mod `blocked-shore`).

Movement speed: `00:D4BD` takes the terrain value at a position (`00:D32F`; values 20 and up are clamped to 19) and
the unit's movement type (`movement` column of `classes`, 0-9), and reads a u16 from `07:D661` (file `0x3D661`):
40 bytes per movement type, 20 terrain values. Types 0-1 (large and small flyers) have nearly flat rows; ground types
read 0 at terrain 17 (impassable). Terrain values 20-25 (`$14-$19`) are location kinds: `00:B3D6` sends them to three
handlers (`00:BA28` for 20-21: the two headquarters, `00:BA75` for 22-23, `00:BAC7` for 24-25; see the table). Mods edit the speeds as the `terrain_speed` table. The one-shot walk `00:D49C` (21 sub-steps of `0x5E0`) stops when `00:D4BD` returns `0x100`, the value for terrain `$FF`, so a table value of exactly 256 also blocks; 0 removed a unit in a test. The per-frame mover `00:D3B9` was not seen running from `ogre.state`, so the effect of other speed values is not measured yet.

The first stage starts from the world-map scroll: cancel the menu with B, the cursor is on Castle of Warren, confirm.

## 3.10 New unit art: battle sheets, map sprites (OGRE-69) and portrait busts (OGRE-70) - verified in game

How the class tables lead to the art, and what a mod can add. Used by `src/res/sprites.c` and the hooks in `src/core/classov.c`.

**Battle sprite sheet.** `01:E357 + class` is the sheet number (0..49; the Lord's 0x25 switches to 0x26 by `$7E:F620`). The loaders
`03:8957` (the sheet of battle slot `$F936`) and `03:DFE1` (the unit of `03:DF3D`) multiply it by 3 (`$4202/$4203`), read the 3-byte
pointer `[$02],Y` (`$02` = `00:FB50`, the master table, bank byte `$04` = 0) and decode that block to `7F:0000` with `JSR $E588`
(`$49` = bank, X = address, `$48` = `$7F`). The pointer read is at `03:8979..03:8985` and `03:E006..03:E00F`; the blocks of these two
paths start at `03:8968` and `03:DFF2` (branch targets, so they are hook points). There is no table to extend: entries 50..324 of the
master table are other blocks, and the multiplier takes a byte, so a sheet number above 49 reads the pointer of another block.
A new sheet therefore does not go through the table: the hooks (`hk_newsheet_8968`, `hk_newsheet_DFF2`) let the original code
run up to the `STA $49`, then put the bank and address of the added block in `$49` and X. The block is an ordinary LZ block in the
expansion area, added by `lzblock_extra_add()` (`res/lzblock.h`: added blocks have an index, `LZREF_EXTRA(i)`, and the next
free spot logic of the relocated master blocks counts them). Numbers 50..65 are new sheets; the hooks are only registered when a mod
defines one, so an unchanged install runs exactly the original code (same `--hash`). Frames: a standing unit is four 16x16 OBJ
pieces (OAM size "large") whose tile numbers are consecutive pieces of one row of the sheet: lower left, upper left, lower right,
upper right of a 32x32 picture (seen in the OAM of the first battle: tiles `$98 $9A $9C $9E`). A new sheet has the layout of
the sheet of the class it replaces; a block of 4096 bytes (128 tiles, 8 rows of 16 tiles) is the size of the Fighter's.
The unit's palette is not stored with the sheet (3.6: built from the class descriptor `01:E523`, which a new class overrides with its `palette`).

**Map sprite sheet.** The map sprites are not LZ blocks. They are uncompressed in bank 0A at `0A:A000` (file `0x52000`), 16x16 each
(2x2 tiles), 8 per row pair: sprite `s` (the value of `01:E068 + class - 1`, minus 1) starts at tile
`((s & 0xF8) << 2) | ((s & 7) << 1)` (`00:9A55`), the second tile row of the sprite is `0x200` bytes later (`00:9A6C` copies 64 bytes
twice). The stage map loader `00:C6AA..` copies the sprite of each unit group (`$19CE,X`, the map sprite of its class) from there to
`7F:0000` (the slot table `00:C6E9`), and DMA `00:A0E1` uploads the 8192 bytes to VRAM `$4000` (OBJ characters, small 16x16). The lists
that show a unit (`02:C6E4`, `02:D267`, `02:F3DC`, `05:9A11`, `05:A940`, ...) call `00:9A55` the same way. The sheet holds sprites 0..49 plus
`50` (one more picture) and the sprites `61..` (other pictures); the sprites 51..60 (the values 52..61 of `01:E068`) are zero in
the original: 10 free 16x16 slots, which is where `[map_sprite]` writes (`0x538C0 ..`, `sprites_apply_map`). The hooks of OGRE-64
only replace the value `A` at each reader (`override_at`), so a value 52..61 reaches the sheet read by the loader with no further hook.

**What mods can add.** 16 battle sheets (50..65, any number of tiles from 4096 to 10752 bytes, one `[sprite_sheet]` section each) and 10 map
sprites (52..61, `[map_sprite]`), both for new classes (`sprite`, `map_sprite` columns, docs/TABLES.md "Class overlay phase 4").
Checked in game (`tests/run_class_art_check.py`, example `examples/mods/new-class-art`): a unit of the new class is drawn
from the new sheet in the first battle (player slot poked to the class), and with the stage map's Lord poked it is the new
16x16 sprite; both screens are unchanged for every original class when no unit has the new class, and the recompiled and
`--interp` runs give the same per-frame hash with the mod (battle and map), and the hash without mods is the same as before the change. The two points left open here were
checked in OGRE-70, see "Animation frames and lists" below.

**Animation frames and lists (OGRE-70) - verified in game.** A unit of the new class (player slot poked to class 126 in the first
battle, the example mod) was shown over frames 1500..2460 of the battle every 40 frames: the standing frames and the
frames of the attack and hurt animations all come from the 8 frames of the new 128x64 sheet, with no stray tiles; a base class
with a larger sheet draws more pieces, so the advice to give a new sheet the size of its base class's sheet stands. The map sprite of
a new class is drawn on the status screen (top left, next to the class name) and in the formation box of the organise screen
(the unit list of the stage's units): a new game from a cold boot with `--force-class 0=126` reaches it at about frame 9300
(`tests/run_class_art_check.py`, case 3: only those two places differ from the run without the own art). The list palette
is not the unit's palette, so the colour indices of the sprite show in the list's colours (white and grey for the example).

**Portrait busts (OGRE-70) - verified in game.** The only reader of a bust id is the picture routine `05:BB24`
(A = id, Y = the picture id again for the plain opcodes, or a second id in the `_pal` forms where A is the palette row and Y the
picture). It is reached from the event script opcodes only (`05:BAAC .. BB1C`, entered from the command routines at
`05:C055`, `C0FA`, `C258`, `C2AB`, `C2B2`, `C635..C656`, `C65E`; a scan of the ROM for calls to `05:BC3E` and the others
finds no other caller). No class, character or unit table holds a bust id, and the status, unit list and recruit screens do not
call the picture routine: a recruit scene shows its portrait through the script of the scene.
`05:BB59` / `05:BB6B` call `05:BC3E` with A = id: it reads the master pointer `00:FE7D + 3 * (id >> 2)` (`05:BC4C`, `LDY $00,X`
and `LDA $02,X`, bank to `$49`, address to X), decodes it to `7F:0000` (`JSR $9893` at `05:BC60`) and `05:BC67` copies the quarter
`id & 3` (table `05:BCB9`: `0000 0100 1000 1100`, 8 rows of 8 tiles from a 16 tile wide sheet) to VRAM. The palette block
(77 rows, 3.6) is decoded by `JSL $00DEE6` at `05:BB7E` (also at `05:BE18` for the fades `3D..40`, which add `$48` for a palette
number with bit 7), and `05:BB8E` copies row `$12` (`7F:4000 + 32 * row`) to CGRAM. Ids 60..76 of that block belong to other
pictures; the game never reads a row from 77 up. In a running game `7F:49A0 .. 7F:4FFF` holds old scratch data (not a palette); no reader of it was found while a picture is shown, so the hook overwrites it.
The left, centre and right slots draw the picture mirrored (the tilemap flips it), the framed slot does not; the PNGs the
installer exports are the sheet as stored. Slots: two pictures at once (`$1662`, `$1664`).
A mod bust has an id of 80..127 (`[bust]`, `sprites_apply_bust`): its sheet (4 busts of 64x64, sheet `(id - 80) >> 2`, quarter
`id & 3` as above) is an added LZ block like a battle sheet (`lzblock_extra_add`), and the palette row is the PNG's own 16
colours. Two hooks, registered only when a mod defines a bust (so the no-mod run is the original code and its `--hash` is
unchanged): `05:BC3E` (m1 x0) runs the pointer read of the original and then replaces the bank and address with those of the
added sheet; `05:BB88` (m1 x0, the block after the palette block decode) writes the rows of all mod busts into `7F:4000 +
32 * id`, and the original copy then reads the row of the picture as it always does (a fade reads the same rows). Ids 80..127
keep the rows below `7F:5000` (the staging area of `05:BC67`, which the sheet copy uses). Checked in game (`tests/run_bust_check.py`, example
`examples/mods/new-class-art`): the new bust is on screen pixel for pixel (its palette and mirrored or not by the slot) in all four slots, several
busts in one sheet and in different sheets (80, 82, 127), the original pictures give the same screen with and without the mod's
busts (also next to a mod bust), and the recompiled and `--interp` runs give the same per-frame hash with the mod.

## 3.11 Tilemaps, backdrop sheets and palettes as mod data (OGRE-73) - verified in game

**Tilemaps.** 82 blocks of little endian u16 words (most are BG map entries `vhopppcc cccccccc`), exported at install as
`data/base/tilemaps/tilemap_NNN.tsv` (4 digit hex cells, 32 per row, `# ` comment first line) and listed in `tilemaps.ini`
(size, cell count, source). `src/res/tilemap.c` holds the table (from `tools/gfxdump.py --list`): `tilemap_000..019` the 20
u16 layouts at `0x2105E..` (one per stage 0-19), `tilemap_020` the tarot frame tilemap (`0B:A67B`), `tilemap_021..026`
`0xC2EF9`, `0xC3419`, `0xC3547`, `0xCB58F`, `0xCB981`, `0xD6742` (fixed offsets), `tilemap_027..081` the master blocks 72..126. The 22
tarot cards (master 50-71, which `gfxdump` also calls tilemap blocks) are tile sheets, not tilemaps. The `[tilemap]` mod section
(docs/MODDING.md) replaces one; blocks found by offset must pack into their original space, master blocks move to the expansion area.

Verified on screen (first battle of `ogre.state`, stage 19, replacing a block by a constant fill and comparing screenshots, then
the test `backdrop_mods`): `tilemap_019` is the battle floor layout (the isometric terrain, 11 rows of 32 cells) of stage 19, so
`tilemap_000..018` are the floors chosen by the battle floor id `$F925` (3.12); `tilemap_021` (`18:AEF9`, 32 x 32 cells) is the battle screen
layout: the desk and book backdrop, panel frames and text boxes. A scan of all 82 blocks in that battle found no other block on
screen. Which screen reads each block is in 3.12 (traced); some blocks may not be BG maps at all (they are plain words either way).

**Backdrop sheets.** `backdrop_00..02` (master 271..273) hold the pictures 0..11 of the event scripts (`05:BC3E`: block =
271 + (id >> 2), picture `id & 3` is one 128x64 half): a script that shows picture 00 shows `backdrop_00`, pictures 08..0B
show `backdrop_02` (verified with a flat replacement, test `backdrop_mods`). `cloud_backdrop`, `castle_backdrop` and `town_backdrop` are
exported and replaceable like all sheets; no available state reaches the screens that draw them, so nothing was seen in game for them. The
battle screen's desk and book art is the sheet `menu_panel_tiles` (file offset `0xC0BFF` = `18:8BFF`, 15360 bytes, 128x240 PNG, not in the
master table): traced in the first battle of `ogre.state`, the VRAM at the BG character base 0 matches that block tile for tile
(463 of the 470 tiles of `tilemap_021` that the loader uploads from ROM; the other 49 are text and portrait tiles drawn at run time). A
flat replacement of `menu_panel_tiles` removes the desk and the books and leaves the floor, units and text (test `backdrop_mods`, case 2c);
no separate desk sheet exists and none is exported. An earlier scan wrongly counted this sheet as "not the desk" because it also holds the
panel frames. Replace it with `[graphics]` like any sheet; its palette is the ROM one at `0x20C78` (see the sheet entry in `graphics.ini`).

**Palettes.** `pal_mode7` (4 sets of 256 colours at `0A:E000`) and `pal_effect` (spell palettes at `04:DFAD`) were already
exported as tables (3.6). They are verified in game by `backdrop_mods`: a changed `pal_effect` colours spell effects in the first
battle; a changed `pal_mode7` colours the stage map when it loads from the world-map scroll (a save state taken after the load
keeps the old colours, because the game copies the palette to WRAM when the map loads).

## 3.12 Which screen reads each tilemap block (OGRE-97) - traced in game

`ogre --trace-lz` (README) logs each run of the LZ decoder `00:9893` with the image offset of the block it reads and, for the 82 blocks
of 3.11, its name: `lz frame N src OFFSET tilemap_NNN`. It is off in a normal run and does not change the run (`--hash` is the same). The
table below is what the trace saw; test `tilemap_screens` (`tests/run_tilemap_screens_check.py`) checks the first battle, six effect
blocks, the cold boot and the idle title (`tilemap_023`) against it and fails when a block is not read on its screen.

States traced: the first battle of `ogre.state` (stage map to battle, 2000 frames, with every attack code 1..255 held in `$F93A`
from frame 1300, one run per code, the way `run_new_attacks_check.py` does), the new game from a cold boot to the world-map scroll
(`tools/late_states.py` route, 7400 frames), and `tools/late_states.py` `music` and `ending` / `final` (Music Mode, the stage 29 battle,
ending and credits), plus the in-game CTest scripts `army_mouse`, `event_screens_mouse`, `stage_clear_mouse` and `ending_selection`.
OGRE-99 added: the stage 29 army route of `tools/army_route.py` (shop buy, equip, sell, X menu, unit status and info page, remove, formation, Change Class: no tilemap block is read by any of them), the Recruit class list (`02:880D` run with `--call` in `ogre.state`: no block), the stage 0 route of `tools/stage_route.py` (town script, boss meeting, boss battle, clear; reads `tilemap_021`, `019`, three effect blocks, `022` and `024`), and `$F925` poked before the first battle (floors, layout 026). Not reached: battles of other stages (only their floor id is poked, not set by a real battle), the town and map menus other than those, other spells than the attack codes.
Music Mode, the ending, the credits and the final screen read no tilemap block.

The master blocks `tilemap_027..081` are battle effect animation layouts: each attack code with an effect plays one block, and several
codes can play the same block. The attack name is the one in `tables/attack_names.tsv`; "no name" codes are attack codes that table does
not list. The 8 blocks that no traced state read were settled from the ROM code (OGRE-131, `tools/tilemap_callers.py ROM`, CTest `tilemap_callers`): six are
player-side effects (the traced battle runs the enemy side, which reads the next effect kind), two have no caller. `tilemap_000..018` (3.11 said "floors of the other stages by position") are floors chosen by the battle floor id `$F925`, not by the stage number (the stage 0, 19 and 29 battles all read `tilemap_019`; poking `$15FC` changes nothing).

| Block | Read by (screen) |
| --- | --- |
| `tilemap_000` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 0 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 0 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_001` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 1 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 1 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_002` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 2 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 2 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_003` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 3 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 3 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_004` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 4 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 4 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_005` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 5 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 5 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_006` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 6 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 6 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_007` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 7 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 7 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_008` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 8 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 8 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_009` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 9 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 9 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_010` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 10 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 10 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_011` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 11 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 11 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_012` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 12 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 12 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_013` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 13 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 13 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_014` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 14 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 14 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_015` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 15 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 15 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_016` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 16 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 16 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_017` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 17 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 17 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_018` | Battle: the floor (isometric terrain) when the battle floor id `$F925` is 18 (floor read at `04:88FD`: `LDX $9036,Y` with Y = 2 * `$F925`, a pointer table of 20 words at `04:9036`). Seen in game by poking `$F925` = 18 before the first battle starts (test `tilemap_screens`). Which battle sets which id was not traced: the first battle and the stage 0 and stage 29 boss battles use 19 (writers of `$F925`: `04:811A`, `04:85AB`, `04:88BD`, `05:92D4`) |
| `tilemap_019` | Battle: the floor (isometric terrain) of the first battle (stage 19), read at the start of the battle. Also the floor of the stage 29 battle |
| `tilemap_020` | New game: tarot card questions (the card frame), read once per card |
| `tilemap_021` | Battle: whole screen layout (desk backdrop, panels, text boxes), read at the start of the battle |
| `tilemap_022` | Battle: effect of an enemy attack in the stage 29 battle and in the stage 0 boss battle (a black hole on the floor; the attack code was not identified), loaded by the routine at `03:C737` after the effect animation of the attack before it |
| `tilemap_023` | the last page (page 27) of the title attract demo: leave the title screen idle (no pad input, no START) for about 24300 frames from a cold boot; read at frame 24302 (`lz frame 24302 src 0C3547 tilemap_023`). Caller chain: the title menu `05:AD12` (called at `00:8072`) returns 2 after the idle time, `00:808E` runs `JSL 06:BD97`, whose loop `06:BE1A` calls `01:F263` (`JSR $1199` inline pointer at `06:BE2C`) once per page with A = `$1783` = 0..27 (about 330 frames per page, first call at frame 15205). `01:F263` sets `$20` = A * 5 and reads `01:F0F9[$20]`, a table of 28 records of 5 bytes (`01:F0F9 + 5 * page`): page 27 is the only record with first byte 0, so `01:F2D8` falls through to `LDX #$B547` at `01:F2E2` (with `$49` = `$18`: ROM `18:B547`, image offset `0C3547`); the other 27 pages index the pointer table at `01:FB50` by `01:E357[byte]` instead. Test `tilemap_screens` case 5 runs the idle title and checks that the block is read after frame 24000 |
| `tilemap_024` | World-map scroll (the map of Zeteginea with the menu box), read when it opens |
| `tilemap_025` | New game: the fortune teller (Warren) scene before the tarot questions |
| `tilemap_026` | Battle: whole screen layout in place of `tilemap_021` when `$F925` is 20 or more (loaded at `04:8762`, with other palette writes; `$F925` = 20, 21 and 25 poked before the first battle all read it and not `tilemap_021`). Which battle has such a floor id was not traced (`04:8596..85AB` sets 20 or 21 from a unit class in `$081E`: `$5A`, `$52`, `$55`, when `$F925` is 25) |
| `tilemap_027` | Battle: effect animation of BOLT (code 40), QUAKE (code 163) |
| `tilemap_028` | Battle: effect animation of ACID (code 112) |
| `tilemap_029` | Battle: effect animation of BLIZZARD (code 38), HEALING (code 160), HEALING+ (code 162), CHARM (code 167) |
| `tilemap_030` | Battle: effect animation of THUNDER (code 104) |
| `tilemap_031` | Battle: effect animation of METEOR (code 109) |
| `tilemap_032` | Battle: effect animation of codes 33 and 176 (`$F934` = `$FF`, the player attacks; effect kind ids 8 and 36, record byte 4 = 5), loaded by the effect loader `03:93B8..03:9457` through `00:FC28` (`03:948B`, master entry 72 + record byte 4). Seen in game with `$F934` = `$FF` held with the attack code (test `tilemap_screens`); the enemy side reads the next kind (flag bit 7 of `01:E128`), another block. Found by `tools/tilemap_callers.py` |
| `tilemap_033` | Battle: effect animation of KATON (code 33), LUNGE (code 175), BLAST (code 176) |
| `tilemap_034` | Battle: effect animation of KATON (code 97), SUITON (code 101), GALE (code 144) |
| `tilemap_035` | Battle: effect animation of codes 97, 101 and 144 on the player side (effect kind ids 10, 12 and 71, record byte 4 = 8), loaded by the effect loader `03:93B8..03:9457` through `00:FC28` (`03:948B`, master entry 72 + record byte 4). Seen in game with `$F934` = `$FF` held with the attack code (test `tilemap_screens`); the enemy side reads the next kind (flag bit 7 of `01:E128`), another block. Found by `tools/tilemap_callers.py` |
| `tilemap_036` | Battle: effect animation of PHANTOM (code 108) |
| `tilemap_037` | Battle: effect animation of attack code 177 (no name) |
| `tilemap_038` | Battle: effect animation of CHARM (code 168), attack code 178 (no name) |
| `tilemap_039` | Battle: effect animation of ICESTORM (code 100) |
| `tilemap_040` | Battle: effect animation of SUITON (code 37) |
| `tilemap_041` | Battle: effect animation of code 37 on the player side (effect kind id 23, record byte 4 = 14), loaded by the effect loader `03:93B8..03:9457` through `00:FC28` (`03:948B`, master entry 72 + record byte 4). Seen in game with `$F934` = `$FF` held with the attack code (test `tilemap_screens`); the enemy side reads the next kind (flag bit 7 of `01:E128`), another block. Found by `tools/tilemap_callers.py` |
| `tilemap_042` | Battle: effect animation of INFERNO (code 65) |
| `tilemap_043` | Battle: effect animation of BANISH (code 52) |
| `tilemap_044` | Battle: effect animation of IKAZUCHI (code 105) |
| `tilemap_045` | Battle: effect animation of IKAZUCHI (code 41) |
| `tilemap_046` | Battle: effect animation of ICEFIELD (code 36) |
| `tilemap_047` | Battle: effect animation of JIHAD (code 117) |
| `tilemap_048` | Battle: effect animation of code 172 on the player side (effect kind id 34, record byte 4 = 21), loaded by the effect loader `03:93B8..03:9457` through `00:FC28` (`03:948B`, master entry 72 + record byte 4). Seen in game with `$F934` = `$FF` held with the attack code (test `tilemap_screens`); the enemy side reads the next kind (flag bit 7 of `01:E128`), another block. Found by `tools/tilemap_callers.py` |
| `tilemap_049` | Battle: effect animation of BLADE (code 172) |
| `tilemap_050` | Battle: effect animation of PUMPKIN (code 169) |
| `tilemap_051` | Battle: effect animation of NITEMARE (code 44) |
| `tilemap_052` | Battle: effect animation of attack code 99 (no name) |
| `tilemap_053` | Battle: effect animation of attack code 76 (no name) |
| `tilemap_054` | Battle: effect animation of POISON (code 45), PETRIFY (code 170) |
| `tilemap_055` | Battle: effect animation of TORNADO (code 48) |
| `tilemap_056` | Battle: effect animation of STARLITE (code 118), attack code 180 (no name) |
| `tilemap_057` | Battle: effect animation of attack code 181 (no name) |
| `tilemap_058` | Battle: effect animation of code 164 on the player side (effect kind id 50, record byte 4 = 31), loaded by the effect loader `03:93B8..03:9457` through `00:FC28` (`03:948B`, master entry 72 + record byte 4). Seen in game with `$F934` = `$FF` held with the attack code (test `tilemap_screens`); the enemy side reads the next kind (flag bit 7 of `01:E128`), another block. Found by `tools/tilemap_callers.py` |
| `tilemap_059` | Battle: effect animation of DEATH (code 164) |
| `tilemap_060` | Battle: effect animation of MAELSTOM (code 145) |
| `tilemap_061` | Battle: effect animation of attack code 182 (no name) |
| `tilemap_062` | Battle: effect animation of GALE (code 113) |
| `tilemap_063` | Battle: effect animation of code 113 on the player side (effect kind id 55, record byte 4 = 36), loaded by the effect loader `03:93B8..03:9457` through `00:FC28` (`03:948B`, master entry 72 + record byte 4). Seen in game with `$F934` = `$FF` held with the attack code (test `tilemap_screens`); the enemy side reads the next kind (flag bit 7 of `01:E128`), another block. Found by `tools/tilemap_callers.py` |
| `tilemap_064` | Battle: effect animation of FIRE (code 66), IAINUKI (code 173) |
| `tilemap_065` | Battle: effect animation of COLD (code 69) |
| `tilemap_066` | Battle: effect animation of KISS (code 161) |
| `tilemap_067` | Battle: effect animation of ACID (code 81) |
| `tilemap_068` | Battle: effect animation of FIREBALL (code 32) |
| `tilemap_069` | Battle: effect animation of ROT (code 77) |
| `tilemap_070` | Battle: effect animation of EVILDEAD (code 110) |
| `tilemap_071` | Battle: effect animation of THUNDER (code 73) |
| `tilemap_072` | no caller in the ROM (OGRE-131, `tools/tilemap_callers.py`, a static scan of the ROM): it is master entry 117, and the six code sites that read the master table (`01:F2FA`, `01:F5D1`, `03:8974`, `03:DFFE`: the class sheet byte `01:E357[class]`, 1..49 and 75 only; `03:948B`, `03:9418`: effect record byte 4 and 6) cannot select it: no effect record has byte 4 = 45, no 3-byte pointer or address immediate to it exists outside the master table. Not used by the original game; the test `tilemap_callers` fails if that changes |
| `tilemap_073` | Battle: effect animation of ICECLOUD (code 102), STUN (code 166) |
| `tilemap_074` | Battle: effect animation of FIREWALL (code 96) in the stage 29 battle; the first battle reads `tilemap_075` for the same code, which of the two is read was not traced |
| `tilemap_075` | Battle: effect animation of FIREWALL (code 96) |
| `tilemap_076` | Battle: effect animation of NOVA (code 98), attack code 183 (no name) |
| `tilemap_077` | Battle: effect animation of attack code 184 (no name) |
| `tilemap_078` | Battle: effect animation of attack code 192 (no name) |
| `tilemap_079` | Battle: effect animation of attack code 185 (no name), attack code 186 (no name), attack code 187 (no name), attack code 188 (no name), attack code 189 (no name), attack code 190 (no name), attack code 191 (no name) |
| `tilemap_080` | Battle: effect animation of MISSLE (code 116) |
| `tilemap_081` | no caller in the ROM (OGRE-131, `tools/tilemap_callers.py`, a static scan of the ROM): it is master entry 126, and the six code sites that read the master table (`01:F2FA`, `01:F5D1`, `03:8974`, `03:DFFE`: the class sheet byte `01:E357[class]`, 1..49 and 75 only; `03:948B`, `03:9418`: effect record byte 4 and 6) cannot select it: no effect record has byte 4 = 54, no 3-byte pointer or address immediate to it exists outside the master table. Not used by the original game; the test `tilemap_callers` fails if that changes |

Not read in traced states: 8 of the 82 blocks (`tilemap_032`, `035`, `041`, `048`, `058`, `063`, `072`, `081`); 29 before OGRE-99, 9 before OGRE-130 (`tilemap_023`: last page of the idle title attract demo).

## 3.13 Battle unit palettes: which OBJ slot a unit gets (OGRE-103) - traced in game

Found with `--trace-cgram` (the six per-unit CGRAM DMAs of the first battle are `00:A0E1` from `7E:F9E4`, 26 bytes each, to CGRAM
`$82 + $10 * slot`), a temporary write hook (not committed) and `tools/disasm.py`. `01:F680` (3.6) holds the same colour builder
but is not run in the first battle; the battle uses `03:85A7`. Test: `unit_palette` (`tests/run_unit_palette_check.py`).

**Slot (OBJ palette number 0-7 = CGRAM row 8 + slot, colours `$80 + $10 * slot ..`).** The battle list `$7E:F977` (index 0.., `$FF` ends it)
names units by `$7E:F98C + index` (unit id; ids from `$7D` are the enemy side); `$0E81 + unit id` is the unit record. The routine
`03:DEFB` (called at `03:818A` before the palettes are built) walks the list and stores one OAM attribute byte per list index at
`$0399 + index` (`STA ($20),Y`, `Y = $0399`, `03:DF6D`, `03:DFAD`); bits 1-3 of that byte are the slot, `$20` priority:

| Unit | Slot | Attribute | Code |
|---|---|---|---|
| player side (id below `$7D`), n-th in list order | counter `$24` = 0, 1, 2, ..; a unit whose record has bit 6 of `$08FA + record` set counts twice | `$20 + 2 * slot` | `03:DF65..DF6D` (`ASL / ORA #$20`) |
| first enemy | 5 | `$2A` | `03:DF91` |
| later enemy, same effective class (`$085A`) as the first enemy | 5 | `$2A` | `03:DF91` |
| later enemy of another class | 6 | `$2C` | `03:DF91` |

The counter is the slot with its upper bits dropped (`$20 + 2 * counter` has bit 4 set from counter 8 on, so the slot is `counter & 7`). Normal
player units use rows 8..12 (five slots), the enemy army rows 13 and 14. First battle:
Lord = slot 0, Fighters = 1, 2, 3, Ice Giant/Cleric = 4, enemy Wizard = 5 (`$0399` = `$20 $22 $24 $26 $28 $2A`). The enemy side counts with `$22` the same way, and the table `03:E065` (3 bytes per number, from `$60`) is read with the counter into `$29`
(seen in code, its use not traced; it does not feed the colours). Several
units of one class do not share a slot: each has its own row (the three Fighters have three equal rows).

**Colours.** `03:8525` walks the same list again; for each entry it takes slot = `($0399 + index >> 1) & 7`, finds the palette class, calls
`03:85A7` (builds colours 2-14 into `7E:F9E4..F9FD`, 26 bytes) and queues a DMA (`03:E55B`, A = `$20`, size `$1A`) to CGRAM `$82 + $10 * slot`. Colours 1 and 15
(`$0842`, `$7FFF`) are written for all eight rows once by `04:85DE` / `04:85EF` when the battle screen starts. Palette class:

1. record `$07BA` (the class the unit was created with) is `$66` or more and `$085A` (effective class) equals `class_remap` of it (`03:EA6E`): the
   palette class is `$07BA` itself (a new class 102..125 keeps its own `class_palette` row);
2. otherwise `$085A`; for the leader (record 0) with class 78..81 it is `78 + ($7E:F620 & 1)`.

Then `class_palette[class]` (`01:E523 + 2 * (class - 1)`) gives ramp a (colours 2-6, `04:DDAD + 10 * n`), ramp b (colours 7-11) and the set
(colours 12-14, `04:DEED + 6 * n`) as in 3.6; the colours are table data (`pal_unit_ramps`, `pal_unit_sets`, `class_palette`), nothing is computed
from the unit besides its class. Colour 0 of the rows is not part of the unit palette. A mod changes a unit's colours with
`class_palette` / the two `pal_unit_*` tables, never by slot; the slot only decides which row of CGRAM the unit lands in and cannot be set per unit.

Checked in game (first battle, all six units): the slot from the rule above equals bits 1-3 of `$0399 + index`, and CGRAM rows 8..13 colours 1-15
equal the colours computed from the install's tables.

Cases poked in (OGRE-106, test `unit_palette`; the poke goes in at frame 660, before the game sorts the list and runs `03:DEFB` at frame 664):

* **Second enemy class (slot 6).** An enemy unit whose effective class differs from the first enemy's gets slot 6 (`$2C`, row 14, CGRAM `$E2`). All
  enemies of classes other than the first enemy's share that one slot, even when they are of different classes among themselves (a class-24 enemy
  and a Lord-record enemy both got `$2C`); the row holds the colours of the one that is last in the list. There is no slot 7 for enemies: a
  third class shares row 14. The first enemy class and all units of it share row 13 the same way.
* **Two-slot units (bit 6 of `$08FA`).** The unit takes one slot (its attribute holds the counter before the increment) and the counter moves
  on by 2, so the next player unit skips a number: with record 4 two-slot the five players got slots 0, 1, 2, 4 and 5. The skipped row gets no unit palette (the colour
  check found no unit with that slot; row 11 held colours of no unit of the battle, where they come from is not traced). The extra slot is a counter step, not a second palette.
* **More than five player units (or two-slot units that use up the counter).** The counter is not capped at the enemy rows: the sixth slot
  is row 13 and the seventh row 14, shared with the enemy slots 5 and 6; the colours of the later unit in list order win. With every player
  unit two-slot (counter 0 2 4 6 8) the slots were 0, 2, 4, 6 and for the fifth unit 8 & 7 = 0, row 8 shared with the Lord (attribute `$30`).
  Whether the original game can field more than five player units in one battle was not established: the poke test could not add a sixth normal
  player unit (the game rebuilds the list and ids from its own data), so the overflow is shown only with two-slot units.

The palettes of non-battle unit sprites (map, menus) are still open.

## 3.14 Optional HD font (OGRE-123, OGRE-125) - verified in game

Menu and window text is drawn from the system font (3.7): the text engine writes the character code as the tile number into
a BG tilemap, so a glyph is a BG tile whose pixels are the pixels of font tile N (the font sits in VRAM as 2bpp on BG3 or as the
first two planes of a 4bpp BG; the army unit window uses 4bpp BG1 at word `$1000`). With `--hd-font` (or `hd_font = 1` in
`<user>/ogre.ini`) `render_bg` (`src/video/ppu.c`) notes every such tile it shows whole (top row visible, not flipped, no
mosaic, not hires) in a list of cells: position, character code and the colour index of the 64 pixels (`src/core/hdtext.h`).
A tile is recognised by an FNV hash of its 16 bytes against the hashes of the font tiles of the glyphs in the atlas (`hdfont_chars`, see below), taken from
block `12:8000` of the program image (so a mod that replaces the font keeps working). The framebuffer and the game state are not
touched, so the state hashes do not change.

`src/platform/hdfont.c` then builds the picture at the output scale (the 256x224 frame repeated `scale` times) and for each cell
draws the glyph of `hdfont_atlas` (32x32 coverage per glyph, bilinear) between the cell's background colour (the colour of the tile's corner pixel) and its ink colour (the highest index of the tile) with the same cell box, so the text stays where it was. A cell is left alone
when its pixels are not what the game's glyph would show (a sprite, the mouse overlay or a see-through background shows
through it: one colour per colour index is required). The window's output scale is the whole multiple of 256 that is nearest
to its width (at most 8). Screenshots use the same picture (`--shot` at `--scale N`).

Glyphs (the font's tile number is the ASCII code): `0-9`, `A-Z`, and the punctuation `! " % & + , - . / : = ?`
(`$21 $22 $25 $26 $2B $2C $2D $2E $2F $3A $3D $3F`). The font has no lowercase and no `' ( ) ;`. The other tiles are not
plain Latin glyphs and stay as they are: `$27-$2A`, `$3B`, `$3C`, `$3E` (small icons and a bar), `$23 $24 $40` (solid blocks),
the pre-drawn labels (`Lv`, `Str.`, `Agi.`, `Int.`, `Cha.`, `Ali.`, `Luk.`, `Cost`, `Goth`, `HP`, ITEM, TAROT, UNIT) and the kana.
The `:` after such a label is a tile of its own and is drawn in HD.

Limits: only the glyphs above; text drawn by sprites
(location labels on the world map, map unit numbers), the proportional story text (BG2 tiles the game rasterizes) and the
battle text are not changed. `tools/gen_hdfont.py FONT.ttf > src/platform/hdfont_data.c` regenerates the atlas (DejaVu Sans Bold,
`third_party/fonts/DejaVu-LICENSE.txt`). Test: `tests/run_hd_font_check.py` (CTest `hd_font`).

## 4. Mode 7 map (`0x1022D5`)

49152 bytes = 3 sets of 256 8bpp tiles (16 KB each), matching the Mode 7 VRAM char layout (the 128x128 map bytes go
in the low bytes, characters in the high bytes). Appears to be three overworld tile sets. The 128x128 map data
itself is not in this block. Loader not traced (not reached by the available save states). Its palette is in 3.6 (`pal_mode7`).

## 5. Uncompressed graphics and palettes in ROM (seen as DMA sources)

DMA from ROM (cold boot + all available save states):

| ROM address | Size | VRAM | Notes |
|---|---|---|---|
| `10:999B` (file `0x8199B`) | 3168 | `$2000` | 99 tiles, 4bpp (guess) |
| `0B:8000` (`0x58000`) | 1024 | `$7A00` | 32 tiles |
| `07:840E` (`0x3840E`) | 160 | `$6000` | 5 tiles |
| `09:B86E`, `09:BA6E` (`0x4B86E`, `0x4BA6E`) | 128 | `$4E40`, `$4F40` | animated tiles (80x per run) |
| `0A:CC00`, `0A:CCA0`, `0A:CD00` (`0x54C00..`) | 32 | `$4860`, `$4960`, `$4A60` | animation frames |
| `0A:D940`, `0A:D980`, ..., `0A:DB40.. ` | 64 | `$4910`, `$4A10` | animation frames |

Palettes: see 3.6.

## 6. `tools/gfxdump.py`

```
gfxdump.py ROM --list                              # all blocks (file offset, size, master/table idx, kind)
gfxdump.py ROM --master N|--block N|--offset 0xOFF [--fmt 4bpp|2bpp|8bpp|mode7|1bpp|raw] [--cols N] \
           [--pal 0xOFF[:N] [--pal-index K]] [--unit-pal N] [--scale S] -o out.png
gfxdump.py ROM --raw 0xOFF --size N -o out.png     # uncompressed data
gfxdump.py ROM --sheet DIR                         # every graphics block, kind-appropriate format (index.txt)
```

PNG output is 8-bit indexed (`PLTE`), grayscale unless a palette is given. `--sheet` skips text blocks.

## 7. Mod pipeline

Export at install: decode with the formats above; per-kind tile arrangement is preserved by writing the sheet in
SNES order (16 tiles per row), so PNG -> tiles -> `lz_compress` (`src/res/lz.c`) -> place is a straight inverse for
4bpp/2bpp/Mode 7 blocks. Constraints:

* Decoder writes into WRAM bank `7F` (index wraps at 64 KB): block size <= 65535; stage terrain buffer `7F:0000` is
  fully used (`0x6000` bytes plus tileset at `7F:3C00`), so tileset and common block sizes must stay the same.
* Pointer rewrite: the 325 master pointers can be redirected by the pack builder. The 110 other blocks are
  referenced from code immediates, so relocating them needs a code hook or keeping them in place (same size or smaller).
* Palettes are not stored with the graphics; a PNG's palette is ignored on import. Palettes are edited through the
  palette tables in 3.6.
* New battle sheets, map sprites and busts (3.10) are added, not replaced: a sheet (or a sheet of 4 busts) is an added LZ block in the
  expansion area and a map sprite goes in a free row of the uncompressed map sprite sheet.
* Tarot layout (3.3), the palettes of map and menu unit sprites, and the 96 map loaders are the open items.

## 8. Open questions

1. Tarot card art arrangement (tilemap id -> tile) and the exact `0xD80` copy layout.
2. Palettes for busts, backdrops, title and battle effects (built by scene code in WRAM).
3. (battle part resolved, OGRE-103, 3.13) Palettes of non-battle unit sprites (map, menus).
4. The Mode 7 palette of the stage maps: not stored as a ROM run or inside an LZ block (built at runtime).
5. (resolved, OGRE-45) `class_sprite` has only 101 valid rows; the "sheets" 52, 65, 66, 69 ... that rows 102+ pointed at
   were the bytes of the attack name list at `01:E3BD`, not sheet numbers.
6. Which screen reads the 29 blocks of 3.11 that the traces of 3.12 never saw, and the other `unclassified` blocks (HDMA, data).
6. Battle sprite sheets larger than 4096 bytes: which parts go to which OBJ VRAM area; OAM sprite compositions.
7. Audio blocks `0x70000..0x7C88F`: loaded at boot to `7F:0000` (`0C:80A1` table); assumed music sequence data.
8. Other stored (csize 0) blocks outside the master table.
