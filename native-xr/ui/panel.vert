#version 450
#extension GL_EXT_multiview : require

layout(push_constant) uniform Panel { mat4 clip[2]; };
layout(constant_id=0) const bool srgb = true;
layout(location=0) in vec4 rect;
layout(location=1) in vec4 atlas;
layout(location=2) in vec4 topInk;
layout(location=3) in vec4 bottomInk;
layout(location=0) out vec2 uv;
layout(location=1) out mediump vec4 color;
layout(location=2) flat out float portrait;

void main() {
    vec2 t = vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1);
    vec2 p = rect.xy + t * rect.zw;
    // Negative atlas width denotes the full-view fade, independent of gaze.
    bool veil = atlas.z < 0.;
    portrait = atlas.w < 0. ? 1. : 0.;
    uv = atlas.xy + t * abs(atlas.zw);
    color = mix(topInk, bottomInk, t.y);
    if (srgb) color.rgb = pow(color.rgb, vec3(2.2));
    gl_Position = veil ? vec4(t*2.-1.,1.,1.) : clip[gl_ViewIndex]*vec4(p,0.,1.);
}
