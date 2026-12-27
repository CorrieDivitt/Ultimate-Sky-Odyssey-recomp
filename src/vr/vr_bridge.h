// Sky Odyssey VR: the interface between a PS2 runtime (today: ps2-native-recomp, patched, see tools\pnr_patches) and our OpenXR/Vulkan
// renderer. Nothing here knows about the runtime: the runtime hands over (1) decoded textures by content hash, (2) one record per drawn
// 3D primitive of a field plus the game camera words of that field. All calls are cheap and never block on the headset.
// Everything is off unless the environment variable SKYO_VR is set to something other than "" / "0" (skyo_vr_enabled()).
// Docs: docs\SLICE_STEP1.md.
#ifndef SKYO_VR_BRIDGE_H
#define SKYO_VR_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// One primitive record = 248 bytes, little endian (the SKYO_TAP record of the PNR patch; written by gs.cpp skyo_tap::prim):
//   +0   u32  magic 0x31504B53 ("SKP1")
//   +4   u8   GIF path (1 = VU1 / 3D world, 2, 3 = EE direct / HUD)
//   +5   u8   vertices in the record (1..3)
//   +6   u8   1 = feedback prim (its texture is the frame buffer of the last 2 fields): the renderer drops it and counts it
//   +8   u64 x13: attr (PRIM word as used for drawing: bits 0-2 type, 3 IIP, 4 TME, 5 FGE, 6 ABE, 8 FST), PRIM, TEX0, CLAMP, TEX1, ALPHA,
//        TEST, FRAME, ZBUF, XYOFFSET, SCISSOR, TEXA, FOGCOL
//   +112 u64  texture content hash (0 = untextured), the same value as given to skyo_vr_texture()
//   +120 u32  sequence number in the field
//   +128 3 x 40 bytes: u32 x, y, z (GS fixed point x/y 12.4, z 24 bit), u32 pad, pad, pad, u32 u, v (12.4, FST only),
//        u32 rgba (r | g<<8 | b<<16 | a<<24), u32 fog (0-255); floats s, t, q overwrite the pad words at +12, +16, +20.
#define SKYO_VR_REC_BYTES 248u

typedef struct SkyoVrCamera {
    uint64_t field;       // trace field the primitives were drawn in
    uint64_t cam_frame;   // vblank counter the words below were read at (= field + 1 for the world camera of `field`)
    float view[16];       // game view matrix, EE RAM 0x57A600 (row vectors: v_view = v_world * M; view x right, y down, z forward)
    float proj[16];       // view -> GS matrix, EE RAM 0x57A970: [0]=fx [5]=fy [8],[9]=centre [10]=B [14]=A (Zgs = A/w + B)
    float k[3];           // EE RAM 0x283484..0x28348F (450, 1, 0.47)
    uint32_t valid;       // 0 when the runtime had no camera words for this field (the renderer then uses the defaults)
    // Slice step 2 (docs\SLICE_STEP2.md): the head steering the runtime wrote for this field (filled by skyo_vr_fill_steer)
    uint32_t steer_valid; // 1 = the steer / clip words below are those written at the vblank before this field
    uint32_t mode;        // game camera mode word 0x283FC0 at that vblank (2 = first person); meaningful when mode_valid
    uint32_t mode_valid;  // 1 = `mode` was read at the vblank before this field (also set when steering is off, for the logs and the offline tests)
    float steer_a, steer_b;   // the words written: rotY (yaw, + = camera turns left) and rotX angle, radians (view_post = view_pre * S(a, b))
    float clip_w, clip_h;     // 0x26C300 / 0x26C304 as written (clip half width / height in pixels at the focal distance k[0])
    float view_pre[16];   // the view matrix BEFORE the steering hook (view * S^T): the cockpit / head-origin anchor (design rule of skeptic 8)
    uint64_t t_write_ns;  // steady_clock ns when the words were written (latency measurement)
    // Slice step 3 (docs\HUD_PANEL_BUILD.md): was this field drawn by the flight loop (camera built through the call at 0x100914 in the last 3 vblanks)? filled by skyo_vr_fill_steer
    uint32_t flight_valid;  // 1 = `flight` is known
    uint32_t flight;        // 1 = flight; 0 = menu / hangar / briefing / pause (no flight-loop camera build)
    // Slice step 4 (docs\COCKPIT_PLACEHOLDER.md): how far the right stick moved the eye along the view direction in first person (game metres, + = forward; 0 in other modes): the cockpit stays on the aircraft
    float eye_fwd_m;
    // B11 (SKYO_VR_CTL_SEAT=0 puts 0 here): the part of eye_fwd_m that is the per-aircraft seat (game metres); the dash panel and the virtual controls hang on the SEATED eye, so they take out only eye_fwd_m - seat_fwd_m
    float seat_fwd_m;
    // B12 (SKYO_VR_CTL_FIXED=0 puts 0 in both): the eye move along the camera up axis in first person (game metres, + = up) and the seat part of it; the dash / controls take out only the difference
    float eye_up_m;
    float seat_up_m;
    // Far land (docs\FAR_LAND.md): the game's eye (EE RAM 0x57A830/838/840, s64 / 32768 = game metres) and the chunk ring words (wanted 0x57AC80, resident 0x585CC0, 9 words z<<8|x, -1 = none) at vblank cam_frame; filled by skyo_vr_fill_steer
    uint32_t far_valid;
    int32_t far_wanted[9], far_resident[9];
    double far_eye[3];
    // docs\FAR_TEX.md: the game's lighting words at the same vblank: 0x57A640 / 650 / 660 (light matrix rows), 0x57A050 / 060 / 070 (light colours), 0x57A080 (ambient), 7 float4
    float far_light[28];
    float far_lt[12];   // B58 lightning (B59: [8] = 1 while a vertical bolt may be cut at the ground, [9] = that ground, game y) (docs\LIGHTNING.md)
    // SKYO_VR_FAROBJ (docs\OBJECT_POPIN.md O6): per ring slot s (0..8) and record index i (0..0x3FF), byte [s*0x400+i]: bit0 = the game's spawn flag (0x3B9F50 + s*0x400 + i) is set, bit1 = an actor with model nodes holds that record. Same vblank as far_wanted.
    uint8_t far_obj[9 * 0x400];
    // B194 (SKYO_VR_FAROBJ_NIGHT): 1 = the clock word 0x284324 at the same vblank is outside 06:00-18:00 (the game then spawns houses / windmills with their night wall texture); 0 = day, or not readable
    uint32_t far_night;
    // B25 (docs\VIEW_LOCK.md): the first-person view lock of the flight-loop camera build this field was drawn with: lock_R = rotation from the plane camera's frame to the locked base frame (OpenXR axes, row-major, applied after the steering anchor); 0 = no lock (identity)
    uint32_t lock_on;
    float lock_R[9];
    // SKYO_VR_SMOOTH (docs\SMOOTH_MOTION.md): 1 = far_eye is an OLDER record's eye (this field's record was missing; SKYO_VR_FAROBJ reuse): the smoothing must not interpolate across it. Filled by skyo_vr_fill_steer.
    uint32_t far_reused;
    // SKYO_VR_SMOOTH_OUTSIDE (docs\SMOOTH_OUTSIDE.md): the own aircraft's pose at the same vblank as the camera words (cam_frame): position 0x457240 / 248 / 250 (s64 / 32768 = game metres, Y down) and attitude 0x4572C0 (rows side, down, nose, 4 floats each, world axes). Filled by skyo_vr_fill_steer.
    uint32_t own_valid;
    double own_pos[3];
    float own_att[9];
    // B63 (docs\UFO_LOOK.md): the aircraft word 0x283F24, the game mode word 0x283F7C and the engine rpm float 0x3765C4 (0..100) read at the same vblank as the pose; ufo_valid = 1 when they were read (far_valid fields)
    uint32_t ufo_valid;
    int32_t aircraft;
    uint32_t game_mode;
    float rpm;
    uint32_t sports;   // B65 (docs\SPORTS_MODEL.md): 1 = the Sports Model flies (host flag on, Free Flight, aircraft 9): the UFO look draws the Sports look
    // B85 (SKYO_PAUSE_EARLY_POPUP): 1 = the flight loop built the camera in the interval of this field (0 = no build: a pause already started, a split frame); built_valid 1 = known. Filled by skyo_vr_fill_steer.
    uint32_t built_valid;
    uint32_t built;
    // B222 (SKYO_VR_FAROBJ_PHASE, docs\WINDMILLS.md): the game's step counter 0x283FA0 and the own aircraft's x, z at the same vblank as the far_* words. Filled by skyo_vr_fill_steer (far_step_ok = 0: not read).
    uint32_t far_step_ok;
    uint64_t far_step;
    double far_ppos[2];
} SkyoVrCamera;

// B10 Dash v1 (docs\COCKPIT_DESIGN.md): the live flight values read from the guest RAM at the newest vblank (read only; never written). valid = 0 until the first read.
// stick_x / stick_y = the game's LX / LY words 0x2843C0 / 0x2843D0 (after its dead zone, -90..90; LY + = stick back), throttle = float 0x3765C0 (0..100), rudder = int 0x3764D4 (-90..90),
// speed_kmh = float 0x3765B0, alt_m = float 0x3766D4, heading / pitch from the attitude matrix 0x4572C0 (game axes: north NOT verified), aircraft = 0x283F24.
typedef struct SkyoVrDash {
    uint64_t frame;
    uint32_t valid;
    int32_t aircraft;
    float speed_kmh, alt_m, throttle, fuel, heading_deg, pitch_deg;
    int32_t stick_x, stick_y, rudder;
    // B21: the seat in use for this aircraft (game metres, aircraft frame, table values without the env trims): seat_kind 0 = the old single seat 1.4 / -0.35 (table off, or aircraft outside the table), 1 = the old table row (SKYO_VR_SEAT_V2=0), 2 = seat table v2
    float seat_z, seat_y;
    int32_t seat_kind;
    int32_t nocockpit;   // B67: 1 = the UFOs (aircraft 9, 10; SKYO_VR_UFO_NOCOCKPIT=0 turns it off): no virtual stick / throttle / pedals / dash in first person, the gauges stay on the HUD sphere
} SkyoVrDash;
float skyo_vr_sports_size(void);   // B95: size factor of the Sports Model ring of light (1 = B94 size)
float skyo_vr_sports_glow(void);   // B67: extra ring-of-light level of the Sports Model's warp drive (0 = none)
void skyo_vr_get_dash(SkyoVrDash *out);

// SKYO_VR_SMOOTH (docs\SMOOTH_MOTION.md): 1 when the smooth-motion feature exists in this run (the skyo_hfr exe, or SKYO_VR_SMOOTH set to something other than 0). The runtime's own-aircraft hook runs only then.
int skyo_vr_smooth_available(void);
// SKYO_VR_NIGHT_BLEND (B252, B256, vr_nightblend.h): light 1's new colour (3 floats) from the light words at 0x57A640 and 0x57A050; null = leave the packet alone. Read only.
const float *skyo_vr_light1_blend(const uint8_t *ram);
// after a non-null answer: turns light 1 in the 3 direction rows (12 floats) of a packet; 0 = not the directions of the light words, rows unchanged
int skyo_vr_light1_turn(float *rows, const uint8_t *ram);
// SKYO_VR_LAND_OWN=1 (docs\SHADOWS.md Gate A): 1 when the runtime should tag the game's land prims (bit 1 of the record word at +124, tools\pnr_patches\skyo_land_tag.patch). Reads the variable itself: callable during static initialisation.
int skyo_vr_land_available(void);

// 1 when SKYO_VR is set (decided once at the first call).
int skyo_vr_enabled(void);
// 1 while the renderer is starting or running (the runtime should keep capturing), 0 once it failed or was never started.
int skyo_vr_wants_data(void);
// Start the renderer thread (idempotent; does nothing unless enabled). Never blocks on the headset.
void skyo_vr_start(void);
// A texture seen for the first time: RGBA8 (r | g<<8 | b<<16 | a<<24; alpha 0x80 = opaque as the PS2 stores it), w x h, copied.
void skyo_vr_texture(uint64_t hash, uint32_t w, uint32_t h, const uint32_t *rgba);
// The primitives of one finished field (copied). `cam` may be NULL.
void skyo_vr_submit_field(const uint8_t *records, uint32_t count, const SkyoVrCamera *cam);
// The runtime's 2D picture (HUD) for a later step. A no-op in step 1.
void skyo_vr_submit_2d(const uint32_t *rgba, uint32_t w, uint32_t h);
// Stop the renderer thread (also run at exit).
void skyo_vr_shutdown(void);
// Called by the runtime when the emulation halts (window closed, frame limit): the process then ends with _Exit, which skips atexit, so the VR threads are
// stopped here. Does nothing unless SKYO_VR is on; SKYO_VR_EXIT_JOIN=0 turns it off.
void skyo_vr_halt(const char *reason);

// SKYO_VR_FAROBJ_ANIM / SKYO_ANIM_TRIGGER (docs\OBJECT_POPIN.md I1, B6): the renderer registers the placed records of the animated / one-shot types (file build\farland\farobj.bin) so the emulation thread can find
// their game actors by (chunk x, chunk z, record index). want_anim: publish the live angles of windmill (168) and waterwheel (56) actors; trigger_m > 0: raise actor+0x1AC of one-shot actors to min(trigger_m, 2200).
typedef struct { uint16_t cx, cz, idx, typ, mid, pad; float r8; } SkyoFoInfo;
typedef struct { uint16_t cx, cz, idx, typ; float inst, a0, a4; } SkyoFoLive;   // inst = windmill node-11 instance angle (+0x80), a0 / a4 = actor +0xA0 / +0xA4
void skyo_vr_far_anim_register(const SkyoFoInfo *recs, uint32_t n, int want_anim, float trigger_m);
// the live game actors (flag set, with model nodes) of the registered types at vblank *frame; returns the count (<= max)
uint32_t skyo_vr_far_anim_get(uint64_t *frame, uint64_t *step, SkyoFoLive *out, uint32_t max);   // *step = the game's step counter at that vblank

// ---- slice step 2: the head steers the game camera (called by the runtime on the emulated EE thread)
// At every vblank, before the game builds that field's camera: writes the steering words (rotY / rotX angle of the code cave, clip half
// width / height) into EE RAM `ram`. Does nothing unless SKYO_VR is on and SKYO_VR_STEER is not 0.
void skyo_vr_vblank(uint64_t frame, uint8_t *ram);
// Fills the steer_* / view_pre fields of `cam` (cam->field and cam->view already set) from what skyo_vr_vblank wrote for that field.
void skyo_vr_fill_steer(SkyoVrCamera *cam);

// ---- all views (docs\ALL_VIEWS_BUILD.md): head steering in the flight loop only, right-stick camera, live world size, analog pad
// The pad of port 1 as latched at a vblank (buttons: bit 1 = L3, bit 2 = R3; axes: right x, right y, left x, left y, 0x80 = centre): the right stick and L3 belong to
// the VR camera / world size, so the game gets neutral right-stick bytes, no R3, and no L3 while it sets the world size. Returns 1 when the bytes the game gets
// changed since the last call (the runtime then hands the port over). Does nothing (returns 0) unless SKYO_VR is on and one of SKYO_VR_STICK_CAM / SKYO_VR_SCALE_LIVE is not 0.
int skyo_vr_pad_filter(uint16_t *buttons, uint8_t *axes, uint64_t frame);
// B69 (PC OPTIONS menu): called by the runtime right after skyo_vr_pad_filter with port 2's copy: neutral while the menu is open. Returns the ports to hand over this frame (bit 0 port 1, bit 1 port 2), 0 = as the host asked.
unsigned skyo_vr_pad_menu(uint16_t *buttons2, uint8_t *axes2);
// ---- SKYO_FLAT (the flat-screen build, docs\FLAT_MODE.md): our renderer owns the window's swapchain and draws flight with one camera; PNR gets no surface and hands its picture over.
// skyo_flat_enabled: SKYO_FLAT is set and not 0 (needs SKYO_VR, which is on by default). The rest are called by the runtime's host code, never in the VR build.
int skyo_flat_enabled(void);
void skyo_flat_window_size(int *w, int *h);                                             // the window's size at start (SKYO_FLAT_W / SKYO_FLAT_H, default 1600 x 900)
void skyo_flat_window_handle(void *hwnd, void *hinstance, int w, int h);                // the SDL window's Win32 handle (after the window exists, before anything is drawn)
int skyo_flat_picture_in(const uint32_t *rgba, uint32_t w, uint32_t h, uint32_t tag);   // PNR's finished picture (copy_frame), `tag` = the emulation frame of its present; copied, never blocks. Returns 0 when the flat renderer failed: the host then draws the picture itself
int skyo_flat_skip3d(uint64_t field);                                                    // GS thread, once per field: 1 = the GS emulation may skip this field's world prims (always 1 outside the flat build)
// SKYO_HOTAS: 1 = the last classified field was a flight field, 0 = menu / hangar / pause, -1 = not known (HUD path off or nothing classified yet)
int skyo_vr_in_flight();
// B66: a HOTAS button mapped to `recentre` (host\window.cpp) asks for the same recentre as F9 (renderer thread takes it; nothing happens without a headset session)
void skyo_vr_request_recentre();
// B66: the flight model's body-velocity clamp (+-600 m/s per axis at 0x155910), asked by the speed_cave pnach through system call 0xE3 (kernel.cpp): 600.0 unless the Sports Model flies
float skyo_vr_speed_cap();
// B24 SKYO_VR_HIDE_PARTS: the first-person hide-parts view (docs\COCKPIT_PARTS.md). The renderer reads `hide = frame glass ...` of each [plane N] section of the dash ini and hands the bit mask per aircraft over;
// skyo_vr_hide_part_bit returns the bit of a part name (frame 1, glass 2, propeller 4, struts 8) or 0 for an unknown name.
unsigned skyo_vr_hide_part_bit(const char *name);
void skyo_vr_set_hide_parts(int aircraft, unsigned mask, int from_ini);
// The game's two terrain functions as mode 0's own ground clamp (0x1E26D8) uses them. op 0: 0x168490(x, y, z), nonzero when the point (record units, y points down)
// lies below the terrain surface; op 1: 0x169090(y), the surface height there (call it right after an op 0 that said yes); *out = the raw return value.
typedef int (*SkyoTerrainFn)(void *ctx, int op, int64_t x, int64_t y, int64_t z, int64_t *out);
// System calls 0xE0 (phase 0, before) and 0xE1 (phase 1, after) of the cave around the flight loop's camera build 0x1B5718 (record = its argument).
// Phase 0 hands the head angles to the steering cave, adds the right-stick eye offset to the record; phase 1 takes them away again. Returns the value for v0.
int64_t skyo_vr_eye_hook(int phase, uint8_t *ram, uint32_t record, SkyoTerrainFn terrain, void *ctx);
// B79 (SKYO_OPT_LIVE): system call 0xE4 of the cave in front of the pause loops' draw call (tools\pnr_patches\pause_cave). Returns 1 when the runtime should run the game's light function 0x1B1108 once now (the PC OPTIONS menu changed the time of day in the pause), else 0.
int skyo_vr_pause_step(uint8_t *ram);
// B101 (SKYO_QUICKSAVE_FIX, docs\QUICKSAVE.md): quick save / quick load anywhere in a level. The runtime (quick_keys.inc, system.cpp; patch skyo_quicksave) calls these on the emulation thread only, at its safe point.
// before_save / after_save wrap the serializing of a state that is written out: our values in the game's memory (Sports Model mass / weight / gains, hidden pilot and cockpit part lists) are put back for that moment and set again after it,
// so a state always holds the game's own values. qs_loaded: a state was loaded (quick load or --load-state): our native state (Sports Model, hidden lists, day / night clock control) is dropped without writing into the loaded memory.
void skyo_vr_qs_before_save(uint8_t *ram);
void skyo_vr_qs_after_save(uint8_t *ram);
void skyo_vr_qs_loaded(uint8_t *ram, uint64_t frame);
// the runtime's quick notice (kind 1 = saved, 2 = loaded, 4 = failed; 0 and 3 are ignored): shown for about 2 s, in flat over the picture, in VR on the HUD board (vr_options.h toast)
void skyo_vr_qs_notice(int kind, const char *text);
// B146 (vr_report.h, patch skyo_report): the picture of an in-game report. request: 1 = a renderer will try (flat: the window picture; VR: the left eye). take: 0 = not yet, 1 = here (*text = the source),
// 2 = not available (*text = the reason). message: the REPORT SAVED note over the picture (SKYO_REPORT_MSG=0 = off).
int skyo_vr_report_request(void);
int skyo_vr_report_take(uint32_t *w, uint32_t *h, uint64_t *field, const char **text, void *ctx, uint32_t *(*alloc)(void *ctx, uint32_t w, uint32_t h));
void skyo_vr_report_cancel(void);
void skyo_vr_report_message(void);
// B112 (SKYO_SPEEDRUN_AUTOSTART, docs\SPEEDRUN.md): the runtime calls this for every file the game searches on the disc (sceCdSearchFile, cdvdfsv.cpp, tools\pnr_patches\skyo_speedrun_search.patch; the game loads BRIEFING.DAT, PICITEM.DAT ... this way, not through the fileio open), on the IOP thread; the path as the game gave it.
// Cheap tail compare; it only notes PICITEM.DAT (read when Begin Mission is pressed) and does nothing unless the autostart or SKYO_SR_LOG is on.
void skyo_vr_file_open(const char *path);
// B102 (SKYO_QUICKLOAD_HINT, default 1): the HOTAS quick button of host\window.cpp: state 1 = held long enough to be more than a tap (shows HOLD TO LOAD...), state 2 = let go before the load (ms held; logs, clears the hint)
void skyo_vr_quick_hint(int button, int state, unsigned ms);
// the runtime's own request (system.cpp): 0 = quick save, 1 = quick load; used by the pad chord and the key poll of the bridge
void skyo_quick_request(int kind);

#ifdef __cplusplus
}
#endif
#endif
