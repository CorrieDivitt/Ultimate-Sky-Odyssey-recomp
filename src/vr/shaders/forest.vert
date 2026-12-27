#version 450
#extension GL_GOOGLE_include_directive : require
// B232: tree crowns, instanced (one instance per tree, the shape's vertices read from a storage buffer). Lit per vertex by the game's own lights (docs\CHUNK_DECODE.md), like the far land.
// FOREST_SH: with sun shadows (the land's near map and the placed objects' map, which the trees are drawn into too).
#include "forest_common.glsl"
#include "forest_tree.glsl"
#ifdef FOREST_SH
#define SH_SET 3
#define SH_NO_DERIV
#include "shadow_common.glsl"
#endif
layout(push_constant) uniform PC {
    mat4 vp;
    vec4 org;     // xyz: the 250 m square's corner relative to the eye (y: the sea level), w unused
    uvec4 draw;   // x: detail step, y: vertices per tree of this step, z: the first tree of this square that only the near distance draws, w unused
    vec4 fog;     // see far.frag
} pc;
layout(set = 2, binding = 0) uniform Lights { vec4 q0, q1, q2, c0, c1, c2, amb; } L;
layout(location = 0) in uvec4 in_tree;
layout(location = 0) out vec2 uv;
layout(location = 1) out vec4 col;     // rgb: the multiplier of the leaf picture (0..1), w: share of the leaf picture that is left (melting far away)
layout(location = 2) out vec3 rel;
layout(location = 3) flat out vec4 info;   // x: fade in, y: fade out (the cross-fade of the detail steps), z: 1 = bark, w: detail step

void gone() { gl_Position = vec4(0.0); uv = vec2(0.0); col = vec4(0.0); rel = vec3(0.0); info = vec4(0.0); }

#include "cave.glsl"   // B274
layout(location = 5) out float caveS;
void main() {
    caveS = 1.0;
    const Tree t = forest_tree(in_tree);
    const uint lod = pc.draw.x;
    const bool wall = t.kind >= 5u;
    vec3 base = vec3(pc.org.x + t.xz.x, pc.org.y + t.ytop, pc.org.z + t.xz.y);
    const float d = length(base);
    float R = wall ? 3.0 + 1.6 * t.u.y : 2.6 + 0.1 * float(t.size);
    const float sy = wall ? 4.0 + float(t.size) : R;
    float keep = 1.0;
    if (uint(gl_InstanceIndex) >= pc.draw.z) {   // thinned out far away
        const float th = mix(F.thin.x, F.thin.y, t.u.z);
        keep = 1.0 - smoothstep(th - 250.0, th + 250.0, d);
    } else {
        R *= 1.0 + 0.7 * smoothstep(F.thin.x, F.thin.y, d);   // the rest grows to cover
        if (F.far.w > 0.0) {   // B233: very far one covering tree in four stays, twice as wide: clumps that keep the wood uneven
            if (uint(gl_InstanceIndex) >= pc.draw.w) {
                const float th = mix(F.far.y, F.far.z, t.u.z);
                keep = 1.0 - smoothstep(th - 700.0, th + 700.0, d);
            } else R *= 1.0 + 0.9 * smoothstep(F.far.y, F.far.z, d);
        }
    }
    const float melt = smoothstep(F.thin.z + 600.0 * (t.u.w - 0.5), F.thin.w + 600.0 * (t.u.w - 0.5), d);
    // detail steps: every tree changes at its own distance, and cross-fades there
    const float dl = d * (0.88 + 0.24 * t.u.z);
    const float lo = lod == 0u ? 0.0 : lod == 4u ? F.far.x : F.ld[lod - 1u], hi = lod == 4u ? 1e9 : lod == 3u ? (F.far.w > 0.0 ? F.far.x : 1e9) : F.ld[min(lod, 2u)];
    const float w = F.tune.z;
    const float fin = lod == 0u ? 1.0 : clamp((dl - lo * (1.0 - w)) / (lo * 2.0 * w), 0.0, 1.0);
    const float fout = hi > 1e8 ? 0.0 : clamp((dl - hi * (1.0 - w)) / (hi * 2.0 * w), 0.0, 1.0);
    if (keep <= 0.02 || melt >= 0.98 || fin <= 0.0 || fout >= 1.0) { gone(); return; }
    Vert v;
    if (lod < 4u) v = forest_vert(F.mofs[t.kind][lod] + uint(gl_VertexIndex));
    else {   // B233: the farthest step, an uneven five-sided cap: a lit side, a shaded side, a rounded top
        const uint side = uint(gl_VertexIndex) / 3u, k = uint(gl_VertexIndex) % 3u;
        if (k == 0u) {
            v.p = vec3(0.5 * (t.u.y - 0.5), 0.0, 0.5 * (t.u.w - 0.5)), v.n = vec3(0.0, 1.0, 0.0), v.shade = 1.3;
        } else {
            const float an = 6.2831853 * float((side + k - 1u) % 5u) / 5.0;
            v.p = vec3(cos(an), -1.1, sin(an)), v.n = normalize(vec3(cos(an), 0.45, sin(an))), v.shade = 0.72;
        }
        v.bark = 0.0, v.uv = vec2(0.5);
    }
    // shrinking lowers a tree towards the surface: nothing floats, nothing pops
    const float k = keep * (1.0 - melt);
    base.y += (wall ? 1.0 : 2.5) * (1.0 - k);
    const float sx = R * (0.35 + 0.65 * k), sh = sy * (wall ? 1.0 : 0.25 + 0.75 * k);
    const float yaw = t.u.x * 6.2832, cs = cos(yaw), sn = sin(yaw);
    vec3 p = base + vec3((v.p.x * cs - v.p.z * sn) * sx, -v.p.y * sh, (v.p.x * sn + v.p.z * cs) * sx);
    const vec3 n = normalize(vec3(v.n.x * cs - v.n.z * sn, -v.n.y, v.n.x * sn + v.n.z * cs));
    if (lod <= 1u && F.wind.z > 0.0 && d < 500.0) {   // sway with the wind: the upper parts lean downwind and back, gusts travel across the wood
        const float hgt = wall ? clamp(1.0 + v.p.y, 0.0, 1.0) : clamp(0.6 + 0.5 * v.p.y, 0.0, 1.0);
        const float ph = 6.2831853 * fract(F.wind.w * (0.62 + 0.45 * t.u.y) + t.u.w);
        const float a = F.wind.z * hgt * (1.0 - smoothstep(300.0, 500.0, d)) * (0.55 + 0.45 * sin(ph) + 0.12 * sin(2.7 * ph + 11.0 * dot(v.p, vec3(1.0))));
        p.xz += F.wind.xy * a;
    }
    const vec3 l0 = vec3(L.q0.x, L.q1.x, L.q2.x), l1 = vec3(L.q0.y, L.q1.y, L.q2.y), l2 = vec3(L.q0.z, L.q1.z, L.q2.z);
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
        if (SH.op.z > 0.0 && dark < SH.op.z) {   // objects and neighbouring trees; moved 4 m towards the sun so that a crown does not shade itself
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
    // the painted ground's own light (a face looking up), shaped by the first light on the crown: the average stays the ground's at every hour (day, dusk, night, overcast)
    const vec3 up_l = L.amb.rgb + L.c0.rgb * (max(0.0, -l0.y) * sun) + L.c1.rgb * max(0.0, -l1.y) + L.c2.rgb * max(0.0, -l2.y);
    const float wr = clamp((dot(n, l0) + 0.12) / 1.12, 0.0, 1.0), wr_up = clamp((max(0.0, -l0.y) + 0.12) / 1.12, 0.0, 1.0);
    const vec3 light = up_l * clamp(1.0 + 0.6 * (wr - wr_up), 0.55, 1.45);
    vec3 base_c = F.pal[t.pal].rgb * vec3(0.91 + 0.11 * t.u.w, 0.92 + 0.03 * t.u.w, 1.02 - 0.09 * t.u.w);   // variation towards yellow-green only
    const float gy = dot(base_c, vec3(1.0 / 3.0));
    base_c = max(vec3(0.0), gy + (base_c - gy) * 1.2);
    const float g = F.tune.x * (lod == 0u ? 0.9 : lod == 1u ? 0.98 : lod == 2u ? 1.01 : 1.02);
    const float day = smoothstep(0.4, 0.75, dot(up_l, vec3(1.0 / 3.0)));   // the sunlit crown tops read brighter than the ground: held back in daylight, dusk and night keep the full gain
    const float far_m = smoothstep(3000.0, 6000.0, d);   // far away the crowns take the painted ground's own light
    const vec3 near_c = base_c * light * (v.shade * (0.82 + 0.36 * t.u.y) * g * (1.0 - 0.23 * day));
    // far away the leaf grain goes; the lit and shaded sides and the trees' own tones stay, so that a far wood does not flatten into the painted ground
    const vec3 far_c = F.far.w > 0.0 ? base_c * up_l * (clamp(1.0 + 0.6 * (wr - wr_up), 0.55, 1.45) * mix(1.0, v.shade, 0.7) * (0.82 + 0.36 * t.u.y) * (1.0 - 0.08 * day)) : base_c * up_l;
    col = vec4(mix(near_c, far_c, far_m) / 255.0, lod == 4u ? 0.0 : 1.0 - far_m);
    if (F.tune.w > 0.0) col = vec4(lod == 0u ? vec3(1.0, 0.1, 0.1) : lod == 1u ? vec3(1.0, 0.9, 0.1) : lod == 2u ? vec3(0.1, 1.0, 0.2) : lod == 3u ? vec3(0.1, 0.8, 1.0) : vec3(1.0, 0.2, 1.0), 0.0);
    uv = v.uv;
    rel = p;
    info = vec4(fin, fout, v.bark, float(lod));
    caveS = cave_air(rel);
    gl_Position = pc.vp * vec4(p, 1.0);
}
