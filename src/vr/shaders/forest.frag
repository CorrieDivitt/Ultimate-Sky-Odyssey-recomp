#version 450
#extension GL_GOOGLE_include_directive : require
// B232: tree crowns. The leaf picture gives the grain and the leaf shapes (alpha to coverage); colour and light come from the vertex shader. Haze and mist as the far land's.
#include "forest_common.glsl"
#ifdef FOREST_SH
#define SH_SET 3
#include "shadow_common.glsl"
#endif
layout(set = 0, binding = 0) uniform texture2D atlas;
layout(set = 1, binding = 0) uniform sampler smp;
layout(push_constant) uniform PC {
    mat4 vp;
    vec4 org;
    uvec4 draw;
    vec4 fog;
} pc;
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
layout(location = 3) flat in vec4 info;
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
    if (info.x < 1.0 || info.y > 0.0) {   // cross-fade: the two detail steps take complementary pixels
        const float nz = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
        if (nz >= info.x || nz < info.y) discard;
    }
    const float d = length(rel);
    const vec4 t = texture(sampler2D(atlas, smp), uv, -0.35);
    vec3 m = t.rgb * (255.0 / 128.0);
    const float grain = dot(m, vec3(1.0 / 3.0));
    if (info.z > 0.5) m = vec3(1.15, 0.9, 0.72);
    else if (info.w > 1.5) m *= (1.0 + (grain - 1.0) * 0.75) / max(grain, 0.02);
    m = mix(vec3(1.0), m, col.w);
    float cover = 1.0;
    if (info.w < 1.5 && info.z < 0.5) {
        // a card seen nearly edge-on fades out (from the eye's position only: nothing turns with the head)
        const vec3 fnrm = normalize(cross(dFdx(rel), dFdy(rel)));
        const float thr = (118.0 + 140.0 * (1.0 - smoothstep(0.08, 0.38, abs(dot(fnrm, rel)) / max(d, 0.1)))) / 255.0;
        cover = clamp((t.a - thr) / max(fwidth(t.a), 1.0 / 64.0) + 0.5, 0.0, 1.0);
        if (cover <= 0.0) discard;
    }
    vec3 c = col.rgb * m * 255.0;
#ifdef FOREST_SH
    c += col.rgb * m * lt_light(rel) * 255.0;   // B58: the lightning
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
    if (F.tune.y > 0.5) o = to_linear(o);
    outc = vec4(o, cover);
}
