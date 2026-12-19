#version 450
#extension GL_EXT_multiview : require
#include "uniform.glsl"
#include "approach.glsl"
layout(location=0) in vec3 point;
layout(location=1) in vec3 normal;
layout(location=2) in vec4 surface;
layout(location=3) out float vapor;
layout(location=0) out vec3 ground;
layout(location=1) out vec3 slope;
layout(location=2) out vec3 sight;
void main(){
    vapor=surface.r;
    ground=point;
    slope=normal;
    vec3 p=surfacePosition(point);
    sight=p-scene.eye.xyz;
    gl_Position=scene.vp[gl_ViewIndex]*vec4(p,1.);
}
