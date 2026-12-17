# How much would mountain shadows show? (I58, 2026-12-17)

Offline only: no game run, no build. Scripts and raw tables: `build\inv58\`. O = read from the game's code or data, or computed from them. I = inferred. G = my choice.

## Verdict: refuted as a general rule
"Shadows cover little and darken too little to notice" is **wrong for the mountain, canyon and crater missions** and **right for open country around midday**.
- Missions 0, 1, 4, 6, 9, 11 to 15: 13-59 % of the open land on screen is in cast shadow. All but mission 9 (weak morning sun) get clearly darker over much of it.
- Missions 2, 8, 16, 17 and Free Flight from 10:00 to 14:20: 1-17 %, with 1-8 % clearly darker.
- The builder's test place is one of the weak ones. At the same clock time, three points I chose near that airport give 4.5 % of the land in shadow and 2 % clearly darker.
- Seen from above, over all land within 10 km, the hypothesis looks right at midday (2-12 %). It fails on screen because a pilot flies low between cliffs, and the cliffs fill the view.

## 1. Time, sun and light

### Light model (O)
- Hourly colour tables 0x26AE60 (sun) and 0x26AFF0 (ambient), blended by the clock (0x1B1108). Checked against logged light words: directions and colours agree at 12:00 and 14:20.
- Two fill lights use the sun's colour at 70-100 % and 40-100 %. They turn with the sun, and no shadow removes them.
- Overcast (0-100) takes at most 20 % off the sun. The "dim" word takes its own percentage. Neither makes the sunlight less directional.
- The sun is due south at 12:00, 40 deg high. It sets at 17:15.

### Adventure missions
Mission start (0x1B0E70): 12:00, clock stopped, clear. Each mission's start routine (table 0x24CFA0) then changes it. Sun and ambient are red, green, blue after weather. Azimuth is from north: 90 = east, 180 = south.

| mission | start | clock | sun height / azimuth | sun colour | ambient | weather at the start |
|---|---|---|---|---|---|---|
| 0 Sekicyu | 12:00 | stands | 40 / 180 | 0.52 all | 0.07 all | overcast 40-100, dim 12-30 |
| 1 Mizu no seichi | 12:00 | stands | 40 / 180 | 0.64 all | 0.07 all | clear, changed by its script |
| 2 Kikyu | 12:00 | stands | 40 / 180 | 0.64 all | 0.07 all | clear, haze 30 |
| 3 Matenrou | 19:00 | stands | below horizon | 0.25 0.25 0.45 | 0 | night |
| 4 First | 12:00 | stands | 40 / 180 | 0.64, down to 0.38 | 0.07 all | clear, then overcast and rain within 5 km of one point |
| 5 Doukutsu | 12:00 | stands | 40 / 180 | 0.64 all | 0.07 all | clear |
| 6 Daikeikoku | 12:00 | stands | 40 / 180 | 0.64 all | 0.07 all | haze 20 |
| 7 Resya | 12:00 | stands | 40 / 180 | 0.64 all | 0.07 all | haze 50 |
| 8 Touka | 12:00 | stands | 40 / 180 | 0.64 all | 0.07 all | clear |
| 9 Mori | 8:00 | stands | 14 / 121 | 0.36 0.36 0.51 | 0.15 0.17 0.19 | haze 40 |
| 10 Kotei kiryu | 18:00 | 12 x | below horizon | 0.35 0.23 0.05 | 0.05 0.15 0.20 | haze 30 |
| 11 Kyodai sanmyaku | 12:00 | stands | 40 / 180 | 0.36 all | 0.07 all | overcast 100, dim 30 |
| 12 Kakou ruto | 7:15 | **follows height** | 6 / 114 to 40 / 180 | 0.32 0.32 0.47 to 0.51 | 0.12 0.17 0.21 to 0.07 | clear high up, overcast low down |
| 13 Keikoku | 12:00 | stands | 40 / 180 | 0.51 all | 0.07 all | overcast 100, dim 0-40 |
| 14 Daibakuhu | 12:00 | stands | 40 / 180 | 0.64, or 0.51 from 13 | 0.07 all | sets none of its own |
| 15 Virudoval | 12:00 | stands | 40 / 180 | 0.51 all | 0.07 all | overcast 100, haze 85, dim 0-30 |
| 16 Kuuchu kyuyu | 15:50 | 8 x | 16 / 237 | 0.58 0.58 0.54 | 0.10 all | clear |
| 17 Kuubo | 12:00 | stands | 40 / 180 | 0.36 all | 0.07 all | storm: overcast 100, dim 30 |
| 18 Free | stub | | | | | not a mission |
| 19, route 1 | 12:00 | stands | 40 / 180 | 0.36 all | 0.07 all | storm, then overcast |
| 19, route 2 | 8:00 | stands | 14 / 121 | 0.36 0.36 0.51 | 0.15 0.17 0.19 | haze 40, then overcast |
| 19, route 3 | 12:00, later 7:15 | stands | 40 / 180, later 6 / 114 | 0.64, later 0.32 0.32 0.47 | 0.07, later 0.12 0.17 0.21 | clear |

- **Mission 12:** the script sets the clock from the plane's height: 7:15 at 2,000 m and above, 10:13 at 1,000 m, 12:00 at 400 m, 13:11 at sea level.
- **Mission 16:** the sun sets after about 10.6 minutes of flight. At 5 minutes it is 16:30 and 9 deg high.
- Missions 12 to 15 flown as one chain: the start routine is skipped between them, so weather and clock carry over.

### Other modes
| mode | time |
|---|---|
| Free Flight | **the player's choice** on the forecast screen, which starts at 13:00 and steps 10 minutes. It then runs in real time. Two recordings started near 14:20 and 17:50 |
| Target | the same screen, but the clock stands still in flight |
| Sky Canvas | 12:00, stands. Course 10 starts at 16:48 (sun 5 deg), then runs about 475 x to 19:00 |
| Training | 12:00, stands. The fifth lesson starts at 16:30 in real time |

This corrects `GAME_CLOCK.md`: word 0x58BD60 is not only a replay's clock. It holds the forecast screen's time.

## 2. Share of land in shadow

**How measured.** Rays through all 5.6 million decoded land triangles, with the stored smooth normals.
- "From above": top surface by map area, within 10 km of the start or any checkpoint of the route (list 0x24C838).
- "On screen": views from the start and every checkpoint, at the checkpoint's height, facing the next one, 100 x 70 deg, all distances. Share of the land pixels.
- "Open": the same without land that has other land above it (caves, tunnels, overhangs).
- "Clearly darker": loses over 20 % of its stored colour value (G: my threshold).
- Free Flight: 18 mission starts, 150 m above ground, four headings each.

| mission, time | sun | above: cast / away | screen: cast / away | open: cast / away | open, clearly darker at 0.7 / 1.0 | under other land |
|---|---|---|---|---|---|---|
| 0, 12:00 | 40 | 3 / 1 | 42 / 47 | 59 / 22 | 51 / 54 | 73 |
| 1, 12:00 | 40 | 3 / 2 | 31 / 39 | 23 / 21 | 20 / 20 | 57 |
| 2, 12:00 | 40 | 4 / 1 | 6 / 7 | 6 / 7 | 4 / 5 | 1 |
| 3, 19:00 | none | none | none | none | none | |
| 4, 12:00 | 40 | 4 / 2 | 20 / 26 | 21 / 15 | 15 / 17 | 21 |
| 5, 12:00 | 40 | 4 / 2 | 31 / 44 | 1 / 1 | 0 / 1 | 76 |
| 6, 12:00 | 40 | 6 / 3 | 22 / 60 | 23 / 57 | 13 / 16 | 12 |
| 7, 12:00 | 40 | 7 / 3 | 38 / 28 | 18 / 7 | 16 / 17 | 57 |
| 8, 12:00 | 40 | 2 / 1 | 2 / 2 | 1 / 2 | 1 / 1 | 1 |
| 9, 8:00 | 14 | 22 / 15 | 50 / 27 | 47 / 10 | 2 / 5 | 61 |
| 10, 18:00 | none | none | none | none | none | |
| 11, 12:00 | 40 | 3 / 1 | 52 / 27 | 44 / 23 | 34 / 37 | 39 |
| 12, 7:15 | 6 | 31 / 29 | 52 / 31 | 56 / 27 | 34 / 39 | 12 |
| 12, 9:30 | 29 | 17 / 9 | 25 / 24 | 26 / 19 | 20 / 21 | 12 |
| 12, 12:00 | 40 | 12 / 5 | 27 / 21 | 27 / 18 | 20 / 22 | 12 |
| 13, 12:00 | 40 | 7 / 4 | 46 / 39 | 49 / 31 | 40 / 42 | 55 |
| 14, 12:00 | 40 | 6 / 3 | 39 / 40 | 39 / 25 | 36 / 37 | 57 |
| 15, 12:00 | 40 | 11 / 4 | 42 / 43 | 13 / 29 | 7 / 9 | 73 |
| 16, 15:50 | 16 | 12 / 8 | 12 / 54 | 10 / 52 | 4 / 6 | 10 |
| 16, 16:30 | 9 | 17 / 16 | 14 / 53 | 13 / 52 | 5 / 6 | 10 |
| 16, 17:00 | 3 | 26 / 26 | 18 / 52 | 17 / 52 | 6 / 7 | 10 |
| 17, 12:00 | 40 | 8 / 5 | 12 / 9 | 12 / 8 | 4 / 8 | 1 |
| 19 strip, 12:00 | 40 | 8 / 27 | 30 / 48 | 19 / 50 | 17 / 18 | 60 |
| 19 strip, 8:00 | 14 | 17 / 32 | 30 / 60 | 24 / 65 | 19 / 22 | 60 |
| 19 strip, 7:15 | 6 | 27 / 39 | 26 / 72 | 25 / 71 | 18 / 20 | 60 |
| Free Flight 8:00 | 14 | 17 / 11 | 20 / 19 | 20 / 18 | 2 / 4 | 3 |
| Free Flight 10:00 | 33 | 6 / 3 | 10 / 12 | 10 / 11 | 6 / 7 | 3 |
| Free Flight 13:00 | 38 | 5 / 3 | 9 / 11 | 8 / 10 | 6 / 6 | 3 |
| Free Flight 14:20 | 30 | 8 / 4 | 9 / 13 | 9 / 12 | 7 / 7 | 3 |
| Free Flight 15:30 | 19 | 13 / 7 | 16 / 16 | 16 / 15 | 9 / 13 | 3 |
| Free Flight 16:00 | 14 | 18 / 10 | 24 / 18 | 23 / 17 | 5 / 17 | 3 |
| Free Flight 16:30 | 9 | 26 / 16 | 39 / 20 | 39 / 20 | 7 / 10 | 3 |
| Free Flight 17:00 | 3 | 46 / 30 | 55 / 27 | 55 / 26 | 7 / 10 | 3 |
| Sky Canvas 10, 16:48 | 5 | 28 / 19 | 9 / 24 | 8 / 21 | 1 / 2 | 10 |

- Numbers are percent. Sun = height in degrees.
- Shadows bunch up. In mission 4, 7 of 13 views have over a tenth of the open land clearly darker; in mission 13, 11 of 15; in Free Flight at 14:20, 9 of 72.
- Missions 5, 7 and 15 show shadow mostly in caves and tunnels. The shadow build uses its weaker roof strength (0.4) close under a roof, so there the 0.7 and 1.0 figures overstate it.

## 3. Brightness kept in cast shadow
Percent of the unshadowed colour value, as stored in the picture. Slope = 30 deg, facing the sun.

| light | flat, 0.7 | flat, 1.0 | slope, 0.7 | slope, 1.0 |
|---|---|---|---|---|
| 12:00 clear | 58 | 40 | 43 | 19 |
| 12:00 storm (11, 17) | 61 | 45 | 47 | 25 |
| 13:00 | 61 | 45 | 47 | 24 |
| 14:20 | 70 | 57 | 55 | 35 |
| 15:30 | 80 | 71 | 63 | 46 |
| 16:00 | 85 | 78 | 66 | 52 |
| 8:00 (mission 9) | 87 | 82 | 66 | 51 |
| 16:30 | 91 | 87 | 71 | 59 |
| 7:15 (mission 12) | 94 | 92 | 72 | 59 |
| 17:00 | 97 | 96 | 77 | 67 |

So late and early the shadows are long but faint on flat ground: the sun gives it little light to lose. The strongest mix of size and depth in Free Flight is about 15:00 to 16:00.

## 4. What would make them clearer
Percent kept on flat ground / on the sun-facing slope.

| option | 12:00 | 14:20 | 16:00 | lit parts |
|---|---|---|---|---|
| strength 0.7 (today) | 58 / 43 | 70 / 55 | 85 / 66 | unchanged |
| **strength 1.0** | 40 / 19 | 57 / 35 | 78 / 52 | unchanged |
| 1.0, and fill lights + ambient x 0.6 in shadow | 24 / 12 | 34 / 21 | 47 / 31 | unchanged, but see below |
| 1.0, sun lowered to 18-20 deg | 56 / 23 | 66 / 38 | already lower | flat ground loses 28 % (12:00) or 14 % (14:20) |

On screen, share clearly darker (all land) and mean brightness of the land against the game's picture without shadows:

| option | mission 4 | mission 6 | mission 13 (clear sky) | Free Flight 13:00 |
|---|---|---|---|---|
| 0.7 | 14 %, -7 % | 12 %, -6 % | 40 %, -23 % | 6 %, -2 % |
| 1.0 | 15 %, -10 % | 15 %, -9 % | 42 %, -32 % | 7 %, -3 % |
| 1.0 and x 0.6 | 20 %, -14 % | 22 %, -15 % | 46 %, -41 % | 9 %, -5 % |
| 1.0, sun at 18 deg | 40 %, -34 % | 17 %, -19 % | 46 %, -40 % | 23 %, -30 % |

- **Strength 1.0** leaves exactly the light the game already gives to land turned away from the sun, so nothing gets darker than the game's own light allows.
- **Cutting the fill lights and ambient** goes darker than that. I: it also draws a seam where a hillside turns away from the sun, because one side is cut and the other isn't. Avoiding the seam means darkening all land turned away, which is 10-57 % of the open land on screen in most missions.
- **A lower sun** adds the most shadow, but dulls all flat ground and changes the look of every mission. Moving only the shadow direction keeps the lit parts, but then shadows and shading disagree.

**Recommendation: strength 1.0, with the game's own sun, fill lights and ambient.** Judge it in mission 6 or 13, or in Free Flight over mountains at 15:00 to 16:00, not near the carrier airport.

## Decision to take with it
`SHADOWS.md` proposes fading shadows out with overcast. I found no use of the overcast word in the shadow build's sources. With that fade, missions 11, 13, 15, 17 and 14 (when reached from 13) would lose their shadows, and 0 much of them: several of the missions where they show most.
The game itself keeps a directional sun under full overcast, so leaving the fade out matches its light. Crisp shadows under a grey sky may still look wrong: for the owner's eye.

## Not checked
- Any picture or headset view. "Clearly darker" is a number, not what an eye reports.
- Textures, haze and fog. Haze 40-100 in several missions would weaken distant shadows.
- Flight lengths, and the paths between checkpoints. Views are weighted equally, and checkpoints are often in tight places, so typical flight may show less.
- Mission start heights (30 m above ground assumed). For mission 19 only the strip is measured, not its three starts.
- Weather changes inside missions, beyond the values listed. Mission 12's height rule is read from code, not seen in a run.
- Shadows from trees, buildings and aircraft, and on the sea.
