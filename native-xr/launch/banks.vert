#version 450
#extension GL_EXT_multiview : require
#include "uniform.glsl"
#include "approach.glsl"
layout(location=0) in vec3 centre;
layout(location=1) in vec3 dimensions;
layout(location=2) in vec4 variant;
layout(location=0) out vec2 st;
layout(location=1) out vec3 tint;
void main(){
    vec2 q=vec2(gl_VertexIndex&1,gl_VertexIndex>>1);
    int cell=int(round(variant.r*255.));
    st=(vec2(cell&3,cell>>2)+mix(vec2(.009),vec2(.991),q))*vec2(.25,.5);
    vec3 c=surfacePosition(centre);
    vec3 v=normalize(scene.eye.xyz-c);
    vec3 side=normalize(cross(vec3(0.,1.,0.),v)+vec3(1.e-6,0.,0.));
    vec3 up=cross(v,side);
    vec3 pos=c+side*((q.x-.5)*dimensions.x)+up*((.5-q.y)*dimensions.y);
    float range=length(scene.eye.xyz-c);
    float horizon=smoothstep(330.,3000.,range);
    // Soften the cloud base before it intersects the deeper cloud deck.
    tint=vec3(horizon,dimensions.z,scene.planetZ.w>0.?centre.y+(pos.y-c.y):pos.y-inst.offset.y);
    gl_Position=scene.vp[gl_ViewIndex]*vec4(pos,1.);
}
