// B241 (docs\PLANE.md, SKYO_VR_PLANE_LIGHT): the added light on the player's plane. The same arithmetic as build\b241\src\plane_light.h, which made the test pictures. Own code.
// Included into the plane variants of world.frag / world_sh.frag (build_plane_shaders.py). Needs sky_common.glsl before it.
layout(set = PL_SET, binding = 0, std140) uniform PlaneU {
    vec4 l0, l1, l2, c0, c1, c2, amb, skyAmb, gndAmb, sunCol, up;
} PL;
float pl_lum(vec3 a) { return dot(a, vec3(0.3, 0.59, 0.11)); }
// c: the game's finished colour 0..255; alb0: the paint itself (textured: texture x 178/128), used when textured; vn: the rebuilt normal; mpos: mesh frame
vec3 plane_apply(vec3 c, bool textured, vec3 alb0, vec3 vn, vec3 mpos) {
    const float s = PL.skyAmb.w;
    if (s <= 0.0) return c;
    vec3 g = cross(dFdx(mpos), dFdy(mpos));
    g = dot(g, g) > 1e-20 ? normalize(g) : PL.up.xyz;
    if (dot(g, -mpos) < 0.0) g = -g;
    vec3 n = dot(vn, vn) > 0.01 ? normalize(vn) : g;
    if (dot(n, g) < 0.0) n = -n;
    const vec3 v = normalize(-mpos);
    const vec3 li = PL.amb.rgb + PL.c0.rgb * max(0.0, dot(n, PL.l0.xyz)) + PL.c1.rgb * max(0.0, dot(n, PL.l1.xyz)) + PL.c2.rgb * max(0.0, dot(n, PL.l2.xyz));
    const float lg = pl_lum(li);
    vec3 o = min(c / 255.0, vec3(1.0));
    const vec3 alb = textured ? alb0 : min(o / max(li, vec3(0.3)), vec3(1.0));
    const float up = 0.5 + 0.5 * dot(n, PL.up.xyz);
    const vec3 amb = mix(PL.gndAmb.rgb, PL.skyAmb.rgb, up);
    o += (alb * 0.88 + 0.07) * amb * (s * (1.0 - 0.92 * smoothstep(0.12, 0.62, lg)));   // fill: only where the game's light is weak
    const float nl = dot(n, PL.l0.xyz);
    if (nl > 0.0) {   // a soft highlight
        const float h = max(0.0, dot(n, normalize(v + PL.l0.xyz)));
        o += PL.sunCol.rgb * (0.26 * pow(h, 24.0) * smoothstep(0.0, 0.25, nl) * (0.35 + 0.65 * min(1.0, pl_lum(alb))) * s);
    }
    vec3 env = PL.gndAmb.rgb * 1.6;
    const vec3 r = n * (2.0 * dot(n, v)) - v;
    if (PL.gndAmb.w > 0.5) {
        const vec3 rw = vec3(dot(skyu.w0.xyz, r), -dot(skyu.w1.xyz, r), dot(skyu.w2.xyz, r));   // sky frame, y up
        env = mix(sky_colour(rw), env, smoothstep(0.0, 0.25, -dot(r, PL.up.xyz)));
        if (PL.sunCol.w > 0.0) {   // evening: a touch warmer on the sunlit side, in the colour the sky has towards the sun
            vec3 t = sky_colour(vec3(skyu.sun.x, 0.105 * length(skyu.sun.xz), skyu.sun.z));
            t = clamp(t / max(pl_lum(t), 0.02), vec3(0.6), vec3(1.5));
            o *= mix(vec3(1.0), t, 0.45 * s * PL.sunCol.w * smoothstep(0.0, 0.5, nl));
        }
    }
    o = mix(o, env, pow(1.0 - min(1.0, abs(dot(n, v))), 4.0) * 0.28 * s);
    return clamp(o, 0.0, 1.0) * 255.0;
}
