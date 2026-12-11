# Mouse coverage by screen

Audit of OGRE-58. Every screen reachable from a new game and from the three test save states was driven
headless with `--click F:x,y[,r|,m|,h]` and checked on screenshots. Method and module list: README "Mouse".
Mouse support calls the game's own routines and never emulates pad presses.

Status: **mouse** = fully mouse-driven, **mouse (partial)** = see note, **no input** = the screen takes no
input, **gap** = still keyboard / pad only.

| Screen | How it is reached | Mouse status | Verified by |
|---|---|---|---|
| Title: New Game / Continue | cold start, START | mouse (`title_screen.c`) | `--click 1300:90,127` starts the new game; `title_sequence_mouse` goes from a cold boot to the title and starts the new game with clicks only; `save_mouse` clicks Continue and compares with the pad |
| Boot screens before the title: "Presented by Enix America" text, copyright text, logo / castle scenes | cold start | mouse: a left or right click anywhere. The publisher text (`10:96C8`) has no button handling in the game, only a fixed 300 frame hold (`10:96EB`, Y counts down); the click sets Y to 1. The copyright text (`07:8166`) and the scenes (`05:B17F`, once per frame while `$1F02` is not `$FFFF`) end on a new button press (`$A9`); the click takes the same exits (`07:8172`, `05:AD4F`). A click is one frame, so it is remembered (`skipping`) and the following screens end the same way until the title menu runs (`title_screen.c`, new) | `title_sequence_mouse`: with `--click` only, `05:AD4F` runs before frame 600 (without clicks it is not reached by 600) and the title words are on screen |
| Story scroll (attract screens: idle on the title, "OGRE BATTLE SAGA / Episode Five", Tarot cards, the "Imperial Year 24" text) | the title idle timer, about 4000 frames after cold start | mouse: a left or right click anywhere. The scenes end on a held A / X / L / R / B / Y / Select / Start (`07:E0E9`, `$A7`, `$A8` & `$F0`); the click takes the same exit (`07:E169`, SEC, RTL), then the castle scene ends the same way and the title comes back (`title_screen.c`, new) | `title_sequence_mouse`: click during the story, title words back about 500 frames later |
| New-game speech (Warren) | New Game | mouse: click = next page (`prompts.c`, `04:E97C`, new) | clicks at 40 frame spacing reach the name entry |
| Name entry grid, END, delete | Warren's speech | mouse (`name_entry.c`); END now also works when clicking its right half (new) | `--click 20:46,92`, `40:196,140` types A and reaches "Is the name OK?" |
| "Is the name OK?" Yes / No, sex choice | name entry | mouse (`text_engine.c`); the box position was stale on this screen, now taken from the sprite grid (new) | hover moves the arrow, `--click 100:60,191` accepts and reaches "Please tell me your sex" |
| Tarot questions (choice lists, card reveal pages) | new game | mouse (`text_engine.c`, `prompts.c`) | a click-only run from the name entry reaches the world map |
| Tarot card pick (fan of 16 cards) | new game, last question | mouse: hover points at a card, click takes it (`tarot_deck.c`, new) | from a state at the deck: `--click 10:100,50` (text), `--click 60:100,50` (pick), one more click, then the Hierophant page shows |
| World-map scroll: cursor, stage select | after the tarot, or from `worldmap.state` | mouse: hover moves the hand and shows the label, click on a location starts the stage, click elsewhere does nothing, right click opens the menu, pointer left or right of the map scrolls it (`scroll_map.c`, new) | `worldmap.state` + `--click 20:196,104` shows SCENE 1 and then the stage-0 map |
| World-map scroll menu (EDIT UNITS / OPTIONS / DATA) | right click on the scroll | mouse (`icon_rows.c`) | `--click 5:125,105` opens OPTIONS, `5:143,105` opens DATA (SAVE / LOAD), `5:109,105` opens the army screen; `save_mouse` (DATA) |
| OPTIONS screen (world map, `04:AE41`) | scroll menu | mouse (`options_screen.c`): hover highlights a row, click on a value box sets it, right click goes back | `options_mouse`: every value box of the five rows chosen by click gives the same option bytes (`$1659`-`$165D`) as the pad, leaving ends with the same WRAM and picture, right click equals B |
| OPTIONS panel (stage map, `06:BBF7`) | stage map: right click (X menu), fifth icon | mouse (`options_screen.c`): hover highlights a row, click on a value box sets it, right click goes back to the X menu | `stage_options_mouse` (stage-0 map from a cold boot with clicks): every value box of the five rows gives the same option bytes (`$1659`-`$165D`) as the pad, hover equals UP / DOWN, leaving ends with the same picture and WRAM apart from the live map's scratch bytes (`STAGE_BUSY` in `tests/mouse_pad.py`), right click equals B |
| DATA: SAVE / LOAD row and slot column | scroll menu, DATA | mouse (`icon_rows.c`, `04:B169`, `04:B30B`), right click goes back | `save_mouse`: save and load by clicks equal the pad, right click equals B |
| DATA LOAD: three slot boxes | title, Continue | mouse (`save_slots.c`, `04:B905`), right click goes back | `save_mouse`: the loaded WRAM equals the pad load, right click equals B |
| Scene card ("SCENE 1 Beginning") | stage start | no input (advances by itself) | `worldmap.state` run, no input needed to reach the stage map |
| Stage map, map menus, battle command bar, shops, unit screens, status, formation, items | stages | mouse (see README table) | earlier milestones, `stage0-start.state` |
| Dialogue pages and "next page" boxes | any | mouse (`prompts.c`) | click-only runs above |
| Music Mode (hidden sound test) | name entry: type `MUSIC/ON` (8 characters, grid has `/`), END, Yes; `tools/late_states.py music` | mouse: click on the song box plays the song (B), wheel up/down = previous/next line, right click stops the music (A) (`music_mode.c`, new, `04:E8D9`). The game has no exit | `music.state` + `--click 10:128,92,d --click 30:128,92` shows "04 OLD MAN'S PRAYER" and calls the sound loader `0C:8062`; a click outside the box does nothing |
| Ending scene pages (one of 13, `docs/CAMPAIGN.md` section 4) | stage 29 cleared; `tools/late_states.py ending` (name `FIRESEAL`, boss slots forced empty) | no input: the pages advance by a timer. Pad mashing and clicks leave the run unchanged (`05:C897` is reached at frame 18440 either way) | per-frame `--hash` of `ending.state` with 40 frames of left, right and middle clicks equals the run without clicks |
| "Congratulations" stage-clear screen (bonus money) | stage clear, same route | no input: timer driven (`05:A4D5` at 15658, ending script `05:C132` at 16862 with no input, clicks or pad) | same method |
| Credits (staff roll) and copyright screen | after the ending script (`05:C832`) | no input: timer driven | per-frame `--hash` of `credits.state`, 3000 frames, with and without clicks: identical |
| Last screen ("Chaos Frame / Conquest", Tarot card) | after the copyright screen, about 12000 frames after the credits start | no input: the game waits forever here (no reset in 100000 frames; A, B, START, X, Y, SELECT held for 60 frames do nothing). Reset the console to leave. The loop is `05:A4AB` (wait one frame via `05:A898`, repeat); a left click requests a soft reset (CPU, PPU, APU, timing restart at the reset vector; WRAM and the save file kept), which runs the boot screens and the title again (`src/game/final_screen.c`) | `final.state`: right and middle clicks leave the per-frame hash unchanged; a left click reaches the title setup `05:AD4F` again (CTest `final_screen`) |
| Stages 0 and 1 played to their stage clears, then on to the stage-2 map (stages 2 to 4 to their clears: CTests `stage2_clear_mouse`, `stage3_clear_mouse` and `stage4_clear_mouse`, the last with strengthened units, see "Playing a stage by mouse") | `tools/stage_route.py` (cold boot, 146500 frames, `--click` only; CTest `stage_clear_mouse`) | mouse: unit window (MOVE icon), march destination on the map, "unit / town" choice box, town and temple scripts, Warren's boss meetings, the battle, the stage clear, DATA SAVE, the stage selection and, in stage 1, DEPLOY UNIT, battles and the boss (see "Playing a stage by mouse"). Fixed on the way: the town info plaque (`05:CE48`, `prompts.c`, new) closes on a click; the "Do you wish to pull a card?" / "keep this card?" boxes took clicks at the wrong place (`text_engine.c`: rows of a box drawn over the zoomed-in town count from the scene's text origin); the map cursor now registers its click target owner (`world_map.c`) | the run reaches `05:B801` (town) 3 times, `05:B881` (boss meeting) 4 times, `05:B8A6` (after the battle round) and `05:A4D5` (Congratulations) twice; the test also checks a screenshot of both Congratulations screens (orange text pixels), the unit window on a screenshot of the stage-1 map, and at the end `$15FC` = 2, `$1723` = 1 and `$1724` = 1. Screens checked by eye on screenshots: unit window, march, town plaque, "You liberated", card questions, Warren's pages, Lans (`Lans:My name is Lans...`), the battle, bonus money |
| Army management (shop, items, use and dispose item, equipment, status, formation, stock, class change) | `tools/army_route.py` (cold boot as name `FIRESEAL`, stage 29 map, `--click` only; CTest `army_mouse`). The start state carries one preparation, see below | mouse: the unit on the stage map -> unit window -> a character (the unit info page, `02:D293`, waits at `02:EC3B` / `02:EC3E` and now closes on a click: before, the page never closed and the route stopped there; `prompts.c`) -> BUY ITEM (CURE, amount: wheel up twice with the pointer off the digits, click, "OK?") -> X menu (right click) -> ITEMS -> EQUIP ITEM (SONIC, then DURANDAL: the game swaps) -> SELL ITEM (CURE); USE ITEM and DISPOSE ITEM, see "Army management by mouse only" -> EDIT UNITS (army screen: 8 icons from x=63 here, VIEW STATUS, REMOVE CHARACTER, FORMATION, CHANGE CLASS, CHANGE LEADER, ERASE CHARACTER) | the route is checked in the game's RAM at checkpoint frames: money `$1578` (24 bit) -1200 (3 CURE bought with the wheel, pad path checked equal) / +200, item list `$157E` (id, count), equipment list `$F5BC` (SONIC then DURANDAL), stock list `$0F35..` +1 (REMOVE CHARACTER), leader flag `$08FA..` bit 7 moves (CHANGE LEADER), unit member order `$0E82..` changes (FORMATION), one character gone (ERASE CHARACTER), one class id of `$085A..` changes (Maleena MONK 26 -> CLERIC 24), and a routine hit: `02:D293` opens the info page, `02:EC3B` waits about 60 frames, then stops (the click). Shop price 400 / sell price 200 / 5 buy items (CURE, HEAL, BELL, REVIVE, SUMMONS) are the game's own |
| Stage-map unit window: TACTICS, EDIT (formation, erase, class change), status cards, header | stage map: click a unit | mouse (`widget_menu.c`, `prompts.c`) | `unit_window_mouse` (stage-0 map from a cold boot), see "The unit window of the stage map" |
| Stage-map window of an enemy unit and its members' status cards | stage map: click an enemy unit | mouse (`world_map.c`, `widget_menu.c`, `prompts.c`) | `enemy_window_mouse` (stage-29 map from a cold boot), see "The window of an enemy unit" |
| Town event, temple, recruit screens (stage 0) | the route above: Warren, the two liberated places (cards, tutorials), the hidden Walled City of Zeltenia (Lans, `recruit 01`) | mouse (the pages and yes/no lists use the generic text hooks) | same run |
| Event screens of stages 1-29, by opcode (`docs/EVENTS.md`; OGRE-74). The screens that take input are the four rows below; every other opcode shows no screen that waits (flags, branches, Goth, Chaos Frame, alignment, `take_item`, pictures and their fades, `hide_*`, `set_unit_sprite`, the music and `nop`s) | scripts of all stages | see the rows | the opcode list and use counts come from the exported listing (`events.txt`) |
| Dialogue page (`say`, `say_ext`, opcodes `>= $60`, 05:BF93) | every stage | mouse: text window wait `00:DBB5` / `00:E73C` (`prompts.c`); stage 0 plays it in every script | `stage_clear_mouse`, and `event_screens_mouse` (markers 1, 2) |
| Question (`ask`, `ask_retry`, 05:C005; 113 + 5 uses, the string is the question, YES / NO list) | stages 0-29 | mouse: the list takes hover and click (`text_engine.c`); `ask_retry` repeats until the answer is not negative, so a click on YES or NO ends it | `stage_clear_mouse` (`ask 0C`); `event_screens_mouse`: `ask_retry 0C` answered YES (branch of `if_choice_zero`) and `ask 0C` answered NO (`if_choice_nonzero`) from a cold boot |
| Item window ("You got a ..."; `give_item`, `give_item_99`, `find_random_item` on success; 05:BAAC, 117 + 1 + 68 uses) | stages 1-29 (stage 0 has one `find_random_item`, no `give_item`) | mouse: the message-window wait `00:DE13` (`prompts.c`), a left or right click closes it. It needed no new hook | `event_screens_mouse`: `give_item 6A` window closed by a click, the next line follows, `$157E` = `6A 01`. The `find_random_item` roll fails with the seed of the run, so only its window code (the same as `give_item`) is covered, not its text |
| Recruit (`recruit`, 05:BF84, 21 uses) | stages 0-29 | no screen of its own: a sound, then dialogue pages (`say`) and the question rows above | `stage_clear_mouse` (`recruit 01`, Lans) |
| Recruit command (third icon of the unit window of a unit on a city, id `0C` built at `02:80E9`; class list `02:880D`, list builder `02:894E`; OGRE-195) | stages 1-29 (never the first unit, never stage 0) | mouse: the game's own widgets (icon bar, class list, message, YES / NO, unit panel place); refusals "No more characters" (full unit) and "not enough money" | CTests `recruit_yes_mouse`, `recruit_full_mouse`, `recruit_poor_mouse`, `recruit_back_*_mouse`, `recruit_multi_mouse`, `recruit_big_mouse`, `recruit_big_right_mouse`, `recruit_big_one_mouse` (section "The Recruit command of the unit window by mouse") |
| Scene, battle, ending (`begin_battle`, `scene_begin`, `credits`, `scene_end`, `special` scripts) | stage fights and the 13 endings | no input: timer driven or the automatic battle (see the ending, credits and last-screen rows above) | `late_states`, `stage_clear_mouse` |

## Stages 9-29 audit (OGRE-196)

Owner decision 2026-12-10: no full per-stage mouse routes after stage 8. This section lists what stages 9-29 can show that
needs input, and which test covers it. Method: every script that a stage 9-29 entry (`stage_start`, `stage_script2`, `town`,
`list2`) can reach in the exported listing (`events.txt`, `docs/EVENTS.md`) was walked, and the towns of the stage come from
`data/base/tables/cities.tsv`. CTest `late_events_mouse` (`tests/run_late_events_check.py`) repeats the opcode part from
the install: the only opcodes that wait for input in these scripts are `say`, `ask` / `ask_retry` and `give_item` /
`give_item_99` / `find_random_item`, and `scene_begin` / `credits` / `scene_end` are reached only from `special` (the
endings, no input). Every `ask` has the same YES / NO list (`05:C005`, `00:DC79`; code read), only the question string differs.

| Input screen found | Where | Coverage |
|---|---|---|
| Dialogue page (`say`) | every stage | `stage_clear_mouse`, `event_screens_mouse` |
| Question, YES / NO (`ask`, `ask_retry`): 68 + 5 uses in stages 9-29 (stage 22 and 29 have none) | towns, boss meetings (`stage_script2` of stage 9 asks twice) | `event_screens_mouse` (both opcodes, YES and NO), `stage6_boss_yes_mouse` (boss question) |
| Item window (`give_item`, `give_item_99`, `find_random_item`) | every stage | `event_screens_mouse` |
| Recruit (`recruit`, 12 uses) | stages 9, 11, 12, 13, 15, 16, 25-28 | no screen of its own (sound, then pages and questions above); the Recruit command is a separate item |
| `begin_battle` + `set_unit_sprite` + branch on the Lord's sprite (one use, stage 24 boss script after the first round) | stage 24 | `late_events_mouse`: the same script shape at a stage-0 temple, pages closed by clicks equal the pad (pages 1, 3, 4, the branch picked by the Lord's sprite) |
| Scenes without input: wide pictures, `end_remove_unit`, fades, the endings (13), credits, last screen | stages 21 and 24, 29 and `special` | no input; `ending`, `credits`, `final` rows above, `final_screen` |
| Stage map screens (unit window, march, fights, battle command bar, tarot cards at towns, shops, temples, army screens, save) | all stages | the tests of stages 0-8 above; the code does not depend on the stage |
| World-map stage select, secret stages 25-28 (conditional links) | after stage 24 / Chaos Gate | `scroll_map.c` selects by object, not by stage; link rules in `docs/CAMPAIGN.md` section 3 |

Per stage (script-level counts from the walk; a script reached from two entries counts twice). Towns = rows of `cities.tsv`
with a town type (every stage has one shop, ids 1-28, five items each, the same screen as in stages 0-8).

| Stage | Towns | Questions | Item windows | Recruits | Other flows |
|---|---|---|---|---|---|
| 9 | 11 | 10 | 9 | 2 | - |
| 10 | 9 | 5 | 6 | 0 | - |
| 11 | 10 | 3 | 5 | 1 | - |
| 12 | 7 | 5 | 7 | 1 | - |
| 13 | 11 | 8 | 12 | 2 | - |
| 14 | 14 | 1 | 8 | 0 | - |
| 15 | 13 | 5 | 2 | 1 | - |
| 16 | 8 | 1 | 4 | 1 | - |
| 17 | 8 | 8 | 20 | 0 | - |
| 18 | 15 | 2 | 3 | 0 | - |
| 19 | 8 | 2 | 9 | 0 | - |
| 20 | 12 | 1 | 7 | 0 | - |
| 21 | 9 | 3 | 7 | 0 | - |
| 22 | 9 | 0 | 3 | 0 | - |
| 23 | 15 | 2 | 5 | 0 | - |
| 24 | 16 | 1 | 9 | 0 | begin_battle, set_unit_sprite, wide picture |
| 25 | 15 | 3 | 8 | 1 | - |
| 26 | 6 | 4 | 4 | 1 | - |
| 27 | 9 | 5 | 10 | 1 | - |
| 28 | 9 | 2 | 10 | 1 | - |
| 29 | 9 | 0 | 2 | 0 | - |

Town types 0-7 all occur in stages 0-8 as well (`cities.tsv`); nothing in stages 9-29 is a new kind of place. Stage-specific
map rules (flyer-only or walled areas, stage 6) were done in stages 6-8; stages 9-29 add none that change the screens.

### Not covered: where each line stands

| Line (topic) | State |
|---|---|
| Stage 3 and 4: other towns, shops, temples, other cards, NO to a card | same hooks as the covered ones (generic text list, town plaque, shop and temple screens); not a mouse gap. Shops and temples have follow-up items OGRE-198 and OGRE-199 |
| Boss with the army of the earlier routes, a third unit, fights of two units, neutral fights, units of two members, other large monsters | the fight screens are the generic fight / battle command bar hooks; the unit window of a unit of 2 or 5 members is covered by `five7_window_mouse`, `three7_window_mouse`; not a mouse gap |
| Tactics other than STRONG, TAROT CARD, RETREAT, ANIMATION commands, ANIMATION OFF look | covered by `battle_menu_mouse` (OGRE-197, "Opening the battle command bar by mouse" below) |
| Shops: selling, equipping, other items and amounts, other shops | covered, see "Shop and item flows by mouse" (OGRE-198) below |
| Shop of a town that is not liberated | reason, not a gap (OGRE-202): the game never offers it. The unit window's icon builder asks `05:D092` (through `02:FD30`) for the town under the unit; it answers 1 (city, BUY ITEM / SELL ITEM) or 2 (temple) only when the owner flag `$1C4D + 2 * town` (`$1C75 + 2 * town` for a temple) equals the unit's side (0 = player), else 0. Arrival liberates first (flag 1 -> 0, `town_*` CTests). CTest `shop_unliberated_refused`; see "Shop and item flows by mouse" |
| Temples after stage 0, other temple services | reason, not a gap (OGRE-199): a temple is map tile 25, `05:D092` returns 2 for it, and the only temple service in the unit window is REVIVE CHARACTER, covered by OGRE-171 and follow-ups ("Reviving a dead character at a temple by mouse" below); a temple on a later stage runs the same code |
| A flyer class entering the army by clicks (the class is poked) | class change by mouse is covered (`army_mouse`, `class_change` rows); which class a recruit has is data, not a mouse input. Reason, not a gap |
| Stage 6 flyer not reaching the castle; shorter routes; pad reference runs of stages 6-8 fights | route search and timing only, not screens; the comparison with the pad of the screens is in OGRE-177 / 193 / 191 |
| Stage 9 and later | this section |
| `$7E:F93E` fight setup, how a plan changes targets | the battle is the game's own automatic code; no input after the command bar |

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

## Playing a stage by mouse

`tools/stage_route.py` is the click list of a whole stage-0 run: title, new game, name `A`, the tarot questions and card, the
world map, the stage-0 map (march, two liberated places, Warren four times, the hidden Walled City of Zeltenia, the boss
battle), the stage-clear screen, then stages 1 to 5 to their clears (tables below; stages 4 and 5 with strengthened units, not part of the cold-boot run). It prints the `--click` arguments of one cold-boot run (`tools/stage_route.py`), or runs headless and counts the
checkpoints (`tools/stage_route.py <ogre> <install>`).

From the stage-0 clear to the stage-1 map (OGRE-148), every screen on the way. All of it uses hooks that already existed:

| Screen, in order | Mouse status | Route step (frame: x,y) |
|---|---|---|
| "Congratulations" (bonus money) | no input, timer driven | none |
| DATA SAVE (three slot boxes; the game waits here) | mouse (`save_slots.c`, `04:B905`): left click saves to that slot and goes on, right click goes on without saving | `78400:128,130` (slot 1) |
| World-map scroll with the menu row open | mouse (`icon_rows.c`, `scroll_map.c`): right click closes the menu row | `79000:128,100,r` |
| World-map scroll, newly opened stage 1 (Sharom) | mouse (`scroll_map.c`): hover shows the label, click starts the stage | `79200:200,122` |
| Scene card ("SCENE 2 Rally") | no input, advances by itself | none |
| Stage-1 map (no opening dialogue) | mouse (`world_map.c`): click on the headquarters, where the unit stands | `81000:128,106` |
| "unit / town" choice box | mouse: unit icon | `81200:118,121` |
| Unit window (MOVE and the other icons) | mouse | see the next table |

Stage 1 to its clear (OGRE-149), cleared at `05:A4D5` frame 141747. Again only existing hooks were needed. "Run" means
`stage_clear_mouse` passes through the screen (a lost click would stop the route before the clear); the screens were
also checked by eye on screenshots while the route was written.

| Screen, in order | Mouse status | Route step | Verified by |
|---|---|---|---|
| Map menu row (right click on the map): DEPLOY UNIT icon | mouse (`widget_menu.c`): click the icon; right click closes the row | `128,100,r`, `86,118` | run |
| Unit list of DEPLOY UNIT | mouse (`text_engine.c`): click a line | `110,28` | run |
| "It will cost N Goth to deploy this Unit." and "Do you wish to deploy this Unit?" | mouse: page click, YES / NO | `128,100`, `64,175` | run |
| Destination flag of the new unit (the menu row comes back after it) | mouse (`world_map.c`): click on the map | `128,106` (guard), `133,65` | run |
| "Do you wish to return LANS's unit to the base?" (destination = headquarters) | mouse: NO. This box sits lower than the town questions | `91,191` | run |
| "... has finished moving." / "... has met with the enemy!" | mouse: page click | periodic `90,175` | run |
| "unit / unit / town" choice box (two units on the headquarters) | mouse: first icon = the leader's unit | `112,121` | run |
| Unit window, MOVE, terrain plaque, edge scroll, destination | mouse | `109,118`, `105,60`, hovers, `133,65` | run, unit-window screenshot |
| Automatic battles | no input (`battle_menu.c` offers the command bar, unused here) | none | `05:B8A6`, run |
| Boss talk of stage 1 (dialogue pages, event script) | mouse (`prompts.c`) | periodic `90,175` | run |
| "Congratulations" | no input | none | `05:A4D5` twice, screenshot |
| DATA SAVE, world-map menu row, stage 2 ("Sharom District") on the scroll | mouse (`save_slots.c`, `scroll_map.c`) | `128,130`, `128,100,r`, `184,132` | run, `$15FC` = 2 |
| Scene card ("SCENE 3 Revolution") and the stage-2 map | no input / not played | none | `$15FC` = 2 |

Stage 1 needs a unit at the headquarters: an undefended one is taken by the enemy ("The Rebel Base was taken by the
Empire!") and the game goes back to the world map with the stage not cleared.

Stage 2 to its clear (OGRE-152), `ROUTE2` of `tools/stage_route.py`. Its frames count from the stage-2 map (cold-boot
frame 146500); the clear is at `05:A4D5`, frame 68735. CTest `stage2_clear_mouse` starts from the save state of that map
that `stage_clear_mouse` writes into the build directory, so it needs `stage_clear_mouse` to run first (CTest fixture
`stage2_map`; `ctest -R stage2_clear` runs both). The Lord's unit stays at the headquarters. Six units go to the enemy
headquarters. The army wears down on the way: a first try without tarot cards (the
Lord's unit and five others attacking) was lost.

| Screen, in order | Mouse status | Route step | Verified by |
|---|---|---|---|
| Map menu row, DEPLOY UNIT, unit list, cost page, "Deploy this Unit?" (six times: LANS, WARREN, PLUM, PAD, HOLLINE, BRUNO) | mouse, existing hooks (as in stage 1) | `128,100,r`, `86,118`, `110,28`, `128,100`, `64,175` | run |
| Destination of the first unit: edge scroll to the south-west, click on the enemy headquarters | mouse (`world_map.c`) | hovers `2,100`, `128,222`; `128,100` | run |
| Message pages ("has met with the enemy!", "has finished moving") | mouse (`prompts.c`) | `90,175`, `91,191` | run |
| Fight: opening the command bar | **fixed** (`battle_menu.c`, second wait state `03:8828`) | `200,200,r` | pad comparison |
| Command bar: TACTICS and the list (LEADER), TAROT CARD and the card list | mouse, existing hooks | `120,118`, `48,60`, `104,118`, `80,36` | run; card list and every TACTICS plan: pad comparison |
| The picked tarot card (use / back) | **fixed** (`prompts.c`, `03:CE51`) | `80,36`; right click = back | pad comparison |
| "Congratulations" | no input | none | `05:A4D5`, screenshot |
| DATA SAVE, world-map menu row | mouse (`save_slots.c`, `scroll_map.c`) | `128,130`, `128,100,r` | run, `$1725` = 1 |

Stage 2 ends on the world map (`$15FC` = 2, `$1725` = 1). The ANIMATION icon (OGRE-154) and the RETREAT icon (OGRE-155)
were checked later (below).

Stage 3 (Pogrom Forest) to its clear (OGRE-153), `ROUTE3` of `tools/stage_route.py`. Its frames count from the world map
after stage 2; the clear is at `05:A4D5`, frame 58074. CTest `stage3_clear_mouse` starts from the save state of that map
that `stage2_clear_mouse` writes (fixture `stage3_map`; `ctest -R stage3_clear` runs all three). Only existing hooks were
needed.

| Screen, in order | Mouse status | Route step | Verified by |
|---|---|---|---|
| World-map scroll: stage 3, then the "SCENE 4 Advance" card | mouse (`scroll_map.c`); the card needs no input | `150,124` | run |
| DEPLOY UNIT seven times, every unit to the enemy headquarters (TINKER, LANS, WARREN, HOLLINE, PLUM, BRUNO, PAD); the unit list line picks the unit | mouse, existing hooks | `86,118`, `110,y` (`128,122`), `128,100`, `64,175`, `150,108` | run |
| Message pages | mouse (`prompts.c`) | `90,175` | run |
| Fight: command bar, TACTICS, LEADER, close the bar | mouse (`battle_menu.c`) | `200,200,r`, `120,118`, `48,60`, `200,200,r` | run |
| "Congratulations", DATA SAVE, world-map menu row | as in stage 2 | `128,130`, `128,100,r` | run, `$1726` = 1 |

What made stage 3 winnable:

- The boss stands in the back row behind three monsters. Many attacks reach only the front row, and the default tactic
  spreads the others. With LEADER (target stance 2, `docs/BATTLE.md` 10) every attack that can reach the boss takes it.
- The stage-2 route leaves the army at level 2 or 3. No change to the army or to the earlier routes was needed.
- The result depends on the frame of every click. The clicks were found by trying variations of the deployment order and
  start frame; from the same start, between none of 28 and one in three cleared the stage. A change to any earlier click usually means searching again.
- The unit window on the stage map also has TACTICS (see "The unit window of the stage map"). The route sets the tactic in the fights instead.

A stage-3 town and a tarot card (OGRE-164). The clear route visits no town, so CTest `stage3_town_mouse`
(`tests/run_town_check.py ... stage3`, fixture `stage3_map`) branches off it: TINKER's unit is deployed as in `ROUTE3`, the
map is scrolled south and the click goes to the Trade City LOLAIMA (town 3) instead. A state saved when the march starts
is then played once by mouse and once by pad. Only existing hooks were needed.

| Screen, in order | Mouse input |
|---|---|
| "You liberated the Trade City LOLAIMA!" | click |
| "Do you wish to pull a card?", the card and its effect, "Do you wish to keep this card?" | YES `64,175`, clicks on the pages, YES |
| The town's rumour, "TINKER's Unit has finished moving", "A's unit has met with the enemy!" | clicks |
| Fight of the Lord's unit at the headquarters: command bar, TAROT CARD | `200,200,r`, `104,118` |
| Card list: third line, the picked card, use | hover and click `80,60`, click |

Every screen is the same in both runs. After the liberation, with the card kept and after the card is used, WRAM is the
same apart from pad registers, stack and scratch bytes and the sound count. The town's flag `$1C4D + 2 * town` goes
from 1 to 0. The card stock `$0DBE` (15 card ids, `$FF` = empty) gains the pulled card and loses the used one. The pad
closes the rumour page two frames before the click (one frame elsewhere); with one, the enemy units march a few pixels
apart afterwards.

NO to the card questions (OGRE-170). CTests `stage3_town_nopull_mouse` and `stage3_town_nokeep_mouse`
(`tests/run_town_check.py ... stage3 nopull|nokeep`, same state as above) branch from the same march: NO to "Do you wish to
pull a card?", or YES to pull and NO to "Do you wish to keep this card?". NO is the right-hand entry of the list
(mouse `90,175`, hover then click; pad RIGHT, A). The flow runs to "TINKER's Unit has finished moving" and a bit after. Every
screen is the same in both runs, and WRAM is the same apart from pad registers, stack and scratch bytes and the sound
count. The town's flag goes from 1 to 0 and the card stock `$0DBE` is unchanged in both branches (the pulled card is
not kept). Only existing hooks were needed.

The destination click on LOLAIMA against the pad (OGRE-181). CTest `stage3_town_dest_mouse`
(`tests/run_town_check.py ... stage3 dest`, same state as above) saves a state 365 frames before the march, with TINKER's unit
deployed, the map scrolled south and the destination still to choose. The mouse clicks `149,121` (frame 25); the pad holds
RIGHT then DOWN from frame 4 (12 and 6 frames, ending on the cursor position the click gives, 722,366 in `$14E2/$14E4`)
 and presses A (frames 24 to 26). The menu row is then closed: right click at the cursor (frame 265) against B (frames 265
to 266). Both runs then play the flow above, the liberation, both card questions and the used card; every screen and the
WRAM at "destination set" and after the card is used are the same apart from the usual ignored bytes. Differences left
between the destination and the next fight, so ignored there: the widget focus `$0474`, `$0476`, `$04F0` and its table
`$0500..$0507` (the right click leaves another focus than B) and the frame counts `$0A` and `$14E9`, one apart on the liberation
page. No start frame or hold length of the pad found in a search of about 150 variants made the counts equal. The pad's start
frame (4) and B frames matter: other values gave other screens ("A's unit has met with the enemy!") or more WRAM. A right
click elsewhere (200,200) moves the map cursor, so it is done at the cursor. Only existing hooks were needed.

Not covered on stage 3: other towns, shops and temples, other cards, and the stage clear after this branch. Stage 4 has no NO branch.

Stage 4 (Lake Jannenia) to its clear (OGRE-159), `ROUTE4` of `tools/stage_route.py`. Its frames count from the world map
after stage 3; the clear is at `05:A4D5`, frame 29880. CTest `stage4_clear_mouse` (`tests/run_stage4_clear_check.py`)
starts from the save state of that map that `stage3_clear_mouse` writes (fixture `stage4_map`; `ctest -R stage4_clear`
runs the whole chain). Only existing hooks were needed.

**Not a fair fight: the army is strengthened by a test-only write.** All input is clicks, but at frame 1 the test pokes
(`STAGE4_POKES`) HP and maximum HP to 999 (`$099A`, `$0ADA`) and strength, agility and intelligence to 250 (`$F24C`,
`$F2EC`, `$F38C`) of roster ids 0-9, the Lord's and LANS's units. The stage clock, the enemies and the clear flags are
not written. The army of the earlier routes reaches the boss only at night, where its hits do 1 to 7 damage (found with
`--trace-damage`), and waiting for daylight lost too many units. The route shows that every screen of stage 4 on the way
takes the mouse, not that the stage can be won with that army. Later stage routes may do the same; the earlier routes
poke nothing in their clears.

| Screen, in order | Mouse status | Route step | Verified by |
|---|---|---|---|
| World-map scroll: stage 4, then the "SCENE 5 Advance" card | mouse (`scroll_map.c`); the card needs no input | `188,142` | run |
| DEPLOY UNIT: LANS's unit, "Move?" yes | mouse, existing hooks | `86,118`, `110,28`, `128,100`, `64,175` | run |
| Destination: scroll east and north to the enemy headquarters | mouse: border hover (`world_map.c`) | hover `253,100`, `128,2`, `128,112`, click `151,85` | run |
| Message pages and windows of the march, the fights and the boss; the fights run by themselves | mouse (`prompts.c`) | `90,175` | run |
| "Congratulations", DATA SAVE, world-map menu row | as in stage 2 | `128,130`, `128,100,r` | run, `$1727` = 1 |

The clicks were found with a script that played the route in pieces from save states, logged which hook was waiting
(a temporary print in `hook_find`, not in the tree) and added a click for each message window that stayed open. The
frames depend on the pokes and on every earlier click.

A stage-4 town and a tarot card (OGRE-168). CTest `stage4_town_mouse` (`tests/run_town_check.py ... stage4`, fixture
`stage4_map`) branches off `ROUTE4`: LANS's unit is deployed with the same pokes (`STAGE4_POKES`, own units only), the
map is scrolled east and a little north, and the click goes to the Free City ANTALYA (town 5). The march and its fights
are played by clicks. A state saved at frame 13700, after the last of those fights, is then played once by mouse and once
by pad. Only existing hooks were needed.

| Screen, in order | Mouse input |
|---|---|
| "You liberated the Free City ANTALYA!" | click |
| "Do you wish to pull a card?", the card (DEATH) and its effect, "Do you wish to keep this card?" | YES `64,175`, clicks on the pages, YES |
| Seven pages of Sirius, "LANS's Unit has finished moving", "LANS's unit has met with the enemy!" | clicks |
| Fight of LANS's unit at the town: command bar, TAROT CARD | `200,200,r`, `104,118` |
| Card list: second line (the pulled card), the picked card, use | hover and click `80,48`, click |

The comparisons are those of the stage-3 town. The town's flag goes from 1 to 0 and the card stock gains DEATH and loses
it again. The pad moves down the card list three frames before the click's hover (one frame elsewhere); with one, the
screens are the same but the frame counts `$0A`, `$14E9` and `$165F` end apart on the map after the fight.

Two units on the stage-4 map (OGRE-169). CTest `stage4_two_units_mouse` (`tests/run_two_units_check.py`, fixture
`stage4_map`) deploys LANS's unit and sends it to ANTALYA as above (`STAGE4_POKES`, own units only), saves a state at
frame 4300 of that run while it marches, and plays a second deployment from it once by mouse and once by pad. Only
existing hooks were needed.

| Screen, in order (frames from the branch state) | Mouse input | Pad |
|---|---|---|
| Map menu row | right click `200,200,r` (frame 100) | X |
| DEPLOY UNIT, first unit of the list (WARREN) | hover and click `86,118`, click `110,28` | A, A |
| "It will cost N Goth to deploy this Unit.", "Do you wish to deploy this Unit?" | `128,100`, YES `64,175` | A, A |
| Destination flag of the new unit | hover and click `155,154` | UP and LEFT held for 20 frames, A |
| Menu row comes back: close it, both units march | right click `200,200,r` | B |

The pad cursor starts at the new unit's base and lands on `155,154` (`$14DE`, `$14E0`) after the 20 frames; the click is
placed there. The two destinations differ (ANTALYA, a spot south of it). Ten screenshots are equal in both runs, and the
WRAM at frames 1250, 2200 and 3000 is equal apart from the pad, stack, scratch and sound bytes of the other tests and
`$18B3`, `$18DD` (two bytes that swing with the march; the two runs differ by two there). The unit region
`$0100-$03FF` changes at the deployment and again while the units march. The march is sensitive to the frame of the
last two inputs: the pad's destination A is held at frames 1104 to 1106 and its B on the menu row at 1299 only (found by
trying every frame; one frame off gave other WRAM and, later, other screens).

The first unit's destination on stage 4 (OGRE-182). CTest `stage4_first_dest_mouse` (`tests/run_first_dest_check.py`,
fixture `stage4_map`) starts the stage and deploys LANS's unit by `--click` only (`STAGE4_POKES`, own units only), picks
MOVE and scrolls to the enemy headquarters, and saves a state at frame 3880 just before the destination is chosen. From
it the mouse hovers and clicks `152,85` and right clicks there at frame 333 (the menu row); the pad holds RIGHT for 14
frames and UP for 15 (the cursor goes from `128,112` to `152,85`, `$14DE`, `$14E0`), then A and B. Only existing hooks were
needed. Eight screenshots (frames 5 to 2990) are equal in both runs. WRAM is equal at frame 300 and, but for the frame
counts `$0A` and `$14E9` that end one or two apart, at 2000 and 3000; the pad, stack, scratch and sound bytes are
ignored as in the other tests. The march is sensitive to the frames of the last two inputs: the pad's A is held at frames
99 to 101 and its B at 333 to 334, the mouse's right click is at 333 (found by trying every frame; with the click at 334
the runs agree to frame 1000 and then part, and one frame off gave other WRAM and, later, other screens). A WRAM dump
also depends on the frame it is taken at: at most frames a few scratch bytes (`$11A`, `$11B`, `$11E`, `$11F`, `$165F`)
differ between the runs, so the test dumps at 300, 2000 and 3000.

Two units on the stage-5 map (OGRE-186). CTest `stage5_second_unit_mouse` (`tests/run_stage5_two_units_check.py`, fixture
`stage5_map`) is the stage-4 test on stage 5. It deploys LANS's unit (`ROUTE5` clicks, `STAGE4_POKES`, own units only),
clicks TALKA (`10,152`, close the menu row at frame 4000), saves a state at frame 4200 while it marches, and plays a
second deployment from it once by mouse and once by pad. Steps and click coordinates are those of the stage-4 table
above (`200,200,r`, `86,118`, `110,28`, `128,100`, `64,175`, destination `155,154`, `200,200,r`); the pad cursor again
lands on `155,154` after UP and LEFT are held for 20 frames. Ten screenshots are equal in both runs. WRAM at frames 1250,
2200 and 3000 is equal apart from the pad, stack, scratch and sound bytes and `$151B`, `$18B3`, `$18DD` (swing with the
march; one or two apart). The unit region `$0100-$03FF` changes at the deployment (96 bytes) and while the units march
(201 bytes): the second unit is out and both units move. Only existing hooks were needed. Timing: the pad's menu-row X
is held at frames 103 to 105 (at 99 to 101 the marching unit's sprite ends in another animation frame than the click's),
the destination A at 1104 to 1106 and the closing B at 1299.
Limits: the units stop at the liberation page of TALKA before frame 3000, so the 3000 dump is compared but shows no further
movement; the second unit's destination is only a spot at `155,154` (no town), and its fights, a third unit and the boss are not covered.

A marching unit's first fight on stage 4 (OGRE-187). CTest `stage4_fight_mouse` (`tests/run_stage4_fight_check.py`,
fixture `stage4_map`) repeats the two-unit deployment of OGRE-169 by mouse and saves a state at frame 1400 of that run
(both units march; LANS's unit meets an enemy about 1000 frames later). From it the mouse and the pad play the fight.
Only existing hooks (`prompts.c`, `battle_menu.c`) were needed.

| Screen, in order (frames from the branch state) | Mouse input | Pad |
|---|---|---|
| "LANS's unit has met with the enemy!" | click `128,100` (frame 1100) | A |
| Command bar | right click `200,200,r` (1500) | A |
| TACTICS, the plan list (opens on LEADER) | hover `120,118`, click (1800) | RIGHT, A |
| STRONG | hover `48,48`, click (2100) | UP, A |
| Bar closed, the fight runs to WINNERS | right click `200,200,r` (2300) | B |
| Result page "You found a "AGI." in the enemy Unit!" | click `128,100` (4200) | A |

Eleven screenshots (frames 1090 to 4600) are equal in both runs. WRAM is equal, with only the pad, stack, scratch and
sound bytes ignored as in the other tests, at the fight start (1390), with the plan set (2200), at WINNERS (3500), at the
result page (4100) and on the map after it (4600). The plan byte `$F902` (`$7E:F901` + unit id 1) goes from 2 (LEADER)
to 1 (STRONG). The pad's A opens the bar only once the fight waits for it: A at frames 1250 and 1300 did nothing, from
1450 on it opened the bar, so the bar opens at 1500 in both runs (the mouse works earlier). No pokes beyond
`STAGE4_POKES` (own units only) in the first part of the run.

Not covered on stage 4: the boss with the army of the earlier routes, tactics other than STRONG, the other fight
commands (TAROT CARD, RETREAT, ANIMATION), fights of the second marching unit, other towns, shops and

A lost fight on stage 4 (OGRE-190). CTest `lost_fight_mouse` (`tests/run_lost_fight_check.py`, fixture `stage4_map`) plays the
branch of `stage4_fight_mouse` (frame 1400 of the two-unit run, same clicks) with no write to memory at all: the army of stage 3
is not strengthened, so LANS's unit (roster ids 5-9, leader id 5) loses to the first enemy unit. Frames count from that state.
Mouse and pad do the same steps as in `stage4_fight_mouse` up to the plan STRONG (bar closed at 2300), then only the pages that
wait for a button: "has met with the enemy!" at 5700, 9700 and 13450 (click `128,100`, pad A). The fight itself needs no input.

The unit has several fights in a row. Its leader (HP at `$09A4`, status byte `$08FF`: 128 alive, 129 dead) falls in the first
one, at about frame 12850; the fight ends at about 13200, a page of the map follows and map control is back at about 13550.
The unit goes on without its leader and meets the next enemy at about 13900. The test checks that the leader is alive at the
fight start and with the plan set, and dead (HP 0, status 129, `$F92A` = 1) at 13000 and 13599 in both runs. Twelve screenshots
and WRAM at 1390, 2200, 13000 and 13599 are equal in both runs apart from the pad registers, `$AB`, the stack, the scratch
bytes of the stage map, the sound count and a few scratch bytes of the fight (`SCRATCH` in the script: `$F0CE-$F0D2`, `$903C`,
`$B03C`, `$92B0`, `$B2B0`), which differ while the screens are the same.

A button in the fight is not a no-op for the pad: A opens the command bar, and a further A picks its first command (a TAROT CARD
was shown at frame 5000). So the pad run presses only at the pages. Limits: only the first fight is played to the end of the
leader's fall; the later fights, the unit's retreat or end, the Lord's death and Game Over, other commands and other stages are
not covered.

A fight of the marching unit on stage 5 (OGRE-188). CTest `stage5_fight_mouse` (`tests/run_stage5_fight_check.py`, fixture
`stage5_map`) deploys LANS's unit and marches it with the `ROUTE5` clicks (`STAGE4_POKES`, own units only) to its first
fight (round start at ROUTE5 frame 6515, after the page "FIGHT IT OUT!" closed at 6015), saves a state at frame 6400
and plays the fight once by mouse and once by pad. Frames count from that state. Mouse: right click `200,200,r` at 200
(the fight keeps the request and opens the command bar at its next wait, about frame 330), hover and click TACTICS
`120,118` (380, 400), hover and click the line WEAK `48,72` (480, 500), right click `200,200,r` at 600 (the bar closes);
the fight then runs to its end by itself. Pad: A at 199 to 201, RIGHT at 375 to 377, A at 399 to 401, DOWN at 450 to 452,
A at 499 to 501, B at 599 to 601. The plan list starts on LEADER, the plan the fight already has, so the test picks the
line below it: the plan byte `$7E:F902` (`$F901` + unit id 1) goes from 2 to 3 in both runs. Six screenshots (fight, bar,
plan list, bar after the pick, fight after, frame 1500) are equal in both runs. WRAM is equal at frames 150 (fight
start), 370 (bar open), 560 (plan picked) and 3500 (fight over, `$F92A` = 1), apart from the pad registers, `$AB`,
the sound count, stack and the scratch bytes of `STAGE_BUSY`. At frame 380 `$57`, `$58`, `$5A` still differ one frame,
so the bar point is 370. A pad A at 316 also opens the bar like the mouse; at 320 to 340 the bar opens at another
wait and the runs part. Only existing hooks were needed.
Limits: a request made after the fight's wait (click at 325) opens the bar later and the clicks then go astray; only the first fight is played, the
other enemies, other commands (TAROT CARD, RETREAT), the boss and neutral fights are not covered on stage 5.

Not covered on stage 4: the boss with the army of the earlier routes, tactics, fights of the two
marching units (the test stops before they meet an enemy), other towns, shops and
temples, NO to either card question, other cards, and the stage clear after this branch.

A stage-5 town and a tarot card (OGRE-183). CTest `stage5_town_mouse` (`tests/run_town_check.py ... stage5`, fixture
`stage5_map`) branches off `ROUTE5`: LANS's unit is deployed as in `ROUTE5` (`86,118` ... `64,175`) with `STAGE4_POKES`
(own units only), and the destination click `10,152` goes to the Self-Ruled City TALKA (town 2) in the view the deployment
leaves: no scroll, the town's pink roof stands at the left edge. The march meets no enemy before the town; the menu row is
closed by `200,200,r` at frame 4000. A state saved at frame 4660, before "You liberated", is played once by mouse and once
by pad. Only existing hooks were needed.

| Screen, in order | Mouse input |
|---|---|
| "You liberated the Self-Ruled City TALKA!" | click `128,100` |
| "Do you wish to pull a card?", the card (DEVIL) and its effect (reputation down), "Do you wish to keep this card?" | YES `64,175`, clicks on the pages, YES |
| Two pages of the rumour about Deneb, "How does the saying go?", "LANS's Unit has finished moving" | clicks |
| An enemy unit comes to the town by itself: "A's unit has met with the enemy!" | click `90,175` |
| Fight at the town: command bar, TAROT CARD | `200,200,r`, `104,118` |
| Card list: second line (the pulled card), the picked card, use | hover and click `80,48`, click |

The comparisons are those of the stage-4 town: screens at 15 steps, WRAM at the liberation page, after the card is kept and
after it is used (apart from the pad registers, stack and scratch bytes and the sound count), and the town's flag (`$1C4D`
+ 2 * 2, 1 to 0) and card stock (`$0DBE`, DEVIL gained then lost). The pad closes the page before "finished moving" two
frames before the click's frame, not one: with one, the enemy unit's position bytes (`$18C7`.., `$18F1`..) end a few
pixels apart with the same screens. Limits: the unit and town were found by trying clicks on the first view (the other
towns of stage 5 were not tried); a right click on the map after the town opens the map menu row, and a click on the unit
there gives the unit window whose bar has no TAROT CARD, so the card is used in the fight the enemy brings.

An item bought at a stage-5 shop (OGRE-185). CTest `stage5_shop_buy_mouse` (`tests/run_shop_check.py`, fixture `stage5_map`). Of
the nine towns of stage 5 only town 3, the Trade City ROSEANHELS, has a shop (`$1C25 + 2 * 3` = 5: CURE 400, HEAL 700, BELL
2000, REVIVE 2000, SUNSHINE 4000). It lies far west of the headquarters. By `--click` only the script deploys LANS's unit as in
`ROUTE5` (with `STAGE4_POKES`, own units only), scrolls west (pointer at the left edge `2,112,h` for 100 frames, then
`128,112,h`), clicks the town `85,198` and plays the liberation as in the stage-5 town test (card YES, keep YES, rumour pages,
the fight the enemy brings to the headquarters, which the game plays by itself). Then it scrolls west again and clicks the unit
on the town `75,197`: the "unit / town" choice box. That state (frame 11950) is played once by mouse and once by pad.

| Screen, in order | Mouse input | Pad |
|---|---|---|
| Choice box: the unit icon | `118,121` | A |
| Unit window, a character (LANS), its info page, the page closes | `103,75` three times | UP, A, A |
| Icon bar, BUY ITEM (the fourth of five icons) | hover, then click `143,118` | DOWN, DOWN, RIGHT x3, A |
| Shop list: CURE | `128,40` | A |
| Amount 01, "That comes to a total of 400 Goth, OK?" Yes, "You got a CURE!" | `66,176`, `64,190`, `128,100` | A, A, A |
| Shop list, unit window closed | right click | B, B |

Checks: the 12 screens are equal in both runs; WRAM at the shop list, after the purchase and on the map is equal apart from
the pad registers, stack and scratch bytes, the sound count and the direct-page scratch `$00..$1F`, `$6F`, `$73`, `$165F` (the
map loop is live, a frame ends at another instruction); the Goth (`$1578`, 24 bit) drops by 400 and the item list (`$157E`)
gains one CURE (165), in both runs, and the purchase stays after the shop closes. No new hook was needed. The pad starts in the
unit window on the icon bar, so it needs UP before a character, and its characters differ from the mouse's: the mouse clicks
the first character (`103,75`) to get the same info page as the pad's.

Not covered here: selling, equipping, other items or amounts and other shops (see "Shop and item flows by mouse", OGRE-198),
the per-frame hashes outside the inputs (not compared here, like the other town tests), and the fight at the headquarters
(played by the game).

Stage 5 (Deneb's Garden) to its clear (OGRE-167), `ROUTE5` of `tools/stage_route.py`. Its frames count from the world
map after stage 4; the clear is at `05:A4D5`, frame 33995. CTest `stage5_clear_mouse` (`tests/run_stage5_clear_check.py`)
starts from the save state of that map that `stage4_clear_mouse` writes (fixture `stage5_map`; `ctest -R stage5_clear`
runs the whole chain). Only existing hooks were needed.

**Not a fair fight either.** The stage-5 run writes no memory, but its start state still holds the stats that
`STAGE4_POKES` raised for stage 4.

| Screen, in order | Mouse status | Route step | Verified by |
|---|---|---|---|
| World-map scroll: stage 5, then the "SCENE 6 Glass Pumpkin" card | mouse (`scroll_map.c`); the card needs no input | `160,162` | run, screenshot |
| DEPLOY UNIT: LANS's unit, cost page, "Deploy this Unit?" yes | mouse, existing hooks | `86,118`, `110,28`, `128,100`, `64,175` | run |
| Destination: scroll south and west to the enemy headquarters | mouse: border hover (`world_map.c`) | hover `2,222`, `128,222`, `128,112`, click `150,125` | run |
| Message pages and windows of the march, the fights and Deneb; the fights run by themselves | mouse (`prompts.c`) | `90,175` | run |
| Deneb's question "Will you forgive me?" | mouse: NO (the box sits lower than the town questions) | `91,191` | run, screenshot |
| "Congratulations", DATA SAVE, world-map menu row | as in stage 2 | `128,130`, `128,100,r` | run, `$1728` = 1 |

YES to Deneb's question (OGRE-173), CTest `stage5_deneb_yes_mouse` (`tests/run_stage5_deneb_check.py`, same fixture
`stage5_map`). A state is saved just before the box (`ROUTE5` clicks, frame 33300). From it the mouse answers YES and the
pad A, and the screens and WRAM match at each step. YES asks a second time, "You'll really forgive me?" (the box sits
higher: YES at `64,178`, the first at `64,191`), then "Thank you!", the "Congratulations! You liberated VALPARINE!" box,
the stage clear (`$1728` = 1) and DATA SAVE. A third run answers NO as `ROUTE5` does; YES and NO leave other words and other
WRAM: `$1271` is 0 after YES and 1 after NO, `$1273`, `$1275` and `$1277` are 1 after YES and 2 after NO. No hook was needed.
Limits: the test stops at DATA SAVE (the slot click is in `stage5_clear_mouse`); the mouse run moves the pointer off the
slots at frame 1500, since the last page click leaves it over slot 2 and the cursor would follow it; the stats from
`STAGE4_POKES` stay; the bonus money after YES is not compared with NO.

Not covered: stage 9 and later (stages 6, 7 and 8 are in the next sections). On stage 5: the boss with the army of the earlier routes, towns other than TALKA, a third marching unit and fights of two marching units (the first unit's first fight and its tactics are covered by `stage5_fight_mouse`).

### The unit window of the stage map

Click a unit of your army on the stage map (with a town under it, the unit icon of the choice box). The window is a widget
menu (`widget_menu.c`): hover focuses, left click confirms, right click is B. CTest `unit_window_mouse`
(`tests/run_unit_window_check.py`, needs `OGRE_TEST_INSTALL`) works the Lord's unit on the stage-0 map by mouse and by
pad from one state. After every step it compares the picture and the WRAM, and a right click with B at every step. All of
it uses hooks that already existed. MOVE is covered by the stage routes above.

| Widget or screen | Mouse input | Result | Verified by |
|---|---|---|---|
| MOVE (first icon) | `111,119` | destination on the map | run (stage routes) |
| TACTICS (second icon): list BEST, STRONG, LEADER, WEAK | `127,119`, then a line `110,62` / `76` / `90` / `104`; right click closes the list | tactic byte `$7E:F901 + unit id`; the list opens on the plan in force | pad comparison, all four plans |
| EDIT (third icon): sub-bar FORMATION, ERASE CHARACTER, CHANGE CLASS | `143,119`; right click closes the sub-bar | sub-bar in the same three places | pad comparison |
| FORMATION: unit panel and new panel | `111,119`, a character on the left, a free place on the right, until the left panel is empty, then "Are you sure?" Yes (`64,175`); right click = B | places of the unit | pad comparison, army data changed |
| ERASE CHARACTER: character, "permanently erased?" | `127,119`, a character, YES / NO (`64,191` / `90,191`); "You cannot erase the Opinion Leader." closes on a click | character gone from the unit | pad comparison, Lord refused, No, Yes |
| CHANGE CLASS: character, class list, "Is that OK?" | `143,119`, a character marked OK, a class line, YES; right click closes the character list. "Sorry! This character cannot become any other class." closes on a click | class `$085A + character` | pad comparison, one refusal, one change |
| Character places of the window: status card | click the character; any click closes the card (`prompts.c`, `02:EC3E`) | none | pad comparison, two characters |
| Header (top left of the window) | `96,48`, each click: unit name, cost, terrain | none | pad comparison, three clicks |

- A refusal in ERASE CHARACTER or CHANGE CLASS, and "No" to the erase question, go back to the sub-bar.
- A right click goes where the pointer is. A pointer moved to another widget first moves the focus, as a d-pad press
  before B would.
- The window of a marching unit has the same three icons (checked by eye, not by the test).
- The stage map is live, so the test leaves out scratch and animation bytes whose value depends on where a frame ends
  (`BUSY` in the test, with the pad registers, the stack and the sound count). Army data, tactics and widgets are compared.

### The window of an enemy unit

Click an enemy unit on the stage map. The window has one place per member: no icon bar and no header. Hover focuses,
a click on a member opens the status card, any click closes the card, and a right click closes the window.
`tests/run_unit_window_check.py` opens a window, works every card and closes it, by mouse and by pad from one state, with
no pokes:

| CTest | Unit | Clicks on |
|---|---|---|
| `enemy_window_mouse` | stage 29, four members | HP gauges |
| `large_window_mouse` | stage 29, three witches and a COCKATRIS (large: it takes two of the five slots) | pictures |
| `boss_window_mouse` | stage 0, the boss alone (card shows `??` for level and HP) | the picture |

Each place is mirrored against your own units' window: the HP gauge is on the left and the picture is right of it. A boss
has no gauge. The click target covers both (`widget_menu.c`, only in the loop `02:C9DE` with `$0473` set). Before
OGRE-165 only the gauge half answered, so a click on a picture did nothing and a boss's card could not be found by sight.

A neutral monster has no window. Only units 0..9 (yours) and 10..19 (enemy) are on the map (`00:B40C`), and `05:9188`
hands a neutral monster straight to the battle as unit `$23`.

An enemy unit is drawn only when one of yours has come near it (bit 7 of `$19F5 + 2 * unit`), so a boss cannot be clicked
before that.

Fixed on the way: the status card of an enemy member took no click, so a mouse player was stuck on it. It has its own
wait loop (`02:EC69`, not the `02:EC3B` loop of your own characters); `prompts.c` now answers a click there with the
game's own A (`02:EC80`) or B (`02:EC7A`) exit.

- The map runs until the click is answered, a few frames after it (`SETTLE_FRAMES`, `world_map.c`). The test therefore
  clicks 5 frames before it presses A.
- The test compares 40 frames after each step. Later, after the window has closed, the two runs have marching enemy units
  one movement step apart (`$18C5`, `$18EF`), because of where a frame ends.
- On the map a right click opens the map menu and B does nothing, so the right click is compared with B only in the window.
- Units of five and of three members on stage 7 (OGRE-179). CTests `five7_window_mouse` and `three7_window_mouse` (kinds
  `five7`, `three7` of `tests/run_unit_window_check.py`, fixture `stage7_map`) cut the stage-7 map from the world map after
  stage 6 with the clicks of ROUTE7 (no pokes) at frame 28000 (unit 14, five members, cursor 131,52) and 34000 (unit 12, three
  members, cursor 88,32), and run the same flow as `enemy_window_mouse`: open by click or A, a status card of every member
  by click or A and back, the right click against B. The focus starts on the right column's lower place of the five-member
  window and on the left place of the three-member one; the d-pad paths are in `KINDS`. Mouse and pad agree at every step.
  No window step failed by mouse, so no hook changed.
- Not covered: units of two members (the only one on a stage-7 map, unit 10 after it lost members, is the boss's, and the
  stage ends in dialogue before the cursor is free; no other stage state was scanned past stage 7), other large monsters
  and other bosses, and fighting the unit. The squad sizes seen on the stage-7 map are 3, 4 and 5.

Tips for writing a route of your own:

- One click per frame at most; an unclaimed click lives 4 more frames (`CLICK_LIFETIME`, `src/ui/ui.c`), so a click during a screen that is not waiting for one is lost.
  Dialogue runs use one click every 30 to 100 frames (`F1-F2/step:x,y`).
- `90,175` is both "next page" on a text page and "NO" on a yes/no list; use it for a run that may end with "Shall I repeat that?".
- A unit that stands on a town gives a small choice box first: unit icon at `118,121`, town icon at `135,121` (the town icon only
  shows the name and population plaque; the town scripts run when a unit arrives).
- Edge scrolling: a hover (`,h`) at the border for 12 to 30 frames moves the map, then hover back to the middle.

## Stage 6, the walled city: why MOVE refuses every destination inside the walls (OGRE-177)

**Answer: case (a), the original game's rule. The pad is refused too.** `tools/stage6_city_probe.py <ogre> <install> <stage6-state>` shows it. State: the world map after stage 5; the probe deploys the first unit with the DEPLOY clicks of ROUTE5 (stage click 131,138; the "Move?" answer at 64,175, frame 3479), which leaves the game asking for the destination (unit LANS, movement type `$19A5` = 2, cursor at 620,559). From there the pad alone (held d-pad runs, then A; no click) gives:

| Destination (cursor in 1/16 units, flood cell) | Answer |
|---|---|
| small walled place north of the start, 645,246 (cell 40,15) | "Sorry! This unit cannot move there." |
| city street, 152,228 (cell 9,14) | Sorry |
| castle in the city centre, 200,258 (cell 12,16) | Sorry |
| open ground outside the walls, 405,480 (cell 25,30), control | accepted |

The mouse gives the same: hover 128,2 (frames 20-120, the map scrolls north), 128,112, click 155,98 lands on cursor 640,246 in the small walled place and answers Sorry (block `00:AE12` runs once, as for the pad); the sweep of OGRE-175 refused the castle and both castle bridges by mouse. The mouse is not the cause: it moves the game's cursor object and calls its A handler, so the answer depends only on the cursor position.

**The refusing code.** The MOVE order handler (the code around `00:AE08`) sets the unit's destination (`$1955/$197D,unit`, routine `00:C47A`) and builds the route with `00:BC22` (traced: it runs once per A press). `00:BC22` reads the flood fill and walks it back from the destination cell; if the destination cell was never reached (`7E:8F28` cell = `$7FFF`, check at `00:BC4E`) the route length stored in `$19A6,unit` stays 0. Back in the handler, `00:AE0D` reads `$19A6,unit`; zero goes to `00:AE12`, which clears the destination (`$1905,unit` = 0) and shows system message 20 (`LDA #$14`, `JSR $1199` at `00:AE1E`). The flood fill is `00:D4FE` (a Dijkstra over 64 x 64 cells of 2 x 2 tiles with 8 neighbours, called per unit from `00:BCF4` when `$19A5` is 2..9, `$19A5` = movement type). Its inputs: the tile map `7F:8000` (even tile rows) and `7F:A000` (odd rows), the four terrain quarters per tile `7F:C000`, and the cost table `07:D7F1` (20 bytes per movement type, one per terrain 0..19, the dearest of the four quarters wins). A step costs the sum of the cost of the two tiles it crosses; a sum of 256 or more (carry at `00:D627`) cancels the step. Walkers (types 2..9) read 255 on terrain 17 and 18.

**Why the city cannot be entered.** The wall ring of the city, the ring around the small walled place and the gates are tiles `$B0..$BF` (cost 255), whose quarters are terrain 18 (`wall`). The two gate doors of the city (north and south) are rows of tile `$B5` (all four quarters terrain 18) under a bridge of tiles `$AB/$AD/$97`; the door is wall for a walker, so no cell inside is reached. The probe shows the flood reaching 2213 of the 4096 cells and none of the interior. So stage 6 does have terrain 18; the wall tiles are `$B0..$BF`, in which one quarter may be 3 (the dearest quarter decides, so they still cost 255).

**What would enter it (from the tables, not played).** The cost rows of movement types 0 and 1 (flyers) read 7 and 35 on terrain 18 (`07:D7F1`), so a flyer is not stopped by the wall; only classes 74-77 (type 0) and 60-73 (type 1) have those types (`02:FD35`, movement of the slowest member decides, `05:CF72`). Types 0 and 1 are not flooded by `00:BCF4` (it needs 2..9), so they take the other path (`00:BD0F`) that was not traced; a mouse-only route that enters the city must therefore put a squad of flyers on the map by mouse (army screens, `tools/army_route.py`) and march it. Whether the army can recruit such a class before stage 6 is open; no flyer was deployed here.

### A flyer is let in (OGRE-175)

CTest `stage6_city_mouse` (`tests/run_stage6_city_check.py`, needs the fixture `stage6_map` that `stage5_clear_mouse` writes) deploys LANS's unit as in the probe and asks for the castle in the city centre twice, once with a walker and once with a flyer. The flyer is made by one poke: `--hold16 3400-3690:19A7=0` holds the movement type of the unit (`$19A5` + unit slot 2) at 0 while the "Move?" answer at 64,175 creates the order, so the flood fill for the walker types (`00:BCF4`, types 2..9) is not run for it. The hover list `20:128,2,h`, `120:128,112,h`, `240:2,100,h` scrolls the map NW (the castle is then at screen 122,124) and `400:122,124` clicks it. The pad run holds the d-pad (`5 N LEFT`, `5 M UP`, measured and corrected until the cursor is in the same cell as the mouse's, 135,278 against 137,276 in 1/16 units) and presses A.

| Unit | Mouse and pad | `$1905`/`$192D` (destination) | `$19A8` (route length) |
|---|---|---|---|
| walker (type 2) | "Sorry! This unit cannot move there." both | cleared to 0 | 0 |
| flyer (type 0) | accepted both, the destination is the clicked position (cell 8,17) | same cell | 1 |

The walker's flood fill reaches the open land (over 1500 cells) and not the castle cell. After the accepted order a right click at 200,200 closes the menu row and the flyer marches NW, from cursor position 620,559 towards the city. So the mouse has no bug here: the same click is refused for a walker and accepted for a flyer, as with the pad; flyers are not blocked by the wall (cost 7 on terrain 18).

Not covered: the flyer does not reach the castle in the test. After about 1000 frames it meets an enemy unit at cursor position 494,487 (cell 30,30), the fight runs, and the same enemy units keep forcing the fight ("has met with the enemy!" page after page, the unit stays at 494,487 and its destination is cleared to `$7FFF`), so the march needs the fights won first (done by `stage6_clear_mouse`, below). Mouse and pad are compared by the order they give, not by screens (the pointer shows in the mouse screens only); how a flyer class gets into the army by clicks is open (the type is poked); other cells inside the walls were not tried for a flyer.

### Stage 6 to its clear (OGRE-172)

Stage 6 (the walled city, SCENE 7) to its clear, `ROUTE6` of `tools/stage_route.py`. Its frames count from the world map
after stage 5; the clear is at `05:A4D5`, frame 185958 (the Congratulations screen is checked at +700). CTest
`stage6_clear_mouse` (`tests/run_stage6_clear_check.py`) starts from the save state that `stage5_clear_mouse` writes (fixture
`stage6_map`; `ctest -R stage5_clear` runs the chain, `ctest -R stage6` then plays stage 6). About 4 minutes interpreted.
No new hook was needed: every step is an existing mouse hook.

**Test-only writes (owner rule for routes).** The unit must be a flyer, because the game refuses every MOVE destination inside
the walls to a walker (previous section). `STAGE6_HOLDS` hold `$19A7` (the movement type of LANS's unit) at 0 for 290 frames
around each MOVE order (the "Move?" answer at the start, and the MOVE click of orders 2 to 6); the game builds the order
(and, for walkers, the flood fill) when MOVE is clicked, and puts the type back afterwards. Pokes still held from stage 4
(`STAGE4_POKES`) keep the unit strong. Nothing else is written: not the clock, not the enemies, not the clear flags. The test
checks that the command line has `--hold16` only for `19A7=0`, and no `--script`, `--auto-dismiss` or `--poke16`.

**The route.** DEPLOY is as `ROUTE5` (stage click `131,138`). Then six orders for LANS's unit, each a hover-then-click chain:
click the unit (an own unit on the map opens its window), MOVE `111,119`, the page click `105,60`, scroll by border hover,
click the destination, right click `200,200` closes the menu row.

| Order | Destination | What happens |
|---|---|---|
| 1 | castle (screen `122,124` after scrolling NW) | the flyer marches, meets the enemy near cell 30,30 and fights; "has met with the enemy!" pages (`90,175` every 300 frames) go on for about 70000 frames until the enemy units are beaten, then it stands there, its destination cleared |
| 2 | castle | stops short (cursor 484,463) after a short march |
| 3 | a spot NW (`20,30`) | arrives, no fight |
| 4 | castle (`12,86` after scrolling NW) | one fight with the boss's escort, the boss-meeting script `05:B881` runs, march ends early |
| 5 | castle (`118,80`) | arrives near cell 18,17, no fight |
| 6 | castle (`118,80`) | the boss asks "Don't be fools! Surrender to me now!" with YES / NO: NO at `91,191` (as Deneb's question on stage 5); the boss fight runs, `05:A4D5` fires, Congratulations |

A flyer's order ends when its route ends or a fight clears its destination, and a flyer unit stops after about one leg, so
the route repeats the order until it arrives (the exact stopping rule of the flyer path `00:BD0F` was not traced). The
mouse-to-cursor mapping used to find the castle on screen is measured: hover a point, read the cursor `$14E2` / `$14E4`
(in map pixels; one screen pixel is about 0.78 map pixels in x and 1.43 in y after the map is scrolled). After "finished
moving" the camera stays where it was, so the unit is found by scrolling (it is dark at night; the dialog box colour
(41,66,165) is a usable detector).

| Screen, in order | Mouse status | Verified by |
|---|---|---|
| DEPLOY UNIT, "Move?" yes | mouse, existing hooks | run |
| Unit window, MOVE, page, destination by border hover | mouse (`world_map.c`, unit window) | run, `$1905` order set, `$19A8` route |
| Message pages of the fights | mouse (`prompts.c`) | run |
| The boss's surrender question | mouse: NO (box low, as Deneb's) or YES (see below) | run, screenshot |
| Congratulations | no input | run, orange text pixels, `$15FC` = 6, `$1728` = 1 |

DATA SAVE (slot 1 at `128,130`, frame 188100) and the world map (right click `128,100` closes the menu row, frame 188700) follow
the clear as in `ROUTE5`; the run now ends there (`LAST6_FRAME`) and writes the state that `stage7_clear_mouse` plays on from.

Not covered: an army without a flyer (the class is poked, how a flyer class gets into the army by
clicks is open), tactics, other towns and enemy units of the city, walkers (they never enter), a shorter route (the hops and
the waits were found by search; the wait of order 1 is for the fights to end), and stage 7 and later.

### Stage 7 to its clear (OGRE-189)

Stage 7 (the island Avalon, SCENE 8 "The Black Knight") to its clear, `ROUTE7` of `tools/stage_route.py`. Frames count from the
world map after stage 6 and its DATA SAVE. The clear is at `05:A4D5`, frame 47325 (Congratulations is checked at +700). CTest
`stage7_clear_mouse` (`tests/run_stage7_clear_check.py`) starts from the state that `stage6_clear_mouse` writes (fixture
`stage7_map`; `ctest -R stage6_clear` runs the chain, `ctest -R stage7` then plays stage 7). About 80 seconds on its own. No new
hook, no write of any kind (no `--poke16`, no `--hold16`): the test checks that the command line has only `--click` inputs. The
army is the one of the earlier stages (`STAGE4_POKES` values still in the state).

**The route.** On the world map, hover and click the flag of the island Avalon at `140,105` (a hover over a flag shows its name in
the bottom plaque: this one reads ISLAND AVALON; `131,138` reads SLUMS OF ZENOBIA, the stage 6 flag). DEPLOY is as `ROUTE5`. The
destination of the deployed unit is the castle in the north: the game shows the map at the unit, so scroll east (hover `254,112`,
92 frames), then north (hover `128,2`, 120 frames), park the cursor in the middle (`128,112`) and click the castle at `165,35`.
The menu row opens after the destination click; a right click closes it and the unit marches by itself.

| Screen, in order | Mouse status | Verified by |
|---|---|---|
| World map after stage 6: select the island Avalon | mouse (`world_map.c`, flag hover and click) | run, `$1729` = 1, `$172A` = 0 at start |
| SCENE 8 title, the stage map | no input | run |
| DEPLOY UNIT, unit list, "Move?" / "deploy this Unit?" yes | mouse, existing hooks | run |
| Destination: scroll east and north by border hover, click the castle | mouse (`world_map.c`) | hovers `254,112`, `128,2`, `128,112`, click `165,35` |
| Message pages of the march, the boss escorts' fights and the boss | mouse (`prompts.c`) | `90,175` every 300 frames |
| Congratulations | no input | run, orange text pixels, `$15FC` = 7, `$172A` = 1 |
| DATA SAVE, world map | mouse: slot 1, right click on the menu row | `128,130`, `128,100` |

The march meets the escorts and the boss in a row: `05:B881` (boss meeting) fires 14 times and `05:B8A6` after each fight. The
whole run needs no question to be answered (the message click only goes forward). The camera hops after the scroll
(`$007C` / `$007E` hold the camera, `$14E2` / `$14E4` the cursor in map pixels; the map is about 640 by 700 pixels).

Not covered: the pad reference run of the fights, the boss and the clear (the deploy and the destination are checked against
the pad in OGRE-193 below; the rest was compared to the earlier stages' by eye on screenshots), what the other cities of the island give (towns on the way, shops), tactics, a second unit, a shorter route (the
waits were found by search), the army of the earlier routes without `STAGE4_POKES`, and stage 9 and later (stage 8 is the next section).

### Stage 7 deploy and destination against the pad (OGRE-193)

CTest `stage7_deploy_mouse` (`tests/run_stage7_deploy_check.py`, fixture `stage7_map`). Two states are cut from the `ROUTE7`
clicks (`--click` only, no pokes): frame 2400 (stage-7 map, menu row not opened) and frame 4000 (unit deployed, MOVE open, map
scrolled to the castle, cursor at `128,112`). From each, one run uses the mouse and one the pad. No new hook.

| Step (frames from the branch) | Mouse | Pad |
|---|---|---|
| Map menu row (100) | right click `200,200,r` | X (held 99 to 101) |
| DEPLOY UNIT (250) | hover `86,118` (220), click (250) | A |
| First unit of the list (450) | click `110,28` | A |
| Cost page (650) | click `128,100` | A |
| YES (850) | click `64,175` | A |
| Destination, from the state at 4000 (100) | hover `170,33` (60), click (100) | RIGHT 10 to 29, UP 10 to 40 (cursor ends at `170,33`), A held 99 to 101 |
| Close the menu row (333) | right click `170,33,r` | B held 333 to 334 |

Six screenshots of the deployment (frames 90 to 1000) and six of the destination (5 to 1200) are equal in both runs. WRAM is
equal at 1050 and 1300 (deploy) and at 280 and 600 (destination), with only the pad, stack, scratch and sound bytes ignored as in
the other tests, plus `$0A`, `$14E9`, `$53`, `$22E` after the destination (frame counts and scratch one or a few apart). Unit
tables `$0100-$03FF` change at the deployment (160 bytes) and when the destination is set (87 bytes). A WRAM dump depends on the
frame it is taken at: at other frames (for example 950, 1200, 1500 for the deployment) the runs differ in `$00-$0F` and similar
scratch while the screens stay equal.

Limits: the march after frame 600 is compared by screenshot only (1200); fights, the boss, other units and the clear are not covered.

### Stage 8 to its clear (OGRE-192)

Stage 8 (the Kastolatian Sea, SCENE 9 "Legend"), `ROUTE8` of `tools/stage_route.py`. Frames count from the world map after stage 7 and
its DATA SAVE. CTest `stage8_clear_mouse` (`tests/run_stage8_clear_check.py`) starts from the state that `stage7_clear_mouse` writes
(fixture `stage8_map`). `05:A4D5` fires by itself at frame 51882; the route goes on through DATA SAVE (slot 1, frame 54024) to the world
map (frame 54624). About 2 minutes. Input is `--click` only; the only writes are the frame-1 pokes below.

**Not a fair fight: the flying squad is strengthened by a test-only write** (owner rule of OGRE-159, `STAGE8_POKES`). At frame 1 the test
pokes HP and maximum HP to 999 (`$099A`, `$0ADA`) and strength, agility and intelligence to 250 (`$F24C`, `$F2EC`, `$F38C`) of three
characters only: WARREN (roster id 10) and the two GRYPHONs of the stock (ids 47, 48). The clock, the enemies, the boss and the clear flags
are not written. Without them the squad (leader plus two level-2 GRYPHONs, HP about 90) was wiped out by the enemy flyers on the way in
every try.

Why a flying squad: the start island is cut off from the rest of the map (`stage_08.png` in the pack: the nearest land across the water is
4 to 5 tiles away) and the army is all walkers. `05:CF72` gives a unit the movement type of its **heaviest** member (a tie takes the lower
type), so a flying unit needs a flyer as its heaviest member. The stock (`$0F35`) holds two GRYPHONs (movement 0, weight 5, cannot lead).

The route, all by mouse:

1. World map, right click (menu row), EDIT UNITS `109,105`. REMOVE CHARACTER (`103,117`), unit 3 `30,185`, a character `24,58`, then
   `24,71`, Yes `64,176`; twice. WARREN stays alone in unit 3 (the two HELLHOUNDs go to the stock).
2. ADD CHARACTER (`87,117`), unit 3, the message (click), a GRYPHON `24,128`, a free place `104,58`; the list stays open; one right
   click shows "This unit will be registered. OK?", Yes. Again: the second GRYPHON, place `104,80`; the unit is full and the question
   follows at once, Yes. The unit window reads HIGH SKY. Two right clicks leave the army screen and close the menu row.
3. The flag of the Kastolatian Sea `188,58` (hover reads KASTOLATIAN SEA; `$15FC` = 8). DEPLOY as `ROUTE5`, the unit at `110,44`.
   First destination: the castle JABB `123,62` (no scroll). The unit flies there and fights flyers on the way.
4. Second order, with the unit at JABB (frame 13300): click the unit (`127,99`), MOVE `103,118`, one click for the plaque, scroll up and
   right (hover `254,3` for 100 frames, `254,100` for 60, then `128,100`) and click the enemy headquarters, the white castle in the
   north-east, at `178,62`. The unit crosses the sea; about 38000 frames of messages and fights follow (the message click only goes forward).
5. The clear, Congratulations (no input), DATA SAVE slot 1 `128,130`, a right click closes the menu row on the world map.

A destination click right after the MOVE plaque closes counts as the order. Do not click the castle's own window: the click at the
castle position opens its menu, the unit's sprite sits a few pixels above it.

Not covered: the pad reference run, the boss fight's tactics (the squad wins by stats), the towns of the island, a stage-8 run without
`STAGE8_POKES`, and stage 9 and later.

### YES to the boss's surrender question (OGRE-191)

CTest `stage6_boss_yes_mouse` (`tests/run_stage6_boss_yes_check.py`, fixture `stage6_map`). `ROUTE6` is played from the stage-6
state up to the question (frame 182018, `--click` and the `$19A7` holds only) and a state is saved there. From it one run
answers YES by mouse and one by the pad (A); a third run answers NO as `ROUTE6` does. About 4 minutes interpreted.

YES is the left entry of the list: hover and click `64,191` (NO is `91,191`, same row). No hook was needed. The game then shows:
"Excellent. As you see, the Empire can be quite merciful." (click), "LANS's Unit has surrendered to the Empire" (click), and
three page clicks `90,175` (frames 200, 500, 800 after the answer) end the messages. The screen then goes to the stage-6 map
by day with no unit and waits for input: no boss fight, no `05:A4D5`, no Congratulations; `$1728` = 1 and `$15FC` = 6 are as
before the question. Mouse and pad give the same screenshots at the question, the answer, the surrender message, the dark map
(frame 1500) and the map by day (4500). WRAM is the same at 100, 300 and 4500 apart from the pad registers, stack, `$AB`,
the sound count, `STAGE_BUSY` and the frame-dependent scratch `$11A`, `$11B`, `$11E`, `$11F`, `$165F`. After the last page the
mouse pointer rests where it clicked, and the pad cursor at `128,112`: the test hovers `128,112` (frame 1000) so that the map
cursor bytes (`$14DE` to `$14E9`) and the sword sprite match.

Limits: what the map by day leads to afterwards (a further order, the stage's end) was not played; only frames up to 12000 after the
answer were looked at, with no change after 5000. YES and NO leave 6015 WRAM bytes different at 4500 (not itemised).

## Shop and item flows by mouse

CTests `shop_items_<variant>_mouse` (`tests/run_shop_items_check.py`, OGRE-198; needs `OGRE_TEST_INSTALL`, no save state). The start
state is the one of `tools/army_route.py` (cold boot with `--click` only, stage 29, 300000 Goth, a shop on each of its five
towns): the unit of the Lord stands on town 0. Item variants start from the item icon row of the map's X menu with the item list
set by a poke (`build_item_state`, test-only setup: SONIC x2, DURANDAL x2, CURE x3). Each variant is played once by mouse (`--click`
only) and once by pad (`--script`). Both runs give the same screenshot before every step and the same WRAM at the end apart from the
pad registers, stack and scratch bytes and the sound count, and the game's own state moves as expected (Goth, item list, equipment).

| Variant | Flow | Check |
|---|---|---|
| `buy_heal3` | unit, its icon, BUY ITEM (third icon), the second list row HEAL, amount 3 (wheel up twice / DOWN twice), "OK?" Yes | Goth -2100, 3 HEAL |
| `buy_shop7`, `buy_shop28` | the shop word of the five towns is set to 7 / 28 (`$1C25 + 2 * town`, poke at frame 5, setup only): other stock, its fifth item | Goth -82000 and item 136 / Goth -36000 and item 182 |
| `sell_cure2` | SELL ITEM, third row CURE, amount 2, the price message, "Are you sure?" Yes | Goth +400, CURE 3 -> 1 |
| `sell_sonic` | SELL ITEM, first row SONIC (equipment), amount 1 | Goth +66000, SONIC 2 -> 1 |
| `equip_sonic`, `equip_durandal` | EQUIP ITEM, row, "Please choose a unit.", the unit, a first click that shows the hand and a second that picks the leader (right column, where the pad's hand rests), the status page, "Are you sure?" Yes | the item is the first of the equipment list `$F5BC`, one less in `$157E` |

Findings: a list takes a click only after a hover; the pad walks to a list row with DOWN while the pointer hovers it; the unit
window's hand appears with its first click; the mouse clicks the map unit at `128,112` (where the pad's cursor rests), another place
shifts the window; amounts: wheel up = pad DOWN. Equip with a second item on the same character (the swap) was not compared: in the
second flow the item list kept the first flow's hand, and the pad and mouse runs diverged in the test; the click route of the swap
is in `army_mouse`.

Shop of a town that is not liberated (OGRE-202): not reachable, so not a gap. `05:D092` (called through `02:FD30`; A = the unit's
slot, dp `$08` = 0 for a player slot, 1 for an enemy slot) returns A = 1 (city) only when `$1C4D + 2 * town` equals dp `$08`, and
the icon builder adds BUY ITEM / SELL ITEM from that answer. A unit enters a town that is not liberated (flag 1) and liberates it on
arrival, which clears the flag; before that the answer is 0 and no shop icon exists. CTest `shop_unliberated_refused` calls `02:FD30`
for the unit on town 0 of the shop-test start state: owner 0 gives A = 1, owner poked to 1 gives A = 0. A click flow cannot start
from an enemy-held headquarters: the stage ends within 240 frames and a click on the unit opens nothing.
Other shops: only shops 7 and 28 (the stock of each shop is the game's own table `07:CACA`); the code does not depend on the id.

## Army management by mouse only

`tools/army_route.py` is the click list, `tests/run_army_check.py` (CTest `army_mouse`, needs `OGRE_TEST_INSTALL`) runs it and
checks the game's RAM. About 5 minutes interpreted.

Start state (`build_start`): the cold boot of `tools/late_states.py` / `tools/stage_route.py` with clicks only (name `FIRESEAL`:
the army of 39 characters in 7 units and 300000 Goth; tarot questions; stage 29, Dragon's Haven, started by a click on its place
on the world map). When the stage map is loaded **one preparation is poked before the state is saved**, because no town of stage 0
or 29 offers what the route needs and the game has no way to get it by clicks at that point: shop 0 and the player as owner on
every town (`$1C25 + 2 * town` and `$1C4D + 2 * town`; the shop table of the stage, `07:CACA`, then lists CURE, HEAL, BELL, REVIVE,
SUMMONS) and two equipment items, ids 1 and 2 (`$157E`), two of each. After the state is saved the route is clicks only (the test
checks that the command line has no `--script`, `--auto-dismiss`, `--poke16` or `--hold16`).

Findings that a route of your own needs:

- The army screen's icon bar is VIEW STATUS, ADD CHARACTER, REMOVE CHARACTER, FORMATION, ERASE CHARACTER, CHANGE CLASS,
  CHANGE LEADER, ITEM, from the X menu of a stage map and from the world-map scroll menu alike. With **8 icons** the first is
  centred at x=71; ADD CHARACTER is missing when the stock is empty (as in a new game), leaving **7 icons** from x=79.
- A unit that is out on the stage map shows "OUT" in the picker of REMOVE CHARACTER, FORMATION and CHANGE LEADER and cannot
  be picked (the route's unit 1; it uses units 2 and 5, which are not deployed). On the world map no unit is deployed.
- FORMATION: the left panel is the unit, the right panel is the new arrangement. Pick a character (click), drop it in the right panel
  (click on a free slot; large characters need two slots), until the left panel is empty: then "Are you sure?" appears. Nothing is
  stored before the Yes.
- A choice list takes a click only when the pointer was over it for a frame: send `,h` first (`F:x,y,h`), then the click.
- The "Are you sure?" box sits at y=175 for the formation, equip, sell and remove boxes, "That comes to a total of ... OK?" at y=190.
- One right click leaves the character list after REMOVE CHARACTER, two leave it after VIEW STATUS; one more would leave the army screen.
- Unequip: the game offers no click that only removes an item; EQUIP on a character that already has one swaps ("A SONIC was removed,
  and a DURANDAL equipped") and the old item goes back to the item list.
  CTest `equip_swap_mouse` (`tests/run_equip_swap_check.py`) plays EQUIP SONIC, then EQUIP DURANDAL on the same character, by mouse and
  by pad: same screenshots and WRAM, DURANDAL equipped, SONIC back in the item list. The old item returns only after the info
  page that follows the swap is closed (one more click). The divergence seen in OGRE-198 was a test artifact, not a hook bug: the
  game redraws the item list with the hand on its first row, and a pointer left on a row (the closing click) hovers the hand
  there, as a mouse should; the test clicks off the rows.

Fixed on the way: the unit info page (`02:EC3E`, which waits for A or B) had no click handler, so any flow that shows it (the unit
window's character, EQUIP ITEM) stopped there; the unit picker (`unit_picker.c`) treated only widgets of kind `$F0` as unit panels,
but the ADD CHARACTER picker numbers the panels of the 2nd and 3rd column `$FF` and `$F1`, so a click on them did nothing.

ADD CHARACTER (stock to a unit) is driven to the end by clicks (`ADD_STEPS` in `tools/army_route.py`, after REMOVE CHARACTER has freed
a slot of unit 2; a full unit answers "No more characters may be added"): the icon (hover, click), the unit panel (`unit_picker.c`),
the message "Please choose the character you wish to add." (`prompts.c`, the message window `00:DE13`), a character of the stock list,
the free slot of the unit panel, "This unit will be registered. OK?" Yes. The CTest `army_mouse` runs the same steps with the pad from
the same state and compares roster `$0E82..`, stock `$0F35..` and the picker's widget table; it also checks that a right click at each
step after the unit pick leaves the same state as B. Fixed on the way: the message window close (`00:DE13`) answered a right click like A;
the game stores `$126D = $FF` for B (`00:DE4B`, from `$AA` bit 7) and ADD CHARACTER cancels on it, so a right click now sets that answer.

A stock of more than 22 characters is shown as pages of 22 (2 columns of 11 rows): page 1, 2 and 3 are panels of the same picker
(`02:AEE1`, kinds `$F0`, `$FF`, `$F1`; the panel table `$0350 + $1777 + widget` holds `$F0 + page` instead of a unit id), and one is
chosen before a character. A page panel is as high as its rows (14 + 16 per row of two characters, up to 190 pixels), not 62 like a
unit panel, so a click low in a long page did nothing before (`unit_picker.c`, `stock_page_height`). The CTest `army_mouse` pokes
a stock of 50 characters, clicks low in page 2, adds its first character and compares with the pad (RIGHT, A). The game sorts the stock
itself, so the added character is not the one at the poked position.

CHANGE LEADER is driven by clicks (`CHANGE_LEADER_STEPS`, after CHANGE CLASS): the icon (hover, click), the unit panel
(`unit_picker.c`), then a character of the unit. There is no "Are you sure?": picking a character who may lead moves bit 7 of
`$08FA[character]` (the squad leader flag, `docs/BATTLE.md`) and the game reorders `$0E82..`; the character list stays open
until a right click. It needed no new hook. `army_mouse` compares roster and leader flags with the pad run from the same
state, and a right click with B at each step from the unit pick. Checked by hand against the pad too: the two refusals,
"This character cannot become a Leader." (a character marked X) and "There are no other characters who can become a Unit
Leader." (unit 3 of this army), close on a left or right click.

USE ITEM and DISPOSE ITEM are driven by clicks from both places that open the item icon row: the map's X menu (ITEMS) and
the army screen (ITEM icon). Steps are `USE_STEPS`, `USE_ARMY_STEPS` and `DISPOSE_STEPS` in `tools/army_route.py`; the item
list is poked by `build_item_state`. Order of the screens:

- USE: icon, item, then from the map "Please choose a unit." and the unit on the map (its window: one click shows the hand,
  the next picks a character, as with two A presses); from the army screen the unit picker and the character list. The item
  list comes back after the effect; a right click leaves it.
- DISPOSE: icon, item, "How many will you throw away?" (wheel up = more, click on the number), "Are you sure?" Yes.

CTest `army_mouse` runs each flow by clicks and by pad from the same state and compares item list, character arrays,
strength / agility / intelligence, equipment and the final screen; a right click at each step equals B. Fixed on the way:
the unit picker reads input only once every 5 frames, but an unclaimed click expired after 3, so a click (left or right)
could be lost; clicks now live 5 frames.

ERASE CHARACTER is driven by clicks (`ERASE_STEPS`, `ERASE_STOCK_STEPS`): the icon (hover, click), a unit or the stock
panel, a character, "This character will be permanently erased. Is that OK?" Yes. The roster is stored when the character
list closes (right click). A Unit Leader is refused ("You cannot erase a Unit Leader.", closes on a click). A right click
at the icon bar, the picker or the character list backs out, and at the question it answers No.

The unit picker shows three columns of a longer row; the stock pages come after the units. The pad scrolls by pushing past
an outer column (`02:B16F` right, `02:B08D` left). With the mouse, turn the wheel (down = right) or click the next column
peeking in at the screen edge (8 pixels); both run the same handlers (`unit_picker.c`). `army_mouse` compares the army
data `$0800..$0F90` of both erase flows with the pad run from the same state, and a right click with B at each step.

Fixed on the way: the picker's loop takes up to 5 frames while the game animates the focused panel (the click
lifetime above covers it); and the character list of the stock, whose widgets are kind `$FF` like a middle-column
panel, got panel-sized click areas, so a click picked the first character.

The army screen of the world-map scroll menu (right click on the scroll, EDIT UNITS) needs no extra hook: VIEW STATUS,
REMOVE CHARACTER, FORMATION and CHANGE LEADER run by clicks to the end, with 8 icons and with 7 (`world_flow` and
`build_world_states` in `tools/army_route.py`; the 7-icon state empties the stock with one poke before the screen opens).
CTest `army_mouse` compares army data and screen with the pad run; with 8 icons also a right click with B at each step
from the unit pick. A unit panel under the pointer takes the picker's cursor, so a right click elsewhere on the picker can
leave another unit highlighted than B does. `army_mouse` also checks that a click on a deployed ("OUT") unit does what
the pad's A does there: nothing.

ERASE CHARACTER is covered on both army screens. On the world map `world_flow` runs "erase" (a character of unit 2),
"erase leader" (the Unit Leader refusal) with 8 and 7 icons, and "erase stock" with 8 (7 icons means an empty stock).
CTest `army_mouse` compares army data `$0800..$0F90` and screen with the pad run, and a right click with B at each step
from the icon. It needed no new hook.

## Reviving a dead character at a temple by mouse (OGRE-171)

CTests `temple_revive_mouse` and `temple_revive_no_mouse` (`tests/run_temple_check.py [no]`, needs `OGRE_TEST_INSTALL`, no state;
about 1 minute each interpreted). The script plays stage 0 from a cold boot with `--click` only (`tools/stage_route.py`) to the
Roshfallian Temple on the hill (liberated; the unit stands on it), clicks the unit and its icon in the choice box (unit window open,
frame 28060), and saves a state. The one preparation is a poke at frame 27700 that kills character 1 of the unit: HP `$099C` = 0 and
status `$08FB` = 1 (own unit only). From that state one run uses the mouse and one the pad.

Flow (unit window at the temple, mouse position, pad):

| Step | Mouse | Pad |
|---|---|---|
| REVIVE CHARACTER, the third icon of the unit window (it shows only at a temple with a dead character in the unit; icons MOVE, TACTICS, REVIVE CHARACTER, EDIT) | hover, click `132,118` | RIGHT (the hand rests on TACTICS), A |
| the dead character in the unit panel | hover, click `137,67` | RIGHT, A |
| "It will cost 780 Goth to revive this character." | click anywhere | A |
| monk: "Are you ready?" YES / NO | YES: hover, click `62,192`; NO: hover, click `90,192` | YES: A; NO: RIGHT, A |

The price is 3 times the character's deployment cost (the monk's own words, `dialogue/119` line 94). Both runs give the same
screenshot at all 8 checked screens and the same WRAM apart from pad registers, stack and scratch bytes and the sound count. With
YES the gold `$1578` (24 bit) drops 30000 -> 29220 and the character is alive (HP 93, status bit 0 clear). With NO the gold stays 30000
and the character stays dead. No new hook was needed: the icon, the character list, the message and the YES / NO list are the game's
own widgets and already take clicks.

Refusals (OGRE-174, CTests `temple_revive_poor_mouse` and `temple_revive_away_mouse`, arguments `poor` and `away`): `poor` pokes the
gold to 100 with the same flow up to the price; the game then says "You don't have enough money to revive this character." (message 60,
no monk question), and a click dismisses it. `away` saves the state at frame 12220 (unit window open at the
start of the stage, the unit not on a temple, character dead): the window has no REVIVE icon, the third icon is EDIT (mouse `143,118`,
pad RIGHT, A). In both, mouse and pad give the same screenshots and WRAM, the gold is unchanged (100, 30000) and the character is still dead. No hook was needed.

Two dead characters and right clicks (OGRE-178, CTests `temple_revive_two_mouse`, `temple_revive_back_list_mouse` and `temple_revive_back_monk_mouse`,
arguments `two`, `back_list`, `back_monk`): the poke also kills the character under the hand when the list opens (HP `$099E` = 0, status `$08FC` = 1), so two of
the unit are dead. `two` picks the second one in the list (`137,67`, pad RIGHT, A) and says YES: the gold drops 30000 -> 29220 (780), only the picked character
is alive and the other stays dead. `back_list` and `back_monk` press a right click (mouse, `20,20`) or B (pad) at the character list and at the monk's
"Are you ready?" in place of that step: the game goes back the same way for both (same screenshots and WRAM), the gold stays 30000 and both stay dead. The
right click already took the game's own cancel path, so no hook was needed.

From the map and at the price (OGRE-180, CTests `temple_revive_unit_mouse` and `temple_revive_back_price_mouse`, arguments `unit` and `back_price`):
`unit` saves the state at frame 27870, on the stage map with the unit on the temple and the character dead, and runs the whole flow from there.
Unit click: mouse click `128,112` (the pad's cursor rests there on the unit), pad A. Choice box: first icon UNIT, mouse `118,121`, pad A. The unit
window opens the same for both (same screenshots), with the hand on MOVE, so the pad needs two RIGHT to reach REVIVE CHARACTER (the mouse hovers
over TACTICS on the way). The rest is the YES flow above: same screenshots at all 10 checked screens, same WRAM, gold 30000 -> 29220, character alive.
A click at another point of the unit (`131,105`) opens the same window, but the game's cursor position bytes (`$174D`, `$174F`, `$14E2`, `$14E4`)
then follow the pointer and differ from the pad's, so the test clicks where the pad's cursor is. `back_price` presses a right click (mouse, `20,20`) or B
(pad) at the price message: the game goes back to the character list, the same for both (same screenshots and WRAM), the gold stays 30000 and the
character stays dead. No hook was needed.

Other temples (OGRE-199, code read, no new route): a temple is map tile 25 and `05:D092` returns 2 for it on every stage. The unit window offers only REVIVE at a temple, so there is no other temple service to click. The flow above does not depend on the stage. Reason, not a gap.

## The Recruit command of the unit window by mouse (OGRE-195)

CTests `recruit_yes_mouse`, `recruit_full_mouse`, `recruit_poor_mouse`, `recruit_back_list_mouse`, `recruit_back_cost_mouse`,
`recruit_back_sure_mouse` and `recruit_back_place_mouse` (`tests/run_recruit_ui_check.py <variant>`, needs `OGRE_TEST_INSTALL`, no
state; about 1.5 minutes each interpreted). The script plays stage 0 from a cold boot with `--click` only (`tools/stage_route.py`) to the
stage-1 map (frame 82900: the Lord's unit and Lans's unit stand on the headquarters, a city), clicks Lans's unit (`128,106`, the
second icon of the choice box `127,121`) and saves a state with its unit window open. From it one run uses the mouse and one the pad.

Where the command is. RECRUIT CHARACTER is the third icon of the unit window (icon id `0C`, centre `132,118`; MOVE, TACTICS, RECRUIT
CHARACTER, EDIT). The icon list builder (`02:80AE`..`02:813D`) adds it when the unit is not squad 0 (`$04EE`, the Lord's unit
never has it), the town under the unit is a city (type 1 from `05:D092`; a temple gets REVIVE, id `0D`) and the stage number
`$15FC` or the stage-0 clear flag `$1723` is non-zero. So stage 0 never offers it (checked at the stage-0 Trade City with the Lord's
unit: three icons), and it needs a second unit on a city; the choice box lists the units first, the town icon last.
Help text (dialogue 152, lines 34 and 35): "Adds a Character to the Unit. Can only be used in cities", "Classes which can be recruited
depend on the Unit Leader."

Flow (mouse position, pad):

| Step | Mouse | Pad |
|---|---|---|
| RECRUIT CHARACTER (the hand rests on MOVE) | hover `120,118` on the way, hover and click `132,118` | RIGHT, RIGHT, A |
| class list (`02:880D`, built by `02:894E` from `recruit.tsv`; Lans's leader offers FIGHTER) | hover, click `104,28` | A |
| "It will cost 120 Goth to add this character." | click anywhere | A |
| "Are you sure?" YES / NO | YES: hover, click `64,175` | A (the hand rests on YES) |
| the free place of the unit panel (widget `8`, `128,76`, the hand rests on it) | hover, click `132,82` | A |

No new hook was needed: the icon bar, the class list, the message, the YES / NO list and the unit panel's places are the game's own
widgets and already take clicks (`widget_menu.c`, `prompts.c`). Both runs give the same screenshot at all 7 checked screens and the same
WRAM apart from pad registers, the stack, scratch bytes (`$00`..`$1F`, `$6F`, `$73`, `$11A`.. in the test) and the sound count.

- `yes`: the one preparation is a poke on the roster: `$0E8A` = `$FF` (the last member of Lans's unit leaves, `$0E8B` stays), so the
  unit has a free place. After the place is clicked the gold `$1578` drops 38134 -> 38014 (120) and `$0E8A` holds a new character
  (`$33`, class 1 at level 2, the leader's level 4 minus 2).
- `full` (no poke, five members): the whole flow up to YES, then "Sorry! No more characters may be added to this unit."; a click
  closes it and the window is back. Gold and roster are unchanged. The game does not look at the free places before the
  class and the question.
- `poor` (as `yes` with the gold `$1578` poked to 100): right after the class the game says "Sorry! You don't have enough money to
  add this character." (no cost message, no question); a click closes it, the window is back, gold and roster are unchanged.
- Right click against B (mouse `20,20`, pad B), the same screenshots and WRAM, gold and roster unchanged: at the class list,
  at the cost message, at "Are you sure?" and at the free place (`recruit_back_list_mouse`, `recruit_back_cost_mouse`,
  `recruit_back_sure_mouse`, `recruit_back_place_mouse`).

Longer class list and large characters (OGRE-200; CTests `recruit_multi_mouse`, `recruit_big_mouse`, `recruit_big_right_mouse`,
`recruit_big_one_mouse`, same script, same `$0E8A` poke). Setup pokes only: the leader's class `$07BF` (Lans, roster id 5) is set to
99 or 101 so the recruit row is longer; inputs stay mouse-only.
- `multi`: class 99 offers KNIGHT, SAMURAI, MAGE, SHAMAN, MERMAID (class list rows 16 pixels apart from `104,28`). The mouse hovers down
  the list to the fourth entry and clicks it; the pad presses DOWN three times and A. Same screens, same WRAM, gold 38134 -> 37584 (not
  the FIGHTER's 120), the new character has class 25 (SHAMAN).
- `big`: class 101 offers RED DRAGON, GOLD DRAGON, TIAMAT, WYVERN; the first (class 52) is a large character. With three free
  places (`$0E87`..`$0E8A`) it is added (gold 38134 -> 36584), same screens and WRAM for mouse and pad. With one free place
  (`big_one`) the game says "Sorry! You cannot add a large character to this unit." after YES (gold and roster unchanged, a click
  closes it), the same for both.
- Place choice: the unit panel's free places are widgets (`$0426`/`$0446` x, y: `96,52` is the hand's first rest, then `128,52`..`128,84`
  eight pixels apart). The pad's hand rests on the first free place; `big` clicks it (`104,62`) and `big_right` hovers and clicks the
  one RIGHT reaches (widget 5, `136,55`, the top right place) against pad RIGHT then A. Same screens and WRAM; a click lower in the
  right column (`132,68`, widget 7) is a different place and shows a different panel, so the click must be on the pad's place.
No hook was needed.

Not covered: the recruit in a later stage than stage 1 (the same routine and widgets; stages 9-29 audit above).

## Saving and loading by mouse

The game saves on the world map only; the X menu of a stage map has no save entry.

- Save: right click on the world map (the scroll menu), DATA (the feather), SAVE (left icon), then a slot. The slot is
  written at once, without a question, and "SAVED" shows. Right click backs out one level.
- Load after a start of the program: Continue on the title, then a slot box of DATA LOAD.
- Load during a game: the scroll menu, DATA, LOAD (right icon), then a slot.

CTest `save_mouse` (`tests/run_save_check.py`, needs `OGRE_TEST_INSTALL`, about 3 minutes interpreted) runs each flow by
clicks and by pad from the same start. The save RAM of the two saves is identical, and so is the WRAM after Continue.
After a save or a DATA LOAD the only WRAM byte that differs is `$D2`, the count of sound commands: hovering moves a
highlight silently, while the pad plays a cursor sound. A right click equals B at each step; the comparison also leaves
out the game's pad registers (`$AA`, `$AC`) and, on the title, the idle timer `$1C` that B restarts. No fix was needed.

## Opening the battle command bar by mouse

In a fight the wait state `03:86F4` turns a new A press (`$A9` bit 7) into the request "open the bar": when `$0420` is 0 it
stores 2 there and sound `$66` in `$D6`, then counts the wait timer `$07A2` down (`03:8706`). The bar's own state (`03:CA03`)
builds the icons once it sees `$0420`. A second fight state, `03:8828`, makes the same A test and goes on at `03:883A`
(OGRE-152: the stage-2 fights run it; before, the pad opened the bar there and the mouse did not). A right click with no
bar open writes that same request (`battle_menu.c`, hooks at `03:86F4` and `03:8828`); the icons then take hover and
click as before, and a right click with the bar open closes it. Only the A press windows of these two states are used, so
a right click at any other time is left alone. A tarot card picked from the list is shown and waits at `03:CE51`: a left
click uses it (A) and a right click goes back to the list (B) (`prompts.c`, OGRE-152; checked by `stage2_clear_mouse`). CTest `battle_menu_mouse`
(`ogre.state`, the stage-0 fight, `--auto-dismiss`): the open bar and the Tarot card list after a click on the first icon
have the same screenshot and the same frame hashes as the pad (A, A), apart from the frames of the input itself; with no
input there is no bar.

The ANIMATION icon (fourth, centre `152,119`; OGRE-154) needed no fix: a click runs the same routine as A (`03:CBCB`),
which flips `$D8` (0 = ON, 1 = OFF), copies it to the option byte `$165D`, shows the banner "ANIMATION ON" / "OFF" for a
moment and returns to the bar with the icon still selected. There is no separate choice screen. When `$7E:F93E` is `$19`,
as in the stage-0 fight of `ogre.state`, the game skips the flip: neither the pad nor the mouse changes the setting there.
`battle_menu_mouse` checks that case, and the flip with `$7E:F93E` poked to 0: a click equals A (setting, screenshots,
WRAM, frame hashes), and a right click equals B both with the icon selected (the bar closes) and during the banner.
Hovering over the icons ends in the same setting, screenshots and WRAM, apart from the sound count `$D2` (the hover is
silent) and unused stack bytes.

A second A or click after the banner turns it ON again (OGRE-160; `$D8` and `$165D` back to 0), also without a fix. The
test compares both runs the same way (setting, screenshots of the "OFF" and "ON" banners, WRAM, frame hashes outside the
two inputs and banners), and hover with two clicks against the pad. The first banner must be over before the second
click: the test clicks 80 frames after the first one, and a click during the banner was not tried.

ANIMATION OFF look (OGRE-197): `battle_menu_mouse` turns it OFF (`$7E:F93E` poked to 0, setup only), closes the bar by B at frame
1200 and lets the fight play on to frame 2000. A click, and hover and click, give the same screenshots (1300, 1500, 1999) and
WRAM as the pad, and the fight looks other than with ANIMATION ON.

TAROT CARD use (OGRE-197): in the stage-0 fight the card stock `$0DBE` holds cards without a poke. `battle_menu_mouse`
opens the bar, the card list, takes the first line (`80,36`) and then the third (`80,60`), and uses the card. Mouse and pad
(A, DOWN x n, A, A; the pad presses one frame before the click) give the same screenshots and WRAM, apart from the sound
count and stack bytes, and the same card stock afterwards. A right click on the card page equals B: the card stays in stock.

Not covered: a fight where `$7E:F93E` is not `$19` without the poke, and what `$7E:F93E` holds.

TACTICS (second icon, centre `120,119`; OGRE-155) needed no fix. The list has four lines, 12 pixels apart: BEST
`48,36`, STRONG `48,48`, LEADER `48,60`, WEAK `48,72`. A pick stores 0 to 3 in `$7E:F901` (unit id 0 here) and returns to the bar.
`battle_menu_mouse` checks every line: a click equals A (plan byte, screenshots, WRAM), and so do hover and click alone.
Before BEST, the plan the fight starts with, the test pokes `$7E:F901` to 3. Right click equals B with the list open and
on the bar after a pick. Frame hashes are compared for STRONG and LEADER only: after BEST and WEAK a few unused stack
bytes (a hook skips the calls of the pad branch) stay different, so the hashes cannot match.

RETREAT (third icon, centre `136,119`; OGRE-155, OGRE-158) needed no fix. The game never refuses it and never asks a
question, so there is no message page and no YES / NO. The icon is always on the bar (`03:CB02` marks slots 2 and 3
available without a test), the confirm `03:CB90` tests nothing, and the retreat states `03:DB30` and `03:DC32` read no
pad. The unit leaves the fight at once and the game returns to the stage map: `03:DE20` sets `$7E:F92A` to 1, with
`$7E:F928` = 1. `03:DE20` would leave by `07:E6E3` instead if `$7E:F929` were not 0, but the direct stores to it found in
the ROM all write 0. Tarot card 9 (docs/BATTLE.md) also runs `03:DB30`, with bit 3 of `$7E:F931` set, so that the
enemy leaves; that is a card, not this icon. The only bar condition is on opening it: `03:CA03` shows no bar when
`$7E:F946` is set (the battle is ending). All of this is read from the code; the one path is what the tests play.

A click equals A in screenshots and WRAM, during the retreat and on the map, apart from the stack. Right click equals B
with the icon selected (the bar closes) and during the retreat (neither stops it). Frame hashes are equal up to the
input. After it the pad's held-button byte `$AB` stays set, while the mouse leaves it 0; during the retreat no other WRAM
byte differs. With `$AB` poked in the mouse run, the stage-0 hashes are equal for the first 24 frames of the retreat.
Later frames (and the stage-2 fight) also differ in unused stack bytes, scratch bytes and the A and X registers, which
the hash includes.

In the second fight state `03:8828` (OGRE-156) both needed no fix either. CTest `battle_menu_step_mouse` replays the
stage-2 mouse route up to a fight that waits only there, opens the bar by right click and repeats the TACTICS and RETREAT
checks above. Every plan and RETREAT give the same screenshots and WRAM as the pad, apart from the pad registers and
stack bytes (and the sound count `$D2` for hover and click alone). The plan byte is `$7E:F901` plus the unit id,
`$7E:F904` in that fight. Frame hashes of a click and A are equal for BEST, STRONG and WEAK; after LEADER unused stack
bytes stay different.

BEFRIEND (fifth icon, centre `160,119`; OGRE-157) needed no fix. The game shows it only when `$7E:F93E` is `$23` and
bit 1 of `$7E:F931` is clear (`03:CA73`). `$23` is what `05:9188` passes to the battle start for a neutral monster
fight. `05:90B3` makes that roll on the stage map: for a unit standing on the terrain of one of the stage's three
`encounters` records, a chance of 0 to 25 percent that grows with the unit's luck. With five icons the
bar starts at x = 88, so all centres move 8 pixels left: TAROT CARD `96`, TACTICS `112`, RETREAT `128`, ANIMATION `144`,
BEFRIEND `160` (all at y `119`). A pick runs battle state 10 (`03:DA03`), which sets that bit of `$7E:F931` (the icon is
gone for the rest of the fight) and shows the result. `battle_menu_mouse` pokes `$7E:F93E` to `$23` in the stage-0 fight:
hover equals RIGHT, a click equals A (screenshots, and WRAM during the result message; on the stage map afterwards only
the picture), and right click equals B with the icon selected (the bar closes) and on the result message. Frame hashes are
not compared: the pad's `$AB` and unused stack bytes stay different.

A real neutral fight needed no fix either (OGRE-161). CTest `befriend_neutral_mouse` sends the stage-2 units on their
march (`ROUTE2` deployment), then only closes message pages until a neutral monster attacks one of them on a mountain;
nothing is poked. It picks BEFRIEND twice, by mouse and by pad, at two frames, since the game's roll (`03:DA03`)
depends on the frame:

- Failure (`03:DAEC`): there is no message. The fight goes on, nobody joins, and the bar opened again has four icons.
- Success (`03:DAB1`): "SUCCESS!", then on the stage map "You have recruited a neutral character to the Rebel Forces!".
  After that page is closed, one roster entry (class bytes at `$085A`) holds the monster's class, 74.

Both give the same screenshots, `$7E:F931`, WRAM and roster as the pad, apart from the pad registers and stack bytes (and
the sound count `$D2` for hover and click alone). Frame hashes are not compared, for the same reason as above.

A recruit with a full army needed no fix either (OGRE-166). CTest `befriend_full_army_mouse` meets the same fight and
pokes the 49 free slots of the 100 in `$07BA` to class 1. BEFRIEND itself does not look at the army. After the fight the
map routine `02:9430` shows "You have recruited a neutral character", finds no free slot, shows "Sorry! No more
characters may join the Rebel Forces." and asks "Do you wish to erase this character?" (YES / NO):

- NO or B (right click): "The Neutral character was NOT added to the Rebel Forces."
- YES: "Choose the character you wish to erase.", then the ERASE CHARACTER screen (`02:94AC`). After "permanently
  erased" YES, one B (right click) leaves it, and the monster takes the freed slot without another message. Unit
  leaders are refused ("You cannot erase a Unit Leader."). Leaving the screen with every slot still taken brings back
  "Sorry!" and the question.

The test runs erase, leader refusal, leaving without erasing, NO and right click on the question, each by mouse
(`--click` only) and by pad, with equal screenshots after the steps and equal WRAM at the end, apart from the pad
registers, the stack and the sound count `$D2`.

Two more answers to the question needed no fix (OGRE-176; CTests `befriend_full_erase_stock_mouse`,
`befriend_full_erase_other_mouse`, same setup, YES at `64,191`, page close at `90,175`). The unit picker lists the units 1
to 9 in three columns; units on the map show OUT in the member picker (1, 3 and 5 do) and cannot be erased from. Each flow is run by mouse
(`--click` only) and by pad with equal screenshots after every step and equal WRAM at the end:

- A member of unit 9 (not on the map): hover then click `200,200`, then hover and click the second member at `22,78`, YES
  at `64,191`, right click to leave. The pad pushes RIGHT, RIGHT, DOWN, DOWN, A, DOWN, A. The unit lists change and the
  monster (74) takes the freed slot.
- A stock character: one turn of the wheel down at `128,100` scrolls the picker to the stock panel (the pad's third
  RIGHT does the same); hover and click `200,40` opens the stock list, then the second character at `56,48`, YES, right
  click. Only the stock list changes, the unit lists stay, and the monster takes the freed slot. On the way back to the
  map the pad's B must come a frame after the right click for the end states to match, and the scratch bytes `$0A`,
  `$73`, `$0202`, `$04EE`, `$14E9` are not compared.

Not covered: neutral fights on other stages, terrains and monster classes, and how each plan changes the targets.

## Notes

- The tarot card pick needs one more click than the pad path expects between the pick and the reveal; this is the
  game's own flow (the same count of presses, text close plus pick plus confirm).
- Edge scrolling on the scroll map writes the game's own scroll request (`$A7` bit 5 / 4, the same bits
  `04:ACBF` / `04:ACD6` set when the cursor hits an edge), not a pad press.
- With the mouse never used (headless, no `--click`), per-frame state hashes are identical to the build before
  this change (checked: cold boot run through the tarot, and the three save states, interpreter and recompiled).
