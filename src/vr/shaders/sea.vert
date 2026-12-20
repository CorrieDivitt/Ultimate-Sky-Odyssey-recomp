#version 450
// New sea (docs\NEW_SEA.md, SKYO_VR_SEA=1): one flat plane at the game's sea level, generated here from gl_VertexIndex as a polar grid around the eye
// (no vertex buffer). Rings grow geometrically out to the horizon; the surface itself is shaded in sea.frag from WORLD coordinates, so the mesh moving with the eye changes nothing.
layout(set = 0, binding = 0, std140) uniform SeaU {
    mat4 vp;            // eye projection * eye view * local-from-mesh: local frame = game world axes (y down) with the eye's x / z subtracted
    vec4 eye;           // xyz: this eye in the local frame, w: world y of the sea plane
    vec4 sun;           // xyz: direction to the sun (y UP), w: glitter strength
    vec4 sunc;          // rgb: sun colour (linear), w: wave strength
    vec4 skyh;          // rgb: sky at the horizon (linear), w: quality (0 low, 1 high)
    vec4 skyz;          // rgb: sky at the zenith (linear), w: 1 = the swapchain is sRGB (write linear)
    vec4 deep;          // rgb: deep water colour (linear), w: foam strength
    vec4 shal;          // rgb: shallow water colour (linear), w: daylight factor 0..1
    vec4 lay_a[4];      // per wave layer: xy uv phase, z 1 / tile length (1/m), w slope amplitude
    vec4 lay_r[4];      // per wave layer: x cos, y sin of the layer's rotation
    vec4 bed;           // sea bed map: x0, z0 (world m), 1 / width, 1 / height (1/m); z <= 0: no map
    vec4 misc;          // x: time (s), y: gust scale, z: base roughness^2, w: unused
    vec4 fogp;          // B75: x, y: fog clear share a + b / dist (1, 0 = none), z: draw limit (m, 0 = none), w: fog colour bits (sea.frag)
    vec4 smart0;        // B80 SMART mist: x, z: the game eye's world x, z (m), y: enabled (1), w: 1 / texel
    vec4 smart1;        // B80: x, y: the map's corner (world x, z), z, w: map width, height (texels)
    vec4 smart2;        // B82: ray parameters (sea.frag)
} u;
layout(location = 0) out vec3 lp;

const int kSeg = 96;
const int kRings = 46;
float ring_r(int i) {   // 0, then 5 m growing by 1.3 per ring: ring 45 is beyond 400 km
    if (i <= 0) return 0.0;
    if (i >= kRings) return 4.0e5;
    return 5.0 * pow(1.3, float(i - 1));
}
void main() {
    const int cell = gl_VertexIndex / 6, corner = gl_VertexIndex % 6;
    const int di = (corner == 1 || corner == 2 || corner == 4) ? 1 : 0;
    const int dj = (corner == 2 || corner == 4 || corner == 5) ? 1 : 0;
    const int ring = cell / kSeg + di, seg = cell % kSeg + dj;
    const float a = 6.28318530718 * float(seg) / float(kSeg);
    const float r = ring_r(ring);
    const vec3 p = vec3(u.eye.x + r * cos(a), u.eye.w, u.eye.z + r * sin(a));
    lp = p;
    gl_Position = u.vp * vec4(p, 1.0);
}
