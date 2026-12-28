// Sky Odyssey B82: the SMART fog integrated along the view ray (SKYO_FOG_SMART_RAY, default on under SMART; 0 = the B81 per-pixel lookup).
// Include AFTER defining the function-like macro SMART_FETCH(ij) (ivec2 -> the map's texel, RGBA8: R = density 0..1, G = top above the sea / 20 m).
// The fog is a world-fixed volume: density(x, z, h) = R(x, z) * (1 - smoothstep(prof * top, top, h)); optical depth tau = K * integral of the density along the ray from the
// ground point P to the eye E; the picture gets mix(colour, fog colour, 1 - exp(-tau)). prm: x = most steps, y = K (1/m), z = prof, w = highest top (m).
vec4 smart_bil(vec2 wxz, vec2 corner, float invt, vec2 sz) {
    const vec2 q = (wxz - corner) * invt - 0.5;
    if (q.x < -1.0 || q.y < -1.0 || q.x > sz.x || q.y > sz.y) return vec4(0.0);
    const ivec2 i0 = ivec2(floor(q));
    const vec2 f = q - vec2(i0);
    const ivec2 mx = ivec2(sz) - 1;
    const vec4 a = SMART_FETCH(clamp(i0, ivec2(0), mx)), b = SMART_FETCH(clamp(i0 + ivec2(1, 0), ivec2(0), mx));
    const vec4 c = SMART_FETCH(clamp(i0 + ivec2(0, 1), ivec2(0), mx)), d = SMART_FETCH(clamp(i0 + ivec2(1, 1), ivec2(0), mx));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}
float smart_tau(vec2 exz, float he, vec2 pxz, float hp, vec2 corner, float invt, vec2 sz, vec4 prm, vec2 frag) {
    const float T = prm.w;
    if (hp >= T && he >= T) return 0.0;
    float s0 = 0.0, s1 = 1.0;
    if (hp < T && he >= T) s1 = (T - hp) / (he - hp);
    else if (hp >= T && he < T) s0 = (hp - T) / (hp - he);
    const float L = length(vec3(exz - pxz, he - hp));
    if (L < 1.0) return 0.0;
    if ((s1 - s0) * L > 40000.0) s1 = s0 + 40000.0 / L;   // far pixels: the stretch next to the ground point only
    const float len = (s1 - s0) * L;
    const int n = int(clamp(ceil(len / 800.0), 4.0, prm.x));
    const float j = fract(52.9829189 * fract(dot(frag, vec2(0.06711056, 0.00583715))));
    float acc = 0.0;
    for (int i = 0; i < n; ++i) {
        const float s = s0 + (s1 - s0) * (float(i) + j) / float(n);
        const vec4 t = smart_bil(mix(pxz, exz, s), corner, invt, sz);
        const float top = t.g * 5100.0;
        // no `continue` here: it crashes NVIDIA's compiler on GTX 10-series (driver 582.28) when the pipeline writes no colour
        if (top > 0.0) acc += t.r * (1.0 - smoothstep(prm.z * top, top, mix(hp, he, s)));
    }
    return acc * (len / float(n)) * prm.y;
}
