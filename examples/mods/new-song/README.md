New Song: adds one song with its own upload id. `[song]` with `song = 33` assembles `tune.txt` (the song listing format of
docs/MODDING.md "Songs") into a new block; the game's upload routine serves it for upload id 37, the first id after the 37
the game has. `scene_music.tsv` makes the title screen play it (`upload` 37, `head` 1). A new stage can use it with
`music = 37 1`. The tune is original; no game data is included.
