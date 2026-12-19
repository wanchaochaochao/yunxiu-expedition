#version 450
layout(push_constant) uniform Light { mat4 light; };
layout(location=0) in vec3 point;
layout(location=2) in vec2 tex;
layout(location=3) in vec4 tint;
layout(location=4) in vec4 x;
layout(location=5) in vec4 y;
layout(location=6) in vec4 z;
layout(location=7) in vec4 base;
layout(location=8) in vec4 emitCut;
layout(location=0) out vec2 uv;
layout(location=1) out mediump vec2 mask;
void main(){
    vec4 p=vec4(point,1.);
    gl_Position=light*vec4(dot(p,x),dot(p,y),dot(p,z),1.);
    uv=tex;
    mask=vec2(tint.a*base.a,emitCut.a);
}
