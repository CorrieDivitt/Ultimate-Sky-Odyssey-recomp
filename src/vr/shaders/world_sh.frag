#version 450
#extension GL_GOOGLE_include_directive : require
#define SH_SET 2
// PS2 GS colour / alpha / fog / alpha test, as far as the 3D world of Sky Odyssey needs (docs\SLICE_STEP1.md).
// flags (p.x): bit0 TME, bits1-2 TFX, bit3 TCC, bit4 FGE, bit5 ATE, bits6-8 ATST, bits9-16 AREF, bit17 fixed alpha (alpha = q.y), bit18 write alpha 1 (HUD panel: opaque draw), bit19 alpha-to-coverage (B9), bit20 (B16) glitter wash: the GS's 8-bit alpha makes a < 1 nothing, so 1 is taken off the alpha (a < 1 -> 0)
// bit25 (B229) a near tree card (object texture 321): lit as if facing up, like our far copy
// q.w: 0 = GS colour path; 1 / 2 = show the HUD panel texture (premultiplied gamma-space colour + coverage) as premultiplied (1) / straight (2) linear colour (slice step 3)
layout(set = 0, binding = 0) uniform texture2D tex;
layout(set = 1, binding = 0) uniform sampler smp;
layout(push_constant) uniform PC {
    mat4 vp;
    uvec4 p;
    vec4 q;   // x: 1 = output linear (sRGB swapchain), y: fixed alpha 0..1, z: vertex mode, w: fragment mode
    vec4 fm;  // B76 (SKYO_FOG_MODEL): see world.frag
} pc;
layout(location = 0) in vec2 uv;
layout(location = 1) in vec4 col;
layout(location = 2) in float fog;
layout(location = 3) in vec3 mpos;
#include "shadow_common.glsl"
#include "smartfog.glsl"
#define SKY_SET 1
#define SKY_BIND 3
#include "sky_common.glsl"
#define CAVE_WATER   // B285
#define CAVE_FRAGMENT
#include "cave.glsl"   // B274
layout(location = 0) out vec4 outc;

vec3 to_linear(vec3 c) {
    return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), greaterThan(c, vec3(0.04045)));
}

void main() {
    if (pc.q.w > 0.5) {   // the panel as an image: the GS blended in gamma space into a premultiplied target; the compositor wants linear premultiplied (or straight) colour
        const vec4 t = texture(sampler2D(tex, smp), uv);
        const float a = t.a;
        vec3 u = a > 0.002 ? min(t.rgb / a, vec3(1.0)) : t.rgb;   // straight colour (additive-only pixels: a = 0, the colour is what is added)
        if (pc.q.x > 0.5) u = to_linear(u);
        outc = vec4(pc.q.w > 1.5 || a <= 0.002 ? u : u * a, a);
        return;
    }
    const uint f = pc.p.x;
    vec3 c = col.rgb * 255.0;
    float a = col.a * 255.0;
    vec3 alb = vec3(0.5);
    if ((f & 1u) != 0u) {
        vec4 t = texture(sampler2D(tex, smp), uv) * 255.0;
        alb = t.rgb / 128.0;
        if (((f >> 23) & 1u) != 0u) t.a *= 128.0 / 255.0;   // texture pack (BC7): the pack stores alpha as round(PS2 alpha * 255 / 128)
        const uint tfx = (f >> 1) & 3u;
        const bool tcc = ((f >> 3) & 1u) != 0u;
        if (tfx == 0u) {            // MODULATE
            c = c * t.rgb / 128.0;
            a = tcc ? a * t.a / 128.0 : a;
        } else if (tfx == 1u) {     // DECAL
            c = t.rgb;
            a = tcc ? t.a : a;
        } else if (tfx == 2u) {     // HIGHLIGHT
            c = c * t.rgb / 128.0 + a;
            a = tcc ? t.a + a : a;
        } else {                    // HIGHLIGHT2
            c = c * t.rgb / 128.0 + a;
            a = tcc ? t.a : a;
        }
    }
    {   // the game's own prims have their light baked in: the sun's share of this facet's light is taken out by the matching ratio (docs\SHADOWS.md Gate B)
        const vec3 rel = SH.m0.xyz * mpos.x + SH.m1.xyz * mpos.y + SH.m2.xyz * mpos.z;
        vec3 nf = cross(dFdx(rel), dFdy(rel));
        const float nl = length(nf);
        nf = nl > 1e-12 ? nf / nl : vec3(0.0, -1.0, 0.0);
        if (dot(nf, -rel) < 0.0) nf = -nf;   // towards the game's eye
        if (((f >> 25) & 1u) != 0u) nf = vec3(0.0, -1.0, 0.0);   // B229 (SKYO_VR_NEARFIX): the trees' normals point up, as in the far copy (y down)
        const float s0 = dot(SH.lc0.rgb, vec3(0.3333)) * max(0.0, dot(nf, SH.ld0.xyz));
        const float tot = s0 + dot(SH.lc1.rgb, vec3(0.3333)) * max(0.0, dot(nf, SH.ld1.xyz)) + dot(SH.lc2.rgb, vec3(0.3333)) * max(0.0, dot(nf, SH.ld2.xyz)) + dot(SH.lam.rgb, vec3(0.3333));
        if (((f >> 24) & 1u) == 0u) {   // bit 24 (B58): a translucent prim that only the lightning reaches: no sun ratio
            float shl, shk; vec3 shw;
            sh_eval(rel, dot(nf, SH.sun.xyz) < 0.0 ? -nf : nf, shl, shk, shw);
            c *= 1.0 - shk * (1.0 - shl) * (s0 / max(tot, 1e-4));
            if (SH.p2.w > 0.5) c = sh_debug(c, shl, shk * (s0 / max(tot, 1e-4)), shw);
        }
        c += alb * lt_light(rel) * 255.0;   // B58: the lightning
    }
    c = min(c, vec3(255.0));
    a = min(a, 255.0);
    if (((f >> 20) & 1u) != 0u) a = max(a - 1.0, 0.0);   // B16: the wash's clamped edge texels (alpha 1 of 255 x the vertex alpha 52/128 = 0.4 -> 0 on the GS) must not add a faint tint in the linear-light blend
    float cw = 1.0;
    if (cave.c1.y > 0.5 && pc.q.z < 0.5 && ((f >> 27) & 1u) == 0u) {   // B274: things that arrive already lit take the daylight where they are; glowing effects, HUD and panel do not
        const vec3 crel = vec3(dot(skyu.w0.xyz, mpos), dot(skyu.w1.xyz, mpos), dot(skyu.w2.xyz, mpos));
        const float cv_fp = max(length(dFdx(crel.xz)), length(dFdy(crel.xz)));   // B285
#ifdef PL_SET
        const float S = cave.eye.w;   // the player's plane: one value, smoothed
#else
        const float S = cave_air(crel);
#endif
        if (S < 1.0) c *= cave_factor(S);
        cw = cave_w(S);
        cave_hz = cave_haze(S);
#ifdef PL_SET
        if (cave.lp.w > 0.0) c = min(c + alb * cave.lc.rgb * (255.0 * 0.5 * 0.34 * (1.0 - cw)), vec3(255.0));   // B275: a little of the lamp comes back to the plane
#else
        if (cave.lp.w > 0.0) {
            const float ck = ((f >> 28) & 1u) != 0u ? cave.wt.x * (1.0 - cw) : 0.0;   // B285: bit 28 = a flat sheet of the game's lake water
            vec3 la = vec3(0.0);
            if (ck < 1.0) la = cave_lamp_lit(alb * 0.5, crel, cave_face(crel));
            if (ck > 0.0) {
                const vec3 me = cv_eye(pc.vp) - mpos;
                const vec2 cwp = mod(cave.eye.xz + crel.xz, 4096.0);
                la = mix(la, cave_water(crel, normalize(vec3(dot(skyu.w0.xyz, me), dot(skyu.w1.xyz, me), dot(skyu.w2.xyz, me))), cv_ripple(cwp, cv_fp)), ck);
            }
            c = min(c + la * 255.0, vec3(255.0));
        }
#endif
    }
    if (((f >> 26) & 1u) != 0u) c = mix(c, land_lift(c), cw);   // B234 SKYO_VR_LAND_LIFT
    if (((f >> 4) & 1u) != 0u) {    // FGE: fog 0..1 (1 = clear) towards the fog colour
        const vec3 fc = vec3(float(pc.p.y & 255u), float((pc.p.y >> 8) & 255u), float((pc.p.y >> 16) & 255u));
        float fg = fog;
        if (fg < -0.5) {   // B76 (SKYO_FOG_MODEL=1): a prim that takes the game's K * Z fog (marker -1 from the mesh): the fog share is worked out here from the distance, at every frame
            fg = 1.0;
            if (pc.fm.y > 0.0) {
                const float d = length(mpos) * pc.fm.w;
                if (d >= pc.fm.z) discard;
                fg = clamp(pc.fm.x + pc.fm.y / max(d, 1.0), 0.0, 1.0);
            }
        }
        vec3 fcs = fc;
        if (skyu.s0.x > 0.5 && pc.q.z < 0.5 && all(lessThan(abs(fc - skyu.old.rgb * 255.0), vec3(10.0)))) {   // B234: fog towards the old sky colour now goes towards the sky behind this pixel (the game's clouds too)
            fcs = sky_behind(vec3(dot(skyu.w0.xyz, mpos), dot(skyu.w1.xyz, mpos), dot(skyu.w2.xyz, mpos))) * 255.0;
        }
        c = c * fg + fcs * cave_hz * (1.0 - fg);
    }
    if (((f >> 27) & 1u) == 0u && pc.q.z < 0.5) c = sky_haze(c, vec3(dot(skyu.w0.xyz, mpos), dot(skyu.w1.xyz, mpos), dot(skyu.w2.xyz, mpos)));   // B234
    if (((f >> 5) & 1u) != 0u) {    // ATE
        const uint atst = (f >> 6) & 7u;
        const float aref = float((f >> 9) & 255u);
        const float ia = floor(a);
        bool ok = true;
        if (atst == 0u) ok = false;
        else if (atst == 2u) ok = ia < aref;
        else if (atst == 3u) ok = ia <= aref;
        else if (atst == 4u) ok = ia == aref;
        else if (atst == 5u) ok = ia >= aref;
        else if (atst == 6u) ok = ia > aref;
        else if (atst == 7u) ok = ia != aref;
        if (!ok) {
            if (((f >> 19) & 1u) == 0u) discard;   // bit 19 (B9): alpha-to-coverage pipeline (ATST >= / > only): no discard, the sharpened coverage below decides
        }
    }
    if (pc.q.z < 0.5) c = smart_fog_apply_cam(c, mpos, vec3(float(pc.p.y & 255u), float((pc.p.y >> 8) & 255u), float((pc.p.y >> 16) & 255u)));   // B80: SMART mist (world prims only)
    float oa = ((f >> 17) & 1u) != 0u ? pc.q.y : clamp(a / 128.0, 0.0, 1.0);
    if (((f >> 19) & 1u) != 0u) {   // coverage = 1 where a passes the test (a >= AREF for ATST 5; a >= AREF + 1 for ATST 6), an edge about one pixel wide
        const float thr = float((f >> 9) & 255u) + (((f >> 6) & 7u) == 6u ? 1.0 : 0.0);
        oa = clamp((a - thr) / max(fwidth(a), 2.0) + 0.5, 0.0, 1.0);
    }
    vec3 o = clamp(c / 255.0, 0.0, 1.0);
    if (pc.q.x > 0.5) o = to_linear(o);
    if (((f >> 18) & 1u) != 0u) oa = 1.0;
    outc = vec4(o, oa);
}
