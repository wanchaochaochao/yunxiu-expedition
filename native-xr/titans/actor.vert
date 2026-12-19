#version 450
#include "stereo.glsl"
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec2 tex;
layout(location=3) in vec4 tint;
layout(location=4) in uvec4 joints;
layout(location=5) in vec4 weights;
layout(location=4) out vec3 local;
layout(location=5) flat out vec4 effects;
layout(location=0) out vec3 world;
layout(location=1) out vec3 smoothNormal;
layout(location=2) out vec2 uv;
layout(location=3) out vec4 color;
void main(){
    uv=tex;
    color=tint;
    if(gl_InstanceIndex==1){
        local=position;
        world=(ride*vec4(position,1.)).xyz;
        smoothNormal=mat3(ride)*normal;
        effects=vec4(1.,0.,0.,0.);
        gl_Position=vp[gl_ViewIndex]*vec4(world,1.);
        return;
    }
    mat4 m = bone[joints.x]*weights.x;
    if(weights.y>0.) m += bone[joints.y]*weights.y;
    if(weights.z>0.) m += bone[joints.z]*weights.z;
    if(weights.w>0.) m += bone[joints.w]*weights.w;
    local=(m*vec4(position,1.)).xyz;
    world=(model*vec4(local,1.)).xyz;
    effects=fx;
    if(joints.x==73u) effects.x=1.;
    smoothNormal = mat3(model)*mat3(m)*normal;
    gl_Position=vp[gl_ViewIndex]*vec4(world,1.);
}
