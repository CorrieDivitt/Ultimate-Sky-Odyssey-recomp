# Cockpit design: real cockpits, gauges in the cockpit, virtual stick and throttle (I5, 2026-12-14)

Design research only. No code changed, no game run. O = observed (file:line, picture, address), I = inferred, G = guess.
Context: owner decision 2026-12-12b "cockpit = the game's own plane, no made-up cockpit" (`docs\HYPOTHESES.md:13`); owner 2026-12-14 work item (4) now asks for
real cockpits, key HUD items as cockpit gauges, and a virtual stick/throttle that follow the HOTAS (`docs\HYPOTHESES.md:219`). **The coordinator should confirm with the owner that (4) replaces the 12-12b rule
(an interior of our own drawn INSIDE the game's plane).**

## 1. The game's aircraft and the real aircraft behind them
Aircraft records (O, `docs\PLANE_UNLOCK.md`): 11 records, names in the save at 0x3825F0 + i*0xE4. Model slot = record index is proven for slot 1 only (`docs\SEAT_PER_AIRCRAFT.md`).
Real cockpit layouts below are from general knowledge (G) unless a source is named. Pictures are for layout only; none is copied into the repo.

| # | game name | real aircraft (I from name / ELF strings `Shinden, F117, Me262, Ufo`, `docs\MODELS.md`) | real cockpit: key instruments and layout | throttle / stick |
|---|---|---|---|---|
| 0 | Bf-109 CUSTOM | Messerschmitt Bf 109 (customisable parts) | separate flight sub-panel: airspeed upper left, altimeter on the same sub-panel, rate of climb upper right, **repeater compass at the bottom** (K-4 handbook, airpages.ru); turn/bank and AH centre (G); engine group (boost ATA, RPM, temps, fuel) right (G); Revi gunsight above centre; cramped, heavily framed canopy | throttle lever on the left wall (G); centre stick; trim wheel left (G) |
| 1 | SWORDFISH Mk.I CUSTOM | Fairey Swordfish (biplane; in game a yellow customised biplane, `docs\showplane_images\`) | open cockpit, small windscreen; RAF standard **blind-flying panel ("basic six")**: top row airspeed, artificial horizon, rate of climb; bottom row altimeter, direction indicator, turn and slip (Wikipedia "Blind flying panel"); 5 panel versions over production (ww2aircraft.net forum); engine RPM/boost/oil around it, P-type compass low centre (G) | throttle left (G); spade/ring-grip centre stick (G) |
| 2 | PULSE JET "TEST TYPE" | fictional (G) | none real: use the generic prop/jet class | generic |
| 3 | SHINDEN | Kyushu J7W1 Shinden (canard pusher, 2 built; the one survivor is at NASM) | no panel photo found; Japanese Navy set (G): airspeed, altimeter, turn/bank, rate of climb, compass, RPM, boost, oil, fuel; references: NASM object page, Bunrin-Do book (panel pages listed by largescaleplanes.com), Zoukei-Mura 1/48 kit decal (cybermodeler.com) | throttle left, centre stick (G) |
| 4 | SHINDEN-KAI | J7W2 jet version, never built (fictional) | reuse #3 | reuse #3 |
| 5 | Stealth Jet | Lockheed F-117A ("F117" string) | HUD; **two multifunction displays** left and right, a digital moving map (OCIP upgrade; f117sfa.org), small analog standby gauges; NMUSAF has front-panel photos (US Air Force photos) | twin throttles left console (G); centre stick (G, not confirmed by search) |
| 6 | Me-262 | Messerschmitt Me 262 | **offset panel** (Wright Field photo caption, NASM): flight instruments left/centre (airspeed, AH/turn, altimeter, climb, repeater compass), engine instruments in pairs right (2x RPM, exhaust temp, fuel/oil pressure) (G); Revi gunsight | two throttle levers left console (G) |
| 7 | F4U CORSAIR | Vought F4U Corsair | 4 instrument panels + 2 side consoles (F4U-5, forum); flight group centre-left (airspeed, gyro horizon, altimeter, DG, turn/bank, climb), engine group right (RPM, manifold pressure) (G); gunsight on top; deep cockpit | throttle quadrant left console (G) |
| 8 | AUTOGYRO XG-1 | fictional autogyro (G) | generic open cockpit: airspeed, altimeter, rotor/engine RPM | generic |
| 9, 10 | UFO TYPE SILVER / GOLD | fictional | out of scope (owner item 3 excludes UFOs); 2 and 11 seated aliens in the dome (`docs\MODELS.md`) | none |

Practical sizes (G, standard aviation): flight instruments 3 1/8 in (80 mm) bezels, small engine gauges 2 1/4 in (57 mm); panel 0.6-0.8 m from the eye, its top 15-25 cm below eye level.
Useful conclusion (I): the WWII types (0, 1, 3, 6, 7) share one pattern: a "basic six"-like flight group centre/left, engine gauges right, compass low, throttle on the LEFT, stick in the centre. Only #5 is a glass cockpit.

## 2. What the game's own plane gives in first person (O pictures, run-3 aircraft = slot 1 only)
- `docs\pilot_images\pilot_before_after.png` (seat + pull-back, pilot hidden on the right): a yellow windscreen frame, the fuselage top running to the engine, and **a brown panel face below the windscreen with a low-resolution, blurred texture of lighter rectangles** (G: a painted instrument panel). `docs\MODELS.md` says no panel NODE exists; this face is likely part of the fuselage mesh (inward faces were "NOT checked" there). Surprise, see below.
- `docs\showplane_images\showplane_sheet.png` D/E/F: upper wing overhead (needs `SKYO_VR_GAME_NEAR=0.1`), struts, cylinder heads, a blue round disc with N/S/E letters on top of the fuselage ahead of the pilot (A, D-F; origin unknown: model texture or a game HUD object, not checked).
- `docs\pilot_images\pilot_lookdown_before_after.png`: looking down from the seat shows the closed yellow fuselage top: no floor, seat, stick or throttle.
- `docs\nearparts_images\nearparts_before_after.png` F: looking up shows the wing underside.
- Other aircraft: no first-person pictures yet; their seats fail today (Shinden, Shinden-Kai, Stealth; owner item 3, investigator I3). Canopies are separate nodes (`docs\MODELS.md`); glass drawing in first person never checked.
- Conclusion (I): the game offers an exterior shell with a cockpit opening (biplane) and at most a blurred panel texture. Anything readable must be ours.

## 3. Live values available for real gauges (from our docs; P = 0x375FA0, A = 0x457210)
| value | address | status |
|---|---|---|
| airspeed km/h (16-frame mean; HUD KNT = /1.852) | P+0x610 = **0x3765B0** float | O (FLIGHT_STATE) |
| altitude m | float copy P+0x734 = **0x3766D4**, or -(int64 P+0x558 = 0x3764F8)/32768 | O |
| height above ground m | P+0x5C4 = 0x376564 float | O |
| vertical speed m/s up | -(A+0x14) = 0x457224 float | I (one delta pair) |
| attitude matrix (rows side, down, nose) | A+0xB0 = **0x4572C0** 4x4 float | O; derive pitch/roll/heading from it |
| pitch deg | A+0xA0 = 0x4572B0 | O (written every frame, H2) |
| heading / roll deg | A+0xA4 / A+0xA8 | **suspect**: not written after field 7317 in H2; use the matrix. North not checked |
| throttle setting 0..100 | **0x3765C0** float | V (H2, HOTAS loop uses it) |
| engine output % ("RPM") | 0x3765C4 float | I (follows throttle with lag) |
| fuel % | P+0x618 = 0x3765B8 float | O |
| rudder -90..90 | **0x3764D4** int32 | V (H2) |
| stick LX / LY after the game's dead zone | 0x2843C0 / 0x2843D0 | O (H2; LY back = nose up) |
| gear toggle / its ramp 0..100 | P+0x630 = 0x3765D0 / P+0x62C = 0x3765CC | G (Triangle = gear per owner) |
| time of day, seconds | gp-0x524C = 0x284324 | O (O6) |
| units flag (0 metric) | 0x3825A4 | O |
The renderer already gets per-field values from guest RAM through the bridge snapshot (pattern: `far_vblank` -> `SkyoVrCamera` -> `Mesh`, `src\vr\vr_bridge.cpp:815,1124`); a gauge snapshot is the same pattern.

## 4. Options, ranked by value / cost
Infrastructure that exists (O): cockpit frame `cockpit_model()` (aircraft-fixed, eye-forward stick offset removed, `src\vr\vr_render.cpp:2115`); HUD tiles as textured quads in both eyes with optional depth test (`record_sphere_eye`, `:2311`; `gauge_model`, `:2298`); flat-shaded geometry path (`vr_cockpit.h`, 148 tris); CPU-to-GPU texture upload with mips (`:806-833`). Missing: no glTF loader, no PNG/JPEG decoder in `src\vr` or PNR.
Note (I): in first person `panel_base_` (`:2600`) is the same recentre frame the cockpit uses, so today's sphere tiles already bank with the plane; only the distance (2 m), the shape (sphere) and the eye-forward offset differ from a dashboard.

1. **(a) HUD tiles re-anchored to the dashboard** (value high, cost low, ~120-150 lines). New per-gauge ini keys `anchor = dash`, `x y z` (m in the cockpit frame), `width` (m), `tilt` (deg back from vertical). In mode 2 + flight the tile is drawn with `cockpit_model(base) * dash_model(g)` instead of the sphere; elsewhere (chase views) it falls back to its sphere yaw/pitch. Depth-tested against the world with a small pull toward the eye (BirdmanVR found tiles drawn on top broke depth with hands; it pulls depth 20%: `F:\BirdmanVR\docs\notes\vr.md:333-360`, MIT), so the game's own panel face does not hide them. Uses the game's art (the gold speed dial already looks like a real gauge), no assets, no licences. Resolution (G): speed tile 245 panel px over ~12 cm at 0.7 m = ~25 px/deg, about the headset's density.
2. **(d) virtual stick, throttle, pedals** (value high in VR with the HOTAS, cost low-medium, ~200 lines). Flat-shaded boxes/cylinders like `vr_cockpit.h`, one model matrix per part per frame. Drivers: stick = final LX/LY bytes (pad or HOTAS, after "larger deflection wins") recorded in `skyo_vr_pad_filter` (`src\vr\vr_bridge.cpp:735`, sees `axes[2..3]`; G: called only when the port is dirty, so hold the last value) or the game's 0x2843C0/D0 (always there, but after the game's dead zone/smoothing); throttle = the HOTAS lever (needs a small PNR export from `host\window.cpp` `thr_lever`, ~20 lines) else the game value 0x3765C0 (lags the lever up to ~3.3 s, skeptic 15); pedals = 0x3764D4 / 90.
   Pivots (G, WWII single-seater, origin = eye, +x right, +y up, -z forward): stick pivot (0, -0.95, -0.45), length 0.55 m (grip top about 0.42 m below and 0.45 m ahead of the eye), pitch +-18 deg (back = LY back), roll +-15 deg; throttle on the left wall, pivot (-0.30, -0.62, -0.35), lever 0.20 m, arc 0..60 deg forward = 0..100 %; pedals at z -0.95, y -0.90, x +-0.15, travel +-0.08 m fore/aft. Jet (#5): short stick pivot y -0.75, twin throttle levers. The T.Flight Hotas X is a desk set, so the real hand is not where a cockpit stick sits (G: offer a stick-position offset later).
3. **Real-looking needle gauges from live values** (value medium-high, cost medium, ~300-400 lines). Dial faces drawn once on the CPU at start (procedural: ring, ticks, numbers from a small built-in font; the quickmenu 5x8 font is a start, `HUD_LAYOUT.md` section 4) and uploaded with the existing texture path; needle = a thin quad rotated by the value. Set per class: airspeed, altimeter (2 needles), attitude (horizon disc from the matrix), heading (compass card), climb, RPM, fuel, clock (time of day). No third-party images, so no licence questions.
4. **(b) parametric cockpit per class** (value medium, cost medium, ~400-500 lines + numbers per aircraft). Extend `vr_cockpit.h` from one fixed placeholder to a generator fed by a per-aircraft ini: tub width, rim height, panel distance/height/shape, consoles, stick type, throttle side/count, gauge list with positions. Per aircraft the numbers come from the CXM models offline (`tools\cxm.py`: fuselage opening and pilot node), so the interior fits inside the game's shell. **Blocked on the per-aircraft seat (I3)**; the game's fuselage faces in the cockpit area will cover or z-fight with ours unless the tub sits inside the opening.
5. **(c) per-aircraft modelled cockpits (glTF)** (value high, cost high). Code: cgltf (MIT, single header) + stb_image (public domain/MIT) + a lit textured pipeline (the far-land lighting path is a model) ~400-600 lines. Assets: 7-8 cockpits modelled from references, G 1-3 artist days each, nobody on the project models; third-party models (e.g. Sketchfab) have mixed licences (CC-BY needs credit, many non-commercial; check each). Not now.

## 5. Recommended first step (one headset run)
"Dash v1" for the run-3 aircraft (slot 1 biplane, the only one with a known seat: SEAT_Z 1.4 / SEAT_Y -0.35): options 1 + 2, each behind its own switch, both off by default.
- `SKYO_VR_DASH=1`: the speed dial, altitude tape, compass/minimap and throttle bar tiles on the panel face at about 0.65-0.75 m ahead, 0.20-0.30 m below the eye, tilted ~15 deg back, ~10-14 cm wide each (positions in `skyo_vr_hud.ini`, hot-reloaded); clock, icon, messages and warning stay on the sphere edges. The builder measures the biplane's panel face from the CXM model (slot 1) to put the tiles just in front of it.
- `SKYO_VR_VSTICK=1`: stick + throttle lever + pedals as in section 4.2; new bridge snapshot of LX/LY, 0x3765C0, 0x3764D4 into `SkyoVrCamera`/`Mesh` (~40 lines).
- Size (G): ~130 (dash anchor, ini keys, fallback) + ~40 (snapshot) + ~200 (controls geometry and matrices) = **~370 lines**, in `vr_render.cpp`, `vr_bridge.cpp/.h`, `vr_mesh.h`, a new `vr_controls.h`. One builder session. Offline check: replay with scripted pad lines (as H2) for stick/throttle/rudder pictures; switch-off identity diff.
- Owner question for the run: in first person, do the gauges on the panel read as instruments at a comfortable place and size, and do the stick and throttle move with your HOTAS?
Next after that: option 3 (needle gauges) for the biplane, then other aircraft once I3 gives seats.

## Sources (layout reference only; images NOT copied)
- Bf 109 K-4 handbook excerpt: https://airpages.ru/eng/lw/109k_01.shtml ; NASM Me 109G panel object: https://si.edu/object/instrument-panel-me-109g%3Anasm_A19740626000 (Smithsonian terms per item)
- Blind flying panel (basic six): https://en.wikipedia.org/wiki/Blind_flying_panel (CC BY-SA text); Swordfish panel variants: https://ww2aircraft.net/forum/threads/confused-over-the-instrument-panel-layout-in-a-swordfish-mk1.62320
- J7W1: https://si.edu/object/kyushu-j7w1-shinden-magnificent-lightning:nasm_A19600333000 ; https://www.largescaleplanes.com/reference/details.php?title=810 ; https://cybermodeler.com/hobby/kits/zmi/kit_zmi_48001.shtml
- F-117: https://www.f117sfa.org/f117-history ; https://www.nationalmuseum.af.mil/Upcoming/Photos/igpage/16/igtag/Fighter (US Air Force photos, generally public domain; check each page)
- Me 262: https://airandspace.si.edu/multimedia-gallery/web10866-2008hjpg ; https://www.awm.gov.au/collection/C245571
- F4U: https://ww2aircraft.net/forum/threads/looking-for-dimensions-of-f4u-corsair-instrument-panel-for-1-1-model-flight-sim.65560 ; https://si.edu/object/nasm_A19610124000
- BirdmanVR dashboard gauges and comfort notes (MIT, `F:\BirdmanVR\LICENSE`): `F:\BirdmanVR\docs\notes\vr.md:317-372, 483-512` (showing the vehicle in first person "really helped with immersion and not feeling nauseous").
