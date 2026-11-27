Stage Song: stage 0 (The Castle of Warren) uses music type 2 instead of type 1, so its stage song is song 5
(upload 9) instead of song 4 (upload 8). Other stages stay as they are. Row 1 of `stage_music_type` is stage 0.
See `docs/AUDIO.md` section 3a for the music types. Start stage 0 and listen, or run
`ogre --headless N --trace-call 0C:8062` and look for `A=0009` instead of `A=0008`.
