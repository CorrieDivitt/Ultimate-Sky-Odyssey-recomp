#version 450
#extension GL_GOOGLE_include_directive : require
// Sky Odyssey far land fragment: the GS modulate of world.frag (colour * texture / 128, alpha * texture alpha / 128, no fog, no alpha test) for the L0 draw groups,
// the albedo map (L1 / L2) times the lit colour, or an untextured tint. The output conversion (sRGB swapchain) is the same as world.frag's.
layout(set = 0, binding = 0) uniform texture2D tex;
layout(set = 1, binding = 0) uniform sampler smp;
layout(push_constant) uniform PC {
    mat4 vp;
    vec4 q;
    vec4 tint;
    vec4 org;
    vec4 fog;
} pc;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 col;
layout(location = 2) in float fdist;
layout(location = 3) in vec3 frel;
layout(location = 0) out vec4 outc;
#include "smartfog.glsl"

vec3 to_linear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), greaterThan(c, vec3(0.04045)));
}

#define SKY_SET 1
#define SKY_BIND 3
#include "sky_common.glsl"
#include "ground.glsl"   // B240
#define CAVE_FRAGMENT
#include "cave.glsl"   // B274
layout(location = 4) in float caveS;
layout(location = 5) in vec3 camb;
layout(location = 6) in vec3 vnrm;   // B277
// B234: the colour distant things fade into: the game's one colour, or with the new sky the sky behind the pixel
vec3 far_fog_colour(vec3 r) {
    if (skyu.s0.x > 0.5) return sky_behind(r) * 255.0;
    const uint fc = floatBitsToUint(pc.fog.w);
    return vec3(float(fc & 255u), float((fc >> 8) & 255u), float((fc >> 16) & 255u));
}

// B75 (docs\PC_OPTIONS.md, DISTANCE): the PC OPTIONS fog and draw limit for our own passes. pc.fog = (a, b, limit, colour bits r | g << 8 | b << 16): clear share F = clamp(a + b / d) of the game's own fog
// curve (F = K * Z * S / 255, Z = B + A / w), d = distance from the eye in game metres; limit > 0: a soft fade to the fog colour over the last 20 % and nothing beyond. a = 1, b = 0, limit = 0: no change.
vec3 own_fog(vec3 c, float d, vec3 fcol) {
    float f = clamp(pc.fog.x + pc.fog.y / max(d, 1.0), 0.0, 1.0);
    const float lim = pc.fog.z;
    if (lim > 0.0) {
        if (d >= lim) discard;
        if ((floatBitsToUint(pc.fog.w) >> 24) == 0u) f *= clamp((lim - d) / (0.2 * lim), 0.0, 1.0);   // B76: bit 24 = the fog function's own end (the share is 0 there): no extra fade
    }
    return mix(fcol, c, f);
}

void main() {
    vec3 gr_t = vec3(128.0);
    vec3 c = col.rgb * 255.0;
    float a = col.a * 255.0;
    if (pc.org.w < 0.0) {   // B191: a mixed water square, one side of a height only (org.w = -split: above it; -(100000 + split): below it)
        float s = -pc.org.w;
        const bool low = s > 50000.0;
        if (low) s -= 100000.0;
        if ((pc.org.y - frel.y > s) == low) discard;
    }
    if (caveS < 1.0) c = mix(min(camb * 255.0, c), c, cave_w(caveS));   // B275 (far_sh.frag)
    if (pc.tint.a > 0.5) {
        vec4 t = texture(sampler2D(tex, smp), uv) * 255.0;
        t.rgb = ground_texel(frel, uv, t.rgb);
        gr_t = t.rgb;
        if (pc.q.z <= 0.0) t.a *= pc.tint.g;   // texture pack (BC7): tint.g = 128 / 255 (the pack stores alpha as round(PS2 alpha * 255 / 128)); 1 for the RGBA8 textures
        if (pc.q.z > 0.0) c = c * t.rgb * pc.q.z / 128.0;   // albedo map (stored albedo / scale)
        else {
            // SKYO_VR_FAROBJ objects (docs\OBJECT_POPIN.md O5, I1): tint.a = 2: alpha-correct mips, alpha test at half opacity (64 of 128); tint.a = 3 (SKYO_VR_FAROBJ_FILTER=game): the game's ATST GREATER AREF 0 on nearest texels
            // tint.a = 4 (B9, alpha-to-coverage pipeline): the same half-opacity cut-out, but as a coverage mask with a sharpened edge (no discard)
            if (pc.tint.a > 3.5) {
                const float ta = t.a / 128.0;
                const float s = clamp((ta - 0.5) / max(fwidth(ta), 1.0 / 64.0) + 0.5, 0.0, 1.0);
                c = c * t.rgb / 128.0;
                a = 128.0 * s;
            } else {
                if (pc.tint.a > 2.5) { if (t.a < 0.5) discard; }
                else if (pc.tint.a > 1.5 && t.a < 64.0) discard;
                c = c * t.rgb / 128.0;
                a = a * t.a / 128.0;
            }
        }
    } else {
        c = pc.tint.a < -0.5 ? pc.tint.rgb * 255.0 : c * pc.tint.rgb;   // B191: tint.a -1 = unlit colour (rivers 336 / 337)
        if (pc.tint.a > 0.0) a *= pc.tint.a * 2.0;   // B191: water 339 / 340, blended over the bed (tint.a is 0 everywhere else)
    }
    // B240: valleys, soft patches and fine detail: land only (not objects, not water)
    if (pc.q.y <= 0.0 && pc.org.w >= 0.0 && !(pc.tint.a < -0.5 || (pc.tint.a > 0.001 && pc.tint.a < 0.9))) { c *= ground_valley(frel) * ground_mul(frel, gr_t, 1.0); c *= ground_cliff(frel, vnrm, gr_t, cave_w(caveS)); }
    c = min(c, vec3(255.0));
    if (pc.tint.a > 0.5 && pc.tint.a < 1.5 && pc.tint.r < 0.999) c *= mix(pc.tint.r, 1.0, smoothstep(600.0, 3500.0, length(frel)));   // B232: the forest floor under the near tree crowns (vr_forest.inc)
    const float cw = cave_w(caveS);
    if (cave.lp.w > 0.0) {   // B274: the lamp
        vec3 la = vec3(0.5);
        if (pc.tint.a > 0.5) la = pc.q.z > 0.0 ? gr_t * pc.q.z / 256.0 : gr_t / 256.0;
        else if (pc.tint.a < -0.5 || pc.tint.a > 0.0) la = vec3(0.12, 0.16, 0.18);   // water
        else la = pc.tint.rgb * 0.5;
        c = min(c + cave_lamp_lit(la * gr_hollow, frel, ground_face(cave_face(frel))) * 255.0, vec3(255.0));
    }
    cave_hz = cave_haze(caveS);
    const vec3 fcl = far_fog_colour(frel) * cave_hz;
    // B234: land only (not water, not see-through effects): the lift and the thin haze
    if (pc.tint.a > -0.5) c = mix(c, land_lift(c), cw);
    c = sky_haze(c, frel);
    if (pc.fog.x < 1.0 || pc.fog.y > 0.0 || pc.fog.z > 0.0) c = own_fog(c, fdist, fcl);
    c = smart_fog_apply(c, frel, fcl);   // B80: SMART mist
    if (pc.org.w > 0.0) a *= pc.org.w;   // B81: the SMART skirt fade (org.w is 0 everywhere else)
    a = min(a, 255.0);
    if (cave.c0.w > 0.5) c = vec3(caveS * 255.0);
    vec3 o = clamp(c / 255.0, 0.0, 1.0);
    if (pc.q.x > 0.5) o = to_linear(o);
    outc = vec4(o, clamp(a / 128.0, 0.0, 1.0));
}
