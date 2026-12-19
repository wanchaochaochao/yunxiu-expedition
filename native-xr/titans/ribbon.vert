#version 450
#include "stereo.glsl"
layout(location=0) in vec3 position;
layout(location=1) in vec3 params;
layout(location=0) out vec3 ribbon;
void main(){
    ribbon=params;
    gl_Position=vp[gl_ViewIndex]*model*vec4(position,1.);
}
