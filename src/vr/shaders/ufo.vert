#version 450
// B63 (docs\UFO_LOOK.md): the own UFO. mode 0 = the rounded hull, 1 = the propulsion balls (both from the vertex buffer: position, normal, uv), 2 = the halo of one ball:
// a quad at the ball's centre that faces THIS eye (eye position from the uniform block), made from gl_VertexIndex.
layout(set = 0, binding = 0, std140) uniform UfoU {
    mat4 vp;
    vec4 eye;       // xyz: this eye in the mesh's space, w: 1 = the swapchain is sRGB (write linear)
    vec4 up;        // xyz: world up in the mesh's space, w: contrast
    vec4 sun;       // xyz: direction to the sun, w: sun strength
    vec4 sunc;      // rgb: sun colour, w: daylight 0..1
    vec4 skyh;      // rgb: sky at the horizon (linear), w: cloud strength
    vec4 skyz;      // rgb: sky at the zenith (linear), w: SKYO_UFO_RIM (gold)
    vec4 gnd;       // rgb: ground seen in the reflection (linear), w: haze towards the horizon
    vec4 glow;      // x: glow 0..1, y: halo strength, z: hull light strength, w: unused
    vec4 ball[8];   // xyz: centre, w: radius
    vec4 misc;      // x: balls, y: halo size (x radius), z: 1 = the cloud texture is bound, w: kind (1 silver, 2 gold)
    vec4 ringc;     // B95: xyz: the ring of light's centre, w: its size factor (1 = as built; the Sports Model's warp drive grows it)
} u;
layout(push_constant) uniform PC { int mode; } pc;
layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec3 in_n;
layout(location = 2) in vec2 in_uv;
layout(location = 0) out vec3 wp;
layout(location = 1) out vec3 wn;
layout(location = 2) out vec2 uv;
layout(location = 3) flat out int bidx;
layout(location = 4) out vec2 quv;
void main() {
    if (pc.mode == 2) {
        const int b = gl_VertexIndex / 6, c = gl_VertexIndex % 6;
        const vec2 q = c == 0 ? vec2(-1, -1) : c == 1 ? vec2(1, -1) : c == 2 ? vec2(1, 1) : c == 3 ? vec2(-1, -1) : c == 4 ? vec2(1, 1) : vec2(-1, 1);
        const vec4 B = u.ball[b];
        const vec3 f = normalize(B.xyz - u.eye.xyz);
        const vec3 helper = abs(dot(f, u.up.xyz)) > 0.98 ? vec3(1.0, 0.0, 0.0) : u.up.xyz;
        const vec3 r = normalize(cross(f, helper));
        const vec3 uu = cross(r, f);
        const float R = B.w * u.misc.y;
        const vec3 p = B.xyz + (r * q.x + uu * q.y) * R;   // (B95: the balls' centres and radii arrive already grown by the size factor)
        wp = p, wn = vec3(0.0), uv = vec2(0.0), bidx = b, quv = q;
        gl_Position = u.vp * vec4(p, 1.0);
    } else {
        vec3 P = in_pos;
        if (pc.mode == 1 && u.misc.w > 2.5 && u.ringc.w != 1.0) P = u.ringc.xyz + (in_pos - u.ringc.xyz) * u.ringc.w;   // B95: the Sports Model's ring of light grown about its centre (radius and tube alike) by the warp drive
        wp = P, wn = in_n, uv = in_uv, bidx = int(in_uv.x + 0.5), quv = vec2(0.0);
        gl_Position = u.vp * vec4(P, 1.0);
    }
}
