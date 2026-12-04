New Song: adds songs with their own upload ids. `[song]` with `song = 33` assembles `tune.txt` (the song listing format of
docs/MODDING.md "Songs") into a new block; the game's upload routine serves it for upload id 37, the first id after the 37
the game has. `song = 34` (`tune2.txt`, the same tune a little faster) is upload id 38; up to four songs, 33..36, upload ids
37..40, added in order. `scene_music.tsv` makes the title screen play the first (`upload` 37, `head` 1); `upload` 38 plays the
second. A new stage can use them with `music = 37 1`. The tunes are original; no game data is included.
