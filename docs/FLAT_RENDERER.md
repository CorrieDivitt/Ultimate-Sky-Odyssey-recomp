# Which renderer should draw the flat-screen widescreen version? (investigator, 2026-12-15)

O = observed (file:line, log, picture), I = inferred, G = guess. A = PNR's own GS renderer, B = our `src\vr` renderer with one mono camera, C = a mix.
Clone = `external\ps2-native-recomp`. Nothing in src, tools or the clone was changed; no build was made.

## Verdict
**C: B draws flight (world + HUD), A draws everything else (movies, menus, loading, briefing, hangar) and stays as fallback and reference.**
- B already gives a correct mono picture at 21:9 and 32:9, with nothing missing at the edges in the two flight fields checked, and it is the only path with MSAA, mipmaps, 16x AF, far land and shaders we own.
- B alone is not enough: it shows black for the movie and a garbled briefing (pictures below). A draws both correctly.
- A alone also works at 21:9 with two memory patches, today, without code. It is the cheap first version, but it stops at 4x, has no anti-aliasing, stretches the HUD and keeps the 2 km world.

## The test (O)
Same pads in all runs (owner run 15 recording), a copy of the main exe in `build\inv_flat\bin`, script `build\inv_flat\run.sh`, offscreen, muted, new empty memory card.
| run | what | size | horizontal x vertical view |
|---|---|---|---|
| A219 | `SKYO_VR=0`, `PS2_SCALE=4`, patches 0x283488 = 0.5581 and 0x26C300 = 573.3 | 2560x1792, shown at 2.39:1 | 103.3 x 55.8 deg |
| B219 | offscreen renderer, eye distance 0, pose 0, scale 1, seat offset off, HUD as one head-locked panel over the middle 4:3 | 3440x1440 | 103.35 x 55.82 deg |
| B329 | same, far land / far sea / far objects off, fog on, far 2000 | 5120x1440 | 124.05 x 55.82 deg |

Pictures (`docs\flat_images\`):
- `a_vs_b_21x9_7800.jpg`: A on top, B below. Same terrain, trees, plane and framing. A stretches the HUD 1.79x; B keeps its shape.
- `b_32x9_8400.jpg`: B at 32:9, terrain to both edges.
- `briefing_a_vs_b.jpg`: A left, B right (fields 6600 and 5400).
- `birds_shadow_a_vs_b_7800.jpg`: the two flight faults of B found here.
B shows a field about 2 fields later than A (HUD clock 4.70 against 4.66 s), so the pictures are not pixel-comparable.
Do not use the game picture saved inside a B run as "the original": its haze is too heavy because the VR build sets `SKYO_VR_GAME_NEAR=0.1` (docs\FOG.md). Run A219 has the stock fog.

## 1. How each path draws today
- **A (O):** GIF data -> `kick()` -> compute-shader GS -> SDL window through WebGPU on Direct3D 12 (`PNR_INTEGRATION.md`; log "presenting through WebGPU", "Direct3D 12"). Fields of 224 lines; `SKYO_FIELD_FIX` corrects the half-line offset. The picture is fitted to 4:3, or 16:9 with `--widescreen` (`gpu.cpp:6551`, `:6651`).
- **B (O):** the tap in `gs.cpp` copies every primitive; `vr_mesh.cpp` turns path-1 triangles back into view-space geometry; `vr_render.cpp` draws them on its own thread with its own Vulkan device, into OpenXR images or offscreen images. It has no window surface or window swapchain.
- **Desktop window in the VR build (O):** it is still A's window. `SKYO_VR_SKIP_GS3D=1` (default) records world triangles but does not draw them there, so it shows HUD and 2D without the 3D world (`PERF_TAP.md` finding 4). It is not a view of the headset picture.

## 2. What B needs
| item | state | size (G) |
|---|---|---|
| Window output | Missing. Needs a Vulkan surface and swapchain, resize, fullscreen, vsync. The offscreen path already creates a Vulkan device without OpenXR (`vr_render.cpp:489`, `:512`) | medium |
| Who owns the window | SDL window, input, sound and F1 menu belong to PNR (`host\window.cpp`), and its WebGPU surface is attached to that window. I: two APIs should not present to the same window. Options: two child windows, one shown at a time, or copy A's picture into B | medium; the main design question |
| Pacing | The offscreen loop is a 33 Hz test loop that waits for the GPU (`loop_offscreen`). Flat needs "present each new field at 60 Hz". Above 60 Hz needs interpolation between fields, which does not exist | small at 60 Hz, large above |
| Camera | Solved. Fixed pose 0 gives the game's own camera in all modes; the head-steering words stay 0 (log: yaw and pitch 0.0). VR-only defaults must be off: seat table, seat offset, hidden pilot, world scale, sphere HUD, near 0.1 | small |
| Start without a headset | OpenXR start-up must be skipped; today only the test switch `SKYO_VR_OFFSCREEN` does that | small |

### What B draws wrongly or not at all
| item | evidence | status |
|---|---|---|
| Intro movie | 172,800 points per field, 4,000 kept, black picture (fields 2400, 2550; `vr_mesh.cpp:388`) | O: missing. Let A show it |
| Briefing | old text lines and the whole minimap show, because SCISSOR is ignored (`HUD_LAYOUT.md` section 1) | O: wrong. Let A show it, or add scissor |
| Loading screen, title card | match (fields 3000, 4200) | O: right |
| Plane shadow | darkest patch 50.2 in B against 24.8 in A, ground beside it 89.7 against 88.5 | O: too light. I: B blends in linear light (sRGB target), the PS2 blends in gamma space; 89.7 x (24.8/88.5)^(1/2.2) = 50.3. All see-through effects should be affected, **also in the headset** |
| Bird flock at the runway | about 50 birds in A, about 5 in B | O: mostly missing. I: dropped by the "equal Z and equal Q" rule in `vr_mesh.cpp` (165 triangles skipped at field 7819); not proven. **Also in the headset** |
| Previous-frame blur | feedback prims are dropped on purpose (`FEEDBACK_PRIMS.md`); 0 per field in this flight | O: not drawn. Seen in the attract demo |
| Path-1 lines (attract demo) | not triangles, skipped (`HUD_LAYER.md` finding 1) | O from docs: missing |
| Lens flare | handled for VR (`SUN_FLARE.md`) | not checked in mono |
| Sea glitter | the game limits it to an area in front of the plane; its edge shows in wide views (`SUN_FLARE.md`) | O from docs; B has an extension, not checked here |
| Hangar, results screen, pause, replays, split view, Sky Canvas | not reached by this recording. Whether the game has a split view was not established | not checked |

## 3. Widescreen
- **Projection (O, `CAMERA_CULLING.md`):** screen scale 0x283488 and the culling half-width 0x26C300 are separate. Culling is a frustum test on boxes, shared by terrain and objects, plus a 2000 m square limit for terrain.
- **Angles** (vertical view kept at 55.8 deg, from 112 lines / 211.5):
| screen | horizontal view needed | half | covered by the widened cull? |
|---|---|---|---|
| 4:3 | 70.8 | 35.4 | stock |
| 16:9 | 86.5 | 43.3 | yes |
| 21:9 (3440x1440) | 103.3 | 51.7 | yes: 71.7 deg half set in B219, not covered 0.00 % |
| 32:9 | 124.1 | 62.0 | yes: 77.0 deg half set in B329 (the cap), not covered 0.00 % |
- The cap is 77 deg half (154 deg total), from the GS coordinate range at the stock screen scale (O, log "GS range cap"). 32:9 keeps 15 deg of margin. Path A squeezes the picture through 0x283488, so it doesn't meet this cap at 32:9 (I).
- **Edges (O):** no holes at 21:9 or 32:9 in fields 7800 and 8400. "Not covered" only tests the culling frustum; it doesn't prove that every object type appears. Pop-in at the edges **while turning** was not checked (still pictures only).
- A flat camera has no head movement, so the steering delay that needs a margin in VR doesn't apply (I).
- **HUD (recommendation):** default = gauges in their original shape, moved to the left and right edges, with a "safe width" setting (for example 16:9) for 32:9 screens. Messages and menus stay centred at 4:3. Target markers and the lens flare are placed by the game's own projection, so they must stay tied to the middle 4:3 scale and must not move with the gauges (I). The per-gauge tiles of the VR build already separate the elements (`vr_render.cpp`, B22), but their flat placement is new work.

## 4. Limits of A
- **Resolution (O):** `PS2_SCALE` 1 to 4 (`gpu.cpp:5176`, `:6491`); 4x gives 2560x1792 for the whole picture. Squeezed wide, that is 0.74 pixels per screen pixel across 3440 and 0.5 across 5120. Memory and work grow with the square of the scale; raising the clamp was not tried.
- **Look (O):** `PS2_LOOK` (6 enlargement filters, some with edge smoothing), `PS2_SHARP_2D`. No MSAA. This game uses no PS2 mipmaps (log "mipmaps: 0 setups"), so distant textures shimmer (I).
- **Widescreen (O):** `--widescreen` is fixed at 16:9 and only changes the window fit and the console's setup word. The game ignores that word as far as known (G). 21:9 and 32:9 need a new aspect setting in 6 places (`gpu.cpp:3712`, `:6551`, `:6651`, `:6859`, `window.cpp:1765`, `:2299`), plus the two patches.
- **HUD (O):** stretched with the picture. Correcting it needs a per-primitive hook in `kick()` (I).
- **Textures (O):** dump and PNG replacement at 1x to 8x, with hot reload (`PS2_TEX_DUMP`, `PS2_TEX_OVERRIDES`, clone README). B has no replacement yet. B identifies textures by content hash, so it could be added (I).
- **Shaders (O):** `PS2_GS_SHADER` and `PS2_BLIT_SHADER` load replacement files. The blit shader suits screen effects. The GS shader is a PS2 rasteriser, with no world positions or normals: poor ground for modern lighting (I).
- **Draw distance:** the far patches extend the game's own 2000 m, but the disc-built far land and objects exist only in B (O).
- **Speed (O, indicative):** 16.7 ms per field at 4x, 2 fields over 20 ms in 1900.

## 5. Routes compared
| | A alone | B alone | C |
|---|---|---|---|
| First usable version | smallest: patches + aspect setting | medium | medium |
| Any resolution | no (4x) | yes | yes in flight; menus up to 4x, which is enough for 2D (I) |
| Anti-aliasing, mipmaps, 16x AF | no | yes | yes |
| HUD shape at 21:9 / 32:9 | stretched | right | right |
| Movies, menus, briefing | right | wrong or missing | right |
| Modern graphics later | screen effects, texture packs | own shaders, depth, positions | both |
| Main risk | dead end for quality | rebuilding every 2D screen | switching between two renderers in one window; a primitive type B drops without notice |

Cost of B measured here: 1.45 ms GPU mean for **two** 3440x1440 views including far land (log "whole eye pass", RTX 4090), so a mono view should cost about half (I).
The tap costs the render thread several ms per field (`SMOOTHNESS_VISUALS.md` I4b). B219 had 203 of 1900 fields over 20 ms, but it drew the world in both paths, dumped pictures and ran beside other work, so this is not a verdict on B's speed.

**Shared by VR and flat:** tap, mesh builder, textures, far land / sea / objects, fog, HUD capture, the widened cull, all fixes for missing primitives.
**Flat only:** window and swapchain, aspect and view settings, HUD placement, the switch to A outside flight.
**VR only:** OpenXR, head steering, seat and cockpit, sphere HUD.

## Suggested order (not started)
1. Fix the two flight faults in shared code, each behind a switch: gamma-space blending, and the dropped birds. Both also help VR.
2. Window output for B at 60 Hz, flight only, with A shown outside flight. Settle the window question first with a small test.
3. HUD placement, then resolution and aspect settings in the launcher.
4. Keep A with the two patches as the reference picture for every comparison.

## What would change the verdict
- If A and B can't share or swap a window cleanly: copy A's picture into B (one 2D image per field).
- If the hangar, results, replays or a split view turn out to run inside the game's flight loop with effects B drops: more work for B, or A for those too.
- If the owner only wants 16:9 at up to about 2560 pixels wide, soon: A with the patches is enough.

## Assumptions not checked
- One recording, two flight fields, chase camera, daylight, on the runway. No turn, storm, cave, night or other mission.
- Two graphics APIs in one window (I, not tried).
- The cause of the missing birds. The cause of the light shadow fits one measured patch; no build with the other blending was made.
- PAL or JP versions.
