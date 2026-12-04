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
| 24 | `8F:B3ED` (`0x7B3ED`) | LZ | `0x2ADB@1E00`: an 11 KB N-SPC song (the ending, `scene_music` 23); overwrites the id 0 block at `$1E00` (sound effects, section 5) |
| 25-29 | `00:8000` | - | unused (dummy pointers) |
| 30-36 | `08:8000` .. `08:CCB9` (`0x40000` ..) | chain | `4@18F0` (directory entry 60), a sample `@E900`, `6@1DF8` (instrument parameters): 7 alternative samples for slot 60 |

Added songs (OGRE-113, OGRE-132): a mod's `[song]` 33..36 have upload ids 37..40 (song + 4), past the table; they are added in order. The table has 37 entries and other data
follows, so nothing is written there; the hook `music_upload` (`core/musicov.c`) at `0C:806D`, the block of `0C:8062` after the
compare with `$D3`, serves ids 37..40: it stores `$D3` and Y = the id, writes the bank (`$49`) and address (`$00`/`$01`) of the added LZ block in
the 2 MB area, as the LZ branch (bank bit 7) does for ids 4-24, and goes on at `0C:8096`. Other ids, and added ids no mod declares, run the original code (the routine only compares A with `$D3` near `0C:8062`, so ids 38..40 collide with nothing). `0C:8023`
only reads raw chains (no LZ branch), so it is not hooked: the game starts songs through `0C:8062`. Without a mod song no hook is
registered. Test `new_song` (the title screen plays song 33, 34 or 36 by its scene row; sound RAM `$3400`+ equals the listing assembled as song 0).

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

Import (`[sample]` mod section): the WAV is encoded to BRR and written in place; a longer one is added to upload chain 2
in a free range (section 2b). Upload chains have fixed block sizes, so there is no other room. A sample may run from one
upload block into the next (`s24` at `$9ED2` crosses from id 0's `$5000` block into id 2's `$A000` block), so samples are
read and written through a map of ARAM built from uploads 0 and 2. Directory loop fields of every
entry that uses the sample are updated.

## 2b. ARAM map and free ranges (OGRE-104)

Mapped from `--dump-apu` at the title screen and in battle, the upload chains (section 1), the song sizes and the driver
(`tools/spc700.py`). Addresses are ARAM.

| Range | Content | Evidence |
|---|---|---|
| `0000`-`04FF` | SPC700 direct page, stack, driver variables | driver code `0500`+ addresses it; not free |
| `0500`-`17D8` | driver code (upload 0, `0x12D9` bytes) | section 1 |
| `1800`-`19FF` | sample directory, entries 0-44 and 64-82 (entry 60 swapped by uploads 30-36) | section 2; DSP `DIR` = `$18` |
| `1A00`-`1D8B` | instrument and parameter tables | section 2a, 5.3 |
| `1E00`-`3305` | sound effect block (`$1507` bytes); the ending song (upload 24, `$2ADB` bytes) overwrites `1E00`-`48DA` | 5.2 |
| `3306`-`33FF` | unused at boot, but covered by the ending song | dump zero; upload 24 |
| `3400`-`4DB3` | song (uploads 4-23, `$3400` + decompressed size; the longest is 6580 bytes) | section 3 |
| **`4DB4`-`4FFF`** | **free: 588 bytes, no song reaches it** | longest song ends at `4DB3` |
| `5000`-`DA3F` | samples (uploads 0 and 2) | section 1 |
| **`DA40`-`DAFF`** | **free: 192 bytes, the gap between the two blocks of upload 2** | chain 2 blocks `A000`+`3A40` and `DB00`; zero in dumps |
| `DB00`-`FEEF` | samples; slot 60's alternatives load at `E900` (uploads 30-36) and upload 3 restores the block | section 1 |
| **`FEF0`-`FEFF`** | **free: 16 bytes after the last sample** | upload 2 block ends at `FEEF` |
| `FF00`-`FF03` | echo buffer | driver `16DC`: `ESA` = `$FF`; the init table at `1730` sets `EDL` = 0 (4 bytes) and `FLG` = `$20` (echo writes off) |
| **`FF04`-`FFBF`** | **free: 188 bytes** | the echo parameter commands `F5` and `F7` are skipped by driver code (`1630`, `1636`: three argument bytes dropped), so `EDL` stays 0 for every song |
| `FFC0`-`FFFF` | IPL ROM shadow area; not used | |

Free in total 984 bytes (109 BRR blocks, 1744 samples). `$3306`-`$33FF`, the zero bytes between the tables and the
instrument ranges `$18B4`-`$1900`, `$194C`-`$1A00`, `$1B0E`-`$1C00` are zero in dumps but were not shown to be unused by the
driver, so they are not used.

Placement (mods, `[sample]`): a replacement longer than the original is encoded, a block is added to upload chain 2 (it
is uploaded at boot; later uploads do not write these ranges, and ARAM keeps its contents between uploads) at the smallest free gap that holds it, and every directory entry of the sample gets the new start and loop
address. Upload chain 2 is copied to the expansion area (`0x180000`+) with the extra block and the audio upload table entry
2 points there. The first range ends before the song limit: it starts after the longest song of the current image, and a
`[song]` mod that reaches a placed sample is refused. The original bytes of the sample stay (dead space).

Battle start (OGRE-107, in-game test `battle_sample`): checked uploads 16 (battle song of the first battle of `ogre.state`)
and 3 (second block of chain 2 alone, `DB00`+). Neither writes a placed sample: the song goes to `3400`+ and ends before
`4DB4`, upload 3 writes `DB00`-`FEEF`, and the directory entries are outside both. After battle start the placed bytes
(`4DB4`, 405 bytes), the repointed entries and all free ranges are equal to the boot values, and `5000`-`FEEF` equals
the cold boot. No fix was needed. Not checked: upload 15 and 17 (same destination ranges as 16 by the table above), the
ending (24) and uploads 30-36 (out of scope). A saved state holds the sound RAM of the run that saved it, so the test
copies the placement from a cold boot into a copy of `ogre.state`; a state loaded under a mod does not show the placement itself.

## 2a. Instruments - verified

ARAM `$1A00` (file `0x615AB`), 45 records of 6 bytes: sample (directory entry), ADSR1, ADSR2, GAIN, pitch (u16, scale in
"Pitch" below). Record *i* uses sample *i*. In a battle and at the title every voice playing a
directory entry below 45 has exactly that record's SRCN, ADSR and GAIN in the DSP. The song command `instrument NN`
selects record NN (`E0`). Mods edit it as the `instruments` table.

**Pitch.** verified (code, game). The pitch u16 of a record (bytes 4-5, little endian) is a multiplier in 1/256 units. The
driver stores it per track in `$0344`/`$0345` when it selects the instrument (`0D84`, stores at `0DFA` and `0E00`) and turns a note into the voice's DSP pitch in `0F1A` (called from the note start `0D49`, and from the percussion
start `0D7D`):

```
note   = (note byte - $80) + song transpose ($0312) + channel transpose ($0314), 0..$47 (a larger value is set to $47)
semi   = note mod 12, oct = note div 12            (c1 = 0, b6 = 71, the names of the song text)
base   = word table at ARAM $1755 + 2 * semi       (12 words, about 2143 * 2^(semi/12); word 12 = twice word 0)
raw    = (base * pitch) >> 8, 16 bit              (0F2D-0F52: four 8x8 multiplies)
DSP    = raw >> (5 - oct)                         (0F54-0F60; the voice's P register is $0102 + 8 * track, 14 bit)
```

The DSP plays a sample at `DSP / 4096` times its stored rate (32000 Hz for the exported WAV). So one octave up doubles
the value, `pitch` scales it linearly (`pitch = 256` plays note c6 (note 60) at 2143/4096 = 0.523 times the rate), and
a value above `$3FFF` is clipped by the DSP. Vibrato, pitch slides and the pitch envelope change the value after this. A record's
pitch is the tuning of its sample, so a replacement sample whose tone has another frequency needs another pitch:
`new pitch = old pitch * old tone Hz / new tone Hz` (worked example in MODDING.md). `tools/pitch.py` computes it, and the
CTest `pitch_scale` (`tests/run_pitch_check.py`) checks the formula against the DSP pitch registers of the title music
(`--dump-apu`; all 20 voice reads of three frames match, with 10 distinct note/record pairs), then against an `instruments`
mod (record 8 pitch 976 -> 1952 and 1076: the same notes give the formula's new values) and an `sfx_instruments` mod
(record 10 pitch 896 -> 2000: the menu confirm effect voice 3750 -> 8371, note 48).

The `$1C00` table (66 records of 6 bytes) has the same layout and is the instrument table of the sound effects (section
5.3); record 84 at `$1DF8` is written by uploads 30-36.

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
| 0 | 4 | Overture (1) | title screen (`07:E79C`, head 5); music mode head 2 (`scene_music` 1 = `04 02`, used by `05:AD28`, a scene entered from `05:AD10`, not identified) | title: verified (game); `05:AD28` is the title screen itself: at frame 976 of a cold boot `05:AA7F` (A = 1) asks upload 4 (verified (game), CTest `music_scenes`) |
| 1 | 5 | Entrance Parade (2, 3) | title attract demo after about 4700 idle frames (`06:BE08` head 1 or `07:E0CA` head 2, not told apart); `scene_music` 2, 3 (`05 01`, `05 02`) | attract demo verified (game): upload 5, head 2 (A = `0205`) from `07:E0CA` at frame 4707 of a cold boot, `06:BE08` is not called; `scene_music` 2, 3 are played by MUSIC MODE lines 2 and 3 only (verified (game): both ask upload 5); a scan of `JSR` / `JSL` to `05:AA52`, `AA7F`, `AAA1` finds no other caller with A = 2 or 3 |
| 2 | 6 | Old Man's Prayer (4) | prologue with Warren (`04:E6F5`) | verified (game) |
| 3 | 7 | Atlas (5) | army organisation and world-map scroll (`04:AAC9`) | verified (game) |
| 4 | 8 | Thunder (6), Shimmering Heat (14, head 5) | stage type 1 stages (table above), type 5 stages after the first visit | verified (game); head 5 variant: `05:B311` (via `00:BB80`) stops the music and sets head 5 of the running song (`scene_music` 19 = `FF 05`) after `INC $1657`, `$1576` is raised up to 999; verified (game): in stage 0 left idle for about 14,000 frames `05:AA7F` is called with A = `$13` at frame 22,980 of a cold boot, no upload follows |
| 5 | 9 | Santa's Coming (7) | stage type 2 stages | verified (game) |
| 6 | 10 | Autumn Sky/Womanheart (8) | stage type 0 stages (16, 25-27) | verified (game) |
| 7 | 11 | Sand Storm (9) | stage type 3 stages (11, 18) | verified (game) |
| 8 | 12 | Viking Spirits (10) | stage type 4 stages (8, 19, 21) | verified (game) |
| 9 | 13 | Wall of Defense (11) | stage type 5 stages on the first visit (6, 17, 24, 28) | verified (game) |
| 10 | 14 | Love Me Tonight (12) | `$1667` set, i.e. after event opcode 52 (`scene_music` 12) | verified (game): a mod script `begin_battle` then `play_scene_song` as the stage 0 boss-meeting script gives `05:AAA1` A = `$0C`, upload 14 (CTest `music_scenes`); `$1667` = 1 after it. The scripted battle of stage 24 (`SB102`) runs the same two opcodes |
| 11 | 15 | Guerrilla War (15) | battle, default | verified (game, `7E:F93E` = 0); MUSIC MODE line 15 asks upload 15 |
| 12 | 16 | Do or Die (16) | battle when `7E:F93E` = `$19` (first battle of `ogre.state`) | verified (game) |
| 13 | 17 | Wave of Darkness (17), Dangerous (18, head 2), Brass of Victory (19, head 3) | battle when also `$081E` = `$55` (head 1) | upload: verified (game); MUSIC MODE lines 17, 18, 19 all ask upload 17 (heads 1, 2, 3 come from the `music_menu` rows) |
| 14 | 18 | Thrill of Liberation (20) | `05:8971`: stop, then `scene_music` 20 (`12 01`) when the stage is not 24 (`05:8976`); called by `05:8951` and `05:B8D2`, the latter right before the special scripts of `07:B950` | verified (game): at the stage 0 clear (mouse route of `tools/stage_route.py`, from `05:B8D2`) `05:8971` is entered once, `05:AA7F` gets A = `$14`, upload 18 follows (CTest `music_scenes`). An enemy-held town other than the headquarters (`05:88F0`) is not needed for it |
| 15 | 19 | Morning Star (21) | same routine, stage 24 (`scene_music` 21 = `13 01`) | verified (game): the same stage 0 clear with `$15FC` poked to 24 just before it gives `05:AA7F` A = `$15` and upload 19 (CTest `music_scenes`); the in-play stage 24 clear takes the same path |
| 16 | 20 | Festival Drums (22) | `05:C7F6`: `scene_music` 22 (`14 01`) in the special scene `05:C780` (stage forced to 6, then the scripts of `07:B950`) | verified (code); **unreachable**: a scan of the whole ROM finds no `JSR` / `JSL` / `JMP` / `JML` to `05:C780` or its inner entries (`05:C792`, `05:C7F6` is inside it), no 16-bit or 24-bit pointer to them (also minus one) in any table, so nothing starts the scene; the song is heard only from MUSIC MODE line 22 (verified (game)) |
| 17 | 21 | Rest in Peace (23) | `05:9ECC` (stop, `scene_music` 24 = `15 01`, then text from `$0C7E`, `$1571-$1573` cleared; entered when bit 0 of `$08FA` is set) | verified (game): poking `$08FA` = 1 on the stage 0 map runs `05:9ECC` and asks upload 21 (CTest `music_scenes`); what sets the bit in play is not known |
| 18 | 22 | A Brief Respite (24) | `04:AB0B` (mode with `$CA` = 2 from `05:A550`, or 6 from `00:811A`, the main loop) | verified (game): the clear of stage 0 (after Congratulations and the bonus money) enters `04:AAFB` (`$CA` = 2) and asks upload 22 from `04:AB0B` (CTest `music_scenes`); `00:811A` (`$CA` = 6) was not reached |
| 19 | 23 | Go-Go March (13) | stage type 6 stages (2, 3, 13, 20) | verified (game) |

`scene_music` 23 (`18 81`) plays upload 24 (the `$1E00` sequence data replacement, section 1) with head `$81`; it is
called by `05:C849` right after the `05:C832` check (`05:C6FE`, event opcode 56): the credits after every ending
(docs/CAMPAIGN.md section 4.3). The call with A = `$17` is verified (game, `--trace-call 05:AA7F`, the last stage forced to its ending): it asks upload 24 at frame 18,398 of `tools/late_states.py ending` (CTest `music_scenes`). `scene_music` 13 (`FF 08`) and 25 (`17 01`, the type 6 entry) complete the table; entry 13 has no
caller found.

Export (installer): `data/base/audio/songs/song_NN.txt` (text listing of the song, see MODDING.md) and `songs.ini`.
Import (`[song]` mod section): the text is assembled, wrapped in an upload chain and LZ-compressed; it is written in
place when it fits, otherwise moved to the expansion area with the upload table pointer updated.


Export (installer): `data/base/audio/songs/song_NN.txt` (text listing of the song, see MODDING.md) and `songs.ini`.
Import (`[song]` mod section): the text is assembled, wrapped in an upload chain and LZ-compressed; it is written in
place when it fits, otherwise moved to the expansion area with the upload table pointer updated.

## 5. Sound effects

Grades: **verified (game)** = seen in a run (DSP registers, `--wav`, traces), **verified (code)** = read in the 65816 or
SPC700 disassembly (`tools/spc700.py`), **guess**.

### 5.1 Request path

* The 65816 side sends 3 bytes per `0C:8157` call (done every frame by the main loop): `$D4` -> port 0 (song head or music
  command), `$D5` -> port 1 (sound effect for slot A), `$D6` -> port 2 (slot B). `$D2` is the handshake counter on port 3;
  the three bytes are cleared after a send, and nothing is sent while all three are 0. verified (code, `0C:8157`); a
  menu confirm seen as `$D5` = `$68` in `--trace-call 0C:8157`: verified (game).
* The SPC700 reads the ports at `$163C`/`$1662` into `$D8`-`$DA`; `$0566` moves `$D9`/`$DA` to `$CF`/`$D0`; `$0891` (called
  by the effect tick `$0620`) turns each non-zero value into a sound id: `$FF` = stop that slot, `$E0`-`$FE` = id
  `value - $60` (`$80`-`$9E`), `$80`-`$DF` = id `value & $7F` with the **request flag** set (`$A5`), `$01`-`$7F` = id as is.
  verified (code). The flag is read by `pan_flag` (`FB`) and `flag_call` (`FD`) in tracks; no effect that a menu plays
  was seen using a different path with it set: meaning of the flag beyond that is guess.
* Static senders: `05:AAC3` (A = index, value = table byte `05:AB5A + index`, sent as `$D5`; skipped while `$165A` is
  non-zero, the "sound effects off" option); `04:AB47` and `03:809B`/`03:80A5` send what is in `$D5`/`$D6` (`$165A` clears
  them). Callers of `05:AAC3` use indices 1, 0A, 20, 21, 24 and computed ones (`05:B28F`). The table has 37 entries
  (highest index used 36), exported as `sfx_request`. Values stored directly (`LDA #imm`, `STA $D5/$D6`, scan of banks
  00-0B): `$66` (menus and battle, many sites), `$68` (`04:ABF5`..), `$6C` (`04:AC0F`, `04:B369`, `04:B924`), `$6D`,
  `$52`, `$21`, `$01`, `$5A`, `$5C`, `$A0` (id `$20`, flag), `$DC` (id `$5C`, flag), `$ED`, `$EE`, `$F0`, `$F3`; on port 2
  `$33`, `$53`, `$66`. verified (code). Seen in a run: `$68` (world map X/A), `$66` (world map B), `$71` (world map
  cursor/scroll, every 2nd frame), `$4E`, `$42`, `$74`, `$33` (battle, `03:809B`), `$68` and `$66` on the title/new game
  menus. verified (game). Section 5.5 maps the ids seen.
* Two slots: slot A (port 1) plays on DSP voices 0-3, slot B (port 2) on voices 4-7, effect track *k* on voice
  `4 * slot + k`. A playing effect mutes the music on its voices (`$0181`/`$0182` = `$80` while a slot plays, `$60` = voice
  mask). verified (game: a 2-track id from port 1 gave mask `03`, from port 2 mask `30`; voice 0 `SRCN` `$40` while id
  `$6C` played) and (code, `08DA`, `12F4`).

### 5.2 Data layout (ARAM `$1E00`, image offset `0x6189D`, `0x1507` bytes)

* It is the last block of upload chain 0 (section 1; chain 0 is raw, so it cannot be relocated or grown). Upload 24 is not
  sound effect data: it is an 11 KB N-SPC *song* assembled at `$1E00` (1 phrase list, 1 pattern, 8 tracks; it parses with
  the song format and exports with `base 1E00`), which overwrites the effects while it plays (`scene_music` 23, the
  ending). verified (code).
* Table 1: `$1E00`, u16 record pointer for id `n` at `$1E00 + 2 * (n - 1)`, ids `01`-`7F` (the word at `$1EFE` is 0).
  Table 2: `$1F00`, ids `80`-`9E` (31 words), then records. 157 ids are used (`01`-`7E`, `80`-`9E`). verified (code
  `08F7`-`0902`, `08EB`).
* Record: up to 4 u16 track pointers, one per voice; a word with high byte 0 ends it (all are `0000`), no terminator
  after 4. verified (code `090D`-`093F`).
* Track: the song track format (section 3) played by the same driver code. Observed commands: `E0 E1 E3 E4 EA EB ED EE EF F1
  F3 FB FD FE`. `FB a b` (pan, same store as `E1`) uses `a` when the request flag is set, else `b`; `FD p1 p2` (4 bytes)
  calls `p1` when the flag is set, else `p2` (like `EF`, return address kept; used by id `2C`, not seen playing). verified
  (code `107B`, `119F`). `FE` has no argument (handler `0C69`, purpose not decoded); `FF 00` follows one track as 2
  bytes no item covers.
* Following every record and track (including both `FD` targets) from the 157 ids covers the whole block except the
  word at `$1EFE`, one `00 00` and one `FF 00` pair, which the export keeps as `db` lines. Text -> bytes of the whole
  export is byte-identical to the original block (tested on the real ROM). verified (code, tool run).
* Effect tracks run in the driver's second tick (`$0620`, `$59` = 1) with their own track state; that is why they use the
  `$1C00` instruments. The timing relation to the music tempo was not studied: guess.

### 5.3 Instruments

Instrument `E0 nn` in an effect track selects record `nn` of the table at `$1C00` (image `0x6170D`, 66 records of 6 bytes:
sample, ADSR1, ADSR2, GAIN, pitch u16), not `$1A00`. verified (code `0D84`: `$59` set -> `$1C00 + 6 * nn`, and note + `$40`),
verified (game: record 0 -> `SRCN $40`). The `sample` byte is not a directory slot: the DSP plays slot
`(sample + $40) mod $70`, so samples 0-18 are directory slots 64-82 (the second directory piece, section 2) and
`$32`-`$5C` fall back to slots 2-`$2C`; bit 7 set means noise (the low 5 bits are the DSP noise clock, `0DB5`).
Instruments `FC`-`FF` read `$1DF8 + 6 * (nn - $FC)` (the slot 60 record of the uploads 30-36). Bit 7 of `nn` is ignored for
the lookup (`$7F` mask, 11 distinct values `86`-`BD` occur). Exported as `sfx_instruments` (66 rows).

### 5.4 Export and mods

* `data/base/audio/sfx.txt` (installer): the song text format with `base 1E00`, `sfx ID LABEL` lines (ids not listed =
  unused), `record LABEL...` (0-4 tracks), tracks, `flag_call L1 L2` (`FD`), `pan_flag a b` (`FB`), `db` for the rest.
* `[sfx] file = x.txt` (mod.ini): assembles the text and writes it over the block; the rest of the block is zeroed; the
  text may not be longer than `0x1507` bytes (an error says so). `sfx_instruments` and `sfx_request` are `[table]` mods
  (change a pitch, or which sound a menu event plays).
* **Mod effect on `--wav`** (cold start, `--script` with `1200 1205 START` and `1260 1265 A`, 1400 frames; the A press makes `$D5` = `$68`
  at frame 1261): an `[sfx]` mod changing effect `68` from `c5` to `g5` makes the recording differ from game frame 1262.3
  (sample 672106 at 32 kHz) to 0.18 s later; an `sfx_instruments` pitch change for instrument `0A` and an `sfx_request`
  change of index 3 to `$66` differ at the same moment; an `[sfx]` mod with the unchanged export is identical. verified
  (game). A save state keeps the driver's ARAM, so a mod is heard from a state only after the driver is uploaded
  again (boot): test from a cold start. Example: `examples/mods/sfx-retune`.
* Limits: the total size, and at most 4 tracks per effect; the ids and the voice split are fixed by the driver.

### 5.5 What each requested id is used for (OGRE-101)

`ogre --trace-sfx` (README) prints one line to stderr per call of the sender `0C:8157` that carries a request, `sfx frame N A=XX B=YY from BB:AAAA up UUUU`:
`N` counts from the start of the run (like `--shot`), `XX` / `YY` are `$D5` / `$D6` (slot A / B request bytes, section 5.1 says how they map to a sound
id), `from` is the code that called the sender (`05:AAD5`, `04:AB54`, `03:80A4` are the three wrappers of 5.1) and `up` is the return address of the
routine above it (the 16-bit offset only; a guess for wrappers entered by `JSL`). A request the driver does not take yet is shown again on the next call.
It is off unless given and does not change the per-frame hashes (CTest `sfx_trace`).

Traced: a cold boot to the new-game map (title, fortune teller, tarot questions, 7400 frames), the first battle of `ogre.state` to frame 2400, `worldmap.state`
with A / B / D-pad, and the stage-0 start of `stage0-start.state` (4000 frames). Id = what 5.1 derives from the byte (a byte `$80`-`$DF` is id `byte - $80`,
flag set; `$E0`-`$FE` is id `byte - $60`).

| Byte | Id | Slot | Use | Caller | Verified |
| --- | --- | --- | --- | --- | --- |
| `$68` | `68` | A | confirm in the title menu (New Game), also the fortune teller answer (`04:EBED`) and the end of the new-game flow (`04:AB54`); `sfx_request` index 3 | `05:AAD5` index 3, `04:EBED`, `04:E742`, `04:AB54` | game: A at frame 1240 of a cold boot, `--shot` shows the title menu |
| `$66` | `66` | A | A on the first stage of the world map; also menu cancel (`sfx_request` index 1) | `04:AB54` (up `AC33`), `05:AAD5` | game: `worldmap.state` + A, CTest `sfx_trace` |
| `$6C` | `6C` | A | A on a world map location that is not the first stage (D-pad moved first); `sfx_request` index 2 | `04:AB54` (up `119E`) | game: CTest `sfx_trace` |
| `$71` | `71` | A | one text tick of a dialogue box that prints text, every 2nd frame (`sfx_request` index 7); the 100 ticks at frames 52-459 of `ogre.state` and the fortune teller text of a cold boot (frames 1345-1416) coincide with the printing text (`--shot` 80 and 1380) | `05:AAD5` index 7 | game |
| `$61` | `61` | A | stage 0 map, once about every 720 frames while A is pressed repeatedly (index 16) | `05:AAD5` | game; the action behind it is not decoded: guess |
| `$F0` | `90` | A | each tarot question of the new game, at the question | `04:F0DF`, `04:F5B0` | game: the 6 questions of the cold boot (`tilemap_020` is read 170 frames after each) |
| `$EF` | `8F` | A | seen once at frame 501 of the cold boot (title screen) | `05:AAD5` | game; use not decoded |
| `$F8` | `98` | A | seen once at frame 515 of `ogre.state` (battle start) | `05:AAFD` | game; use not decoded |
| `$74` | `74` | A | start of the first attack of the battle (frame 970 of `ogre.state`) | `03:80A4` | game |
| `$B8` | `38` flag | A | start of an attack animation (frame 1472, 1217 with the attack code held); then the sound of the attack | `03:80A4` | game, CTest `sfx_trace` |
| `$42`/`$C2` | `42` | A | the effect of ICECLOUD (102): `$42` in the first attack, `$C2` (flag set) in the second | `03:80A4` | game: `$F93A` = 102 |
| `$53`/`$D3` | `53` | A | the effect of BOLT (40) | `03:80A4` | game, CTest `sfx_trace` |
| `$D7` | `57` | A | the effect of FIREBALL (32) | `03:80A4` | game, CTest `sfx_trace` |
| `$B1` | `31` | A | the effect of METEOR (109) | `03:80A4` | game, CTest `sfx_trace` |
| `$CB` | `4B` | A | the effect of HEALING (160) | `03:80A4` | game: `$F93A` = 160 |
| `$CF` | `4F` | A | the effect of NITEMARE (44) | `03:80A4` | game: `$F93A` = 44 |
| `$3E` | `3E` | A | 30 frames before the NITEMARE effect, with its name banner | `03:80A4` | game, `--shot` 1930 |
| `$88` | `08` flag | A | the swing of a melee attack (a sword on screen at frame 1790 and 2165) | `03:80A4` | game |
| `$33` (B), `$34` (A) | `33`, `34` | B, A | a pair after an attack lands: `$33` on slot B, 10 frames later `$34`; "MISS!" is on screen 8 frames after `$33` at frame 1254 | `03:80A4` | game: `--shot` 1272 shows MISS!; hit and miss are not told apart |
| `$80`+`$B3` (B) | `33` flag | B | seen once at frame 1975 with the NITEMARE effect | `03:80A4` | game; use not decoded |
| `$A0`, `$DC`, `$ED`, `$EE`, `$F3`, `$52`, `$21`, `$01`, `$5A`, `$5C`, `$6D` | | | stored in the ROM (5.1) but never requested in these traces: shop, item use, death, level up and the other menus were not reached by the scripts | | code only |

The attack effect id depends on the attack code (`$F93A`, the same code that picks the tilemap block of GRAPHICS.md 3.12), which is why a modder who wants a different
"hit" sound edits the track of the id in the table: `sfx.txt` has one record per id. The ids of the menus come from `sfx_request`: index 1 (`$66`),
2 (`$6C`), 3 (`$68`), 7 (`$71`) were seen. The names `map_blocked` (2), `confirm` (3) and `text_tick` (7) can be used in the `id` column of an `sfx_request` mod
instead of the row number (the row id is the index + 1); the other indices have no name because no use was seen.

## 6. Open questions

1. Closed (OGRE-76): every scene of section 3c is verified (game) or marked unreachable (Festival Drums, `05:C780`: no caller or pointer in the ROM).

MUSIC MODE (24 lines, `music_menu`) is verified (game) for every line: upload = song + 4 as in the table (CTest `music_scenes`). A `scene_music` mod row changes the song of Rest in Peace (row 25 = upload 9 gives upload 9, not 21). No town visit starts a song, so there is no town song to change.
2. Closed (OGRE-102): the pitch scale of the instrument records is the formula in section 2a. Not covered: the absolute tuning of a note name against concert pitch (only ratios are verified), and the vibrato / pitch envelope arithmetic after the base value.
3. Narrowed (OGRE-101): section 5.5 lists the ids seen in the traced states and their use. Not seen: sounds of the shop, item use, death, level up and the stage clear (their bytes are in 5.1), the second slot besides `$33`, the `FE` command and the meaning of the request flag.
