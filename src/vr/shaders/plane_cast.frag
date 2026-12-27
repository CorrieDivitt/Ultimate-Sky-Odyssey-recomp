#version 450
// B244: see-through pixels (glass, the propeller disc) cast no shadow: the same alpha as world.frag, cut at opaque. Own code.
layout(push_constant) uniform PC { mat4 vp; uvec4 p; vec4 q; vec4 fm; } pc;
layout(set = 0, binding = 0) uniform texture2D tex;
layout(set = 1, binding = 0) uniform sampler smp;
layout(location = 0) in vec2 uv;
layout(location = 1) in float va;
void main() {
    const uint f = pc.p.x;
    float a = va * 255.0;
    if ((f & 1u) != 0u) {
        const float ta = texture(sampler2D(tex, smp), uv).a * 255.0;
        const uint tfx = (f >> 1) & 3u;
        const bool tcc = ((f >> 3) & 1u) != 0u;
        if (tcc) a = tfx == 0u ? a * ta / 128.0 : tfx == 2u ? ta + a : ta;
    }
    if (a < 127.0) discard;
}
