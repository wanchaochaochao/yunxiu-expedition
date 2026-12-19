#version 450
#extension GL_GOOGLE_include_directive : require
#include "daylight.glsl"
#include "water.glsl"
#include "temple.glsl"
precision highp float;
precision highp int;
layout(binding=0) uniform sampler2D albedo;
layout(binding=1) uniform sampler2D normalRough;
layout(binding=2) uniform sampler2D dataMap;
layout(binding=3) uniform sampler2D emissive;
layout(binding=4) uniform samplerCube environmentMap;
layout(set=1,binding=1) uniform sampler2DShadow shadow;
layout(constant_id=0) const bool cutout=false;
layout(constant_id=1) const bool encode=false;
// 0 covers every material. Specializations only omit features absent
// from a verified batch. The unlit one also keeps sky overdraw cheap.
layout(constant_id=2) const uint materialClass=0u;
// 4 = dielectric normal map, 5 = clearcoat with normal map.
// The renderer verifies every material sharing the original batch key.
layout(constant_id=3) const bool outsideTemple=false;
layout(location=0) in vec2 uv;
layout(location=1) in mediump vec4 color;
layout(location=2) flat in mediump vec4 emit;
layout(location=3) in vec3 world;
layout(location=4) flat in uint flags;
layout(location=5) in mediump vec3 normalW;
layout(location=6) flat in uvec3 surface;
layout(location=7) in vec2 secondaryUV;
layout(location=0) out mediump vec4 result;
#include "lighting.glsl"

void main() {
    // Derivatives are evaluated before alpha discard and divergent branches.
    vec2 du=dFdx(uv),dv=dFdy(uv);
    vec2 su=dFdx(secondaryUV),sv=dFdy(secondaryUV);
    vec3 dx=dFdx(world),dy=dFdy(world);
    vec3 geom=unitVector(normalW);
    vec3 slope=max(abs(dFdx(geom)),abs(dFdy(geom)));
#ifdef YX_OPT_SHADER
    mediump vec4 texel=vec4(1.);
    if((flags&0x80000000u)==0u)texel=textureGrad(albedo,uv,du,dv);
#else
    mediump vec4 texel=texture(albedo,uv);
#endif
#define YX_FRONT gl_FrontFacing
#include "surface_color.glsl"
}
