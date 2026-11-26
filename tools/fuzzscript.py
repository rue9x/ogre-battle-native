"""Generate a reproducible joypad script for coverage runs.

usage: fuzzscript.py SEED FRAMES [start_frame] > script.txt
Taps START through the intro, then mixes A presses, d-pad walks, B, menus.
"""
import random
import sys

seed = int(sys.argv[1])
frames = int(sys.argv[2])
start = int(sys.argv[3]) if len(sys.argv) > 3 else 1000
rng = random.Random(seed)
# per-seed input style weights: a, dpad, b, x, start, y, other
W = [rng.uniform(0.2, 0.6), rng.uniform(0.15, 0.4), rng.uniform(0.03, 0.15), rng.uniform(0.0, 0.05),
     rng.uniform(0.0, 0.04), rng.uniform(0.0, 0.04), rng.uniform(0.0, 0.03)]
tot = sum(W)
C = []
acc = 0
for w in W:
    acc += w / tot
    C.append(acc)
for f in (600, 700, 800, 900):
    print(f, f + 3, "START")
f = start
while f < frames:
    r = rng.random()
    if r < C[0]:
        print(f, f + 3, "A"); f += rng.randint(12, 40)
    elif r < C[1]:
        d = rng.choice(["UP", "DOWN", "LEFT", "RIGHT"])
        n = rng.randint(4, 60)
        print(f, f + n, d); f += n + rng.randint(2, 10)
    elif r < C[2]:
        print(f, f + 3, "B"); f += rng.randint(10, 30)
    elif r < C[3]:
        print(f, f + 3, "X"); f += rng.randint(10, 30)
    elif r < C[4]:
        print(f, f + 3, "START"); f += rng.randint(20, 60)
    elif r < C[5]:
        print(f, f + 3, "Y"); f += rng.randint(10, 30)
    else:
        print(f, f + 3, rng.choice(["L", "R", "SELECT"])); f += rng.randint(10, 30)
