# More Events

Gives the first town of stage 0 a scene (the pictures and lines 5-7 of the stage's dialogue) that is too long for
the event regions A and B of the ROM, which are full. The engine keeps the script in an overflow area at
`07:4400` (7168 bytes), so no other script is shortened. The log of `ogre` says how many bytes of it a mod uses.

See `docs/MODDING.md`, "Events".
