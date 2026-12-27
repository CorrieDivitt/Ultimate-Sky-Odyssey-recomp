#version 450
#extension GL_GOOGLE_include_directive : require
// B243: bushes, stones, tufts. Haze, cloud shade and mist as the land.
#include "clutter_common.glsl"
#ifdef FOREST_SH
#define SH_SET 3
#include "shadow_common.glsl"
#endif
layout(set = 0, binding = 0) uniform texture2D atlas;
layout(set = 1, binding = 0) uniform sampler smp;
#include "smartfog.glsl"
#define SKY_SET 1
#define SKY_BIND 3
#include "sky_common.glsl"
#define CAVE_NOMAP
#define CAVE_FRAGMENT
#include "cave.glsl"   // B274
layout(location = 5) in float caveS;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 col;
layout(location = 2) in vec3 rel;
layout(location = 0) out vec4 outc;

vec3 to_linear(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), greaterThan(c, vec3(0.04045))); }
vec3 own_fog(vec3 c, float d, vec3 fcol) {   // as far.frag (B75)
    float f = clamp(pc.fog.x + pc.fog.y / max(d, 1.0), 0.0, 1.0);
    const float lim = pc.fog.z;
    if (lim > 0.0) {
        if (d >= lim) discard;
        if ((floatBitsToUint(pc.fog.w) >> 24) == 0u) f *= clamp((lim - d) / (0.2 * lim), 0.0, 1.0);
    }
    return mix(fcol, c, f);
}

void main() {
    const float d = length(rel);
    if (pc.draw.y == 2u) { outc = vec4(vec3(1.0 - col.a), 1.0); return; }   // contact patch: multiplied into the ground
    vec3 m = vec3(1.0);
    float cover = 1.0;
    if (uv.x >= 0.0) {
        const vec4 t = texture(sampler2D(atlas, smp), uv, -0.35);
        m = t.rgb * (255.0 / 128.0);
        cover = clamp((t.a - 0.47) / max(fwidth(t.a), 1.0 / 64.0) + 0.5, 0.0, 1.0);
        if (cover <= 0.0) discard;
    }
    vec3 c = col.rgb * m * 255.0;
#ifdef FOREST_SH
    c += col.rgb * m * lt_light(rel) * 255.0;
#endif
    c = min(c, vec3(255.0));
    if (caveS < 1.0) c *= cave_factor(caveS);   // B274
    if (cave.lp.w > 0.0) c += cave_lamp_lit(col.rgb * m * 0.5, rel, cave_face(rel)) * 255.0;
    c = min(c, vec3(255.0));
    cave_hz = cave_haze(caveS);
    vec3 fcl;
    if (skyu.s0.x > 0.5) fcl = sky_behind(rel) * 255.0 * cave_hz;
    else { const uint fc = floatBitsToUint(pc.fog.w); fcl = vec3(float(fc & 255u), float((fc >> 8) & 255u), float((fc >> 16) & 255u)); }
    c = sky_haze(mix(c, land_lift(c), cave_w(caveS)), rel);   // B234
    if (pc.fog.x < 1.0 || pc.fog.y > 0.0 || pc.fog.z > 0.0) c = own_fog(c, d, fcl);
    c = smart_fog_apply(c, rel, fcl);
    vec3 o = clamp(c / 255.0, 0.0, 1.0);
    if (C.tune.y > 0.5) o = to_linear(o);
    outc = vec4(o, cover);
}
