#version 450
#extension GL_EXT_multiview : require
#include "uniform.glsl"
layout(location=0) in vec3 point;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 base;
layout(location=0) out vec3 pos;
layout(location=1) out vec3 N;
layout(location=2) flat out vec4 surface;
void main(){
    vec3 turn=inst.offset.w<-.5?vec3(-1,1,-1):vec3(1);
    pos=turn*point+inst.offset.xyz;
    N=normal*turn;
    surface=base;
    surface.a*=255.;
    if(abs(surface.a-14.)<.5){
        // Rotor pivot is derived from the regularly spaced offshore masts.
        float i=round(point.x/62.);
        vec2 pivot=vec2(i*62.,52.5);
        float a=scene.eye.w*(.53+i*.014);
        float co=cos(a),si=sin(a);
        mat2 yaw=mat2(co,si,-si,co);
        pos.xy=pivot+yaw*(point.xy-pivot);
        N.xy=yaw*N.xy;
    }
    if(inst.offset.w>1.5){
        float spin=inst.offset.w>2.5?.095*scene.mech.w+.87*scene.channel.z:-.011*scene.mech.w;
        mat2 rot=mat2(cos(spin),sin(spin),-sin(spin),cos(spin));
        N.xy=rot*normal.xy;
        pos=inst.offset.xyz+vec3(rot*point.xy,point.z)*scene.channel.x;
    }else if(inst.offset.w>.5){
        float co=cos(scene.craft.w),si=sin(scene.craft.w);
        mat2 yaw=mat2(co,-si,si,co);
        pos.xz=yaw*pos.xz;
        N.xz=yaw*N.xz;
        pos+=scene.craft.xyz;
    }
    gl_Position=scene.vp[gl_ViewIndex]*vec4(pos,1.);
}
