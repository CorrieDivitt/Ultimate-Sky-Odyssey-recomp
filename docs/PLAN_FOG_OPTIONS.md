# Plan: fog and the options menu (2026-12-18b)

Status (2026-12-19): **carried out, with changes. The text below this box is the original plan and is kept for the record; where it differs, this box is right.** All on branch `view`, helper checks only, not yet flown by the owner. Evidence: `docs\HYPOTHESES.md`, session 2026-12-18b.

- Part 1 (fog): F1 was built (B76, `SKYO_FOG_MODEL`) and flown. The owner then found the FOG row pointless (it only pulled the distance fade closer) and decided to **remove the FOG row** (B78, `SKYO_OPT_FOG_ROW=0`). DRAW DISTANCE alone now decides: STOCK = the original fog; other steps fade over the last 20% of the distance in our own passes; MAX = no limit.
- Part 2 (options menu): O0 done (I75: the pause redraws the 3D scene every field; owner confirmed the picture). O1 done (B78 flat, B79 VR board; `SKYO_PAUSE_OURS`). O2 done in part (B79, `SKYO_OPT_LIVE`): live = TIME OF DAY, UFO LOOK, UFO GLOW, DRAW DISTANCE; on resume = WORLD SCALE, HIDE PARTS, HORIZON LOCK, LANDING GUIDE, LIGHTNING; restart = SPORTS MODEL. O3 (owner run) is open.
- Part 3 (enhanced fog): E0 done (I79: the main fault is 77 "cut wall" sides, 271 km). Owner decision: no separate row; a **SMART step of DRAW DISTANCE between 30 KM and MAX**. E1 built as B80-B82: SMART = MAX + a placed fog cover (`SKYO_FOG_SMART`, map farland_smartfog2.bin, integrated along the view ray, sky colour of the hour; runways clear). Sea-level cliff faces on the cut walls also exist (`SKYO_FAR_SKIRT_SEA`, fade from `SKYO_FAR_SKIRT_ALT` 1500 m over `SKYO_FAR_SKIRT_BAND` 500 m) but are off under SMART. Owner 2026-12-19: both are "a really good start"; locked in. `SKYO_FOG_PLACED` and `config\fog_places.ini` were never built.
- Open: SMART tuning from the owner's flight notes (bank too solid from low); slow motion at 30 KM (the game's own half rate under load); the repeated filler squares; the plain rectangles on the north island.

## What we know
- Stock fog, clear weather: none to about 1 km, half at 1.3 km, full at the 2 km limit (game code 0x1B1700; checked against an earlier PS2 GS dump).
- The start is not fixed. The game's weather value pulls the fog and the far limit in together: at value 40, fog runs 0.7 to 1.6 km; at 80, 0.3 to 1.2 km. Read from code only, not yet seen in a stock picture.
- Our B75 fog is the stock formula stretched over the raised draw distance (at 12 km: 1.7 to 11.3 km; HEAVY starts at 0.9 km). That is the haze near the player.
- The pause screen falls back to the game's 4:3 picture because our renderer steps aside there; our menu redraws a held flight frame instead (from code, not seen in a run).
- About half the menu rows already change live behind the menu. Fog, time of day, UFO look, hide parts and horizon lock are fixed into the held frame.

## Part 1: fog

### Step F0: owner answers (done, 2026-12-18b)
1. The owner wants fog to work like the original game's.
2. Decision: like the original, in proportion to the chosen draw distance.
3. Enhanced fog: see Part 3.

### Step F1: one fog function (builder, one switch `SKYO_FOG_MODEL`, 0 = today's B75)
- The original's fog curve, including its weather, with every distance multiplied by (chosen draw distance / 2 km).

| Draw distance | Clear: starts / half / full | Hazy (40): starts / full | Heaviest (80): starts / full |
|---|---|---|---|
| STOCK 2 km | 1.0 / 1.3 / 2.0 km | 0.7 / 1.6 km | 0.3 / 1.2 km |
| 12 km | 6.0 / 8.0 / 12 km | 4.1 / 9.5 km | 1.8 / 7.1 km |
| 30 km | 15 / 20 / 30 km | 10 / 24 km | 4.5 / 18 km |

- At STOCK the result is the original's fog.
- One function, used by the game's meshes and by all our own passes (land, far land, sea, far objects), measured as straight-line distance from the eye, so it does not move when the head turns in VR and has no seam where the two meet.
- Fog is no longer fixed into the picture's vertices, so it can preview live in the menu.
- The old layers (edge fog, fog fix, radial, B75 curve) are folded in or switched off by default. No new layer on top.
- Open point for the owner's run: at long distances storms thin out in proportion (the skeptic's concern).

Menu rows after the change: DRAW DISTANCE (as now) and FOG (OFF / ON). FOG DENSITY goes away.

### Step F2: checks
- Helper: one stock-look frame in hazy weather to confirm the weather part against the code, and a contact sheet of the new model at 2 / 12 / 30 km in clear and hazy weather, flat and VR.
- Owner: one flat and one VR run.

Not proven yet: the weather curve in a stock picture; fog colour by hour; who resets the weather value each frame in Free Flight.

## Part 2: options menu

### Step O0: one pause check (helper, one short run, before any code)
Dump one paused frame to learn: does the pause redraw the 3D scene or show a saved copy; is there a full-screen dim layer; can the pause text be told apart from the HUD. The design below depends on the answers.

### Step O1: pause screen in our look (builder, switch `SKYO_PAUSE_OURS`)
- While paused, show the held flight frame in our look, full width, as behind our menu, with the game's pause text on top.
- Hold it for the few frames after unpausing so there is no 4:3 flash.
- Flat first, then the same for VR.
- Risks to check: HUD drawn twice, the dim layer covering only the 4:3 box, pauses in missions, Adventure and replays.

### Step O2: live preview for every row (builder, switch `SKYO_OPT_LIVE`)
- Already live: shadows, texture packs, field of view, render scale, HUD size and width, VR HUD distance and size.
- Fog and draw distance: live once step F1 is in.
- Rows fixed into the held frame (time of day, UFO look, hide parts, horizon lock, world scale, landing guide): let the game advance one frozen step when the row changes, so the held frame is rebuilt with the new setting. To be proven on TIME OF DAY first; if a frozen step is not possible, those rows keep "applies on resume" and say so.
- Sports Model stays "needs restart", labelled.
- Fix in passing: UFO GLOW never applies without a restart; UFO LOOK can only be switched if the game started with it on.

### Step O3: owner run
One flat and one VR run covering the pause look and live preview together, each with its own switch.

## Part 3: enhanced fog (owner idea, 2026-12-18b)
In Free Flight, fog placed by hand over the whole map: around the map's edges and wherever it looks bad from the air (shorelines, seams, broken parts), so the map looks good from most angles.

### Step E0: survey (investigator, before any code)
- A top-down map of the Free Flight world from our land data, with the bad spots marked: world edges, shorelines, seams between land squares, holes and broken parts. Pictures from several heights.
- How the original's own fog-zone objects work and where they sit, in case they can be reused.
- How to draw placed fog in our renderer: low-lying fog banks (position, radius, height, thickness) added to the fog function from step F1, so it needs F1 first.

### Step E1: build (builder, switch `SKYO_FOG_PLACED`, menu row ENHANCED FOG)
- Fog banks listed in a plain file (`config\fog_places.ini`), so spots can be added or tuned without a rebuild.
- A first set placed from the survey; the owner flies it and names what still looks bad.

Not known yet: how many spots there are, whether low fog banks hide shorelines well from high up, and the cost in VR.

## Order
O0 (cheap, independent) and F1 in turn, F2, O1, O2, O3, then E0 and E1 (they build on F1). The owner's VR run of branch `view` (b75_vr, chase camera in VR) can happen any time no helper is running.
