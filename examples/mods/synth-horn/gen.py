#!/usr/bin/env python3
"""Write horn.wav: a synthesized 32000 Hz mono 16-bit tone, made from scratch (no game data).
Usage: gen.py [out.wav]. 1024 samples: a short attack, then a 32-sample cycle that loops from 64."""
import math, struct, sys, wave

RATE, PERIOD, TOTAL = 32000, 32, 1024
out = sys.argv[1] if len(sys.argv) > 1 else "horn.wav"
frames = []
for i in range(TOTAL):
    ph = 2 * math.pi * (i % PERIOD) / PERIOD
    s = math.sin(ph) + 0.5 * math.sin(2 * ph) + 0.25 * math.sin(3 * ph)
    env = min(1.0, i / 64.0)
    frames.append(int(max(-1, min(1, s / 1.75 * env)) * 20000))
w = wave.open(out, "wb")
w.setnchannels(1); w.setsampwidth(2); w.setframerate(RATE)
w.writeframes(b"".join(struct.pack("<h", v) for v in frames))
w.close()
