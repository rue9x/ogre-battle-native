# Mouse coverage by screen

Audit of OGRE-58. Every screen reachable from a new game and from the three test save states was driven
headless with `--click F:x,y[,r|,m|,h]` and checked on screenshots. Method and module list: README "Mouse".
Mouse support calls the game's own routines and never emulates pad presses.

Status: **mouse** = fully mouse-driven, **mouse (partial)** = see note, **no input** = the screen takes no
input, **gap** = still keyboard / pad only.

| Screen | How it is reached | Mouse status | Verified by |
|---|---|---|---|
| Title: New Game / Continue | cold start, START | mouse (`title_screen.c`) | `--click 1300:90,127` starts the new game |
| New-game speech (Warren) | New Game | mouse: click = next page (`prompts.c`, `04:E97C`, new) | clicks at 40 frame spacing reach the name entry |
| Name entry grid, END, delete | Warren's speech | mouse (`name_entry.c`); END now also works when clicking its right half (new) | `--click 20:46,92`, `40:196,140` types A and reaches "Is the name OK?" |
| "Is the name OK?" Yes / No, sex choice | name entry | mouse (`text_engine.c`); the box position was stale on this screen, now taken from the sprite grid (new) | hover moves the arrow, `--click 100:60,191` accepts and reaches "Please tell me your sex" |
| Tarot questions (choice lists, card reveal pages) | new game | mouse (`text_engine.c`, `prompts.c`) | a click-only run from the name entry reaches the world map |
| Tarot card pick (fan of 16 cards) | new game, last question | mouse: hover points at a card, click takes it (`tarot_deck.c`, new) | from a state at the deck: `--click 10:100,50` (text), `--click 60:100,50` (pick), one more click, then the Hierophant page shows |
| World-map scroll: cursor, stage select | after the tarot, or from `worldmap.state` | mouse: hover moves the hand and shows the label, click on a location starts the stage, click elsewhere does nothing, right click opens the menu, pointer left or right of the map scrolls it (`scroll_map.c`, new) | `worldmap.state` + `--click 20:196,104` shows SCENE 1 and then the stage-0 map |
| World-map scroll menu (EDIT UNITS / OPTIONS / DATA) | right click on the scroll | mouse (`icon_rows.c`) | `--click 5:125,105` opens OPTIONS, `5:143,105` opens LOAD, `5:109,105` opens the army screen |
| OPTIONS screen | scroll menu | mouse (`options_screen.c`), right click goes back | clicks on ON/OFF, right click returns to the menu |
| DATA: save-slot list | scroll menu | mouse (`save_slots.c`), right click goes back | `--click 5:143,105`, right click returns |
| Scene card ("SCENE 1 Beginning") | stage start | no input (advances by itself) | `worldmap.state` run, no input needed to reach the stage map |
| Stage map, map menus, battle command bar, shops, unit screens, status, formation, items | stages | mouse (see README table) | earlier milestones, `stage0-start.state` |
| Dialogue pages and "next page" boxes | any | mouse (`prompts.c`) | click-only runs above |
| Music Mode (hidden sound test) | name entry: type `MUSIC/ON` (8 characters, grid has `/`), END, Yes; `tools/late_states.py music` | mouse: click on the song box plays the song (B), wheel up/down = previous/next line, right click stops the music (A) (`music_mode.c`, new, `04:E8D9`). The game has no exit | `music.state` + `--click 10:128,92,d --click 30:128,92` shows "04 OLD MAN'S PRAYER" and calls the sound loader `0C:8062`; a click outside the box does nothing |
| Ending scene pages (one of 13, `docs/CAMPAIGN.md` section 4) | stage 29 cleared; `tools/late_states.py ending` (name `FIRESEAL`, boss slots forced empty) | no input: the pages advance by a timer. Pad mashing and clicks leave the run unchanged (`05:C897` is reached at frame 18440 either way) | per-frame `--hash` of `ending.state` with 40 frames of left, right and middle clicks equals the run without clicks |
| "Congratulations" stage-clear screen (bonus money) | stage clear, same route | no input: timer driven (`05:A4D5` at 15658, ending script `05:C132` at 16862 with no input, clicks or pad) | same method |
| Credits (staff roll) and copyright screen | after the ending script (`05:C832`) | no input: timer driven | per-frame `--hash` of `credits.state`, 3000 frames, with and without clicks: identical |
| Last screen ("Chaos Frame / Conquest", Tarot card) | after the copyright screen, about 12000 frames after the credits start | no input: the game waits forever here (no reset in 100000 frames; A, B, START, X, Y, SELECT held for 60 frames do nothing). Reset the console to leave | `final.state`: clicks leave the per-frame hash unchanged |
| Rarely seen event screens (town events, recruit) | later stages | gap: not reached by the late states; the generic text, choice and prompt hooks cover them where they use the same routines | - |

## Reaching late-game screens without save states

`tools/late_states.py <ogre> <install-dir> <out-dir> [music|ending|final|all]` plays from a cold boot (it needs only the
install made from your own ROM; the states it writes belong in a scratch directory, never in the repo). It uses the game's
own name-entry codes, found at `04:EDD3` (the typed name is compared with strings at `04:EF41..EF65`):

| Name typed | Effect | Verified by |
|---|---|---|
| `MUSIC/ON` | the new-game screen machine (`$CB`) skips to its Music Mode state (`04:E755`, sound `$F5`) | `music.png`: the "MUSIC MODE / 01 OVERTURE" screen |
| `FIRESEAL` | the name is replaced by `LEXAR`, flag `$7EF92C` = 1, stage `$15FC` = 29 (Dragon's Haven), an army of 39 units and 300000 Goth; the world-map hand then rests on Dragon's Haven | `stage29.png` (stage 29 map); the ending below |
| (third string, `04:EF5C`, not decoded: game-coded characters) | moves the machine one state further | not reached (open) |

`ending` then holds the boss slots `$0EFE/$0EFF` empty (`--hold16`, as `tests/run_ending_check.py`) and runs the stage with
`--auto-dismiss`; the stage clear fires after about 7000 frames, ending number 12 plays (script `BD3B`), then the credits.
`final` runs on to the last screen. Frames are deterministic from a cold boot (START at 1200, name entry from 1736).
`tests/run_late_states_check.py` (CTest `late_states`, needs `OGRE_TEST_INSTALL`) checks all of the above.

## Notes

- The tarot card pick needs one more click than the pad path expects between the pick and the reveal; this is the
  game's own flow (the same count of presses, text close plus pick plus confirm).
- Edge scrolling on the scroll map writes the game's own scroll request (`$A7` bit 5 / 4, the same bits
  `04:ACBF` / `04:ACD6` set when the cursor hits an edge), not a pad press.
- With the mouse never used (headless, no `--click`), per-frame state hashes are identical to the build before
  this change (checked: cold boot run through the tarot, and the three save states, interpreter and recompiled).
