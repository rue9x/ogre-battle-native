Opening Scene: partial events file replacing the opening script of stage 0 (different picture and line). No game data is included.

See it: the script does not run at the stage start. It runs when a unit meets enemy unit 20 (the boss-meeting
script, before that battle), and only when event flag 214 is set (visit town 3 of stage 0 first). To skip the play-through, load a save state taken on stage 0
just before the first battle, set flag 214 with `--poke16 1:8F1C=1` and press A on the dialogue (docs/EVENTS.md, "When each script runs").
