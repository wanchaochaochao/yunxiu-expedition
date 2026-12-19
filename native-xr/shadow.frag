#version 450
precision highp float;
precision highp int;
layout(binding=0) uniform sampler2D albedo;
layout(location=0) in vec2 uv;
layout(location=1) in mediump vec2 mask;
void main(){if(texture(albedo,uv).a*mask.x<mask.y) discard;}
