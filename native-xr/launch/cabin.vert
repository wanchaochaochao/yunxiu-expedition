#version 450
#extension GL_EXT_multiview : require
#include "uniform.glsl"
layout(location=0) in vec3 point;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 base;
layout(location=0) out vec3 pos;
layout(location=1) out vec3 N;
layout(location=2) flat out vec4 surface;
layout(location=3) out float accessibility;
layout(location=4) out vec3 local;
void main(){
    vec3 p=point;
    float a=scene.controls.x+(inst.offset.w==1.?scene.controls.y:0.);
    float s=sin(a),c=cos(a);
    mat3 yaw=mat3(c,0,-s,0,1,0,s,0,c);
    // Retract the lower rim of the panoramic display around the fixed
    // seat socket, exposing the arms below the horizon in the linked view.
    if(inst.offset.w==0. && p.y<0.){
        float r=length(p.xz);
        p.xz*=1.-.72*scene.optics.x*max(r-.55,0.)/max(r,.55);
    }
    if(inst.offset.w==2.){
        vec3 o=vec3(-1.149,.105,-.448);
        p=o+(p-o)*(scene.room.w*smoothstep(.46,.94,max(scene.pilot.x,scene.aisle.z)));
    }
    pos=yaw*p;
    local=p;
    float encoded=length(normal);
    accessibility=clamp((encoded-.25)/.75,0.,1.);
    N=yaw*(normal/max(.01,encoded));
    surface=vec4(base.rgb,round(base.a*255.));
    gl_Position=scene.vp[gl_ViewIndex]*vec4(inst.offset.xyz+pos,1.);
}
