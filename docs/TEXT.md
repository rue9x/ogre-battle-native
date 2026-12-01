# Text engine and text data

Findings from disassembly of `ogre.sfc`. Addresses are `bank:addr`; file offsets are given where useful.
"Unverified" marks anything not confirmed by running the code. `tools/textdump.py` decodes and
re-encodes every string described here (`--selftest ogre.sfc` checks the round trip).

## Text engine (00:E12B)

- Entry `00:E12B`: X = string address, `$49` = bank. Saves `$20-$27`, sets `[$25],Y` as the string pointer
  (`$25/$26` = 0, `$27` = bank), then loops at `00:E15A`: read byte, `INY`; byte `>= $20` calls `00:E240`,
  byte `< $20` calls `00:E29D`. The loop ends when `$1246` or `$1247` is non-zero.
- `00:E240` (print a character): stores a tile word (low byte = the byte, high byte = attribute `$1245`) at
  `7E:2000,X`, X += 2, advances `$1241` (cursor x). Wraps by feeding a `$0D` when x reaches the window width
  `$123D`. In tall mode (`$1240` != 0) it also writes the lower-half tile (`$1262`/`$1264` special cases).
  Optionally flushes (`00:E181`) after each character depending on `$1243` and the held-button bits (`$A7/$A8`),
  which is the per-character delay and skip-on-button behaviour (unverified detail).
- **No multi-byte characters, no dictionary pairs and no special range for bytes `>= $80`.** Every byte `>= $20`
  is one tile index (plus the current attribute). In strings seen so far only `$20-$7E` plus `$7F` occur.
  `$7F` appears at the end of many story lines and mid-line after "Oh" / "So" (e.g. `Oh{7F} It's you!`);
  it is just a tile (likely an ellipsis or dash glyph; unverified).
- `00:E29D` dispatch: `ASL`, `LDA $E2AE,X`, `DEC`, `PHA`, `RTS`, so the handler address is exactly the
  table word. Table at `00:E2AE` (file `0x62AE`), 32 words.
- Window state (WRAM, bank 0): `$1236/$1238` window base, `$123B/$123C` origin, `$123D/$123E` width/height,
  `$123F` top row, `$1240` tall-font flag, `$1241/$1242` cursor x/y, `$1243` flush/delay mode,
  `$1244` call depth (max 16), `$1245` attribute, `$1246` stop flag, `$1247` end flag,
  `$123A` bit7 = no-draw mode. Call stack at `7E:3000`, 3 bytes per entry (return Y and `$26`).

## Control codes

Args = bytes consumed after the code. Names are the markup names used by `tools/textdump.py`.

| Code | Name | Args | Handler | Meaning |
|---|---|---|---|---|
| 00 | END | 0 | E2EE | If call depth `$1244` is 0: set end flag `$1247` (string over). Otherwise pop the call stack and continue at the saved position (return from `CALL`). |
| 01 | POS | 2 | E317 | Flush, then set cursor x,y from the two args; `$FF` leaves that coordinate unchanged. Re-clamps via `E3CD`. |
| 02 | WAITFLAG | 1 | E33B | Store arg in `$1243` (flush / per-character delay mode; unverified exact meaning). |
| 03 | NOP3 | 0 | E2AD | Does nothing (points at the `RTS` of the dispatcher). |
| 04 | BTNMASK | 4 | E71D | Store two 16-bit values: `$1269` (unused here, unverified) and `$126B` (button mask used by codes 05/06). |
| 05 | WAITBTN | 0 | E730 | Unless in no-draw mode, wait (frame by frame) for a button in mask `$126B`; sets `$126D` from the high pad byte. |
| 06 | WAITBTNCUR | 0 | E757 | Same wait, but shows a blinking cursor/arrow at the bottom of the window while waiting (uses `EA1B/EA20`). |
| 07 | CALL | 3 | E624 | Push return position (Y+3) on the call stack and continue at the string at 16-bit address + bank byte (args). Depth limit 16 (else sets `$1246`). |
| 08 | JUMP | 3 | E65E | Continue at the string at 16-bit address + bank byte; no return. |
| 09 | TAB | 0 | E342 | Flush, advance x to the next multiple of 4, re-clamp. |
| 0A | LF | 0 | E36F | Flush; y += 1 (2 in tall mode), x unchanged; may wait/scroll via `EA5D` when the window is full. |
| 0B | HOME | 0 | E35A | Flush; x = 0, y = top row `$123F`. |
| 0C | NOP12 | 0 | E2AD | Does nothing. |
| 0D | NL | 0 | E369 | Flush; x = 0; then as LF (new line). Also used by auto-wrap. |
| 0E | TALLOFF | 0 | E3B4 | Leave tall (double-height) mode. |
| 0F | TALLON | 0 | E399 | Enter tall mode (if not already); cursor moves down one row. |
| 10 | MARK | 0 | E7F5 | Record the current cursor x,y as the next menu choice slot (list at `$1273`, count `$1272`, max 32). |
| 11 | MARKAT | 2 | E81D | Record an explicit choice position (arg1 = y, arg2 = x; negatives become 0, clamped to window). |
| 12 | CHOICES | 3 | E703 | Set up a choice list: 16-bit word to `$126F`, byte to `$126E`, `$1271` = byte & `$3F`; `$1272` reset to 0. |
| 13 | SELECT | 0 | E86F | Run the choice menu over the marked slots (cursor, uses `$1271/$1272`); result is left in game variables (unverified details). |
| 14 | VAR | 1 | E423 | Insert string variable: push return, continue at the string whose 4-byte entry index = arg in table `7E:12B3` (word address, bank byte). Example `{VAR 00}` = first name slot, `{VAR 20}` = a prompt string. |
| 15 | NUM | 1 | E460 | Insert a number: arg indexes table `7E:13B3` (4-byte entries); the 16-bit value read through that pointer is converted to 5 decimal digits (`E56C`, powers table at `E5A6`), leading zeros blanked, printed via a temp string at `7E:3030`. |
| 16 | NUMW | 2 | E4BF | Like NUM with a width/format byte first: bits 0-6 = field width, bit 7 = 24-bit value (`E5B0`, table `E5FC`); second arg = table index (`7E:13B3`). Example `{NUMW 80 00}` = 24-bit money amount. |
| 17 | ATTR | 1 | E6B5 | Set attribute bits `$1245` &= 3, |= arg & `$FC` (palette/priority bits; the low two bits are kept). |
| 18 | RAW | 1 | E66D | Print the arg byte as a tile, even if it is `< $20`. |
| 19 | RAW1 | 1 | E673 | Print arg as a tile with attribute low bits = 1 (restores attribute after). |
| 1A | RAW2 | 1 | E689 | Same with attribute low bits = 2. |
| 1B | RAW3 | 1 | E69F | Same with attribute low bits = 3. |
| 1C | CURR | 0 | E6C3 | Cursor x += 1. |
| 1D | CURL | 0 | E6D3 | Cursor x -= 1. |
| 1E | CURU | 0 | E6E3 | Cursor y -= 1. |
| 1F | CURD | 0 | E6F3 | Cursor y += 1. |

The argument counts were checked against each handler's `INY` pattern and its saved-return arithmetic
(`CALL` saves Y+3, `VAR`/`NUM` Y+1, `NUMW` Y+2). Meanings of 02, 04, 05, 06, 13 are inferred from the code
and not confirmed by running it.

Only codes 00, 0D, 14 and 10 occur in the decoded game text (system messages: 0D, 14, 15, 16, 00;
stage text: 0D, 00, 14, 10).

## System messages

- Table: 137 16-bit pointers at file `0x8D32C` (`11:D32C`). Pointer `p` is bank `11` address `p`,
  file offset `0x88000 + (p - 0x8000)`. Strings follow in id order from `0x8D43E` (`11:D43E`).
- Lookup code (both do the same thing; message id is **1-based**: `DEC; ASL; TAX; LDA long $11D32C,X`,
  then `$49 = $11`):
  - `02:BDB3` (file `0x13DB3`): id in X, returns X = address. Wrappers at `02:BD93`, `BD9D`, `BDA7`
    call it and then print via the `$1199` trampoline.
  - `05:9A67` (file `0x29A67`): id in A (8-bit), returns X = address.
  The caller then enters the text engine (`00:E12B`). Which gameplay event picks which id is not traced.
- Validation with `tools/textdump.py`: walking all 137 strings with the decoder (control-code argument
  lengths honoured, stop at `$00`) ends exactly at the next pointer for 135 of 136 ids that have a
  following pointer, and the last string (id 136) ends at `11:E9DB`. All 136 consecutive pointer pairs are
  strictly increasing (no out-of-order pointer).
- The one exception is id 98 (0-based; message 99 in the 1-based scheme): pointer id 99 (`E368`) points into
  the middle of string 98 (`E34E`), so the strings share a tail: id 98 =
  `A weretiger has appeared!{NL}` + id 99's text (`It seems there are no{NL}weretigers in this area.`).
  Decoding string 98 therefore runs past pointer 99 to pointer 100. This is a shared tail, not a
  decoding error.

## Stage / story text

- The sfc wiki's "Stage Text" at `0x153E30 .. 0x17A2A6` is **compressed** with a simple LZ scheme; it is
  not plain ASCII (the "Shall I repeat that?" tutorial line is in block 117).
- Pointer table of compressed blocks: file `0x7D54` (`00:FD54`), 3-byte LoROM long pointers, entries 0..152+
  (bytes at `0x7F1F` onward are not pointers). Every entry I checked decompresses to a clean block of the
  recorded size. Entries 0..116 are 4096/8192-byte graphics blocks. Entries 117..152 (`0x153E30 .. 0x170549`)
  are text:
  - 117..145 (29 blocks): boss / stage dialogue, one block per stage, in stage order (Warren, Usar,
    Gilbert, Kapella, Sirius, Deneb, Debonair, Gares, ... Galf; block 117 holds the tutorial lines).
  - 146..152: block 146 Albeleo line, 147 class descriptions (`"Magician"` ...), 148 more descriptions
    (`"Sonic Blade"` ...), 149/150 `The New Kingdom of Zenobia...` (ending texts), 151 a 78-byte block,
    152 command help (`"Move" Causes a Unit to move.`).
  Entries after 152 (`0x170B33` ... `0x17A2A6`) are other data (graphics/tables, unidentified here).
  A linear scan from `0x153E30` (each block = header + csize bytes) walks 56 blocks to `0x17B16C` and every one
  decompresses to its stated size.
- Block format (decoder at `00:9893`, LZ loop at `00:98FA`..`00:9972`):
  - header: `u16 size` (decompressed), `u16 csize` (compressed byte count). `csize == 0` means the data is stored
    raw (copy loop at `00:98E6`). The decoder itself stops on the output count, not on `csize`.
  - Registers on entry: `$48` = destination bank, `$49` = source bank, X = source address, Y = destination address.
    The code swaps X/Y and writes to `$48:Y`, reading the source through `[$08],Y` (`$08/$0A` pointer).
  - data: flag byte, LSB first, 8 items per flag byte. Bit 1 = literal byte. Bit 0 = back reference of 2 bytes
    `b1 b2`: `len = (b1 >> 3) + 3`, `off = ((b1 & 7) << 8) | b2`, `dist = 0x800 - off` bytes back from the
    current output position (`src = out_pos + off - 0x800`). Copy byte by byte (overlap allowed).
  - There is no initial window preload; a back reference before the start of output does not occur in the data.
- Decompressed text block layout: array of `u16` offsets (first entry = size of the array in bytes, so
  `n = first / 2` strings), then the strings, each ended by `$00`. Offsets are relative to the start of the decompressed
  block. Several offsets can point to the same empty string. The first block has 62 strings
  (offset array `0x7C` bytes). All 36 text blocks together contain 3319 strings and every one decodes and re-encodes
  exactly with the same markup as above (`{NL}`, `{END}`, `{VAR xx}`, `{MARK}`, plus `{7F}` tiles).
- Strings contain a speaker prefix `Name:` and are laid out with `$0D` line breaks (about 30 columns). Counts of control
  codes in all stage text: NL 4340, END 3319, `{7F}` 602, VAR 188, MARK 15.
- The same decompressor is used for graphics (there are 40+ callers: `JSR $9893` at `00:CF4F`, `D7xx`, `DDC0`,
  `F3EE` and trampoline calls).

### Where dialogue is loaded, size limit (verified by tracing 00:9893 and in game)

- Routine `05:9E85` (A = block number - 117, 0-based): if A equals the cached value in `$1666` it does nothing,
  else it stores A, reads the 3-byte pointer at `00:FEB3 + 3*A` (= table base `00:FD54` + 117*3; the earlier
  "no reference to FD54" was because the code uses the base already offset), sets `$49` = bank, X = address,
  `$48` = `$7E`, Y = `$D028` and calls the decompressor through `$1199`. The block is therefore unpacked to
  `7E:D028`. `05:9EB5` (string id in A, 1-based): `X = long 7E:D028 + 2*(id-1)` read as offset, plus `$D028`
  = the string address in bank `$7E` (then the text engine runs it). The same buffer `7E:D028` is also a target of
  graphics unpacking (`04:81D9`, source bank `19`).
- Room: `7E:D028` to the end of bank 7E is `0x2FD8` = 12248 bytes (the decoder's 16-bit destination index
  would wrap into `7E:0000` beyond that). `7E:F12A..FFFF` is not free: the code reads and writes many addresses
  there (battle and unit state, `7E:F148`, `F1E8`, `F24C`, `F42C`, `F5BC`, `F925..F9FF`, ...), so the game's
  unpack limit stays the largest original block, 8449 bytes (block 148, ends at `7E:F129`). Original sizes: 117 = 4264,
  ..., max 8449. Bank 7F is busy as well (graphics, the map copy at `7F:8000`, unlock state at `7F:7000`).
- Blocks over 8449 bytes (OGRE-84): a mod's block is stored uncompressed (header `csize` = 0, then the bytes; the format
  already allows that) at `0x180000+` inside one 32 KB bank. The hook `dialogue_string` on `05:9E85` (`src/core/itemov.c`)
  reads the pointer at `00:FEB3 + 3 * A` and the header; when `csize` = 0 and `size` > 8449 it does not unpack: it sets the
  cache `$1666`, returns X = block address + 4 + the offset word of string X and A = `$49` = the block's bank (instead of
  `7E`) and does the `RTS` itself. The text engine reads strings through `$49`:X and works with any bank. Every other
  call runs the original code, so a game without a grown block is unchanged (verified: same state hashes). Checked in game:
  `--call 05:9E85` for strings of block 148 with the example mod; string 200 sits 10295 bytes into the data.
- Decoder details (`00:98FA..9972`): the window is the destination memory itself (`src = dst + off - 0x800`
  in bank `$48`, so a reference before the start of the output reads old WRAM; the compressor never
  produces one). Reference length is `(b1 >> 3) + 3` = 3..34, distance 1..0x800. Termination is by exact
  equality of the output pointer with `start + size`, checked after each literal / reference, so a reference
  that overshoots the size makes the decoder run away: `lz_compress` clips the last reference. A size 0
  compressed block would also never terminate (and a raw block copies at least 1 byte), so empty blocks
  are not written. The source pointer (`[$08],Y` with `$0A` = bank) wraps `$FFFF` to `$8000` of the next
  bank, so compressed data may cross a bank boundary; the mod loader still keeps relocated blocks inside
  one 32 KB bank.
- `csize` = number of compressed bytes after the 4-byte header; verified equal to the bytes consumed for all
  36 blocks. `src/res/lz.c` decompresses all 36 blocks identically to `tools/textdump.py` and recompresses them
  (greedy longest match; 2 to 30 bytes smaller than the original encoder, often equal) round trip exactly.
- Modding (`src/res/dialogue.c`): the TSV overlay replaces strings, the block is rebuilt as offset array +
  strings in id order (strings sharing an offset that were not edited keep sharing; tail sharing and any
  unreferenced bytes of the original are dropped; for blocks 136, 138, 139, 148 the rebuilt layout differs from the
  original size by -10..+61 bytes with identical strings), recompressed, written in place if it fits the stored
  block (`4 + csize`), else relocated to `0x180000+` (image grown to `0x200000`, `$FF` fill; LoROM banks `$30-$3F`
  are then mapped directly by `core/snes.c`). The pointer keeps the original bank's bit 7.

### Open questions

- Which event or stage selects which block number and string id (callers of `05:9E85`) is mapped for the stage scripts
  (block `117 + $15FC`) and the endings (blocks 149 / 150, `docs/CAMPAIGN.md` section 4); other callers (`05:9C28`, prompts)
  are not mapped. The loading routine itself is described above.
- Meaning of tile `$7F` (printed at ends of lines and after "Oh"/"So") is not confirmed.
- Exact roles of `$1243`, `$1269`, `$126D`, and of `SELECT` (13) results are inferred, not run.
- Entry 151 (`0x170508`, 78 bytes) and the blocks after entry 152 have not been classified.
- Whether any text block appears in the game both here and elsewhere (e.g. class names in a table) was not checked.
