#version 450
#define FRAGMENT
#include "uniform.glsl"
layout(early_fragment_tests) in;
layout(set=0,binding=3) uniform sampler2D cloudBank;
layout(location=0) in vec2 st;
layout(location=1) in vec3 tint;
layout(location=0) out vec4 color;
void main(){
    vec4 c=texture(cloudBank,st);
    float rim=smoothstep(-60.,145.,tint.z);
    vec3 lit=c.rgb*mix(vec3(.74,.76,.84),vec3(.97,.92,.93),rim);
    lit+=vec3(.065,.010,.0)*smoothstep(.68,1.,c.r);
    color=display(mix(lit,vec3(.84,.77,.80),.18*tint.x),
                  c.a*tint.y*smoothstep(-112.,-71.,tint.z));
}
