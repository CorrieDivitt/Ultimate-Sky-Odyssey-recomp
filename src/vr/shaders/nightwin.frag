#version 450
// B246: the glow's falloff. Alpha-blended towards the window's colour, so that it cannot run past it (never white).
layout(location = 0) in vec2 uv;
layout(location = 1) flat in vec4 glow;
layout(push_constant) uniform PC { mat4 vp; vec4 org; vec4 scr; vec4 fog; } pc;
layout(location = 0) out vec4 o;

void main() {
    const float r2 = dot(uv, uv);
    if (r2 >= 1.0) discard;
    vec3 c = glow.rgb;
    if (pc.scr.w > 0.5) c = pow(c, vec3(2.2));
    o = vec4(c, glow.a * (1.0 - r2) * (1.0 - r2) * (1.0 - r2));   // fades gently
}
