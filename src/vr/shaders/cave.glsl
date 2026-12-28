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
    vec4 wt;    // B285 lamp-lit cave water: x: on, y: game time (s)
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

#ifdef CAVE_WATER
// B285 (SKYO_VR_CAVE_WATER): cave water in the lamp's light: ripples shade it, crests that face the lamp catch it, and it mirrors the lit rock. Only what the lamp adds; axes as rel (y DOWN).
// 1 = solid at this place, 0 = cave air, -1 = under the open sky. Places the map does not list lie behind a cave's wall.
int cv_solid(vec3 rel) {
    const ivec2 i = ivec2(floor((cave.eye.xz + rel.xz) / 20.0 + 0.25));
    const float h = cave.eye.y - rel.y;
    if (i.x < 0 || i.y < 0 || i.x >= 8000 || i.y >= 14000) return 1;
    const uint p = cavem.m[(i.y / 16) * 500 + i.x / 16];
    if (p == 0xFFFFFFFFu) return 1;
    uint at = 437500u + ((p * 16u + uint(i.y % 16)) * 16u + uint(i.x % 16)) * 6u;
    for (int k = 0; k < 3; ++k, at += 2u) {
        const uint a = cavem.m[at], f = a & 0xFFFFu, c = a >> 16;
        if (f == 0xFFFFu) break;
        if (h < float(f) * 0.125 - 1.0) continue;
        if (c == 0xFFFFu) return -1;
        if (h <= float(c) * 0.125) return 0;
    }
    return 1;
}
// this eye's place, from a matrix that takes places to the screen: the planes x = 0, y = 0 and w = 0 meet there
vec3 cv_eye(mat4 m) {
    const vec3 a = vec3(m[0][0], m[1][0], m[2][0]), b = vec3(m[0][1], m[1][1], m[2][1]), c = vec3(m[0][3], m[1][3], m[2][3]), bc = cross(b, c);
    return -(m[3][0] * bc + m[3][1] * cross(c, a) + m[3][3] * cross(a, b)) / dot(a, bc);
}
float cv_h(ivec2 p) { uint h = uint(p.x) * 0x8da6b343u ^ uint(p.y) * 0xd8163841u; h ^= h >> 13; h *= 0x7feb352du; h ^= h >> 16; return float(h & 0xffffffu) / 16777216.0; }
vec2 cv_dn(vec2 p) {   // slope of a smooth noise
    const ivec2 i = ivec2(floor(p));
    const vec2 f = p - floor(p), u = f * f * (3.0 - 2.0 * f), d = 6.0 * f * (1.0 - f);
    const float a = cv_h(i), b = cv_h(i + ivec2(1, 0)), c = cv_h(i + ivec2(0, 1)), e = cv_h(i + ivec2(1, 1));
    return d * vec2(mix(b - a, e - c, u.y), mix(c - a, e - b, u.x));
}
// ripples of still water: four sizes, each goes out before it is smaller than a few pixels (fp: metres of water per pixel)
vec2 cv_ripple(vec2 w, float fp) {
    const float t = cave.wt.y;
    vec2 g = vec2(0.0);
    g += 0.16 * (1.0 - smoothstep(0.15, 0.45, fp / 2.3)) * cv_dn((w + t * vec2(0.55, 0.35)) / 2.3);
    g += 0.20 * (1.0 - smoothstep(0.15, 0.45, fp / 5.3)) * cv_dn((w + t * vec2(-0.7, 0.5)) / 5.3 + 17.0);
    g += 0.17 * (1.0 - smoothstep(0.15, 0.45, fp / 11.0)) * cv_dn((w + t * vec2(0.3, -1.0)) / 11.0 + 53.0);
    g += 0.10 * (1.0 - smoothstep(0.15, 0.45, fp / 27.0)) * cv_dn((w + t * vec2(-1.1, -0.8)) / 27.0 + 91.0);
    return g;
}
// rel: the water point, v: towards this eye, g: slope of the surface along x, z. Gamma colour 0..1 to add
vec3 cave_water(vec3 rel, vec3 v, vec2 g) {
    vec3 d = rel - cave.lp.xyz;
    if (dot(d, d) >= cave.ld.w * cave.ld.w) return vec3(0.0);
    const vec3 n = normalize(vec3(-g.x, -1.0, -g.y));
    vec3 o = vec3(0.0);
    const vec3 L = cave_lamp(rel, n);
    if (L.r > 0.0) {
        const vec2 to = -normalize(d.xz + vec2(1e-4, 0.0));
        const float s = dot(-g, to);
        o = L * (vec3(0.085, 0.115, 0.12) * clamp(1.0 + 4.0 * s, 0.25, 2.0) + vec3(0.34, 0.33, 0.29) * smoothstep(0.10, 0.26, s));
        o = 0.5 * (1.0 - exp(-o / 0.5));
    }
    // the rock in the mirror: along the ray through the map of cave air. Two rays for a calmer and a rougher ripple: softer edges
    for (int k = 0; k < 2; ++k) {
        const float s = k == 0 ? 0.65 : 1.25;
        const vec3 m = normalize(vec3(-g.x * s, -1.0, -g.y * s));
        vec3 r = reflect(-v, m);
        r.y = min(r.y, -0.02);
        r = normalize(r);
        float a = 0.0, b = 12.0;
        int hit = 0;
        for (int i = 0; i < 12 && hit == 0; ++i) {
            hit = cv_solid(rel + r * b);
            if (hit == 0) a = b, b = b * 1.25 + 3.0;
        }
        if (hit <= 0) continue;
        for (int i = 0; i < 4; ++i) { const float q = 0.5 * (a + b); if (cv_solid(rel + r * q) == 0) a = q; else b = q; }
        const float c = clamp(dot(m, v), 0.0, 1.0);
        o += cave_lamp_lit(vec3(0.40, 0.34, 0.27), rel + r * a, -r) * (0.5 * min(0.06 + 0.94 * pow(1.0 - c, 4.0), 0.75));
    }
    return min(o, vec3(0.7));
}
#endif
