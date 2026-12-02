#!/usr/bin/env python3
"""Pitch of the sound driver (docs/AUDIO.md 2a): the DSP pitch value of a note and an instrument record's `pitch`.

  pitch.py note NOTE PITCH          DSP pitch value of the note (c1..b6, c+3, ...) with the record's pitch (decimal or 0x..)
  pitch.py tune OLD_PITCH OLD_HZ NEW_HZ
                                    pitch for a replacement sample whose tone is NEW_HZ in its WAV, in tune with the
                                    sample that had OLD_PITCH and a tone of OLD_HZ in its WAV (the same notes sound the same)
Used by tests/run_pitch_check.py too (`pitch_value`, which takes the 12 base words of the driver's table).
"""
import sys

NOTES = ["c", "c+", "d", "d+", "e", "f", "f+", "g", "g+", "a", "a+", "b"]
# The driver's 12 semitone words (ARAM $1755) are close to 2143 * 2^(i/12); the exact words are read from the ARAM
# dump by the test. This approximation is within 0.2 percent (3 cents), enough to tune a sample by ear and by number.
APPROX_BASE = [round(2143.0 * 2 ** (i / 12)) for i in range(12)]


def pitch_value(note, pitch, base):
    """DSP pitch register value the driver (0F1A) computes: note 0..71 (c1 = 0), pitch = record u16, base = 12 words."""
    r = ((base[note % 12] * pitch) >> 8) & 0xFFFF
    return r >> (5 - note // 12)


def pitch_value_asm(note, pitch, base):
    """The same, in the byte steps of the driver code 0F2D-0F52 (the test checks both give the same value)."""
    lo, hi = pitch & 0xFF, pitch >> 8
    blo, bhi = base[note % 12] & 0xFF, base[note % 12] >> 8
    t = (lo * bhi + hi * blo) & 0xFFFF
    r = ((lo * blo) >> 8) + (((hi * bhi) & 0xFF) << 8) + t
    return (r & 0xFFFF) >> (5 - note // 12)


def parse_note(s):
    """`c1`..`b6` (letters as in song files: c c+ d d+ e f f+ g g+ a a+ b, then the octave 1-6) -> note number 0..71."""
    for i in (2, 1):
        if s[:i] in NOTES and s[i:].isdigit() and 1 <= int(s[i:]) <= 6:
            return NOTES.index(s[:i]) + 12 * (int(s[i:]) - 1)
    raise SystemExit("note must look like c1, f+3, b6")


def main(a):
    if len(a) == 4 and a[1] == "note":
        n = parse_note(a[2])
        print(pitch_value(n, int(a[3], 0), APPROX_BASE))
    elif len(a) == 5 and a[1] == "tune":
        old_p, old_hz, new_hz = int(a[2], 0), float(a[3]), float(a[4])
        print(int(old_p * old_hz / new_hz + 0.5))
    else:
        print(__doc__)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
