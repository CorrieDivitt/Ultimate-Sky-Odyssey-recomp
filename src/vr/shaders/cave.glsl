// B274 (vr_cave.h, docs\\CAVES.md): daylight in caves and the lamp. The includer may set CAVE_SET / CAVE_BIND (block; the map is the next binding) and CAVE_NOMAP.
// rel: from the game's eye, world axes, y DOWN, metres (the same for both eyes).
#ifndef CAVE_SET
#define CAVE_SET 1
#define CAVE_BIND 9
#endif
layout(set = CAVE_SET, binding = CAVE_BIND, std140) uniform CaveU {
    vec4 c0;    // x: daylight from the map on, y: the least light, z: daylight level now against clear noon, w: debug view
    vec4 eye;   // the game's eye: x, height up, z (world metres); w: daylight at the aircraft
    vec4 c1;    // x: the light on a face turned up, y: near things on, z: B275 the game's live sun as a share of the kept one (0..1)
    vec4 lp;    // lamp: place from the eye; w: strength (0 = off)
    vec4 ld;    // direction; w: nothing beyond, metres
    vec4 lk;    // core full inside, gone outside; weak light's share, its end (radians)
    vec4 lc;    // colour; w: half brightness, metres
} cave;
#ifndef CAVE_NOMAP
layout(set = CAVE_SET, binding = CAVE_BIND + 1, std430) readonly buffer CaveM { uint m[]; } cavem;
float cave_column(int X, int Z, float h) {
    if (X < 0 || Z < 0 || X >= 8000 || Z >= 14000) return 1.0;
    const uint p = cavem.m[(Z / 16) * 500 + X / 16];
    if (p == 0xFFFFFFFFu) return 1.0;
    uint at = 437500u + ((p * 16u + uint(Z % 16)) * 16u + uint(X % 16)) * 6u;
    if ((cavem.m[at] & 0xFFFFu) == 0xFFFFu) return 1.0;
    for (int k = 0; k < 3; ++k, at += 2u) {
        const uint a = cavem.m[at], f = a & 0xFFFFu, c = a >> 16;
        if (f == 0xFFFFu) break;
        const float fl = float(f) * 0.125, ce = c == 0xFFFFu ? 1e9 : float(c) * 0.125;
        if (h < fl - 4.0 || h > ce + 4.0) continue;
        if (c == 0xFFFFu) return 1.0;
        const uint b = cavem.m[at + 1u];
        return mix(float(b & 255u), float((b >> 8) & 255u), clamp((h - fl) / max(ce - fl, 1.0), 0.0, 1.0)) / 255.0;
    }
    return -1.0;
}
// daylight 0..1 at a place; height up
float cave_day(vec3 rel, float h) {
    if (cave.c0.x < 0.5) return 1.0;
    const vec2 g = (cave.eye.xz + rel.xz - 5.0) / 20.0;
    const ivec2 i = ivec2(floor(g));
    const vec2 f = g - floor(g);
    float s = 0.0, ws = 0.0;
    for (int j = 0; j < 4; ++j) {
        const float v = cave_column(i.x + (j & 1), i.y + (j >> 1), h);
        if (v < 0.0) continue;
        const float q = ((j & 1) != 0 ? f.x : 1.0 - f.x) * ((j >> 1) != 0 ? f.y : 1.0 - f.y) + 1e-4;
        s += q * v;
        ws += q;
    }
    return ws > 0.0 ? s / ws : 1.0;
}
float cave_air(vec3 rel) { return cave_day(rel, cave.eye.y - rel.y); }
#endif
// share of today's light that stays: 0 in the dark, 1 from a daylight of 1 on
float cave_w(float S) { return smoothstep(0.8, 1.0, S); }
// the haze's share at a place: none in the dark
float cave_haze(float S) { return mix(S * S * S, 1.0, cave_w(S)); }
// the cave's own light (the measure of the land's lit colour)
// B275: it falls fast going in (S is daylight to the power 0.42: its cube is near the daylight itself)
vec3 cave_light(float S) { return 0.55 * S * S * S * cave.c0.z * vec3(0.92, 1.0, 1.1) + cave.c0.y * vec3(1.0, 1.05, 1.2); }
// the factor for things that arrive already lit
float cave_factor(float S) {
    const float k = clamp((0.55 * S * S * S * cave.c0.z + cave.c0.y) / max(cave.c1.x, 0.05), 0.0, 1.0);
    return mix(k, 1.0, cave_w(S));
}
// lamp light at a place with face direction n (towards the eye), one number per colour
vec3 cave_lamp(vec3 rel, vec3 n) {
    if (cave.lp.w <= 0.0) return vec3(0.0);
    vec3 d = rel - cave.lp.xyz;
    const float r = length(d);
    if (r >= cave.ld.w || r < 0.01) return vec3(0.0);
    d /= r;
    const float ang = acos(clamp(dot(d, cave.ld.xyz), -1.0, 1.0));
    if (ang >= cave.lk.w) return vec3(0.0);
    const float cone = (1.0 - smoothstep(cave.lk.x, cave.lk.y, ang)) + cave.lk.z * (1.0 - smoothstep(0.45 * cave.lk.w, cave.lk.w, ang));
    const float q = r / cave.ld.w, e = 1.0 - q * q, h = r / cave.lc.w;
    const float nl = 0.25 + 0.75 * max(0.0, -dot(n, d));
    return cave.lc.rgb * (cave.lp.w * cone * e * e / (1.0 + h * h) * nl);
}
// albedo (0..1) under the lamp, 0..1, with a soft limit so that near rock does not burn out
vec3 cave_lamp_lit(vec3 alb, vec3 rel, vec3 n) {
    vec3 q = alb * cave_lamp(rel, n);
    const float mm = max(q.r, max(q.g, q.b));
    if (mm > 0.45) q *= (0.45 + 0.4 * (1.0 - exp(-(mm - 0.45) / 0.4))) / mm;
    return q;
}
// the face direction of a surface point, towards the eye
vec3 cave_face(vec3 rel) {
#ifdef CAVE_FRAGMENT
    vec3 n = cross(dFdx(rel), dFdy(rel));
    const float l = length(n);
    n = l > 1e-12 ? n / l : vec3(0.0, -1.0, 0.0);
    return dot(n, rel) > 0.0 ? -n : n;
#else
    return vec3(0.0, -1.0, 0.0);
#endif
}
