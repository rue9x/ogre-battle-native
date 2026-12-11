#!/usr/bin/env python3
"""Stages played by mouse only: from a cold boot through stage 0 (OGRE-66), 1 (OGRE-148, OGRE-149), 2 (OGRE-152) and 3 (OGRE-153).

usage: stage_route.py                  print the --click arguments (one per line, "F:x,y[,r|m|h]")
       stage_route.py <ogre> <install> run the route headless and report the checkpoints

No pad input is used (no --script, no --auto-dismiss): every step is a --click event, so every screen on the way
answers the pointer through the game's own routines (src/game/*.c). Frames are deterministic from a cold boot (the
game has no random input before the first battle, and the same clicks always give the same game).

Screen coordinates are in SNES pixels (256 x 224). Three kinds of click make up the route:

  * "anywhere" clicks on a dialogue page: (128,100) / (100,100) close a text box or message ("next page").
  * (90,175) is the one click that works in both places: on a text page it is "next page", on a yes/no list it lands
    on "NO" (the list sits at the bottom of the screen, YES is at x=64), so it is used for dialogue runs that may
    end with "Shall I repeat that?" or "Do you wish to pull a card?". A click that lands on nothing does nothing.
  * pointed clicks: the unit on the map, the MOVE icon (109,118) of the unit window, the destination on the map,
    and the "unit / town" choice box (unit icon (118,121), town icon (135,121)).

How the stage is won (event flags in docs/EVENTS.md, script S88E4 and the town scripts):
  Warren's castle (boss meeting 1, flag 20D), the two temples / towns (20E, 20F), Warren again (210), the same two
  places again (211, 212), Warren again (213), the hidden Walled City of Zeltenia on the small north-east island
  (Lans joins, flag 214), then Warren once more: the boss battle, and the stage is cleared.

After the clear: "Congratulations" (no input), DATA SAVE (click a slot), the world map (right click closes the menu
row, click on stage 1), the scene card (no input), the stage-1 map.

Stage 1: Lans's unit guards the headquarters (without a guard the enemy takes it and the stage is lost), the leader's
unit and three more units march to the enemy headquarters; the battles are automatic. The boss falls, then
"Congratulations", DATA SAVE, the world map and the stage-2 selection.

Stage 2 (ROUTE2): the Lord's unit stays at the headquarters, six units are deployed at the enemy headquarters. The army
is worn down on the way, so the route uses the battle command bar in some fights (tactics LEADER and a tarot card). It
ends on the world map after the clear and DATA SAVE.

Stage 3 (ROUTE3): the Lord's unit stays at the headquarters and seven units march to the enemy
headquarters. The boss stands in the back row, which only some attacks reach, so each unit gets the LEADER tactic in one
of its first fights. Unit positions, battles and damage depend on the frame of every click: a changed click in this or
an earlier route usually means searching the later clicks again.

Stage 4 (ROUTE4): one unit marches to the enemy headquarters; the Lord's unit stays. The routed army cannot win this
stage in daylight, so the test strengthens those two units first (STAGE4_POKES, a documented exception to mouse only;
all input is still clicks). ROUTE4 is not part of cold_boot().

Stage 5 (ROUTE5, OGRE-167): LANS's unit marches to the enemy headquarters and beats Deneb. It plays on from the stage-4
world map, so the strengthened stats are still there; it writes nothing itself. Not part of cold_boot() either.
"""
import os
import subprocess
import sys

# frame[-end/step]:x,y[,r|m|h]   (a range gives one click every `step` frames, end excluded; # starts a comment)
ROUTE = """
# --- title, new game, name, tarot questions, tarot card, world map --------------------------------------------
3400:90,127                  # title: New Game
3500-4281/40:128,100         # Warren's speech, next page (click anywhere)
4400:52,92                   # name entry: the letter A
4450:188,140                 # END
4560:60,191                  # "Is the name OK?" Yes
4900-9381/40:75,191          # sex and the tarot questions: the first answer each time, pages in between
9500:100,50                  # tarot deck: the text, then the card pick (hover and click), then the confirm
9600:100,50
9700:100,50
9800-10881/40:75,191         # card reveal pages
11000:128,100,r              # world map: right click closes the menu row
11200:196,104                # click on stage 0 (Castle of Warren)
# --- stage 0: the unit marches to Warren's castle (boss meeting 1) --------------------------------------------
12180:131,116                # the unit on the map; its window opens
12230:109,118                # MOVE
12280:105,60                 # the terrain plaque closes (a click anywhere)
12380:105,60                 # "Move the cursor to the destination" closes
12480:105,60                 # destination (the road north)
14180:100,100                # "Unit has finished moving" closes
14280:100,3,h                # pointer at the top edge: the map scrolls
14295:100,100,h              # pointer back to the middle: it stops
14380:100,85                 # the unit again
14480:109,118                # MOVE
14530:53,53                  # plaque, message, then the destination: Warren's castle
14630:53,53
14730:53,53
16780:100,100                # "has met with the enemy" closes
16980-18181/100:100,100      # Warren's first talk (boss meeting 1)
# --- the unit marches to the temple on the hill ---------------------------------------------------------------
20680:172,98
20780:109,118
20830:153,68
20930:153,68
21030:153,68
22680:100,100
22780:153,64
22880:109,118
22930:165,78
23030:165,78
23130:165,78
# --- temple: "You liberated", pull a card (YES), keep it (YES), then Warren's help pages ---------------------------
24180-24481/100:128,100
24680:64,175                 # "Do you wish to pull a card?" YES
24880-25181/100:128,100
25380:64,175                 # "Do you wish to keep this card?" YES
25580-27481/100:128,100
27530:90,175                 # "Shall I repeat that?" NO
27680:128,100
27780:128,100
# --- march to the trade city ------------------------------------------------------------------------------------
27880:131,105
27980:118,121                # unit / town choice box: the unit
28180:109,118
28230:229,116
28330:229,116
28430:229,116
29880-30181/100:128,100      # "You liberated ...", card question
30480:89,175                 # NO
30680-30881/100:128,100
31580-32581/100:128,100      # Warren's tutorial pages
32680:90,175                 # "Shall I repeat that?" NO
32880:128,100
32980:128,100
# --- march to the walled castle again (boss meeting 2: "try returning to the places you have freed") -------------
33880:127,105
33980:118,121
34180:109,118
34230:33,100
34330:33,100
34430:33,100
36280-36481/100:128,100
37180:109,118
37230:40,167
37330:40,167
37430:40,167
39180-40381/100:128,100
40680:90,175
40880:128,100
40980:128,100
41080:128,100
# --- back to the two freed places (flags 211 and 212): the town info plaque by the "town" icon of the choice box ---
42480:128,100
42580:128,100
42780:166,88                 # unit on the temple: choice box
42980:135,121                # the town icon: the name / population plaque
43280:128,100                # (plaque closes)
43480:166,88
43580:118,121
43780:109,118
43880:128,100
43980:128,100
44080:254,100,h              # scroll right
44092:128,100,h
44230:244,90
46780:128,100
46880:231,88
46980:109,118
47080:128,100
47180:128,100
47280:248,88
47580:128,100
49680:128,100
49980:230,84
50080:109,118
50180:128,100
50280:128,100
50380:254,100,h
50410:128,100,h
50480:158,88                 # onto the town
50880-52471/30:90,175        # its tutorial (card question and "Shall I repeat" answered NO)
52680:127,105
52780:118,121
52980:109,118
53080:128,100
53180:128,100
53280:30,104                 # the other place
54680-55191/30:90,175
55380:90,175
55680:128,100
55780:127,105
55880:118,121
56080:109,118
56180:128,100
56280:128,100
56380:45,163                 # Warren's castle (boss meeting 3, flag 213: "Zeltenia is on the north-east island")
57680-58371/30:90,175
58480:165,88
58580:118,121
58880:109,118
58980:128,100
59080:128,100
59180:254,3,h                # scroll up and right to the small north-east island
59230:128,100,h
59330:200,126                # Walled City of Zeltenia: "You found ...", the unit marches there
62130-62761/30:90,175
62880:150,100
62980:109,118
63080:128,100
63180:128,100
63280:140,119                # onto the city: "You liberated", Lans joins the army
64680-67561/30:90,175
67880:127,107
67980:118,121
68180:109,118
68280:128,100
68380:128,100
68480:2,222,h                # scroll back down-left
68540:128,100,h
68630:95,77                  # Warren's castle: boss meeting 4, the battle
73130-74451/30:90,175        # Warren's talk, "Let's do it!"
76280-77001/30:90,175        # the battle is automatic; Warren's last talk, then "Congratulations" (timer driven)
# --- stage clear to the stage-1 map (OGRE-148) -------------------------------------------------------------------
78400:128,130                # DATA SAVE: slot 1 (a right click leaves without saving)
79000:128,100,r              # world map: right click closes the menu row
79200:200,122                # click on stage 1 (Sharom); the "SCENE 2 Rally" card advances by itself
# --- stage 1: a guard unit (Lans) is deployed to the headquarters (OGRE-149) ---------------------------------------
80921:128,100,r              # map menu row
81021:86,118,h
81051:86,118                 # DEPLOY UNIT
81221:110,28                 # 2. LANS in the unit list
81421:128,100                # "It will cost 2410 Goth"
81621:64,175                 # "Deploy this Unit?" YES
81901:128,106                # destination: the headquarters itself
82201:200,200,r              # closes the menu row; the map runs again
82401:91,191                 # "Return LANS's unit to the base?" NO
82601:128,106                # "has finished moving" closes
# --- the leader's unit marches to the enemy headquarters in the north-west ------------------------------------------
82921:128,106                # the headquarters: "unit / unit / town" choice box
83101:112,121                # first icon: the leader's unit, its window opens
83221:109,118                # MOVE
83301:105,60                 # terrain plaque closes
83401:2,100,h                # edge scroll: left, left, up, left
83431:128,100,h
83491:2,100,h
83521:128,100,h
83581:128,2,h
83611:128,100,h
83671:2,100,h
83721:128,100,h
83811:133,65,h
83841:133,65                 # destination: the enemy headquarters
# --- three more units are deployed straight at the enemy headquarters ------------------------------------------------
84121:128,100,r              # map menu row
84221:86,118,h
84251:86,118                 # DEPLOY UNIT
84421:110,28                 # 3. WARREN
84621:128,100                # cost
84821:64,175                 # YES
85101:133,65                 # destination: the enemy headquarters
85401:86,118,h
85431:86,118                 # DEPLOY UNIT
85601:110,28                 # 4. PLUM
85801:128,100                # cost
86001:64,175                 # YES
86301:133,65                 # destination: the enemy headquarters
86601:86,118,h
86631:86,118                 # DEPLOY UNIT
86801:110,28                 # 5. PAD
87001:128,100                # cost
87201:64,175                 # YES
87501:133,65                 # destination: the enemy headquarters
87801:200,200,r              # closes the menu row
# --- battles on the way and the boss: automatic; only message pages and NO answers need clicks -----------------------
88401-141701/100:90,175
88451-141701/100:91,191
# --- stage 1 clear: Congratulations (no input), DATA SAVE, the world map, stage 2 ------------------------------------
144201:128,130               # DATA SAVE: slot 1
144801:128,100,r             # world map: right click closes the menu row
145401:184,132,h
145501:184,132               # click on stage 2; the "SCENE 3 Revolution" card advances by itself
"""

# Stage 2 (OGRE-152). Frames count from the stage-2 map (cold-boot frame LAST_FRAME), so that the CTest check can start
# from a save state of that frame.
ROUTE2 = """
# --- stage 2: six units are deployed straight at the enemy headquarters; the Lord stays at the base ------
102:128,100,r                # map menu row
202:86,118,h                 # DEPLOY UNIT (hover, click)
232:86,118
402:110,28                   # 2. LANS (first line of the unit list)
602:128,100                  # "It will cost N Goth"
802:64,175                   # "Deploy this Unit?" YES
1020:2,100,h                 # destination mode: edge scroll left, left, down
1080:128,100,h
1170:2,100,h
1212:128,100,h
1270:128,222,h
1396:128,100,h
1502:128,100                 # destination: the enemy headquarters
1802:86,118,h                # DEPLOY UNIT: 3. WARREN
1832:86,118
2002:110,28
2202:128,100
2402:64,175
2602:128,100
2902:86,118,h
2932:86,118
3102:110,28
3302:128,100
3502:64,175
3702:128,100
4002:86,118,h
4032:86,118
4202:110,28
4402:128,100
4602:64,175
4802:128,100
5102:86,118,h
5132:86,118
5302:110,28
5502:128,100
5702:64,175
5902:128,100
6202:86,118,h
6232:86,118
6402:110,28
6602:128,100
6802:64,175
7002:128,100
7302:200,200,r               # closes the menu row
# --- battles: message pages; command bar (right click) -> TACTICS -> LEADER, TAROT CARD -> card -> use (OGRE-152) ---
9310:90,175
13060:90,175
17410:90,175
21160:90,175
24610:90,175
28360:90,175
29710:90,175
30002:200,200,r              # open the command bar (a click outside the fight's wait is lost, so it is repeated)
30026:200,200,r
30050:120,118                # TACTICS
30200:48,60                  # LEADER
30320:104,118                # TAROT CARD
30470:80,36                  # the first card of the list
30620:80,36                  # the card is shown: use it
33778:90,175
34070:200,200,r
34094:120,118
34244:48,60
34364:104,118
34514:80,36
34664:80,36
36622:90,175
36772:91,191
37222:90,175
37514:200,200,r
37538:200,200,r
37562:120,118
37712:48,60
37832:104,118
37982:80,36
38132:80,36
41590:90,175
41882:200,200,r
41906:200,200,r
41930:120,118
42080:48,60
42200:104,118
42350:80,36
42500:80,36
45208:90,175
45350:200,200,r
49432:90,175
49574:200,200,r
52906:90,175
53048:200,200,r
57130:90,175
57272:200,200,r
60754:90,175
60904:91,191
61054:90,175
61204:91,191
61354:90,175
61504:91,191
61654:90,175
61946:200,200,r
61970:120,118
62120:48,60
62240:104,118
62390:80,36
62540:80,36
65698:90,175
65840:200,200,r
68572:90,175
68722:91,191
# --- stage 2 clear: Congratulations (no input), DATA SAVE, the world map ---------------------------------
72882:128,130                # DATA SAVE: slot 1
73662:128,100,r              # world map: right click closes the menu row
"""

# Stage 3 (OGRE-153). Frames count from the world map after stage 2: the save state of ROUTE2 frame LAST2_FRAME.
ROUTE3 = """
20:150,124,h                 # world map: hover, click on stage 3 (Pogrom Forest); "SCENE 4 Advance" runs by itself
100:150,124
2502:128,100,r               # map menu row
# --- seven units are deployed straight at the enemy headquarters; the Lord stays at the base -------------
2878:86,118,h
2908:86,118
3678:128,122                 # 8. TINKER (a line of the unit list)
4178:128,100
4578:64,175
# --- destination of the first unit: edge scroll, then the enemy headquarters -----------------------------
4778:2,100,h
4976:128,222,h
5106:128,112,h
5228:150,108
# --- 2. LANS ---------------------------------------------------------------------------------------------
5528:86,118,h
5558:86,118
5728:110,28
5928:128,100
6128:64,175
6328:150,108
# --- 3. WARREN -------------------------------------------------------------------------------------------
6628:86,118,h
6658:86,118
6828:110,28
7028:128,100
7228:64,175
7428:150,108
# --- 6. HOLLINE ------------------------------------------------------------------------------------------
7728:86,118,h
7758:86,118
7928:110,60
8128:128,100
8328:64,175
8528:150,108
# --- 4. PLUM ---------------------------------------------------------------------------------------------
8828:86,118,h
8858:86,118
9028:110,28
9228:128,100
9428:64,175
9628:150,108
# --- 7. BRUNO --------------------------------------------------------------------------------------------
9928:86,118,h
9958:86,118
10128:110,44
10328:128,100
10528:64,175
10728:150,108
# --- 5. PAD ----------------------------------------------------------------------------------------------
11028:86,118,h
11058:86,118
11228:110,28
11428:128,100
11628:64,175
11828:150,108
12128:200,200,r              # closes the menu row; the march starts
# --- battles: message pages (90,175); in a unit's fight the command bar (right click) -> TACTICS -> LEADER -> close ------
13962:90,175
14326:200,200,r
14497:120,118
14647:48,60
14767:200,200,r
17607:90,175
21226:90,175
23617:90,175
23918:200,200,r
24089:120,118
24239:48,60
24359:200,200,r
26936:90,175
27243:90,175
27548:200,200,r
27719:120,118
27869:48,60
27989:200,200,r
30921:90,175
33068:90,175
33400:90,175
33697:200,200,r
33868:120,118
34018:48,60
34138:200,200,r
37407:90,175
40088:90,175
43732:90,175
46637:90,175
46834:90,175
46988:90,175
47202:90,175
50263:90,175
50566:200,200,r
50737:120,118
50887:48,60
51007:200,200,r
54174:90,175
54476:200,200,r
54647:120,118
54797:48,60
54917:200,200,r
# --- stage 3 clear: Congratulations (no input), DATA SAVE, the world map ------------------------------------------------
62221:128,130                # DATA SAVE: slot 1
63001:128,100,r              # world map: right click closes the menu row
"""

# Stage 4 (OGRE-159), frames from the stage-3 world map. The army is strengthened first (STAGE4_POKES).
ROUTE4 = """
20:188,142,h               # world map: hover, click on stage 4 (Lake Jannenia); "SCENE 5 Advance" runs by itself
100:188,142
2502:128,100,r             # map menu row
2878:86,118,h              # DEPLOY: LANS's unit, "Move?", yes
2908:86,118
3078:110,28
3278:128,100
3478:64,175
3678:253,100,h             # scroll to the enemy headquarters (east, north), then off the border
3788:128,2,h
3844:128,112,h
3918:151,85                # destination: the enemy headquarters
4218:200,200,r             # close the menu row; the march, fights and the boss run by themselves
# --- messages of the march, the fights and the boss ---
5560:90,175
7482:90,175
7575:90,175
7814:90,175
9695:90,175
11654:90,175
13357:90,175
15906:90,175
17892:90,175
19874:90,175
21433:90,175
23016:90,175
23109:90,175
23292:90,175
25655:90,175
27517:90,175
27732:90,175
27864:90,175
28004:90,175
28150:90,175
28330:90,175
# --- stage 4 clear: Congratulations (no input), DATA SAVE, the world map ---
34027:128,130                # DATA SAVE: slot 1
34807:128,100,r              # world map: right click closes the menu row
"""

# Test-only pokes of ROUTE4 (owner decision on OGRE-159): HP, maximum HP, strength, agility and intelligence of the ten
# characters (roster ids 0-9) of the Lord's and LANS's units are raised once, at frame 1. Nothing else is written.
STAGE4_POKES = (["1:%X=999" % (base + 2 * i) for base in (0x099A, 0x0ADA) for i in range(10)]     # u16 per character
                + ["1:%X=%d" % (base + i, 250 * 0x101) for base in (0xF24C, 0xF2EC, 0xF38C)      # u8 each, two per write
                   for i in range(0, 10, 2)])

# Stage 5 (OGRE-167), frames from the stage-4 world map. No pokes of its own: the state still holds STAGE4_POKES' values.
ROUTE5 = """
20:160,162,h               # world map: hover, click on stage 5 (Deneb's Garden); "SCENE 6 Glass Pumpkin" runs by itself
100:160,162
2503:128,100,r             # map menu row
2879:86,118,h              # DEPLOY: LANS's unit, "Move?", yes
2909:86,118
3079:110,28
3279:128,100
3479:64,175
3679:2,222,h               # scroll to the enemy headquarters (south-west), then off the border
3793:128,222,h
3825:128,112,h
3961:150,125               # destination: the enemy headquarters
4261:200,200,r             # close the menu row; the march, fights and the boss run by themselves
# --- messages of the march, the fights and the boss ---
6015:90,175
8360:90,175
9958:90,175
12464:90,175
15174:90,175
16854:90,175
19220:90,175
21672:90,175
22443:90,175
24440:90,175
26852:90,175
28901:90,175
30810:90,175
31005:90,175
31153:90,175
31321:90,175
31541:90,175
31719:90,175
33121:90,175
33312:91,191               # Deneb: "Will you forgive me?" NO
33499:90,175
33672:90,175
# --- stage 5 clear: Congratulations (no input), DATA SAVE, the world map ---
38143:128,130              # DATA SAVE: slot 1
38923:128,100,r            # world map: right click closes the menu row
"""

# Stage 6 (OGRE-172), frames from the stage-6 world map. LANS's unit is made a flyer for its MOVE orders (the game refuses every
# destination inside the walled city to walkers, docs/UI.md): STAGE6_HOLDS hold the movement type of the unit ($19A7, the high byte
# is the route length and is rewritten by the game) at 0 while each order is made. Nothing else is written; all input is clicks.
STAGE6_HOLDS = ["3400-3690", "76802-77042", "78048-78288", "81049-81289", "121621-121861", "152113-152353"]
ROUTE6 = """
# DEPLOY: LANS's unit, as ROUTE5; the unit is made a flyer by STAGE6_HOLDS during the "Move?" answer
20:131,138,h
100:131,138
2503:128,100,r
2879:86,118,h
2909:86,118
3079:110,28
3279:128,100
3479:64,175
# --- order 1: scroll NW, click the castle; fights on the way, messages ---
3720:128,2,h
3840:128,112,h
3960:2,100,h
4120:122,124
4320:200,200,r
5200-31700/300:90,175
# --- fights go on until the enemy units are gone: messages only ---
31701-76701/300:90,175
# --- order 2: select the unit, MOVE, page, scroll, castle click; the unit stops short; scroll to find it ---
76712:130,110,h
76742:130,110
76802:111,119,h
76832:111,119
77002:105,60,h
77032:105,60
77102:2,100,h
77172:128,112,h
77202:128,2,h
77262:128,112,h
77302:2,100,h
77342:128,112,h
77402:152,80,h
77432:152,80
77502:200,200,r
77702:250,200,h
77762:128,112,h
# --- scroll further to the unit ---
77803:250,200,h
77858:128,222,h
77908:128,112,h
# --- order 3: a hop NW, no fight ---
77958:70,120,h
77988:70,120
78048:111,119,h
78078:111,119
78248:105,60,h
78278:105,60
78348:20,30,h
78378:20,30
78448:200,200,r
79648-80948/300:90,175
# --- order 4: scroll NW to the city, click the castle; a fight with the boss's escort ---
80959:22,28,h
80989:22,28
81049:111,119,h
81079:111,119
81249:105,60,h
81279:105,60
81349:2,100,h
81429:128,2,h
81479:128,112,h
# --- order 4b: the castle click and the messages ---
81535:12,86,h
81565:12,86
81625:200,200,r
82325-121525/300:90,175
# --- order 5 ---
121531:128,108,h
121561:128,108
121621:111,119,h
121651:111,119
121821:105,60,h
121851:105,60
121921:2,100,h
121971:128,112,h
# --- order 5b ---
122027:118,80,h
122057:118,80
122117:200,200,r
122817-152017/300:90,175
# --- order 6: the castle; the boss asks to surrender ---
152023:225,95,h
152053:225,95
152113:111,119,h
152143:111,119
152313:105,60,h
152343:105,60
152413:118,80,h
152443:118,80
152513:200,200,r
152813-182013/300:90,175
# --- the boss: Surrender? NO; the fight; stage clear ---
182019:91,191,h
182049:91,191
182609:91,191
183509:91,191
184409:91,191
185309:91,191
182309-185959/300:90,175
# --- stage 6 clear: Congratulations (no input), DATA SAVE (slot 1), the world map ---
188100:128,130
188700:128,100,r           # world map: right click closes the menu row
"""

# Stage 7 (OGRE-189), frames from the stage-7 world map (the save state of ROUTE6 frame LAST6_FRAME - 1). Stage 7 is the island
# Avalon (scene 8, "The Black Knight"), selected at the flag `140,105`. DEPLOY is as ROUTE5. The first order is a march to the
# castle in the north: scroll east (hover `254,112`, 92 frames), then north (hover `128,2`, 120 frames), click the castle. The
# march, the boss escorts and the boss run by themselves; only message pages need a click. No writes, no pokes.
ROUTE7 = """
20:140,105,h               # world map: hover, click on stage 7 (Island Avalon); "SCENE 8 The Black Knight" runs by itself
100:140,105
2503:128,100,r             # map menu row
2879:86,118,h              # DEPLOY: LANS's unit, "Move?", yes
2909:86,118
3079:110,28
3279:128,100
3479:64,175
3700:254,112,h             # scroll east, then north, to the castle
3792:128,112,h
3800:128,2,h
3920:128,112,h
4010:165,35,h
4040:165,35                # destination: the castle
4300:200,200,r             # close the menu row; the march, fights and the boss run by themselves
# --- messages of the march, the fights and the boss ---
5000-47300/300:90,175
# --- stage 7 clear: Congratulations (no input), DATA SAVE (slot 1), the world map ---
49467:128,130
50067:128,100,r            # world map: right click closes the menu row
"""

# Stage 8 (OGRE-192), frames from the stage-8 world map (the save state of ROUTE7 frame LAST7_FRAME - 1). Stage 8 is the Kastolatian
# Sea (scene 9, "Legend"). The start island is cut off from the rest of the map and the army is all walkers, so first the third unit
# is rebuilt as a flying squad by mouse (EDIT UNITS: REMOVE CHARACTER twice, ADD CHARACTER twice; 05:CF72 gives a unit the movement
# of its heaviest member): WARREN (roster id 10) and the two GRYPHONs of the stock (ids 47, 48). Then the flag `188,58` (plaque
# KASTOLATIAN SEA), DEPLOY, and the castle JABB `123,62` as the first destination. The unit flies on by itself (STAGE8_POKES).
ROUTE8 = """
20:128,100,r                # world map: menu row
80:109,105,h                # EDIT UNITS (army screen)
110:109,105
200:103,117,h               # REMOVE CHARACTER, unit 3, a character, "Are you sure?" Yes; twice
230:103,117
300:30,185,h
330:30,185
400:24,58,h
430:24,58
500:24,71,h
530:24,71
600:64,176,h
630:64,176
700:103,117,h
730:103,117
800:30,185,h
830:30,185
900:24,58,h
930:24,58
1000:24,71,h
1030:24,71
1100:64,176,h
1130:64,176
1300:128,100,r
1330:87,117,h               # ADD CHARACTER, unit 3, the message, a GRYPHON, the free slot
1360:87,117
1430:30,185,h
1460:30,185
1560:128,100
1700:24,128,h
1730:24,128
1800:104,58,h
1830:104,58
2150:128,100,r              # the list stays open for a second add; leaving it shows the question
2400:64,176,h
2430:64,176
2700:87,117,h               # ADD CHARACTER again: the second GRYPHON in the lower left slot; the unit is full, the question follows
2730:87,117
2800:30,185,h
2830:30,185
2930:128,100
3070:24,128,h
3100:24,128
3170:104,80,h
3200:104,80
3370:64,176,h
3400:64,176
3750:128,100,r              # leave the army screen
3900:128,100,r             # right click closes the menu row
4020:188,58,h               # world map: hover, click on stage 8 (Kastolatian Sea); "SCENE 9 Legend" runs by itself
4100:188,58
6503:128,100,r             # map menu row
6879:86,118,h              # DEPLOY: LANS's unit, "Move?", yes
6909:86,118
7079:110,44                # the unit window of the flying squad (HIGH SKY)
7279:128,100
7479:64,175
7700:123,62,h
7730:123,62                # destination: the castle north of the start
8300:200,200,r             # close the menu row; the march and the fights run by themselves
# --- messages of the march and the fights ---
9000-13000/300:90,175
# --- second order: the unit has landed at the castle JABB; across the sea to the enemy headquarters (the white castle, north-east) ---
13300:127,99,h             # the unit: its window
13340:127,99
13470:103,118,h            # MOVE, the plaque
13500:103,118
13650:128,100
13700:254,3,h              # scroll up, then right, to the headquarters
13800:254,100,h
13860:128,100,h
13900:178,62,h
13930:178,62               # destination: the enemy headquarters
# --- messages of the march and the fights ---
14100-51800/300:90,175
# --- stage 8 clear: Congratulations (no input), DATA SAVE (slot 1), the world map ---
54024:128,130
54624:128,100,r            # world map: right click closes the menu row
"""

# Test-only pokes of ROUTE8 (owner rule, OGRE-192): the flying squad's own units are strengthened once, at frame 1: WARREN (roster
# id 10) and the two GRYPHONs of the stock (ids 47, 48). HP and maximum HP 999 (`$099A`, `$0ADA`, u16 per character) and strength,
# agility and intelligence 250 (`$F24C`, `$F2EC`, `$F38C`, u8 per character). The clock, the enemies, the boss and the clear
# flags are not written.
STAGE8_POKES = (["1:%X=999" % (base + 2 * i) for base in (0x099A, 0x0ADA) for i in (10, 47, 48)]
                # pokes are 16-bit: id 11's own byte (60, 70, 43 in the stage-8 state) is written back unchanged in the high byte
                + ["1:%X=%d" % (base + 10, 250 | keep << 8) for base, keep in ((0xF24C, 60), (0xF2EC, 70), (0xF38C, 43))]
                + ["1:%X=%d" % (base + 47, 250 * 0x101) for base in (0xF24C, 0xF2EC, 0xF38C)])


def expand(text=ROUTE, offset=0):
    out = []
    for line in text.splitlines():
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        frames, pos = line.split(":", 1)
        if "-" in frames:
            span, step = frames.split("/")
            a, b = span.split("-")
            out += ["%d:%s" % (f + offset, pos) for f in range(int(a), int(b), int(step))]
        else:
            out.append("%d:%s" % (int(frames) + offset, pos))
    return out


# (what, game routine) pairs the run must reach: `--trace-call` prints "call BB:AAAA frame N"
CHECKPOINTS = [
    ("a unit enters a town (town script)", "05:B801", 3),
    ("a unit meets boss Warren (boss-meeting script)", "05:B881", 4),
    ("battle round over (stage_script2)", "05:B8A6", 2),
    ("stage clear: Congratulations (stages 0 and 1)", "05:A4D5", 2),
]
CLEAR_FRAMES = (76873, 141747)  # `05:A4D5` fires here; the screen then shows Congratulations for a few hundred frames
WINDOW_FRAME = 83181            # stage-1 map: the leader's unit window is open
STAGE0_FRAMES = 82000           # past the stage-0 clear, DATA SAVE and the stage-1 selection (for stage-0 checks)
LAST_FRAME = 146500             # the stage-2 map
BATTLE2_FRAME = 29990           # stage 2 (ROUTE2 frames): a fight, just before the command bar is first opened
CLEAR2_FRAME = 68735            # stage 2: `05:A4D5` fires here
LAST2_FRAME = 74900             # stage 2: the world map after DATA SAVE
CLEAR3_FRAME = 58074            # stage 3 (ROUTE3 frames): `05:A4D5` fires here
LAST3_FRAME = 64000             # stage 3: the world map after DATA SAVE
CLEAR4_FRAME = 29880            # stage 4 (ROUTE4 frames): `05:A4D5` fires here
LAST4_FRAME = 35900             # stage 4: the world map after DATA SAVE
CLEAR5_FRAME = 33995            # stage 5 (ROUTE5 frames): `05:A4D5` fires here
LAST5_FRAME = 39500             # stage 5: the world map after DATA SAVE
CLEAR6_FRAME = 185958           # stage 6 (ROUTE6 frames): `05:A4D5` fires here
LAST6_FRAME = 188900            # stage 6: the world map after DATA SAVE
CLEAR7_FRAME = 47325            # stage 7 (ROUTE7 frames): `05:A4D5` fires here
CLEAR8_FRAME = 51882            # stage 8 (ROUTE8 frames): `05:A4D5` fires here
LAST7_FRAME = 50300             # stage 7: the world map after DATA SAVE
LAST8_FRAME = 55000            # stage 8 (ROUTE8 frames): the world map after DATA SAVE


def cold_boot():
    """The clicks of all four stages for one run from a cold boot. The CTests split the run at the save states of frames
    LAST_FRAME - 1 and LAST2_FRAME - 1 (stage 2 frames); a state is written after its frame, so both give this run."""
    return expand() + expand(ROUTE2, LAST_FRAME) + expand(ROUTE3, LAST_FRAME + LAST2_FRAME)


def command(exe, install, out, shots=(), frames=LAST_FRAME, extra=(), clicks=None):
    cmd = [exe, "--data", install, "--user", os.path.join(out, "user"), "--no-sram", "--no-mods", "--headless", str(frames)]
    for c in expand() if clicks is None else clicks:
        cmd += ["--click", c]
    for f, name in shots:
        cmd += ["--shot", "%d:%s" % (f, os.path.join(out, name))]
    for _, addr, _ in CHECKPOINTS:
        cmd += ["--trace-call", addr]
    return cmd + list(extra)


def run(exe, install, out, shots=(), frames=LAST_FRAME, extra=(), clicks=None):
    cmd = command(exe, install, out, shots, frames, extra, clicks)
    return subprocess.run(cmd, capture_output=True, text=True, timeout=1200).stderr


if __name__ == "__main__":
    if len(sys.argv) == 1:
        print("\n".join(cold_boot()))
    else:
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            err = run(sys.argv[1], sys.argv[2], tmp, frames=LAST_FRAME + LAST2_FRAME + LAST3_FRAME, clicks=cold_boot())
            for what, addr, need in CHECKPOINTS:
                if addr == "05:A4D5":       # stages 2 and 3 as well
                    what, need = "stage clear: Congratulations (stages 0 to 3)", need + 2
                n = err.count("call %s " % addr)
                print("%-50s %s x%d (need %d)" % (what, addr, n, need))
