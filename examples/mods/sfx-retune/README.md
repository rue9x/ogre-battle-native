Sfx Retune: sound effect 68 (the confirm sound of the menus, request index 3 of `sfx_request`) plays g5
instead of c5. `gen.py` makes `sfx.txt` from your install's `data/base/audio/sfx.txt`; run
`python3 gen.py sfx.txt <install dir>` first. To hear it: record `ogre --wav out.wav` from a cold start
with START at frame 1200 and A at frame 1260; the recording differs from an unmodded one from the frame
the effect starts. See `docs/AUDIO.md` section 5.
