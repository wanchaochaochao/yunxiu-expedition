#version 450
#extension GL_EXT_multiview : require
#include "uniform.glsl"
layout(location=0) in vec3 point;
layout(location=1) in vec3 st;
layout(location=2) in vec4 base;
layout(location=0) out vec2 uv;
layout(location=1) flat out int id;
layout(location=2) flat out float phase;
void main(){
    id=int(round(base.a*255.))-20;
    uv=vec2(st.x,1.-st.y);
    vec3 p=point;
    phase=float(id)*1.748+base.r*2.3;
    if(id>=0){
        // A single offset per display: no shearing when the viewer moves.
        p.y+=.009*sin(scene.pilot.w*.86+phase);
    }
    float c=cos(scene.controls.x),s=sin(scene.controls.x);
    p.xz=mat2(c,-s,s,c)*p.xz;
    gl_Position=scene.vp[gl_ViewIndex]*vec4(inst.offset.xyz+p,1.);
}
