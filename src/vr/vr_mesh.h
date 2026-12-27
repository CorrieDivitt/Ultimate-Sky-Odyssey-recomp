// Sky Odyssey VR: a field's primitive records -> a triangle mesh in the game camera's view space (metres), with a draw list that keeps the
// game's primitive order. Pure CPU code: no Vulkan, no OpenXR, no runtime headers (testable offline).
#ifndef SKYO_VR_MESH_H
#define SKYO_VR_MESH_H

#include "vr_trails.h"   // B247
#include "vr_bridge.h"

#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

namespace skyo { namespace brief { struct Snap; } }   // B193 (vr_briefing.h)

namespace skyovr {

// SKYO_VR_FOG_FIX (docs\FOG.md): set by the vblank hook (vr_bridge.cpp), read when a mesh is built. K = the game float at 0x26E21C, near = the value written to 0x28349C (0 = not written, stock 1.0).
extern std::atomic<float> g_fog_k, g_fog_near;
// SKYO_VR_FOG_EDGE (default 1; 0 = NO_FOG / FOG_FIX exactly as before): our own distance fog, 0 up to START metres, linear to the full fog colour at END (game metres, view depth w).
// SKYO_VR_FOG_START / _END override the defaults (0.6 / 0.97 x far, far = SKYO_FAR or 2000). Live: g_fog_start / g_fog_end (vr_bridge.cpp pad filter).
// B78 (SKYO_OPT_FOG_ROW=0, default): the FOG row is gone. fog_row_hidden() = the row is not shown (the fog model is on and SKYO_OPT_FOG_ROW is not 1); then fog_stock_step() = the draw distance is the STOCK step (2000 m for our passes) = the only step with fog.
bool fog_row_hidden();
bool fog_stock_step();
bool fog_off_now();                                 // B76: FOG = OFF now (the DISTANCE page row, else SKYO_VR_NO_FOG; the beta's default is OFF)
bool fog_edge();                                    // false while the far land is drawn (it replaces the edge fog)
// SKYO_VR_FARLAND (docs\FAR_LAND.md): far terrain drawn by our renderer from build\farland\farland.bin. requested = the switch (default 1 in the skyo_vf defaults); active = requested and the file loaded
bool farland_requested();
bool land_own_requested();  // SKYO_VR_LAND_OWN=1 (docs\SHADOWS.md Gate A, default 0): the game's land prims (tagged by the runtime, bit 1 of record byte 124) are kept in Mesh::land_game and the renderer draws our own L0 in the game's 3x3 ring when it can
bool farobj_requested();   // SKYO_VR_FAROBJ=1: host-drawn far objects (docs\OBJECT_POPIN.md O6)
bool farobj_diag();        // SKYO_VR_FAROBJ_DIAG=1: the hand-over diagnostic log
extern std::atomic<bool> g_farland_active;
bool farsea_requested();                                   // SKYO_VR_FARSEA (default 1 in the skyo_vf defaults): a host sea plane at y = 0 out to the horizon, only with the far land
extern std::atomic<std::uint64_t> g_sea_hash;              // texture hash of the game's sea surface prims (TBP 3480), 0 = not seen yet
extern std::atomic<std::uint64_t> g_sea_tex0;             // B13: TEX0 of the sea prims (TBP / CBP / PSM / size, for the capture log)
bool farsea_fix();                                        // B13: SKYO_VR_FARSEA_FIX (default 1; 0 = the old decimal TBP test and colour)
bool wash_full();                                       // B16: SKYO_VR_WASH_FULL (default 1)
bool wash_debug();                                      // B16 debug: SKYO_VR_WASH_DEBUG=1 draws the game's wash lattice red and our extension green
bool fullscreen_panel();                              // B17: SKYO_VR_FULLSCREEN_PANEL (default 1; 0 = a full-screen 2D layer in a flight field stays cut into the sphere gauge tiles)
bool acro_tile();                                       // B18b: SKYO_VR_ACRO_TILE (default 1; 0 = the points counter and the bar beside the throttle stay outside every tile = not shown)
bool popup_skip_fullscreen();                        // B131: SKYO_POPUP_SKIP_FULLSCREEN (default 1; 0 = B130: the pop-up rule runs also in fields with a full-screen layer)
bool pause_dim_not_fullscreen();                     // B131: SKYO_PAUSE_DIM_NOT_FULLSCREEN (default 1; 0 = the pause dim sprite counts as a full-screen layer as in B130)
void mesh_switches_log();                            // B131: start-up lines of the mesh switches (moon, pop-up, pause dim)
bool popup_tile();                                      // B18: SKYO_VR_POPUP_TILE (default 1; 0 = a pop-up outside every gauge tile is lost on the sphere layout)
bool tile_owner();                                      // B22: SKYO_VR_TILE_OWNER (default 1; 0 = every tile shows whatever of the one shared panel picture lies in its rectangle, neighbours' pieces included)
bool hud_clip();                                        // HUD2 (docs\HUD_MISSION.md): SKYO_VR_HUD_CLIP (1 = every flight-field panel prim is cut at the game's own GS SCISSOR; default off, on in skyo_next2)
bool hud_mission();                                     // HUD2: SKYO_VR_HUD_MISSION (1 = the 'mission' / 'checkpoint' / 'other' tiles and the pop-up grouping; default off, on in skyo_next2)
int hud_panel_scale();                                  // HUD2: SKYO_VR_HUD_PANEL_SCALE (1 = 1280 x 896 panel image, 2 / 3 = x2 / x3 in both directions; default 1, 2 in skyo_next2)
constexpr int kGaugeMission = 11, kGaugeCheckpoint = 12, kGaugeOther = 13;   // HUD2: indices of the new tiles in the sphere gauge list (vr_render.cpp default_gauges), after thrbar (10)
bool banner_whole();                                    // B154: SKYO_BANNER_WHOLE (default 1; 0 = B153: the banner is cut at the warning tile's rectangle)
bool banner_tile();                                     // B16: SKYO_VR_BANNER_TILE (default 1; 0 = the banner stays among the gauge prims and bleeds into every tile it overlaps)
bool farsea_wash();                                      // B14: SKYO_VR_FARSEA_WASH (default 1; 0 = the B13 state: the game's glitter wash only inside its own rectangle)
bool farsea_tex();                                        // B13: SKYO_VR_FARSEA_TEX (default 1; 0 = the far sea stays one flat colour)
// New sea (docs\NEW_SEA.md): SKYO_VR_SEA=1 draws our own world-fixed sea and drops the game's sea prims (its translucent layers TBP 0x3480, the black sheet under them, the glitter wash TBP 0x1A40). g_sea2_active is set by the renderer once the new sea can be drawn.
bool sea2_requested();   // the LIVE switch (SKYO_VR_SEA at start, then the sea key / chord): the builder drops the game's sea prims while it is on
bool sea2_capable();     // the new sea's resources are made at start: it was asked for, or live toggles are available (docs\NEXT_BUILD.md)
extern std::atomic<bool> g_sea2_active;
// The new picture work as live switches (docs\NEXT_BUILD.md). keep = SKYO_VR_FLAT_KEEP_3D (birds), rain = SKYO_VR_RAIN, sea = SKYO_VR_SEA; gamma = SKYO_VR_GAMMA_BLEND (0 / 1 / 2, fixed at start, cannot be switched live).
struct PicState {
    std::atomic<bool> keep{false}, rain{false}, sea{false};
    bool keep0 = false, rain0 = false, sea0 = false, avail = false;   // start values; avail = the live keys exist (a switch is on, SKYO_VR_PIC_KEYS=1, or the skyo_next build)
    int gamma = 0;
    PicState() = default;
    PicState(const PicState &o) : keep0(o.keep0), rain0(o.rain0), sea0(o.sea0), avail(o.avail), gamma(o.gamma) { keep = o.keep.load(), rain = o.rain.load(), sea = o.sea.load(); }
};
PicState &pic();
extern std::atomic<std::uint32_t> g_sea_vc;                // their vertex colour r | g<<8 | b<<16 (PS2 scale, 0x80 = 1.0)
bool fog_radial();                                  // SKYO_VR_FOG_RADIAL (default 1; 0 = fade by view depth w): edge fog uses sqrt(X^2+Y^2+w^2) from the head centre, per vertex
float fog_far_m();                                   // SKYO_FAR if > 0 else 2000
extern std::atomic<float> g_fog_start, g_fog_end;   // metres; 0 until fog_edge_defaults() has run
void fog_edge_defaults(float *start, float *end);    // env or 0.6 / 0.97 x far
void fog_edge_init();                                // stores the defaults into g_fog_start / g_fog_end (idempotent)
void lt_texture_note(std::uint64_t hash, std::uint32_t w, std::uint32_t h, const std::uint32_t *rgba);   // B62 (FAULT 37): a copy of the small textures, for the lightning glow's path

// Stage-style axes: +x right, +y up, -z forward (OpenXR), in metres. The game camera is at the origin looking down -z.
struct Vertex {
    float x, y, z;
    float u, v;
    std::uint32_t rgba;   // r | g<<8 | b<<16 | a<<24, PS2 scale (0x80 = 1.0)
    float fog;            // 0..1 (1 = no fog)
    std::uint32_t nrm = 0;   // B241: the rebuilt normal of the player's plane (signed bytes x, y, z); 0 elsewhere
};

// Everything a draw needs besides the vertices: the part of the GS state this renderer reproduces. Plain bytes so that
// operator== is a memcmp (no hidden padding: 20 bytes, a u32, a u64).
struct DrawKey {
    std::uint8_t tme = 0, tfx = 0, tcc = 0, fge = 0, ate = 0, atst = 0, aref = 0, afail = 0;
    std::uint8_t blend = 0;        // 0 none, 1 Cs*As+Cd*(1-As), 2 Cs*As+Cd, 3 Cd-Cs*As, 4 Cs*As
    std::uint8_t alpha_mode = 0;   // 0 = alpha from the fragment, 1 = fixed (alpha_fix / 128)
    std::uint8_t alpha_fix = 0;
    std::uint8_t depth_test = 0, depth_write = 0, color_write = 1;
    std::uint8_t wrap_u = 0, wrap_v = 0;   // 0 repeat, 1 clamp
    std::uint8_t filter = 1;               // 0 nearest, 1 linear
    std::uint8_t sky = 0;                  // camera-fixed layer: drawn first, rotation only, no depth
    std::uint8_t pad = 0;          // HUD panel draws: TW | TH << 4 of TEX0 (a texture size check in the renderer); 0 for the world
    std::uint32_t fogcol = 0;
    std::uint64_t tex = 0;
    bool operator==(const DrawKey &o) const { return std::memcmp(this, &o, sizeof *this) == 0; }
};
static_assert(sizeof(DrawKey) == 32, "DrawKey must have no hidden padding");

struct Draw {
    DrawKey key;
    std::uint32_t first = 0, count = 0;   // vertices
    std::uint8_t own = 0;                 // SKYO_VR_SMOOTH (docs\SMOOTH_MOTION.md): 1 = the prims of this draw were classified as the own aircraft / cockpit: they get no smoothing correction D (0 when the classifier is off); SKYO_VR_SMOOTH_OUTSIDE: 2 = attached to the aircraft (glass, disc, flame, lights), 3 = its shadow, 4 = a wing-tip trail
    std::uint16_t sc[4] = {0, 0, 640, 224};   // HUD2 (SKYO_VR_HUD_CLIP): the GS SCISSOR of the panel prims of this draw, field px x0 y0 x1 y1 (x1 / y1 exclusive); the whole field when the switch is off
    std::uint8_t owner = 255;             // B22: HUD panel draws in a flight field: the gauge tile (index in the sphere gauge list) whose element this prim belongs to; 255 = none / not assigned
};

// B63 (docs\UFO_LOOK.md): the own UFO (aircraft 9 silver, 10 gold) rebuilt as a rounded hull and balls, in the mesh's space (metres, stage axes), ready for the vertex buffer of the UFO pipeline
struct UfoVertex { float x, y, z, nx, ny, nz, u, v; };   // balls: u = the ball's index, v = 0
struct UfoData {
    bool valid = false;           // the hull / balls below replace the game's two hull passes and its balls in this mesh
    bool shape_own = false;       // B66: the Sports Model's own saucer is used (the game's untextured own prims, windows and aliens, are then left out)
    int kind = 0;                 // 1 silver, 2 gold, 3 Sports Model (B65: the silver hull with the satin material and a ring of light instead of the balls)
    std::vector<UfoVertex> hull;  // triangle list (empty in first person: the hull is left out)
    std::vector<UfoVertex> balls; // triangle list
    std::uint64_t cloud_tex = 0;  // texture hash of the game's cloud picture (TBP 0x2710)
    int nballs = 0;
    float ball[8][4] = {};        // centre xyz, radius
    float centre[3] = {};         // the mean of the ball centres (the propulsion light's place)
    float axis[3] = {};           // the hull's axis of turning, pointing up the aircraft
    float build_ms = 0;
    float rpm = 0;                // engine rpm 0..100 (float 0x3765C4) at the field's vblank: the glow's strength
    bool hull_left_out = false;   // first person (camera mode 2): hull and balls of the game left out, nothing drawn in their place
};

struct MeshStats {
    std::uint32_t recs = 0, prims = 0, sky_prims = 0;
    std::uint32_t feedback = 0, not_path1 = 0, not_triangle = 0, fst = 0, flat = 0, bad_q = 0, never = 0, no_cam = 0;
    std::uint32_t wbin[2][1200] = {};   // docs\FAR_BUILD.md: drawn world prims by max view w, 50 m bins; [0] small prims, [1] big prims (longest edge >= 40 m)
    std::uint32_t fog_edge = 0;   // SKYO_VR_FOG_EDGE: prims fogged by the edge fog
    std::uint32_t fog_recomp = 0, fog_skip = 0;   // SKYO_VR_FOG_FIX: prims whose fog was recomputed / left as the game sent it
    std::uint32_t fog_water = 0;   // SKYO_VR_FOG_WATER: land-water prims that failed the K*Z test and are counted in fog_recomp
    std::uint32_t flat_sat = 0, flat_other = 0, near_kept = 0, flat_kept = 0;   // flat = flat_sat + flat_other; near_kept = drawn prims with a saturated-depth vertex (SKYO_VR_NEAR_KEEP)
    // slice step 3 (HUD panel): prims drawn on the panel, and why others were not
    std::uint32_t hud_prims = 0, hud_unsupported = 0, hud_zonly = 0, hud_other_fb = 0, hud_fade_sprites = 0, hud_never = 0, hud_points = 0;
    std::uint32_t wash_decoy = 0;    // B16: planar TBP 0x1A40 triangles that are not the big glitter lattice (small UV repeat)
    std::uint32_t fullscreen_prims = 0;   // B17: full-field (>= 560 x 180 px) alpha-blended prims in a flight field = a full-screen 2D screen (mission results) is up
    std::uint32_t popup_prims = 0;   // B18: panel prims in no gauge tile, in the central message zone (the points / trick pop-ups): drawn whole as the 'popup' tile
    std::uint32_t owned_prims = 0, owner_split = 0;   // B22: panel prims given an owner tile / of those, prims that also overlapped another tile's rectangle (their piece used to show in that tile too)
    std::uint32_t clip_dropped = 0;  // HUD2: of those, prims with no pixel inside the scissor (dropped: the GS draws nothing)
    std::uint32_t minimap_owned = 0;  // SKYO_VR_MINIMAP_OWNER: prims with the minimap's scissor given to the compass tile
    std::uint32_t clip_prims = 0;    // HUD2: panel prims whose GS scissor is smaller than the field (cut by SKYO_VR_HUD_CLIP)
    std::uint32_t mission_prims = 0, checkpoint_prims = 0, other_prims = 0, trick_prims = 0;   // HUD2: prims given to the mission / checkpoint / other tiles, and gathered as one trick-letter group
    std::uint32_t banner_prims = 0;  // B16: level-start banner prims kept apart from the gauges
    std::uint32_t own_prims = 0;     // SKYO_VR_SMOOTH: prims classified as the own aircraft (kept out of the correction D)
    std::uint32_t attached_prims = 0, shadow_prims = 0, trail_prims = 0;   // SKYO_VR_SMOOTH_OUTSIDE: see-through prims within 12 m of the aircraft: follow its pose (class 2) / its horizontal move (shadow, class 3)
    std::uint32_t land_prims = 0, land_recs = 0, land_interleaved = 0;   // SKYO_VR_LAND_OWN: prims kept in Mesh::land_game / records the runtime tagged as land (any path) / times a land prim followed a world prim after the first land prim
    std::uint32_t flare_prims = 0;   // B15: lens-flare prims drawn in the eyes (not on the panel)
    std::uint32_t star_prims = 0, star_other_points = 0;   // B97 (SKYO_VR_STARS): night-star points drawn as sky / other untextured PATH3 points of the field (not stars: left to the old routing)
    std::uint32_t moon_tris = 0;   // B130 (SKYO_MOON_SKY): moon fan triangles of this field
};

struct Mesh {
    bool nobuild = false;   // B85 (SKYO_PAUSE_EARLY_POPUP): no flight-loop camera build in this field's interval (a pause already started, or a split frame)
    std::uint64_t field = 0;
    std::shared_ptr<const skyo::brief::Snap> brief;   // B193 (SKYO_VR_BRIEFING): this field is drawn as a 3D briefing: `panel` holds the game's 2D only
    float brief_fade = 0.0f;   // B201: the game's own full-screen black fade over a briefing field (0..1); the 3D scene follows it
    bool movie = false;            // B117 (docs\MOVIES.md): a movie field: the panel is one quad with the woven movie texture (skyo::movie), not the game's 172,800 points
    std::uint64_t built_ns = 0;
    bool has_bg = false;           // the game's clear colour of this field (first full-screen opaque sprite)
    float own_fog_a = 1.0f, own_fog_b = 0.0f;   // B75 (PC OPTIONS, DISTANCE): the game's fog curve for our own passes: clear share = clamp(a + b / distance in game metres); a = 1, b = 0: no fog (FOG = OFF, or SKYO_OPT_VIEW_OWN=0)
    std::uint32_t own_fog_col = 0;              // B75: the game's fog colour (GS FOGCOL, r | g << 8 | b << 16) of the first fogged prim of this field
    bool own_fog_col_ok = false;
    std::uint32_t bg_rgba = 0;
    std::vector<Vertex> verts;
    std::vector<Draw> sky, world;
    std::vector<Draw> flare;       // B15: the game's lens flare (additive 2D prims after the 3D), in the steered view space at 100 m, drawn rotation-only without depth after the world (SKYO_VR_FLARE_WORLD=0: not used)
    std::vector<Draw> stars;       // B97 (SKYO_VR_STARS 1): the game's night stars (PATH3 points, z 321) as small sky squares in the steered view space at 100 m, drawn rotation-only after the sky list, before any world / land / sea (so everything hides them)
    bool sun_valid = false;        // SKYO_VR_SUN_OCCLUDE: the sun's place in the flare's space (view space at z = -100 m): the common start of the star's rays (first line of the flare); sun_x, sun_y in metres
    float sun_x = 0, sun_y = 0;
    MeshStats st;
    // Slice step 2: how this field's game camera was steered. The vertices are in the STEERED camera's view space; `anchor` takes them to
    // the un-steered (cockpit / head-origin) camera's view space (both OpenXR axes, row-major 3x3). Identity when the field was not steered.
    bool steer_valid = false, mode_valid = false;
    std::uint32_t mode = 0;   // the game's camera mode word at that field (0 = title / menu 3D, 2 = first person, 10-16 = attract demo)
    float steer_a = 0, steer_b = 0, clip_w = 0, clip_h = 0, focal = 450.0f, fx = 450.0f, fy = 211.5f;
    float tan_w = 320.0f / 450.0f, tan_h = 240.0f / 450.0f;   // half extent (as tan of the angle off the forward axis) of the area the game drew
    float anchor[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};   // B25: includes the view lock's rotation (lock_r) when lock_on
    bool lock_on = false;                             // B25 first-person view lock active for this field; lock_r = plane camera frame -> locked base frame (OpenXR axes, row-major)
    float lock_r[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    float view_pre[16] = {};
    std::uint64_t t_write_ns = 0;

    // ---- slice step 3: the flight HUD / the flat picture on a panel (docs\HUD_PANEL_BUILD.md); empty unless SKYO_VR_HUD is on
    bool hud = false;          // the panel list is valid
    bool flight = true;        // the field was drawn by the flight loop (unknown counts as flight); false = menu / hangar / briefing / pause: `panel` is the whole picture, `world` and `sky` are empty
    bool flight_known = false;
    // Panel draws: `verts` entries in game field pixels (x 0..640, y 0..224 as the GS drew them, raw vertex minus the XYOFFSET rounded to whole lines), z = GS depth / 2^24, `fog` = clip w (1/Q)
    std::vector<Draw> panel;
    std::uint8_t prev_owner = 255;   // B22: owner of the previous panel prim (build-time state)
    std::vector<Draw> land_game;   // SKYO_VR_LAND_OWN: the game's own land prims (tag bit 1), in the game's order; drawn at world index land_at when the renderer's land source is the game's (nothing otherwise)
    std::uint32_t land_at = 0;     // world.size() when the first land prim came: the game's land goes between world[0..land_at) and world[land_at..)
    std::vector<Draw> wash_game;   // B16: the game's own glitter-wash prims (planar TBP 0x1A40), apart from `world` (SKYO_VR_WASH_FULL=0: in `world` as before)
    std::vector<Draw> banner;  // B16: the level-start text banner ("Take Off", wide textured strips of the HUD atlas, up to 866 field px wide while it wipes in): its own draw list on the panel; the sphere layout clips it to its tile (SKYO_VR_BANNER_TILE=0: in `panel` as before)
    std::vector<Draw> banner_wide;   // B154 (SKYO_BANNER_WHOLE): `banner` again with x remapped from field x -320..960 to 0..640, for the banner's own double-width picture; empty = the old path
    std::vector<Draw> popup;   // B18: 2D pop-ups of the flight HUD that lie in no gauge tile (SKYO_VR_POPUP_TILE=0: in `panel` as before); drawn into the panel image like `panel`, shown by the sphere layout as one extra tile
    bool cp_seen = false, trick_group = false;   // HUD2 (build state / result): the "Checkpoint!" strips were seen in this field; the trick letters of this field were gathered into the pop-up group
    std::uint32_t owner_mask = 0;   // HUD2: bit i = a panel prim of this field is owned by gauge tile i (the new tiles are shown only when their bit is set)
    float popup_rect[4] = {};  // B18: bounding box of `popup` in the 960 x 672 picture (x0 y0 x1 y1)
    // B78 (SKYO_PAUSE_OURS, docs\PC_OPTIONS.md "B78"): the game's pause screen in our look. Set only for a non-flight field that has a frozen 3D scene (PATH1 prims) and whose 2D tail (after the last PATH1 prim) splits by the pause rule:
    // pause_ui = the pause's own 2D prims, pause_dim = the dim sprite (mission pause). Both are slices of `panel` (same vertices). pause_n2d = 2D prims after the last PATH1 prim, pause_nui = of those taken as pause UI.
    bool pause_valid = false, pause_dim_found = false;
    std::uint8_t pause_dim_a = 0;     // the dim sprite's alpha byte (PS2 scale, 128 = opaque)
    std::uint32_t pause_n2d = 0, pause_nui = 0, pause_hud_n = 0;
    std::vector<Draw> pause_ui, pause_dim;
    // B79 (SKYO_OPT_LIVE, docs\PC_OPTIONS.md "B79"): the same pause field built a second time as a flight picture (the world from its PATH1 prims with the frozen camera of the pause, the flight HUD part of the 2D tail, no pause UI): the pause redraws the frozen scene every field with the
    // game's current state and our current settings, so this is "one new flight field" while the flight stays frozen. Built only for a pause mesh with a valid pause rule, in the windows the renderer asks for (vr_bridge.cpp builder_main).
    std::shared_ptr<const Mesh> live;
    std::uint64_t live_rgb_sum = 0;   // test log only
    std::vector<Draw> fade;    // full-screen NDC triangles (additive, subtractive): the game's full-screen add / subtract sprite pair, applied to the world and the panel
    float fade_add[3] = {}, fade_sub[3] = {};

    // ---- slice step 4 (placeholder cockpit, docs\COCKPIT_PLACEHOLDER.md): copied from the camera words, whatever SKYO_VR_HUD says
    bool fl_known = false, fl = false;   // the flight-loop gate of this field (known only when the bridge computed it: SKYO_VR_HUD or SKYO_VR_COCKPIT on)
    float pullback = 0;                  // SKYO_VR_PULLBACK: game metres the game camera of this field was moved back along its view axis (taken off the depth; 0 = off)
    // far land: this field's game eye (game metres), view 3x3 (row vectors, as cam->view) and ring words; far_scale = the world scale the vertices were built with
    bool far_valid = false;
    bool sea2_dropped_on = false;   // docs\NEXT_BUILD.md: this mesh was built with the game's sea prims dropped, so the renderer draws the new sea for it (and not otherwise)
    double far_eye[3] = {};
    float far_m[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1}, far_scale = 1.0f;
    std::int32_t far_wanted[9] = {}, far_resident[9] = {};
    std::uint8_t far_obj[9 * 0x400] = {};   // SKYO_VR_FAROBJ: per slot / record index, bit0 spawn flag, bit1 actor with nodes (same vblank as far_wanted)
    bool far_night = false;   // B194: the game clock at that vblank is outside 06:00-18:00 (SKYO_VR_FAROBJ_NIGHT)
    bool far_step_ok = false;   // B222: the game's step counter and the own aircraft's x, z of that vblank (SKYO_VR_FAROBJ_PHASE)
    std::uint64_t far_step = 0;
    double far_ppos[2] = {};
    // B13: the game's sea (TBP 0x3480) is drawn as TWO translucent layers (vertex colour / alpha 0x5F505050 then 0x46505050 in run 30), in the order of the records. Each layer's UV map is measured from its own vertices in
    // world coordinates (game metres): u = ux*x + uz*z + u0 (v alike). The game adds a small wave to the UVs (+-0.1 tile), so the fit is the mean map. Layer 0 = the first colour seen in the field, layer 1 = the second.
    struct SeaLayer {
        bool fit = false;
        std::uint32_t tbp = 0, blend = 0, tfx = 0, tcc = 0;   // TBP (0x3480 = the two sea layers, 0x1A40 = the streak layer in the sea plane), DrawKey blend / tfx / tcc
        std::uint64_t tex = 0;         // texture hash
        std::uint32_t vc = 0;          // the vertices' colour r | g<<8 | b<<16 | a<<24 (PS2 scale)
        double g[4] = {};              // ux, uz, vx, vz (texture repeats per metre)
        double ph[2] = {};             // u0, v0 at world x = z = 0, wrapped to 0..1
        float R[2] = {};               // phase concentration of u / v (1 = all vertices agree)
        float gsd[4] = {};             // relative spread (p10..p90 half-range / median) of ux, uz, vx, vz over the triangles
        std::uint32_t tris = 0;
        // B14 (glitter wash only, tbp 0x1A40): absolute UV map in eye-relative metres u = g0*rx + g1*rz + u0, v = g2*rx + g3*rz + v0; lattice extent urng / vrng (UV of its edges), plane world y, vertices / inliers, UV rms of the inliers, game wrap flags (1 = clamp) and filter
        double u0 = 0, v0 = 0, y = 0, urng[2] = {}, vrng[2] = {}, uv_rms = 0;
        std::uint32_t nv = 0, inl = 0;
        std::uint8_t wrap_u = 0, wrap_v = 0, filter = 0;
    };
    SeaLayer sea[3];
    double sea_y = 0;              // world y of the sea plane (median over both layers)
    UfoData ufo;                 // B63: SKYO_UFO_LOOK (vr_ufo.h)
    std::uint32_t ufo_at = 0;    // B63: world.size() when the game's first hull pass came: our UFO is drawn there
    float far_lt[12] = {};       // B59: [8] = 1 while a vertical bolt of the game is cut at the ground, [9] = the ground (game y, down positive). docs\LIGHTNING.md (B58): the lightning light of this field: intensity 0..1, x, z, bolt top y, bottom y (game y), 1 vertical / 2 horizontal, age in fields; [11] = 1 while the game's flash word 0x28432C is set (B259)
    float water_light[3] = {1.0f, 1.0f, 1.0f};   // B192 (SKYO_VR_WATER_LIGHT): factor on the unlit river textures 336 / 337, near and far
    std::shared_ptr<const skyo::trails::Frame> trail;   // B247: the wing-tip points of this field (empty: the game's trails are drawn)
    float far_light[28] = {};   // docs\FAR_TEX.md: L rows q0..q2, C0..C2, ambient (float4 each), read at the same vblank
    float seat_fwd_m = 0;                // metres (mesh scale applied): the seat part of eye_fwd_m (B11)
    float eye_up_m = 0, seat_up_m = 0;   // metres (mesh scale applied): B12, the eye move along the camera up axis (+ = up), total and the seat part
    float eye_fwd_m = 0;                 // metres (mesh scale applied): how far the stick moved the eye forward along the view direction in first person
};

// SKYO_VR_SMOOTH (docs\SMOOTH_MOTION.md): true when the own-aircraft classifier is worth running (the smoothing switch or its live toggle is available: SKYO_VR_SMOOTH_KEYS != 0, or the mode is not 0). Defined in vr_bridge.cpp.
bool smooth_own_wanted();

// SKYO_VR_HUD (default 1; 0 = the all-views build's behaviour: no panel, no HUD records read)
inline bool hud_enabled() {
    static const bool on = [] { const char *v = std::getenv("SKYO_VR_HUD"); return !(v && v[0] == '0' && v[1] == 0); }();
    return on;
}

// B60 (FAULT 37): called by the bridge for every texture that arrives: the bright line per row of the small ones (the lightning bolt sheets), for the glow's path (vr_mesh.cpp)
// scale: metres per game unit. Logs each unsupported GS state once (stderr, "[skyo-vr] unsupported ...").
void build_mesh(const std::uint8_t *records, std::uint32_t count, const SkyoVrCamera *cam, float scale, Mesh &out);
// B79: the builder thread's request for the live pause variant of the NEXT build_mesh call (the caller passes a camera copy with flight = 1): on = no pause rule is run on it (its HUD structure must not enter the flight HUD list),
// hud_cut = the flight HUD's length (2D prims after the last PATH1 prim kept as HUD; the pause UI prims behind them are dropped), -1 = no cut. Reset by build_mesh itself.
struct LiveBuild { bool on = false; int hud_cut = -1; };
LiveBuild &live_build();

}  // namespace skyovr
#endif
