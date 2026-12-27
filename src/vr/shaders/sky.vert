#version 450
// B234 (docs\SKY.md): a full-screen triangle; each corner's view direction in game world axes (y down) from the three columns in the push constant.
layout(push_constant) uniform PC {
    vec4 cx;   // direction = cx * ndc.x + cy * ndc.y + c0
    vec4 cy;
    vec4 c0;
} pc;
layout(location = 0) out vec3 dir;
void main() {
    const vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2)) * 2.0 - 1.0;
    dir = pc.cx.xyz * p.x + pc.cy.xyz * p.y + pc.c0.xyz;
    gl_Position = vec4(p, 0.0, 1.0);
}
