# HOTAS input: how PNR reads the pad today, and how to add a joystick / throttle / rudder (2026-12-13)

Static reading only (no run). O = observed in code, I = inferred, G = guess.
Paths: PNR = `external\ps2-native-recomp\`, generated game code = `build\pnr\generated\skyo\` (gp = 0x289570).

## Verdict on the hypothesis
- "PNR reads input through SDL in host\window.cpp and feeds a pad buffer used by the SIO2 emulation": **confirmed**, but it is **SDL2 2.32.10**, GameController API (not SDL3 `SDL_Gamepad`).
- "The SDL joystick API could be added with little code": **confirmed** (the joystick subsystem is already up; non-gamepad devices are already seen and logged as unused).
- "Sky Odyssey uses digital buttons for throttle and rudder": **confirmed by code** (Square / Cross for throttle, L1 / R1 for the rudder-like value), with the meaning of the fields still partly a guess (see section 4).

## 1. The input path today (O)
1. `SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER)`: PNR `host\window.cpp:1894`. (In SDL2, GAMECONTROLLER implies the JOYSTICK subsystem.)
2. Devices: `open_pad()` `window.cpp:302-320` opens only devices SDL knows as game controllers, into `g_pads[2]` (`:92`). Hot-plug `:1390-1391`. A plain joystick: `:1392-1394` logs `"[pad] <name> is not used: SDL knows no button layout for it"`. Start-up scan `:2006` (`SDL_IsGameController` only).
3. Every window-thread pass: `poll_port(0)`, `poll_port(1)` (`:1398-1399`; body `:784-858`):
   - port 0 first takes keyboard/mouse (`read_keyboard`, `:720-781`, keys.ini via `host\keymap.*`),
   - then the controller: buttons table `kPadButtons` `:73-80`, Select/Start combo `:801-816`, L2/R2 from triggers with pressure `:817-824`, sticks via `stick()` `:250-255` -> `host\stick_map.hpp` (round-to-square, no dead zone; a stick only fills an axis still at 0x80),
   - quick menu blocks input `:829-836`; rumble `:837`.
   - Output: `ps2::set_pad_pressure(8/9)`, `set_pad_buttons`, `set_pad_axis(0..3 = RX, RY, LX, LY)` `:852-858`.
   - Host button bits (from `kNames` `:845`): 0 select, 1 L3, 2 R3, 3 start, 4 up, 5 right, 6 down, 7 left, 8 L2, 9 R2, 10 L1, 11 R1, 12 triangle, 13 circle, 14 cross, 15 square.
4. Runtime: `runtime\src\system.cpp:1571-1597` store into `g_pad_in` under a mutex and mark the port dirty. Only L2/R2 pressure can be set (`:1585-1586`); other pressures stay 0xFF.
5. Once per game frame `latch_pads()` `system.cpp:275-300`: `quick::pads_hook` (recording / replay, `.inputs`), then **`skyo_vr_pad_filter`** on port 0 (`:288-290`, `#ifdef SKYO_VR_BUILD`), then `iop::sio2::set_buttons/set_axis/set_pressure` for dirty ports.
6. SIO2 pad: `runtime\src\iop\sio2.cpp`: modes 0x41/0x73/0x79 (`:36`); poll reply `:157-174` (sticks only if not digital; pressure bytes only in 0x79). `SKYO_PAD_ANALOG` `:97-107` (default on when `SKYO_VR` is on), applied at `:200` (0x44 set-mode keeps analog) and `:732` (start analog).
7. Game: one `scePadRead` at 0x1B7E28, buffer 0x363C80; unpack with dead zone 0x1B7C60 (+-37 around 128) and clamp +-90; LX -> 0x2843C0, LY -> 0x2843D0; edge word 0x2843A0, held 0x2843D8 (docs\RIGHT_STICK.md). Live copy 0x15E16C (`unit_0017.cpp:2720-2760`): held 0x2843D8 -> gp-22104, edge 0x2843A0 -> gp-22140; then 0x15E49C (`unit_0017.cpp:2948-2973`) copies them into the player struct: **P+0x5DC (1500) = held, P+0x5DE (1502) = edge**, P+0x5D4 / P+0x5D6 = 12-frame means of LX / LY.

### SKYO_VR_STICK_CAM's claim (O, `src\vr\vr_bridge.cpp:733-797`)
Port 0 only. Reads RX/RY (`axes[0..1]`) and L3 (bit 0x2) / R3 (bit 0x4). With stick_cam on, the game gets RX = RY = 0x80 and no R3; with scale_live, L3 is hidden while held with the stick. **A HOTAS mapping must not write RX/RY/L3/R3 unless it means the VR camera** (which is useful: map a hat to "right stick" and it moves the VR camera).

## 2. SDL version and joystick state (O)
- SDL **2.32.10**: `third_party\sdl2\include\SDL2\SDL_version.h:59-61`; linked `CMakeLists.txt:831-840` (`SDL2::SDL2`, or `SDL2-static` for the single-file pack).
- Joystick subsystem: initialised (implied by GAMECONTROLLER; `SDL_JoystickNameForIndex` used at `window.cpp:1394`, virtual joysticks for pad scripts `:429-460`). No `SDL_JoystickOpen` for real non-gamepad devices anywhere.
- `SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS` is set only for pad scripts (`window.cpp:1893`). G (not checked here): in VR the desktop window may not have focus, and SDL2 then ignores joystick input. The HOTAS code should set this hint (behind its switch).
- On Windows SDL2 reads such devices through DirectInput / RawInput / HIDAPI backends (G from SDL docs, not checked here); a HOTAS appears as a joystick with N axes, M buttons, K hats.

## 3. Proposed design (G: a design, not built)
**Where to hook:** host side, `poll_port()` in `window.cpp`, right after the controller block (before the quick-menu block at `:829`), port 0 (or a port named in the file). Reasons: the values then go through the same path as a pad (recorded in `.inputs`, so offline replays reproduce a HOTAS flight; the quick menu still blocks them; the VR filter still owns RX/RY/L3/R3).
- New `host\hotas_map.hpp/.cpp`: parser + axis maths, **no SDL** (testable like `stick_map.hpp`, `tests\`).
- In `window.cpp`: open every joystick that matches the file (`SDL_JoystickOpen` at start and on `SDL_JOYDEVICEADDED`, close on removed; do not open devices that are game controllers unless the file names them); read `SDL_JoystickGetAxis/Button/Hat` in `poll_port`.
- Switch: `PS2_HOTAS=<path>` or `hotas.ini` next to `keys.ini`; absent file = no change at all. Log once per device: `[hotas] "<name>" GUID <guid> axes n buttons n hats n -> matched section [..]` and a `PS2_HOTAS_LOG=1` line on change (like `g_pad_log`).

**Mapping file (`hotas.ini`)**, one section per device, matched by GUID or name substring (devices of one HOTAS set are separate USB devices: stick, throttle, pedals):
```
[device]
match = name:T.16000M          # or guid:030000004f0400000ab1000000000000
axis 0 = lx                     # roll
axis 1 = ly invert              # pitch
axis 0 deadzone = 0.04
button 0 = cross
hat 0 = dpad                    # or: hat 0 = rstick  (= VR camera)

[device]
match = name:TWCS Throttle
axis 2 = throttle invert        # lever -> Square / Cross (see below)
button 3 = l2
[device]
match = name:Rudder Pedals
axis 5 = rudder                 # -> L1 / R1 (see below)
```
Targets: `lx ly rx ry` (analog bytes), any button name, `throttle`, `rudder`, `dpad` for hats; per-axis `invert`, `deadzone`, `curve`. An axis only fills a byte still at 0x80 (same rule as `stick()`), buttons OR in.

**Axis -> analog byte (lx/ly):** the game has its own dead zone of +-37 and clamps at +-90 (raw 255 -> 89, raw 208 -> 42, RIGHT_STICK.md). So the HOTAS maps `v` (-1..1, after our small dead zone) to `128 + sign(v) * (38 + |v| * 89)`: skips the game's 29 % dead zone, so a small stick move already does something. Needs `SKYO_PAD_ANALOG` (else the stick bytes are dropped and the stick must fall back to D-pad bits past a threshold).

**Throttle axis -> Square / Cross:** the game only has "more" (Square) and "less" (Cross) buttons (section 4), so a lever needs a position loop. Two options:
- (a) open loop in the host: keep our own estimate of the game's throttle (+0.5 per frame Square, -1.0 per frame Cross, clamp 0..100) and press Square/Cross until the estimate meets the lever. Simple, recorded, but drifts if the game resets the throttle (mission start, crash).
- (b) closed loop: read the game's throttle P+0x620 (0x375FA0 + 0x620 = **0x3765C0**, float 0..100) and press until it is within ~1 % of the lever. Needs guest RAM, which the host has no accessor for (`runtime\include\ps2\system.hpp` has none); it would live in the runtime-side filter next to `skyo_vr_pad_filter` (which has RAM), after the recording hook, so replays would not hold it. Recommended: (b) for play, with (a) as the fallback when not in flight; or add a small `ps2::read_guest_u32()` accessor and keep it in the host.
No pressure handling is needed: the game never uses pressure (bytes 4-7 only, RIGHT_STICK.md) and button pressure in PNR is only L2/R2.

**Rudder axis -> L1 / R1:** the game ramps a value P+0x534 by +-4 per frame to +-90 while R1 / L1 is held and back to 0 by 2 per frame when released (section 4). A pedal position becomes either (a) pulse-width: hold L1/R1 for a duty cycle proportional to the pedal, or (b) closed loop on P+0x534 (0x375FA0 + 0x534 = **0x3764D4**, int) as for the throttle. **Never press L1 and R1 together** (that is a separate action, section 4).

**Size estimate (G):** parser + maths ~200 lines, window.cpp hook ~100 lines, closed loops ~60 lines in the runtime filter, a test ~80 lines. About 1-2 builder sessions; the owner's devices (names, GUIDs, axis numbers) are needed from one logging run.

## 4. The game's flight inputs (player struct P = 0x375FA0, FLIGHT_STATE.md)
Bit names of the game word (held P+0x5DC / edge P+0x5DE = 0x2843D8 / 0x2843A0): O from the earlier probe (CAM_E_FIRSTPERSON.md:35: L2 0x1, R1 0x8, Select 0x100, Left 0x8000) and RIGHT_STICK.md (L3 0x200, R3 0x400); the rest I by the standard libpad byte order: L2 0x1, R2 0x2, L1 0x4, R1 0x8, Triangle 0x10, Circle 0x20, Cross 0x40, Square 0x80, Select 0x100, L3 0x200, R3 0x400, Start 0x800, Up 0x1000, Right 0x2000, Down 0x4000, Left 0x8000.

| Input | What the code does | Evidence | Status |
|---|---|---|---|
| **Square (held, 0x80)** | P+0x620 += 0.5 per call, clamp 100 | 0x15F344, `unit_0017.cpp:4026-4040`; same at 0x166B88 `unit_0019.cpp:3705-3720` | code O; bit = Square I; P+0x620 = throttle % I (clamped 0..100, FLIGHT_STATE G) |
| **Cross (held, 0x40)** | P+0x620 -= 1.0 per call, clamp 0 | 0x15F380, `unit_0017.cpp:4044-4055`; `unit_0019.cpp:3721` | as above: **throttle down** I |
| **L1 (held, 0x4)** | P+0x534 -= 4 per call, clamp -90 | 0x15F468, `unit_0017.cpp:4114-4126` | code O; "rudder / yaw" G (P+0x534 is read by flight code `unit_0018.cpp:798,836,...`, not traced) |
| **R1 (held, 0x8)** | P+0x534 += 4, clamp +90; neither: back to 0 by 2 | `unit_0017.cpp:4127-4145` | as above; matches RIGHT_STICK.md: L1/R1 change the flight path |
| **L1 + R1 together (0xC)** | counter P+0x69C to 60; if P+0x610 >= 10 and gp-22672 < 600 calls 0x1B77D8(0,1,20,80,90); then P+0x534 eases to 0 by 4 | `unit_0017.cpp:4061-4095` | code O; meaning G (0x1B77D8 is next to the pad state machine 0x1B7840: maybe a rumble; the action maybe a brake) |
| **Triangle (edge, 0x10)** | toggles P+0x630 (with conditions), which makes P+0x62C ramp to 100 or 0 with a sound | 0x15F2C8 `unit_0017.cpp:3986-3999`; ramp 0x160008 `unit_0018.cpp:500-540` | code O; meaning G (flaps / gear / boost?) |
| LX / LY | analog roll / pitch (bank responds to LX) in analog mode; D-pad in digital mode | RIGHT_STICK.md section 2 | O for LX -> bank; LY -> pitch G |
| L2 / R2 | HUD toggles (radar / instruments) | RIGHT_STICK.md:48-49 | O |
| Select | camera mode | CAM_E_FIRSTPERSON.md:33-35 | O |
| Circle (0x20) | tested in 3 places (`unit_0013.cpp:4844,4972`, `unit_001E.cpp:925`) | not traced | G (fire / action?) |

How often these run (once per game frame or per field) was not checked: the rates per second are unknown (G).

## BirdmanVR (optional look)
`F:\BirdmanVR`: no joystick/HOTAS mapping code found (grep for hotas/joystick/DirectInput/SDL_Joystick: only a StormLib header and `docs\notes\android.md`). Nothing to copy.

## H2 (runtime check) (2026-12-13)
O = observed in a log, I = inferred, G = guess. Helper runs, muted and hidden (PS2_MUTE=1, PS2_WINDOW_HIDDEN=1), build `native-skyo_vf` (ps2run.exe 20:34), VR offscreen with the run.sh settings, card = the copy inside the replay (`.inputs.ps2`), never `saves\`.
Method: owner run 15 (`run_2026-12-13_01-24-59_f000000.inputs`) copied, cut at frame 9000, scripted `p1` lines appended, played with `--replay --replay-continue`, `PS2_WATCH=<range>` logging every guest write with its frame. Scratch (not kept in the repo): `<scratch>\h2\` (`run.sh`, `hotas1.inputs` = throttle script, `hotas.inputs` = rudder/stick script, `out\P,A,P2,A2,L\stderr.txt`).
Caveat (O): the replay went another way from checkpoint 270/330 on (`[replay] DIFFERENT`), so at frame 9000 the plane is not where the owner was: it flies at ~52 m above ground, 257 km/h, pitch +4.7. It is a live flight (speed, height, pitch move each frame); run 1 crashed into the ground at frame 9444 (height 1.2 m, all P writes stop), so run 2 put rudder/stick first.

### Throttle 0x3765C0 (P+0x620): CONFIRMED (O)
- float, written once per game frame while Square or Cross is held, by the same code (pc 0x15EBB0 in the watch line); first change 1 frame after the pad event (event 9060 -> write 9061).
- Cross: `9061 99.0 was 100.0`, `9062 98.0`, ... reaches 0 at ~9160; held at 0 it writes -1.0 then clamps back to 0.0 each frame.
- Square: `9241 0.5 was 0.0`, `9242 1.0`, ... `9440 100.0`; held at 100 it writes 100.5 then 100.0 each frame.
- Effect (O, with lag): P+0x624 (0x3765C4, "RPM %") follows it slowly: 98.4 at 9050 -> 0.33 at 9245 (throttle 0 from 9160), then rises again after Square. Airspeed P+0x610 stopped rising and fell 270.6 -> 245 km/h at throttle 0 even while the nose went down; then rose to 255 km/h while the throttle climbed. So 0x3765C0 is the throttle setting, 0x3765C4 the engine output that chases it (I).
- HUD bar: P+0x62C (0x3765CC) was NOT written in frames 9050-9444 although the throttle went 100 -> 0 -> 100, so the bar is not P+0x62C (or that field is Triangle's ramp, section 4). Whether the bar follows 0x3765C0 or 0x3765C4 was not checked (needs a picture).

### Rudder 0x3764D4 (P+0x534): CONFIRMED as int, rates (O)
- int32. Written twice per frame at rest (pc 0x15F3BC: `-2` then `0`, i.e. ease-to-0 step and clamp), once per frame while L1/R1 is held.
- L1 at 9020: `9021 -4`, `9022 -8`, ... `9045 -90` (clamp). Release at 9060: `9061 -88` ... `9105 0` (2 per frame back).
- R1 at 9120: `9121 4` ... `9145 90`; release 9160: `9161 88` ... `9205 0`.
- Effect on direction (I, from ground track = atan2 of the P+0x550/0x560 position delta per 10 frames): the track was already turning +0.12 deg/frame before L1 and kept that rate during L1; after R1 the turn slowed and reversed (-30.8 at 9150 -> -34.0 at 9220). So R1 turns the other way with ~30 frames of lag; L1's own effect could not be separated from the turn already in progress. Which way is "left" on screen: not checked.
- A+0xA4 (heading) and A+0xA8 (roll) at 0x4572B4/B8 were NOT written at all after frame 7317 in this flight (0 writes in 9200-9260; pitch A+0xA0 was written every frame). So those two are not live heading/roll in this flight state; FLIGHT_STATE.md's heading/roll addresses need re-checking (G: kept elsewhere, e.g. in the matrix).

### Sticks (O)
- LX: the scripted LX=255 at frame 9220 reaches the game: 0x2843C0 goes 0 -> 0x2D (45) -> 0x43 (67) ..., and the held word 0x2843D8 gets 0x2000 (Right) from the stick. The ground track then turned (-34.0 at 9230 -> -40.5 at 9300): LX steers (bank, I; roll itself not visible, see above).
- LY: LY=255 (stick pulled back) at 9290-9310: pitch -5.1 -> +2.2 deg (nose up). LY=0 (pushed) at 9350-9360: pitch +1.9 -> -3.2 (nose down). So LY = pitch, back = nose up (O).
- Update rate: everything above is once per game frame (one pad read per frame, 0x2843C0 written every frame).

### The T.Flight Hotas X (Question B)
- O (SDL 2.32.10, `third_party\sdl2\bin\SDL2.dll` via Python ctypes, scratch `joylist.py`): `[1] name='T.Flight Hotas X' guid=03006fe34f04000008b1000000000000 vid=044f pid=b108 axes=5 buttons=12 hats=1 isGameController=False`, path `HID#VID_044F&PID_B108`. The Xbox Elite 2 pad is `[0]`, a game controller.
- O: ps2run logs `[pad] T.Flight Hotas X is not used: SDL knows no button layout for it` (P/stderr.txt).
- O: Windows: `HID-compliant game controller HID\VID_044F&PID_B108`, status OK. PID B108 = the PC-mode id (G: the PS3 switch position gives another PID).
- Axis indices: G only, not seen moving (a read at rest gave all 0, which is likely "no report yet" rather than centred values). Expected for this device under SDL2 on Windows (G): 0 stick X (roll), 1 stick Y (pitch), 2 throttle lever, 3 twist (rudder) or rocker, 4 rocker or twist. Needs one logging run where the owner moves each control in turn.
- Background events (G from SDL2 docs, not tested): SDL2 drops joystick input while none of its windows has focus unless `SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS=1`; PNR sets it only for pad scripts (`window.cpp:1893`). In VR the desktop window is usually not focused, so the HOTAS code must set it (behind its switch).

## B101: button name `quick` (2026-12-20)

`buttonN = quick` (config\hotas.ini: button 11, which used to repeat Select; Select stays on button 8): a tap saves a quick save, holding it for 0.5 s loads the newest one (host\window.cpp hotas_apply; log `[hotas] quick button 11 tapped ...` / `held 0.5 s`). Not a pad button. With `SKYO_QUICKSAVE_FIX=0` the word means `select`. Untested with the device (no joystick on the test PC): the mapping parse is checked in the log (`button 11 = quick`). docs\QUICKSAVE.md.
