#version 450
precision highp float;
precision highp int;
// Basin clouds only. No depth writes, no discard and no world lighting.
// Test opaque depth before sampling overlapping transparent atlas cells.
layout(early_fragment_tests) in;
layout(binding=0) uniform sampler2D albedo;
layout(constant_id=1) const bool encode=false;
layout(location=0) in vec2 uv;
layout(location=1) in mediump vec4 color;
layout(location=2) flat in mediump vec4 emit;
layout(location=0) out mediump vec4 result;
void main(){
    mediump vec4 texel=texture(albedo,uv);
    mediump vec4 a=texel*color;
    a.rgb+=emit.rgb;
    if(encode) a.rgb=mix(12.92*a.rgb,1.055*pow(max(a.rgb,vec3(0.)),vec3(1./2.4))-.055,greaterThan(a.rgb,vec3(.0031308)));
    result=a;
}
