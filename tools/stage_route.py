#!/usr/bin/env python3
"""Stages played by mouse only: from a cold boot through stage 0 (OGRE-66), 1 (OGRE-148, OGRE-149) and 2 (OGRE-152).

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
        print("\n".join(expand() + expand(ROUTE2, LAST_FRAME)))
    else:
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            err = run(sys.argv[1], sys.argv[2], tmp, frames=LAST_FRAME + LAST2_FRAME,
                      clicks=expand() + expand(ROUTE2, LAST_FRAME))
            for what, addr, need in CHECKPOINTS:
                if addr == "05:A4D5":       # stage 2 as well
                    what, need = "stage clear: Congratulations (stages 0, 1 and 2)", need + 1
                n = err.count("call %s " % addr)
                print("%-50s %s x%d (need %d)" % (what, addr, n, need))
