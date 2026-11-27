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
| Music Mode | not found | gap: no route found from a new game or the three states (the sound test is not on the title, scroll menu or OPTIONS screen) | - |
| Endings and the credits | end of the game | gap: need a save state near the end (`docs/CAMPAIGN.md` section 4: the ending selector is not decoded) | - |
| Rarely seen event screens (town events, recruit, results after a stage) | later stages | gap: not reachable from the available states; the generic text, choice and prompt hooks cover them where they use the same routines | - |

## Notes

- The tarot card pick needs one more click than the pad path expects between the pick and the reveal; this is the
  game's own flow (the same count of presses, text close plus pick plus confirm).
- Edge scrolling on the scroll map writes the game's own scroll request (`$A7` bit 5 / 4, the same bits
  `04:ACBF` / `04:ACD6` set when the cursor hits an edge), not a pad press.
- With the mouse never used (headless, no `--click`), per-frame state hashes are identical to the build before
  this change (checked: cold boot run through the tarot, and the three save states, interpreter and recompiled).
