#version 450
// B244: the plane's own shadow map, the player's plane seen from the sun. Own code.
layout(push_constant) uniform PC { mat4 vp; uvec4 p; vec4 q; vec4 fm; } pc;   // vp: mesh frame -> map; p.x: the draw's flags (world.frag)
layout(location = 0) in vec3 in_pos;
layout(location = 1) in vec2 in_uv;
layout(location = 2) in vec4 in_col;
layout(location = 0) out vec2 uv;
layout(location = 1) out float va;
void main() {
    gl_Position = pc.vp * vec4(in_pos, 1.0);
    uv = in_uv, va = in_col.a;
}
