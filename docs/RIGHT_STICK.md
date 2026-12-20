# Right analog stick in Sky Odyssey: what the game does with it

Static trace on the disc ELF `extracted\disc\SLUS_201.34` and PNR's generated C++ `build\pnr\generated\skyo\` (gp = 0x289570). No run was made.

## Findings

| Context | Right stick (RX/RY) | Evidence |
|---|---|---|
| Flight, any control type, camera modes 0-3 | **unused** | RX/RY are stored but never read (below) |
| Menus / hangar / map cursor | **unused** | same; menus use the left stick and the D-pad |
| Replay / input recording | **not recorded** | recorder 0x15E16C saves held, edge, LX, LY only |
| R3 / L3 click (bits 0x400 / 0x200) | no direct test on a pad word found (weak) | 8 `&1024`/`&512` tests in the code, none on pad words |

Since nothing reads RX/RY, the control type does not matter for the right stick.

## The pad path (observed)
- One `scePadRead` call: 0x1B7E28 (`unit_002D.cpp:4674`, callee 0x1FF1C8), buffer 0x363C80. No other caller.
- Unpack 0x1B7DA0..0x1B80B4 (`unit_002D.cpp:4807`, `unit_002E.cpp:363-373`). Each value goes through the dead zone 0x1B7C60 (±37 around 128) and the half-step smoothing 0x1B7C98. Per-port words, stride 4:
  - byte 4 RX -> **0x284388**; byte 5 RY -> **0x2843C8**; byte 6 LX -> 0x2843C0; byte 7 LY -> 0x2843D0.
  - Buttons: 0x2843A8 (held), then 0x128850 copies them to 0x2843A0 (edge) and 0x2843D8 (held). LX/LY beyond ±96 also set the D-pad bits 0x2000/0x8000/0x1000/0x4000.
  - A digital pad (type 0x40) makes LX/LY from the D-pad. RX/RY get nothing.
- A raw scan of every loaded segment of the ELF for gp-relative and lui+offset references (scratchpad `xref.py`) finds:
  - RX 0x284388/0x28438C and RY 0x2843C8/0x2843CC: **only the writes at 0x1B7FF8/0x1B8008**.
  - No address-take and no 128-bit copy covering them. 0x284380 is only touched with ld/sd, 8 bytes, so it doesn't include RX.
- LX/LY readers: 0x1077C8 (a cursor clamped to x 320..9920, y 160..3424; guess: a menu or map cursor) and 0x15E16C (copies held, edge, LX and LY per player into the game's input words gp-22140/-22104 and a 64-frame ring buffer at 0x2DCCF0).

## Control types
The "TYPE A..F", "TYPE A Plus" and similar strings at 0x248FC0..0x24901C are **hangar plane-part options**: labels Body, Wing, Stabilizer, Engine, Propeller, Canopye and Tire at 0x248F50 (code at 0x136644). They are not control types. I did not find a control-type setting. It doesn't matter for this question.

## PNR host
`external\ps2-native-recomp\host\window.cpp:826` maps SDL RIGHTX/RIGHTY to PS2 rx/ry, and `:77` maps the right-stick click to R3. Keyboard: right stick on I J K L (`docs\PNR_WINDOWED_BUILD.md:67`). `mouse_stick` (`:775-781`) can also drive rx/ry.

## Quick save / quick load chords (B101)

L3 + L1 = quick save, L3 + R1 held 0.5 s = quick load (docs\QUICKSAVE.md). Both were free in our code; the game reads L1 / R1 as its rudder, so the bridge removes L1 / R1 from the pad while L3 is held with either of them, and the short-L3 hide-parts toggle is blocked for that press. `SKYO_QUICKSAVE_FIX=0` turns the chords off.

## Conflict
psxdatacenter (docs\RESOURCES.md:7) lists "Move camera - Right Analog Stick". The code contradicts it: no reader of RX/RY exists. This is unconfirmed on screen.

## Dynamic test (2026-12-12, scratch `build\inv_rstick2\`)

Set-up: copy of the `inv_ground` VR exe run flat (no `SKYO_VR`), `--window --replay run_2026-12-12_16-24-55_f000000.inputs --replay-continue --frames 9437`, `--frame-every 60`, one run per `PS2_TRACK` range. Forcing is done in a copy of the `.inputs` file (`build\inv_rstick2\force_rstick.py`; the replay feeds these values to sio2 through `latch_pads`, `runtime/src/system.cpp:276`). 120-frame blocks: RX/RY right, down, left, up; R3 held in every third block. Button runs: L2, R2, L1 or R1 held in odd blocks. Baseline is deterministic: three baseline runs gave 157/157 identical pictures. All runs, the baseline included, leave the recording's checkpoints at frame 3375, but mode changes still happen at the run-3 frames.

### Main result: the analog sticks never reach the game in PNR
- The raw pad buffer 0x363C80 holds `xxxx4100` in all 123 changes over frames 0-9437. Byte 1 = 0x41 means **digital mode**, so bytes 4-7 (sticks) are zero-filled (`external\ps2-native-recomp\runtime\src\iop\sio2.cpp:42` starts every pad digital; `:168` zero-fills). Sky Odyssey never switches the pad to analog in this run.
- RX/RY only (`rxonly`): **0 differences** in 0x281570..0x291570, which includes 0x284388 and 0x2843C8. The pictures and the raw buffer are identical. So the test **cannot** show whether the game reads RX/RY. LX 0x2843C0 changes only from frame 5060 on, which fits LX made from the D-pad.
- So the RX/RY question is **inconclusive**. To settle it, the pad must be in analog mode (as after the DualShock ANALOG button).

### R3 / L2 / R2 / L1 / R1 (all of them were in digital mode)
- Any of these held at about frame 1081 **skips the intro** sooner: the first global difference is at 1083/1093 (0x283500). The title then shows 38 frames earlier, and the counter 0x284458 is offset by 0x26.
- **R3**: no other effect. Aircraft 0x457210..0x457410 is byte-identical for the whole run. Camera/view 0x57A600..0x57A8A0 is identical after frame 1182. The 0x283FD4 write log after frame 2200 is identical (89427 lines). Pictures are identical from frame 1740 on.
- **L2**: toggles the top-left compass/radar instrument (cyan, rotated) in flight. Mode-change frames are unchanged. Word 0x2833F8 differs. Picture: `build\inv_rstick2\out\cmp_btn.png` row 1-2.
- **R2**: toggles the lower-right gauge (throttle dial vs bar). Words 0x284408..0x284428 differ. Row 3.
- **L1 / R1**: **flight controls**. The aircraft path diverges (47 vs 49 kt at 4200, different position), and the mode changes after 4154 are missing. Row 4. What they control: not identified (guess: rudder/yaw).
- So L2 and R2 are **used** (HUD toggles), not free.

### Writer of 0x283FD4 (gp-0x559C, halfword per player)
Function 0x15E028 (`unit_0017.cpp:2621`). Watch hits: block pc 0x100614 / ra 0x100620, and 0x15EAC4. In the live path 0x15E16C it zeroes the word. Loop 0x15E250 sums the last 12 entries of the LX ring 0x2DCBF0, which is filled from 0x2843C0 = LX. 0x15E2A8 then divides by 12. So it is a **12-frame mean of LX**. In demo playback (gp-22000 != 0) it comes from table 0x507280 instead.

## Analog mode (2026-12-12, scratch `build\inv_analog\`)
O = observed, I = inferred, G = guess.

### 1. Does the game support the analog sticks? Yes, in the pad's analog mode, which the player selects (ANALOG button)
- O: the game's pad state machine 0x1B7840 (`unit_002D.cpp:4217`) is the usual libpad pattern. libpad entries are told apart by their RPC command numbers: 0x1FF4E8 InfoMode, 0x1FF5F0 SetMainMode (cmd 6), 0x1FF740 SetActAlign (cmd 8), 0x1FF310 InfoAct, 0x1FF2B8 GetReqState.
  - Pad ID 4 (digital): `SetMainMode(port, 0, <current mode offset>, 1)`. That keeps the **current** mode, with lock 1 (not 3 = lock). Then state 40.
  - Pad ID 7 (DualShock): set up vibration, then state 70. It never asks for analog mode.
- O: the unpack 0x1B7E50..0x1B7EF0 uses the type nibble. 0x40 makes LX/LY from the D-pad. 0x70 (0x73 and 0x79) reads raw bytes 4-7 (RX, RY, LX, LY). With any other type, no axes are read.
- I: on a real console the mode stays as the player sets it with the ANALOG button. The game only reads the sticks in that mode.
- O: the ELF has no option strings for vibration, analog or the controller; the only match is `SE_OptionSelect`. Menu text drawn as images was not checked.
- O: PADMAN's own start-up sends `0x44 set mode 00 00` (digital, unlocked) at frame 9 (`PS2_PAD_LOG=1`). So a pad that starts in analog mode is put back to digital anyway.

### 2. Dynamic test with the pad in analog mode
- Scratch exe: a copy of `inv_rstick2\ps2run.exe` with 4 bytes patched, 0x41→0x73. These are file offsets 0x731df and 0x213b988/0x213b996 (the `Pad{}` start-up mode), and 0x77950 (the 0x44 handler's `movl $0x41`: every set-mode now gives analog). The patch acts like an ANALOG button that is always on.
- Proof that it took effect: the pad log shows `pad is in analog (id 73)` from frame 22. The raw buffer 0x363C80 reads `FFFF7300`, with stick bytes after it.
- (b) RX/RY forced (`rxonly.inputs`) against the analog baseline: **0 differing addresses** in 0x281570..0x291570 (excluding 0x284388/0x2843C8, which change 505/501 times), in aircraft 0x457210..0x457410, and in camera/view 0x57A600..0x57A8A0. The only other difference is raw 0x363C84. All 157 pictures are identical in all three run pairs. The baseline is deterministic (two runs: 0 differences). **By the pre-recorded bar, RX/RY are unused**, in menus and in flight, over the modes this replay reaches.
- (a) LX/LY forced (`force_lx.py`, from frame 3400): the game word LX 0x2843C0 = **89 for raw 255 and 42 for raw 208** (proportional after the dead zone, clamped at ±90). The 12-frame mean 0x283FD4 follows it.
  - The aircraft responds from frame 3758: 0x4572B8 (G: bank in degrees) goes to -17 with LX -90 and on to -29 with LX -42, and the attitude vectors change.
  - Whether the response itself is proportional is **not settled**. The first blocks overlap the take-off, and the bank levels off while the stick is still held.
- O: in analog mode **the D-pad no longer steers**. The analog baseline's LX word never changes. Its aircraft path leaves the digital baseline's from frame 4501, and 82/157 pictures differ.

### 3. How the owner flies today (PNR host)
- O: `host\window.cpp:829-830,855-858` passes the SDL left and right sticks to `set_pad_axis`. Because the pad stays digital, `sio2.cpp:162` drops them.
- O: there is no stick-to-D-pad fallback, and no ANALOG-button emulation.
- O: the owner's run-3 recording holds the left stick near the centre (about 120/125). The steering is D-pad bits (0x0010/20/40/80).
- So the owner flies with the D-pad or arrow keys, digitally.
