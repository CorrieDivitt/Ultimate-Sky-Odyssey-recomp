#version 450
#extension GL_GOOGLE_include_directive : require
#include "river_common.glsl"
layout(set = 2, binding = 0) uniform Lights { vec4 q0, q1, q2, c0, c1, c2, amb; } L;
layout(location = 0) in vec3 in_pos;     // world
layout(location = 1) in vec4 in_flow;    // x, y: direction of the flow (game x, z); z: speed (m/s); w: distance to the bank (m)
layout(location = 2) in float in_kind;   // 0 brown, 1 blue-green
layout(location = 0) out vec3 rel;
layout(location = 1) out vec4 flow;
layout(location = 2) out float kind;
layout(location = 3) flat out vec3 sun_dir;
layout(location = 4) flat out vec3 sun_col;
#include "cave.glsl"   // B274
layout(location = 5) out float caveS;
void main() {
    rel = in_pos - pc.org.xyz;
    flow = in_flow, kind = in_kind;
    sun_dir = normalize(vec3(L.q0.x, L.q1.x, L.q2.x));
    sun_col = L.c0.rgb;
    caveS = cave_air(rel);
    gl_Position = pc.vp * vec4(rel, 1.0);
    gl_Position.z *= 1.0003;   // a hair nearer (reversed Z): over the flat water of the coarse land far away
}
