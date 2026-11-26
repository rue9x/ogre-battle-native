# Audio data: upload protocol, layout, samples

Research notes for the audio mod pipeline. File offsets are headerless LoROM image offsets; ARAM is the SPC700's
64 KB audio RAM. Found with `ogre --headless N --dump-apu F:file` (ARAM, SPC700 state, DSP registers) and by searching
the ROM for the ARAM contents.

## 1. Upload routine and source table - verified

`0C:8023` (JSL, `A` = upload id): reads a 3-byte source pointer from the table at `0C:81A3` (address words, 37
entries, file `0x601A3`) and `0C:81ED` (bank bytes, file `0x601ED`), resets the SPC700 to its IPL (`$D1`/`$D4` = `$FD`,
`0C:8157`), waits for `$AA`/`$BB` on `$2140`/`$2141`, then sends the data with the standard IPL block protocol (`0C:80C2`).
`$D3` holds the last id. `0C:8062` is a second entry point that first compares `A` with `$D3`.

Source formats:

* **Upload chain** (raw): blocks of `[len u16][ARAM address u16][len bytes]`, ended by a block with `len = 0` whose
  address is where the SPC700 starts executing (`$0500`, the driver).
* **LZ block** (format in `src/res/lz.h`) whose decompressed contents are one upload chain.

| Id | Source | Format | Contents |
|---|---|---|---|
| 0 | `0C:8212` (`0x60212`) | chain | driver `0x12D9@0500`, sample directory `0x00B4@1800` (entries 0-44), instrument table `0x010E@1A00`, sample directory `0x004C@1900` (entries 64-82), table `0x018C@1C00`, sequence data `0x1507@1E00`, samples `0x5000@5000` |
| 1 | `0C:ADA4` (`0x62DA4`) | chain | the samples block of id 0 alone |
| 2 | `0D:8000` (`0x68000`) | chain | samples `0x3A40@A000`, `0x23F0@DB00` |
| 3 | `0D:BA44` (`0x6BA44`) | chain | the second block of id 2 alone |
| 4-23 | `8E:8000` .. `8F:A99C` (`0x70000` ..) | LZ | one block each to `$3400`: songs 0-19 (section 3) |
| 24 | `8F:B3ED` (`0x7B3ED`) | LZ | `0x2ADB@1E00`: replaces the id 0 block at `$1E00` (sequence data; use not traced) |
| 25-29 | `00:8000` | - | unused (dummy pointers) |
| 30-36 | `08:8000` .. `08:CCB9` (`0x40000` ..) | chain | `4@18F0` (directory entry 60), a sample `@E900`, `6@1DF8` (instrument parameters): 7 alternative samples for slot 60 |

The meaning of the `$1900`-`$1D8C` tables and the instrument parameter format are not decoded.

## 2. Samples - verified

DSP `DIR` = `$18`: the sample directory is at ARAM `$1800`, 4 bytes per entry (start, loop start). The boot upload
writes it in two pieces: entries 0-44 (`$1800`) and 64-82 (`$1900`, samples `$DB00`-`$FEE5`); several entries point to
the same sample (42 distinct samples). Entry 60 is written by uploads 30-36. Live voices use entries of both pieces
(e.g. SRCN `$45` and `$4A` at the title). Dumps at the title screen and in battle show the same directory, so the boot samples stay
loaded during play.

Samples are SNES BRR: 9-byte blocks of 16 samples, header `shift<<4 | filter<<2 | loop<<1 | end`. A sample ends at
the first block with the end bit. Non-looping samples (end block without the loop bit) have a directory loop field
equal to the next sample's start; it is not used.

Export (installer): `data/base/audio/samples/<name>.wav`, 16-bit mono, written at 32000 Hz (the DSP output rate; the
pitch the game plays a sample at depends on the instrument and note, not on this rate), plus `samples.ini`. Names:
`sNN` for boot samples (NN = the lowest directory entry that uses it) and `swapK` for the samples of uploads 30+K.

Import (`[sample]` mod section): the WAV is encoded to BRR and written in place. Upload chains have fixed block sizes
and the ARAM layout is fixed, so a sample cannot grow beyond its original byte size. A sample may run from one
upload block into the next (`s24` at `$9ED2` crosses from id 0's `$5000` block into id 2's `$A000` block), so samples are
read and written through a map of ARAM built from uploads 0 and 2. Directory loop fields of every
entry that uses the sample are updated.

## 2a. Instruments - verified

ARAM `$1A00` (file `0x615AB`), 45 records of 6 bytes: sample (directory entry), ADSR1, ADSR2, GAIN, pitch (u16; higher
plays higher, scale not verified). Record *i* uses sample *i*. In a battle and at the title every voice playing a
directory entry below 45 has exactly that record's SRCN, ADSR and GAIN in the DSP. The song command `instrument NN`
selects record NN (`E0`). Mods edit it as the `instruments` table.

The `$1C00` table (66 records of 6 bytes, samples up to `$5C`, record 84 at `$1DF8` written by uploads 30-36) has the
same layout; it is probably used for sound effects and is not verified.

## 3. Songs - format verified, scene mapping partly verified

Uploads 4-23 are songs 0-19: each LZ block holds one chain block of song data for ARAM `$3400` (space up to `$4FFF`,
samples start at `$5000`; the largest song is 6580 bytes).

The data is in Nintendo's N-SPC sequence format (the driver's command jump table is at ARAM `$0C28`, 32 entries for
`$E0-$FF`, dispatched at `$0BE9`). Parsing every song from its header with the standard N-SPC argument counts reaches
every byte except the `0000` after a phrase-list jump and one padding byte (song 16), so the counts are taken as verified
for the commands the songs use.

* Header: `n`, then `n` pointers to phrase lists. Which list plays is set by the 65816 side in `$D4` (1-based).
* Phrase list: 16-bit words. `0000` end; `00xx` + target: `xx` = `01-7F` repeat count, `80-FF` jump (`00FF` is used);
  other words point to a pattern.
* Pattern: 8 track pointers (0 = channel unused).
* Track: `00` end; `01-7F` note length, optionally followed by a second `01-7F` byte (quantize / velocity); `80-C7` notes;
  `C8` tie; `C9` rest; `CA-DF` percussion; `E0-FF` commands. Argument counts and names: E0 instrument 1, E1 pan 1, E2
  pan fade 2, E3 vibrato 3, E4 vibrato off 0, E5 master volume 1, E6 master volume fade 2, E7 tempo 1, E8 tempo fade 2,
  E9 global transpose 1, EA transpose 1, EB tremolo 3, EC tremolo off 0, ED volume 1, EE volume fade 2, EF call
  subroutine 3 (address, count), F0 vibrato fade 1, F1 pitch envelope to 3, F2 pitch envelope from 3, F3 pitch envelope
  off 0, F4 tuning 1, F5 echo 3, F6 echo off 0, F7 echo parameters 3, F8 echo fade 3, F9 pitch slide 3, FA percussion
  base 1. Handlers that share code: E4 = F3, F2 = F9 (= EF's address minus one), F4 = FA, F6 = F8 = FC.

Song selection (65816 side): `0C:8062` uploads only when the id differs from `$D3`; the head number goes to `$D4`.

* BGM table `01:E629` (read by `04:E8F9`): 24 pairs (upload id, head): `04 02`, `05 01`, `05 02`, `06 01`, `07 01`,
  `08 01`, `09 01`, `0A 01`, `0B 01`, `0C 01`, `0D 01`, `0E 01`, `17 01`, `08 05`, `0F 01`, `10 01`, `11 01`, `11 02`,
  `11 03`, `12 01`, `13 01`, `14 01`, `15 01`, `16 01`.
* Event table `05:AB26` (read by `05:AAAB`): pairs in the same form, `FF` = keep the current song.
* Direct calls: `07:E79C` upload 4 (title), `04:E6F5` 6, `04:AAC9` 7, `04:AB0B` 22, `06:BE08` / `07:E0CA` 5.

Seen with `--trace-call 0C:8062` (A = upload id) on a new game and from the save states:

| Scene | Upload | Song |
|---|---|---|
| boot | 2 | (sample block `$A000`) |
| title screen | 4 | 0 |
| prologue with Warren, tarot questions | 6 | 2 |
| army organisation, world map scroll | 7 | 3 |
| first stage map (stage 0) | 8 | 4 |
| entering a battle: first upload 35 (`swap5`, sample for slot 60), then | 16 | 12 |
| leaving the battle: upload 3 (sample block `$DB00` back), then the stage song | 8 | 4 | Songs 4-10 and 19 have 8 phrase lists that differ only in list 5 (`08 05` in the BGM table plays it).
Which scene uses each BGM entry is not mapped yet.

Export (installer): `data/base/audio/songs/song_NN.txt` (text listing of the song, see MODDING.md) and `songs.ini`.
Import (`[song]` mod section): the text is assembled, wrapped in an upload chain and LZ-compressed; it is written in
place when it fits, otherwise moved to the expansion area with the upload table pointer updated.

## 4. Open questions

1. Which scene uses each BGM table entry beyond the scenes in section 3 (later stages, towns, endings).
2. The `$1C00` instrument table (sound effects?) and the pitch scale of the instrument records.
3. Where sound effects live (upload 24 at `$1E00` or part of the driver data).
