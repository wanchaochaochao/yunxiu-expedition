#version 450
#extension GL_EXT_multiview : require
#extension GL_GOOGLE_include_directive : require
#include "daylight.glsl"
#include "water.glsl"
layout(push_constant) uniform Eyes { mat4 clip[2]; };
layout(std430,set=1,binding=2) readonly buffer SecondaryUV {vec2 uv1[];};
layout(location=0) in vec3 point;
layout(location=1) in vec4 normal;
layout(location=2) in vec2 tex;
layout(location=3) in vec4 tint;
layout(location=4) in vec4 x;
layout(location=5) in vec4 y;
layout(location=6) in vec4 z;
layout(location=7) in vec4 base;
layout(location=8) in vec4 emitCut;
layout(location=9) in uvec4 meta;
layout(location=10) in uvec4 params;
layout(location=0) out vec2 uv;
layout(location=1) out mediump vec4 color;
layout(location=2) flat out mediump vec4 emit;
layout(location=3) out vec3 world;
layout(location=4) flat out uint flags;
layout(location=5) out mediump vec3 normalW;
layout(location=6) flat out uvec3 surface;
layout(location=7) out vec2 secondaryUV;

void main() {
    vec4 p=vec4(point,1.);
    world=vec3(dot(p,x),dot(p,y),dot(p,z));
    gl_Position=clip[gl_ViewIndex]*vec4(world,1.);
    flags=meta.w;
#ifdef YX_OPT_SHADER
    if(meta.x==0u)flags|=0x80000000u;
#endif
    uv=waterUV((flags>>8)&255u,tex,eyeTime.w);
    color=base*tint;
    emit=emitCut;
    surface=params.xyz;
    secondaryUV=uv;
    if((params.z&0x40000000u)!=0u)
        secondaryUV=uv1[uint(gl_VertexIndex)+params.w];
    normalW=vec3(0.,1.,0.);
    if((flags&255u)==0u){
        // Cofactor transform handles nonuniform scale and mirrored winding.
        vec3 v=vec3(dot(cross(y.xyz,z.xyz),normal.xyz),dot(cross(z.xyz,x.xyz),normal.xyz),
                    dot(cross(x.xyz,y.xyz),normal.xyz));
        normalW=v*inversesqrt(max(1e-24,dot(v,v)));
    }
}
