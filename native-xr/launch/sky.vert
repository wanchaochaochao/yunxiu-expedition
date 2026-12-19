#version 450
#extension GL_EXT_multiview : require
#include "uniform.glsl"
layout(location=0) noperspective out vec3 direction;
layout(location=1) flat out vec3 gateOrigin;
void main(){
    vec2 pos=vec2((gl_VertexIndex<<1)&2,gl_VertexIndex&2)*2.-1.;
    gl_Position=vec4(pos,0.,1.);
    mat3 basis=transpose(mat3(scene.vp[gl_ViewIndex]));
    // Extract the homogeneous W row separately for asymmetric, canted views.
    mat4 m=transpose(scene.vp[gl_ViewIndex]);
    vec3 w=m[3].xyz;
    vec3 ray=cross(basis[0]-pos.x*w,basis[1]-pos.y*w);
    direction=ray/dot(ray,w);
    // Select the eye once per vertex. No per-tile dynamic UBO indexing
    // in the fragment stage on multiview foveated targets.
    vec3 shift=gl_ViewIndex==0 ? -scene.halfBaseline.xyz : scene.halfBaseline.xyz;
    gateOrigin=(scene.eye.xyz-scene.mouth.xyz)+shift;
}
