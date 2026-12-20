// Sky Odyssey B80: the SMART mist term, ONE entry point for every ground pass (world, far, sea and their shadow variants, far objects): smart_fog_apply().
// A 2D map over the world (200 m texels, build\farland\farland_smartfog.bin): R = amount, G = top above the sea in 20 m steps. The mist is a function of the WORLD position of the pixel only
// (its x, z and its height above the sea), so it does not move with the head or the eye. amount(x, z, h) = R * (1 - smoothstep(0.5 top, top, h)); colour = the game's fog colour of the hour.
// Set 1 (the sampler set shared by all pipelines): binding 1 = the map, binding 2 = SmartU. SM.s0.x = 0: nothing happens.
#extension GL_EXT_samplerless_texture_functions : require
layout(set = 1, binding = 1) uniform texture2D smart_map;
layout(set = 1, binding = 2, std140) uniform SmartU {
    vec4 s0;    // x: enabled (1), y, z: world x, z of the map's corner (m), w: 1 / texel (1/m)
    vec4 s1;    // x, y: map width, height (texels)
    vec4 eye;   // xyz: the game's eye in game metres (y down)
    vec4 r0;    // rows: position relative to the eye (game metres) = (r0, r1, r2) . (position in the game camera's frame)
    vec4 r1;
    vec4 r2;
    vec4 s2;    // B82: x: most ray steps (0 = the B81 lookup at the surface point), y: K (1/m), z: profile start (fraction of the top), w: highest top (m)
} SM;
#define SMART_FETCH(ij) texelFetch(smart_map, ij, 0)
#include "smartray.glsl"
float smart_amount(vec2 wxz, float h) {
    const vec2 q = (wxz - SM.s0.yz) * SM.s0.w - 0.5;
    const vec2 sz = SM.s1.xy;
    if (q.x < -1.0 || q.y < -1.0 || q.x > sz.x || q.y > sz.y) return 0.0;
    const ivec2 i0 = ivec2(floor(q));
    const vec2 f = q - vec2(i0);
    const ivec2 mx = ivec2(sz) - 1;
    const vec4 a = texelFetch(smart_map, clamp(i0, ivec2(0), mx), 0), b = texelFetch(smart_map, clamp(i0 + ivec2(1, 0), ivec2(0), mx), 0);
    const vec4 c = texelFetch(smart_map, clamp(i0 + ivec2(0, 1), ivec2(0), mx), 0), d = texelFetch(smart_map, clamp(i0 + ivec2(1, 1), ivec2(0), mx), 0);
    const vec4 t = mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
    const float top = t.g * 255.0 * 20.0;
    return t.r * (1.0 - smoothstep(0.5 * top, top, h));
}
// c: gamma colour 0..255; rel: position relative to the eye in game metres (y down); fcol: the fog colour 0..255
vec3 smart_fog_apply(vec3 c, vec3 rel, vec3 fcol) {
    if (SM.s0.x < 0.5) return c;
    if (SM.s2.x >= 1.0) {   // B82: along the view ray
        const float he = -SM.eye.y;
        const float tau = smart_tau(SM.eye.xz, he, SM.eye.xz + rel.xz, he - rel.y, SM.s0.yz, SM.s0.w, SM.s1.xy, SM.s2, gl_FragCoord.xy);
        return tau > 0.0 ? mix(c, fcol, 1.0 - exp(-tau)) : c;
    }
    const float a = smart_amount(SM.eye.xz + rel.xz, -(SM.eye.y + rel.y));
    return a > 0.0 ? mix(c, fcol, a) : c;
}
// the same from a position in the game camera's frame (world prims)
vec3 smart_fog_apply_cam(vec3 c, vec3 mpos, vec3 fcol) {
    return smart_fog_apply(c, vec3(dot(SM.r0.xyz, mpos), dot(SM.r1.xyz, mpos), dot(SM.r2.xyz, mpos)), fcol);
}
