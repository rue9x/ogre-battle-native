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

* Music mode table `01:E629` (read by `04:E8F9`): 24 pairs (upload id, head). It is the table of the MUSIC MODE
  screen (`04:E8A0` text "MUSIC MODE", "01 OVERTURE"; `$07A2` = 0..23 is the cursor, it picks the pair at `01:E629 +
  2 * $07A2` and the line `01 OVERTURE` .. `24 A BRIEF RESPITE`, strings at `11:D13B`), not the in-game song table.
  Exported as `music_menu`. verified (code)
* Scene song table `05:AB26` (read by `05:AAAB` after `TAX` of the index times 2): 26 pairs (upload id, head), `FF` as
  upload id = keep the current song and only set the head. Exported as `scene_music`. verified (code)
* Direct calls (upload id in `A`, head in `$D4` after the call): `07:E79C` upload 4 then `$D4` = 5 (title), `04:E6F5` 6
  (prologue), `04:AAC9` 7 (army organisation), `04:AB0B` 22, `06:BE08` / `07:E0CA` 5, `03:8022` battle (section 3b).

Songs 4-10 and 19 have 8 phrase lists that differ only in list 5 (`08 05` in the music mode table plays it).

Seen with `--trace-call 0C:8062` (A = upload id) on a new game and from the save states:

| Scene | Upload | Song |
|---|---|---|
| boot | 2 | (sample block `$A000`) |
| title screen | 4 | 0 |
| title screen left idle for about 4700 frames (attract demo) | 5 | 1 |
| prologue with Warren, tarot questions | 6 | 2 |
| army organisation, world map scroll | 7 | 3 |
| first stage map (stage 0) | 8 | 4 |
| entering a battle: first upload 35 (`swap5`, sample for slot 60), then | 16 | 12 |
| leaving the battle: upload 3 (sample block `$DB00` back), then the stage song | 8 | 4 |

## 3a. How the game picks the song of a stage - verified (game, code)

`05:AA52` plays "the scene song": it is called when a stage map starts (`00:AC18`), when the map comes back after a
stage result screen (`05:B36F`), from the BGM switch of the options screen (`06:BA0E`, the same screen stops it with
`05:AA89`), and by event opcode 53 (`play_scene_song`, `05:C6D4`). Its logic:

1. `$1667` set (event opcode 52 increments it before a scripted battle; `05:C6AE`) -> `scene_music` index 12 (song 10).
2. Else type = `stage_music_type[stage]` (`05:D443 + $15FC`, 0..6). Index = `music_type_entry[type]` (`05:AA78`).
3. Type 5 is special: while the stage flag `$1723 + stage` is clear (first visit) the table value (11) is used, once
   the flag is set the index is 6.
4. The index goes to `05:AAA1` -> `scene_music[index]`: upload (unless `FF`), head to `$D4`. Nothing plays when `$1659`
   (music off) is non-zero. `05:AA7F` is the same with a stop of the running song first (`05:AA89`).

Exported as `stage_music_type` (30 rows), `music_type_entry` (7 rows) and `scene_music` (26 rows), so a mod changes the
song of one stage (`stage_music_type`), of a whole type (`music_type_entry`) or an entry (`scene_music`).
Example: `examples/mods/stage-song`.

Stage types (`stage_music_type`; all 30 verified (game): `--poke16` of `$15FC` in `stage0-start.state` and
`--trace-call 0C:8062` give the upload below for every stage, with the stage flag clear):

| Type | `music_type_entry` | `scene_music` pair | Song | Stages |
|---|---|---|---|---|
| 0 | 8 | `0A 01` | 6 | 16, 25, 26, 27 |
| 1 | 6 | `08 01` | 4 | 0, 1, 4, 5, 7, 9, 12, 29 |
| 2 | 7 | `09 01` | 5 | 10, 14, 15, 22, 23 |
| 3 | 9 | `0B 01` | 7 | 11, 18 |
| 4 | 10 | `0C 01` | 8 | 8, 19, 21 |
| 5 | 11 (flag clear) / 6 (flag set) | `0D 01` / `08 01` | 9 / 4 | 6, 17, 24, 28 |
| 6 | 25 | `17 01` | 19 | 2, 3, 13, 20 |

Stage 6 with `$1729` = 1 gave upload 8 (verified (game)). Stage numbers are the `$15FC` values (CAMPAIGN.md).

## 3b. Battle music - verified (game)

`03:8000` (battle start) picks the upload from two bytes: `A` = 15, plus 1 when `7E:F93E` = `$19`, plus another 1 when
that holds and `$081E` = `$55`. Seen: the first battle of `ogre.state` plays upload 16 (so `7E:F93E` = `$19` there);
with `7E:F93E` poked to 0 it plays 15 and with `7E:F93E` = 25 and `$081E` = 85 it plays 17 (`bt` runs, frame 750). What
`7E:F93E` and `$081E` hold is not known (`7E:F93D`/`F93E` are set from X/Y at `05:92D9`/`92DE` and to `FF` at `04:8110`).
The routine then uploads 3 (sample block back) and sets `$D4` = 1.

## 3c. Song table: where each of the 20 songs plays

Names are the MUSIC MODE lines (`music_menu` row n shows the n-th name, verified (code)). Grade: **verified (game)** =
seen in a run (upload trace), **verified (code)** = read in the disassembly (call and argument), the scene it belongs to
may be a guess, **guess** = scene inferred. Song = upload id - 4.

| Song | Upload | Name (music mode row) | Where it plays | Grade |
|---|---|---|---|---|
| 0 | 4 | Overture (1) | title screen (`07:E79C`, head 5); music mode head 2 (`scene_music` 1 = `04 02`, used by `05:AD28`, a scene entered from `05:AD10`, not identified) | title: verified (game); `05:AD28`: verified (code), scene guess |
| 1 | 5 | Entrance Parade (2, 3) | title attract demo after about 4700 idle frames (`06:BE08` head 1 or `07:E0CA` head 2, not told apart); `scene_music` 2, 3 (`05 01`, `05 02`) | upload: verified (game); head and `scene_music` 2/3 callers: guess |
| 2 | 6 | Old Man's Prayer (4) | prologue with Warren (`04:E6F5`) | verified (game) |
| 3 | 7 | Atlas (5) | army organisation and world-map scroll (`04:AAC9`) | verified (game) |
| 4 | 8 | Thunder (6), Shimmering Heat (14, head 5) | stage type 1 stages (table above), type 5 stages after the first visit | verified (game); head 5 variant: `05:B311` (via `00:BB80`) stops the music and sets head 5 of the running song (`scene_music` 19 = `FF 05`) after `INC $1657`, `$1576` is raised up to 999; scene guess |
| 5 | 9 | Santa's Coming (7) | stage type 2 stages | verified (game) |
| 6 | 10 | Autumn Sky/Womanheart (8) | stage type 0 stages (16, 25-27) | verified (game) |
| 7 | 11 | Sand Storm (9) | stage type 3 stages (11, 18) | verified (game) |
| 8 | 12 | Viking Spirits (10) | stage type 4 stages (8, 19, 21) | verified (game) |
| 9 | 13 | Wall of Defense (11) | stage type 5 stages on the first visit (6, 17, 24, 28) | verified (game) |
| 10 | 14 | Love Me Tonight (12) | `$1667` set, i.e. after event opcode 52 (`scene_music` 12) | verified (code); not reached in game (`$1667` poked at stage start is cleared) |
| 11 | 15 | Guerrilla War (15) | battle, default | verified (game, `7E:F93E` = 0) |
| 12 | 16 | Do or Die (16) | battle when `7E:F93E` = `$19` (first battle of `ogre.state`) | verified (game) |
| 13 | 17 | Wave of Darkness (17), Dangerous (18, head 2), Brass of Victory (19, head 3) | battle when also `$081E` = `$55` (head 1) | upload: verified (game); heads 2, 3: guess (only in music mode) |
| 14 | 18 | Thrill of Liberation (20) | `05:8971`: stop, then `scene_music` 20 (`12 01`) when the stage is not 24 (`05:8976`); called by `05:8951` and `05:B8D2`, the latter right before the special scripts of `07:B950` | verified (code); scene guess (liberation / special scripts) |
| 15 | 19 | Morning Star (21) | same routine, stage 24 (`scene_music` 21 = `13 01`) | verified (code); scene guess |
| 16 | 20 | Festival Drums (22) | `05:C7F6`: `scene_music` 22 (`14 01`) in the special scene `05:C780` (stage forced to 6, then the scripts of `07:B950`) | verified (code); scene guess |
| 17 | 21 | Rest in Peace (23) | `05:9ECC` (stop, `scene_music` 24 = `15 01`, then text from `$0C7E`, `$1571-$1573` cleared; entered when bit 0 of `$08FA` is set) | verified (code); scene guess |
| 18 | 22 | A Brief Respite (24) | `04:AB0B` (mode with `$CA` = 2 from `05:A550`, or 6 from `00:811A`, the main loop) | verified (code); scene guess |
| 19 | 23 | Go-Go March (13) | stage type 6 stages (2, 3, 13, 20) | verified (game) |

`scene_music` 23 (`18 81`) plays upload 24 (the `$1E00` sequence data replacement, section 1) with head `$81`; it is
called by `05:C849` right after the `05:C832` check (`05:C6FE`, event opcode 56): the end of the game, guess. Not
reached in game. `scene_music` 13 (`FF 08`) and 25 (`17 01`, the type 6 entry) complete the table; entry 13 has no
caller found.

Export (installer): `data/base/audio/songs/song_NN.txt` (text listing of the song, see MODDING.md) and `songs.ini`.
Import (`[song]` mod section): the text is assembled, wrapped in an upload chain and LZ-compressed; it is written in
place when it fits, otherwise moved to the expansion area with the upload table pointer updated.


Export (installer): `data/base/audio/songs/song_NN.txt` (text listing of the song, see MODDING.md) and `songs.ini`.
Import (`[song]` mod section): the text is assembled, wrapped in an upload chain and LZ-compressed; it is written in
place when it fits, otherwise moved to the expansion area with the upload table pointer updated.

## 4. Open questions

1. The scenes marked guess in section 3c (town and ending music, attract demo head, the `$1667` battle).
2. The `$1C00` instrument table (sound effects?) and the pitch scale of the instrument records.
3. Where sound effects live (upload 24 at `$1E00` or part of the driver data).
