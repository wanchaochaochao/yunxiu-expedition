#version 450
#extension GL_EXT_multiview : require
#extension GL_EXT_nonuniform_qualifier : require
#extension GL_EXT_control_flow_attributes : require
#extension GL_GOOGLE_include_directive : require
#include "daylight.glsl"
#include "water.glsl"
#include "temple.glsl"
precision highp float;
precision highp int;

struct Node {vec3 center;uint kind;vec3 extent;uint owner;uvec4 range;};
struct Draw {vec4 x,y,z,base,emit;uvec4 meta,params;};
layout(input_attachment_index=0,set=0,binding=0) uniform usubpassInput visibility;
layout(std430,set=0,binding=1) readonly buffer Nodes {Node nodes[];};
layout(std430,set=0,binding=2) readonly buffer Draws {Draw draws[];};
layout(std430,set=0,binding=3) readonly buffer Indices {uint indices[];};
layout(std430,set=0,binding=4) readonly buffer Vertices {uvec2 packedVertices[];};
layout(set=0,binding=5) uniform sampler2D maps[4096];
layout(set=0,binding=6) uniform samplerCube environmentMap;
layout(std430,set=0,binding=7) readonly buffer Config {
    mat4 clip[2]; mat4 prev[2]; vec4 eyeFocal; vec4 info;
} cfg;
layout(set=1,binding=1) uniform sampler2DShadow shadow;
layout(std430,set=1,binding=2) readonly buffer SecondaryUV {vec2 uv1[];};
layout(constant_id=1) const bool encode=false;
layout(constant_id=3) const bool outsideTemple=false;
const uint materialClass=0u;
const bool cutout=false;
layout(location=0) out mediump vec4 result;
layout(location=0) noperspective in vec2 rasterNdc;
vec3 world;
uvec3 surface;
#include "lighting.glsl"

// Solve homogeneous edge equations without dividing by individual clip w.
// This also handles a clipped triangle whose third vertex is behind the eye.
vec3 normalizedWeights(vec3 h){
    float sum=h.x+h.y+h.z;
    return abs(sum)>1e-24 ? h/sum : vec3(1.,0.,0.);
}
void main(){
    // On PICO B3110 with eye-tracked density, gl_FragCoord diverges from
    // the visibility sample by hundreds of pixels on some right-eye tiles.
    // Use the same interpolant for barycentrics, stride and quad parity.
    // Measure before discard and round out subpixel interpolation noise.
    vec2 pixel=(1.+rasterNdc)*(.5*cfg.info.zw);
    vec2 stepPx=max(vec2(1.),round(abs(vec2(dFdx(pixel.x),dFdy(pixel.y)))));
    uint id=subpassLoad(visibility).r;
    if(id==0xffffffffu)discard;
    uint leaf=id>>10;
    Draw draw=draws[nodes[leaf].owner];
    uvec3 range=nodes[leaf].range.xyz;
    uint tri=range.x+((id>>1)&511u)*3u;
    uint flags=draw.meta.w;
    surface=draw.params.xyz;
    mat3 normalMatrix=transpose(mat3(cross(draw.y.xyz,draw.z.xyz),
                                    cross(draw.z.xyz,draw.x.xyz),
                                    cross(draw.x.xyz,draw.y.xyz)));
    mat3 positions,normals;
    mat3x2 tex;
    uvec3 vertices,packedNormal,packedTint;
    vec3 cx,cy,cw;
    mat4 clip=cfg.clip[gl_ViewIndex];
    // YVR1: three aligned 8-byte loads per 24-byte vertex. Keep packed
    // attributes until needed instead of keeping all interpolants live.
    vec2 offset=waterUV((flags>>8)&255u,vec2(0.),eyeTime.w);
    [[unroll]] for(uint i=0u;i<3u;i++){
        vertices[i]=range.z+indices[tri+i];
        uint j=3u*vertices[i];
        uvec2 xy=packedVertices[j];
        uvec2 zn=packedVertices[j+1u];
        uvec2 tc=packedVertices[j+2u];
        vec4 p=vec4(uintBitsToFloat(uvec3(xy,zn.x)),1.);
        positions[i]=vec3(dot(p,draw.x),dot(p,draw.y),dot(p,draw.z));
        vec4 cp=clip*vec4(positions[i],1.);
        cx[i]=cp.x;cy[i]=cp.y;cw[i]=cp.w;
        packedNormal[i]=zn.y;
        tex[i]=unpackHalf2x16(tc.x)+offset;
        packedTint[i]=tc.y;
    }

    // Evaluate both neighbours on this same triangle, using the signed
    // adjacent lane of the quad. The cross products are affine in x and y.
    vec2 pixelSize=2./cfg.info.zw;
    vec2 dir=1.-2.*mod(floor(pixel/stepPx),2.);
    vec2 delta=dir*stepPx*pixelSize;
    vec3 x=cx-rasterNdc.x*cw,y=cy-rasterNdc.y*cw;
    vec3 h=cross(x,y);
    vec3 w=normalizedWeights(h);
    vec3 wx=normalizedWeights(h-delta.x*cross(cw,y));
    vec3 wy=normalizedWeights(h-delta.y*cross(x,cw));
    vec2 bx=(wx.yz-w.yz)*dir.x,by=(wy.yz-w.yz)*dir.y;
    mat2x3 edges=mat2x3(positions[1]-positions[0],positions[2]-positions[0]);
    mat2 uvEdges=mat2(tex[1]-tex[0],tex[2]-tex[0]);
    vec3 dx=edges*bx,dy=edges*by;
    vec2 du=uvEdges*bx,dv=uvEdges*by;
    world=positions[0]+edges*w.yz;
    vec2 uv=tex[0]+uvEdges*w.yz;
    uint slot=4u*draw.meta.x;
    mediump vec4 texel=textureGrad(maps[nonuniformEXT(slot)],uv,du,dv);

    // Only meshes with a separate TEXCOORD_1 stream need a second set
    // of edge equations. Other materials share the primary gradients.
    vec2 secondaryUV=uv,su=du,sv=dv;
    if((surface.z&0x40000000u)!=0u){
        uvec3 k=vertices+draw.params.w;
        vec2 st=uv1[k.x];
        mat2 extraEdges=mat2(uv1[k.y]-st,uv1[k.z]-st);
        secondaryUV=st+extraEdges*w.yz;
        su=extraEdges*bx;
        sv=extraEdges*by;
    }

    mat3x4 tints;
    [[unroll]] for(uint i=0u;i<3u;i++){
        normals[i]=unitVector(normalMatrix*unpackSnorm4x8(packedNormal[i]).xyz);
        tints[i]=unpackUnorm4x8(packedTint[i]);
    }
    vec3 geom=unitVector(normals*w);
    vec3 slope=max(abs(unitVector(normals*wx)-geom),abs(unitVector(normals*wy)-geom));
    mediump vec4 emit=draw.emit;
    mediump vec4 color=draw.base*(tints*w);
#define normalRough maps[nonuniformEXT(slot+1u)]
#define dataMap maps[nonuniformEXT(slot+2u)]
#define emissive maps[nonuniformEXT(slot+3u)]
#define YX_FRONT ((id&1u)==0u)
#include "surface_color.glsl"
}
