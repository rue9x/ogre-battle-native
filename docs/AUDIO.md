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
| 0 | `0C:8212` (`0x60212`) | chain | driver `0x12D9@0500`, sample directory `0x00B4@1800`, tables `0x010E@1A00`, `0x004C@1900`, `0x018C@1C00`, sequence data `0x1507@1E00`, samples `0x5000@5000` |
| 1 | `0C:ADA4` (`0x62DA4`) | chain | the samples block of id 0 alone |
| 2 | `0D:8000` (`0x68000`) | chain | samples `0x3A40@A000`, `0x23F0@DB00` |
| 3 | `0D:BA44` (`0x6BA44`) | chain | the second block of id 2 alone |
| 4-23 | `8E:8000` .. `8F:A99C` (`0x70000` ..) | LZ | one block each to `$3400`: songs (20) |
| 24 | `8F:B3ED` (`0x7B3ED`) | LZ | `0x2ADB@1E00`: replaces the id 0 block at `$1E00` (sequence data; use not traced) |
| 25-29 | `00:8000` | - | unused (dummy pointers) |
| 30-36 | `08:8000` .. `08:CCB9` (`0x40000` ..) | chain | `4@18F0` (directory entry 60), a sample `@E900`, `6@1DF8` (instrument parameters): 7 alternative samples for slot 60 |

The song ids 4-23 -> music track mapping, the meaning of the `$1900`-`$1D8C` tables, the instrument parameter
format and the sequence format are not decoded.

## 2. Samples - verified

DSP `DIR` = `$18`: the sample directory is at ARAM `$1800`, 4 bytes per entry (start, loop start). The boot directory
has 45 entries; several entries point to the same sample (23 distinct samples, `$5000`..`$FEF0`). Entry 60 is
written by uploads 30-36. Dumps at the title screen and in battle show the same directory, so the boot samples stay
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

## 3. Open questions

1. Song id -> track (title, map, battle, ...) and the sequence format at `$3400`.
2. Tables at `$1900`, `$1A00`, `$1C00` (probably instrument pitch / ADSR per directory entry) and the `$1DF8` record.
3. Where sound effects live (upload 24 at `$1E00` or part of the driver data).
