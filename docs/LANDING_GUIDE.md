# The landing guide (yellow / orange / red stripes before the runway): in the Japanese trial, emptied out in retail (I50, 2026-12-16)

O = observed in code or data, I = inferred, G = guess. Static reading of the trial disc PCPX-96314 (ELF dated 30 Nov 2000, gp 0x28B6F0), the USA retail ELF
(`SLUS_201.34` 1.10, gp 0x289570) and the Sep 2000 prototype ELF. **No game run was made**, of the trial or of retail.

## Answer
- O: the trial has a routine set for it. Its own text calls it "the orange frames": "Follow the orange frames to land." The code's colours, the pulse and the gear message match the owner's screenshot (I: same thing).
- O: retail does not have the routine. The slots are still there, but empty: effect class 0xA1 has update 0x19BA50 and draw 0x1AFBC8, both a bare return, and no direct call that creates class 0xA1 was found.
  Object type 0x92 (0x17D6C0) is a short generic model routine instead of the guide. The prototype has the same generic / empty object routines for types 0x91 to 0x9E.
- So there is **no flag to turn on in retail**. The first version of this page said "not in retail"; that stands. It also called the stripes ground paint and the release unknown; both were wrong.

## How the trial does it (trial addresses)
| part | address | what it does |
|---|---|---|
| set-up at flight start | 0x1F7D20 (from 0x1410A0) | O: only if the aircraft index 0x28614C is 0, 1 or 2 and the stage 0x2850AC is 4 or 7. Creates object 0x91 (take-off help) and 0x92 (landing help). No test of the training mode here |
| landing help | 0x17E6B0 | O: a sequence by distance from the aircraft to the goal runway's centre (id at 0x3889E0): under 2200 "press the button to lower your landing gear", then the stripes, then under 1800 with the gear state set "follow the orange frames" (with the air brake and throttle buttons), and on stage 7 "the guide ends here". Going beyond 2500 resets it. On both stages the take-off point is more than 2500 from the goal runway, so it shows only on arrival |
| stripes, create | 0x17E828 to 0x17E97C | O: 25 effects of class 0xA1. Start at the runway centre, heading 135 degrees (stage 4) or 90 (stage 7), first step 200, then 60 apart; each step turns the path by pitch +0.8 / yaw +0.6 degrees (stage 4) or +0.6 / +0.9 (stage 7). Constants at 0x263D10 |
| stripe, update | 0x19D5B0 | O: colour red 255, blue 96, green 191 - 64 x sine, one cycle in 64 counts, each stripe 8.5 counts after the last: a wave from yellow to red-orange. Removed when the aircraft is more than 2500 from the goal runway |
| stripe, draw | 0x1B1A48 | O: one flat plate, 40 by 30, no texture, normal alpha blending (0x44); alpha rises from 0 at the runway end to 204 at the far end (128 = solid); skipped beyond 2000 from the view |
| button icons | 0x1F7DE0 (0x1F7E28, 0x1F8180) | O: pulsing pad buttons and sticks beside the message |
| message box | 0x1F83B0 | O: prints the text with the right button name for the pad set-up |

- I: this is a curved **path in the air**, not paint on the ground: it climbs to roughly 250 (stage 4) or 190 (stage 7) at about 1600 from the runway centre. Calculated from the constants, not seen.
- O: on stage 4 the heading (135) is the goal runway's own axis and the first step (200) is about half its length (about 396), so the path starts at the runway's end.
- I: units are metres and the 25 stripes appear one per game frame (the counter's increment was not read).
- O: the trial's in-flight tutorial messages belong to the same system: object 0x91 gives the take-off ones (throttle, ease the nose up, raise the gear), object 0x92 the landing ones.
- O: object 0x9E (0x17EB18, empty in retail; made by 0x137F28) is another trial-only routine that steers the aircraft's angles. Not followed up.

## Ways to show the game's own guide in the USA version
| way | verdict |
|---|---|
| a. change a word or flag in retail | Not possible (I, strong): nothing behind the flag |
| b. call a leftover routine in retail | Not possible: the leftovers are bare returns (O) |
| c. take the code from the player's own trial disc at set-up | Possible in principle, large and fragile (I): the routines must be moved to new addresses, every call and data address changed to its retail partner, and the game recompiled. Every player would need that rare disc |
| d. the trial's exact numbers and rules, through retail's own effect system | **Best (I).** Everything the stripes call still exists in retail (create 0x19EA80, remove 0x19EB70, runway position 0x1F11D0, distance 0x13F608, move 0x182B50, transform 0x19EF58, draw list 0x19C350), and class 0xA1 is free. Small to medium: about 250 instructions in the trial, as our own code behind a switch, off by default. Players need only the USA disc |

- Stage 4 starts at the same place and has the same goal runways (0x1001, 0x1002) in both versions (O). Stage 7 uses the same goal runway ids (0x1015, 0x1016) in both (O); the runway records' first corner coordinates are identical too.
- I: d would not touch flight, score or save code. It uses up to 25 effect slots; whether that crowds out other effects is unchecked.
- Faithful means stages 4 and 7 and three aircraft only. Other missions would need a heading and curve per runway, which the trial does not have: that would be our addition.
- Retail still has "Lower your landing gear." in English. The "orange frames" line was not found in retail: leave it out or translate it.

## What retail has in the same place
- O: training = mode word 0x283F7C == 3. Seven lessons, update functions in table 0x25BFF0: 0x14E870 (take-off, turn, landing), 0x14EE60, 0x14F360, 0x14F698,
  0x14F9C0 (carrier), 0x14FD40 (supply drop), 0x1501A8 (test flight in a special aircraft). Step counter 0x284278.
- O: lesson 0x14E870 runs the landing as text steps by distance to the airstrip (0x550D38): 2500 m, 2000 m, 1500 m. The 2000 m step is "Lower your landing gear."
  (skipped for aircraft 1, 8, 9, 10). It is plain text: no button name, no button icon.
- O: when the player is told to come in, the lesson writes the goal position 0x382428.., the goal runway id 0x3823E0 and the flag 0x283FAC = 1.
  Direct references found read 0x283FAC only in the lesson pass / fail test (0x15092C) and in the minimap (0x1D4D20). The goal position is read for drawing only by the minimap.
- O: from the seven lessons and the mode's update function, no direct call chain (5 levels deep) reaches the effect creator 0x19EA80 or the world quad routines (0x1B4010, 0x1B4160, 0x1B3918, 0x1B4260).
  Calls through pointers are not covered by this search.

## Where the stripes were looked for in retail (first search)
| place | result |
|---|---|
| Runway list (walker 0x1F0FF0 / 0x1F1008) | O: used by lookups (0x1F1060, 0x1F12A8) and the minimap (0x1D3B78). No world drawing found |
| Effect classes: draw table 0x266310, update table 0x266710 | O: real code in classes up to 0xA0, plus 0xF0 and 0xF3 (made by the weather code: grey line particles); the rest are empty. The Sep 2000 prototype (draw table 0x26BBD0) has the same list; only a few entries differ in code (0x54, 0x6A, 0x7C, 0x92 and stubs). Not every class was read in full |
| GIF tags for flat, untextured shapes (in data and in code) | O: the fixed-colour world ones are a light beam (0x1A2108), a yellow lamp glow (0x1A2448), a ring (0x1A4908), line effects and smoke / sky canvas (0x14A900); the others are the general model, land and sea routines. None read makes a row of separate stripes. A tag built in an unusual way would be missed |
| Colour constants (float, yellow / orange / red) | O: none forms a yellow-orange-red sequence |
| Models (OBJ 378, OBJJ 11) | O: the long flat ones have no yellow, orange or red vertex colours; the 20 m wide ones read are grey embankments (I: railway). Textures were not checked |
| Text (ELF, TEXT.DAT, USA_TXT.RES, both ELFs' Japanese) | O: no guide or button-style gear prompt. A few Japanese lines are left in TEXT.DAT (tanker found: "use the action button to request refuelling"; an instructor scolding), none about landing |

## The debug flag "12 RunWay Disp" is something else
- O: it is bit 0x10 of byte 0x3825CD (flag menu 0x1347A0). In the prototype the same flag prints the id and corner coordinates of the runway under the aircraft as text (0x1F4208).
- O: in retail that print routine is gone and no direct reader of the bit was found. Setting it should do nothing (I).

## Not checked
- Any run. The trial's pictures would need: its own recompiled build in a separate folder, then stage 4 flown (or replayed) back to within 2200 of the goal runway in aircraft 0 to 2.
- The names of stages 4 and 7 and of aircraft 0 to 2, and whether the trial's menu offers both stages.
- The exact sign of the climb, the gear field's meaning, and calls through pointers in retail.
- The Mar 2001 PAL review build and the full Japanese release: either may have the guide too.
