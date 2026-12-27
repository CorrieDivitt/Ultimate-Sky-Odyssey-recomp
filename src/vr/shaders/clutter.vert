#version 450
#extension GL_GOOGLE_include_directive : require
// B243: one instance per bush / stone / tuft. Light and sun shadows as forest.vert.
#include "clutter_common.glsl"
#ifdef FOREST_SH
#define SH_SET 3
#define SH_NO_DERIV
#include "shadow_common.glsl"
#endif
layout(set = 0, binding = 1, std430) readonly buffer Shapes { vec4 sv[]; };   // 3 per vertex: p+shade, n, uv
layout(set = 2, binding = 0) uniform Lights { vec4 q0, q1, q2, c0, c1, c2, amb; } L;
layout(location = 0) in vec4 in_a;      // world x, y, z; height
layout(location = 1) in vec3 in_b;      // half width, turn, seed
layout(location = 2) in uvec4 in_c;     // painted colour (r, g, b), variant
layout(location = 3) in vec2 in_slope;  // ground dy/dx, dy/dz
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 col;
layout(location = 2) out vec3 rel;

void gone() { gl_Position = vec4(0.0); uv = vec2(-1.0); col = vec4(0.0); rel = vec3(0.0); }

#include "cave.glsl"   // B274
layout(location = 5) out float caveS;
void main() {
    caveS = 1.0;
    const uint kind = pc.draw.x, lod = pc.draw.y;
    const vec3 foot0 = in_a.xyz - pc.org.xyz;
    const float d = length(foot0), seed = in_b.z;
    const float end = C.end[kind] * (0.70 + 0.30 * seed);
    float f = clamp((end - d) / (end * 0.25), 0.0, 1.0);
    f = f * f * (3.0 - 2.0 * f);
    const float cut = C.lod[kind] * (0.88 + 0.24 * fract(seed * 7.31));
    if (f <= 0.01 || (lod == 0u && d > cut) || (lod == 1u && d <= cut)) { gone(); return; }
    const vec3 l0 = vec3(L.q0.x, L.q1.x, L.q2.x), l1 = vec3(L.q0.y, L.q1.y, L.q2.y), l2 = vec3(L.q0.z, L.q1.z, L.q2.z);
    if (lod == 2u) {   // the contact patch: a flat eight-sided spot on the slope, a little away from the sun
        const uint k = uint(gl_VertexIndex) % 3u, side = uint(gl_VertexIndex) / 3u;
        const float r = in_b.x * f * 1.45;
        vec2 o = vec2(0.0);
        if (k > 0u) { const float a = 0.785398 * float(side + k - 1u); o = vec2(cos(a), sin(a)) * r; }
        const vec2 shift = -l0.xz * in_a.w * 0.55;
        const vec3 p = foot0 + vec3(o.x + shift.x, dot(o + shift, in_slope) - 0.06 - d * 0.0004, o.y + shift.y);
        uv = vec2(-1.0); rel = p; col = vec4(vec3(0.0), (kind == 0u ? 0.34 : 0.30) * f * (k == 0u ? 1.0 : 0.0));
        gl_Position = pc.vp * vec4(p, 1.0);
        return;
    }
    const uint i = (C.first[kind][lod] + in_c.w * C.first[kind][2u + lod] + uint(gl_VertexIndex)) * 3u;
    const vec4 v0 = sv[i], v1 = sv[i + 1u], v2 = sv[i + 2u];
    const float h = in_a.w * f, w = in_b.x * (0.4 + 0.6 * f);
    const float cs = cos(in_b.y), sn = sin(in_b.y);
    vec3 base = foot0;
    base.y += min(0.5, length(in_slope)) * w * 0.45;   // sunk a little on a slope
    vec3 p = base + vec3((v0.x * cs - v0.z * sn) * w, v0.y * h, (v0.x * sn + v0.z * cs) * w);
    const vec3 n = normalize(vec3(v1.x * cs - v1.z * sn, v1.y, v1.x * sn + v1.z * cs));
    if (kind != 1u && C.wind.z > 0.0 && d < 400.0) {
        const float hgt = clamp(-v0.y, 0.0, 1.0);
        const float ph = 6.2831853 * fract(C.wind.w * (0.8 + 0.5 * seed) + seed * 3.7);
        p.xz += C.wind.xy * (C.wind.z * hgt * h * (1.0 - smoothstep(250.0, 400.0, d)) * (0.55 + 0.45 * sin(ph)));
    }
    float sun = 1.0;
#ifdef FOREST_SH
    if (SH.p0.x > 0.0 || SH.op.z > 0.0) {
        const vec3 up = vec3(0.0, -1.0, 0.0);
        float dark = 0.0;
        const int mask = int(SH.p3.x + 0.5);
        if ((mask & 1) != 0 && SH.p0.x > 0.0) {   // the land's near map (the trees are not in it): mountains shade the wood
            vec3 q = sh_ndc(0, p + SH.sun.xyz * (sh_bias(0, up) + 3.0));
            q.z = min(q.z, 1.0);
            const vec2 c = q.xy * 0.5 + 0.5, o = vec2(SH.tx[0].z) * 1.2;
            float a = 0.0;
            for (int i = 0; i < 4; ++i) a += textureLod(sampler2DShadow(shm0, shcmp), vec3(c + vec2((i & 1) != 0 ? o.x : -o.x, (i & 2) != 0 ? o.y : -o.y), q.z), 0.0);
            dark = SH.p0.x * (1.0 - 0.25 * a);
        }
        if (SH.op.z > 0.0 && dark < SH.op.z) {   // objects and trees; moved 4 m towards the sun so that a crown does not shade itself
            const vec4 r = vec4(p + SH.sun.xyz * (4.0 + SH.op.w), 1.0);
            vec3 q = vec3(dot(SH.ox, r), dot(SH.oy, r), dot(SH.oz, r));
            const float fade = 1.0 - smoothstep(SH.op.x, SH.op.y, length(p.xz));
            if (fade > 0.0 && max(abs(q.x), abs(q.y)) < 1.0) {
                q.z = min(q.z, 1.0);
                const vec2 c = q.xy * 0.5 + 0.5, o = vec2(SH.ot.z) * 2.0;
                float a = 0.0;
                for (int i = 0; i < 4; ++i) a += sh_obj_cmp(c + vec2((i & 1) != 0 ? o.x : -o.x, (i & 2) != 0 ? o.y : -o.y), q.z);
                dark = max(dark, SH.op.z * fade * (1.0 - 0.25 * a));
            }
        }
        sun = 1.0 - dark;
    }
#endif
    const vec3 up_l = L.amb.rgb + L.c0.rgb * (max(0.0, -l0.y) * sun) + L.c1.rgb * max(0.0, -l1.y) + L.c2.rgb * max(0.0, -l2.y);
    const float wr = clamp((dot(n, l0) + 0.12) / 1.12, 0.0, 1.0), wr_up = clamp((max(0.0, -l0.y) + 0.12) / 1.12, 0.0, 1.0);
    const vec3 light = up_l * clamp(1.0 + 0.6 * (wr - wr_up), 0.55, 1.45);
    col = vec4(vec3(in_c.rgb) / 255.0 * light * v0.w * C.tune.x, 1.0);
    uv = v2.xy;
    rel = p;
    caveS = cave_air(rel);
    gl_Position = pc.vp * vec4(p, 1.0);
}
