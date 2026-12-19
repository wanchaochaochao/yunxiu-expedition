#pragma once
#include "../boarding.hpp"
#include <cmath>
#include <vector>
#include <titan/mesh.hpp>
#include <titan/actor.hpp>

// R19 holds RIFT in both hands. Rotate the entire grip about the line through
// both shoulder joints, preserving every hand/blade and shoulder attachment.
// Supply a fresh copy of Actor::matrices(), before applying the stage transform.
inline void lowerBoardingGrip(float* palette, const titan::Actor& actor, float amount) {
    if (amount == 0.f || actor.matrixCount() != 73) return;
    const float* left = actor.joint("upper_arm_L");
    const float* right = actor.joint("upper_arm_R");
    if (!left || !right) return;
    const auto* p = left + 12;
    float x=p[0]-right[12], y=p[1]-right[13], z=p[2]-right[14];
    const float invLen = 1.f / std::sqrt(x*x+y*y+z*z);
    x *= invLen; y *= invLen; z *= invLen;
    const float angle = 0.2443460953f * amount; // +1 lowers by 14°, negative presents the blade
    const float c=std::cos(angle), s=std::sin(angle);
    for (int j=11; j<=72; ++j) {
        if (!(j<=30 || (j>=33 && j<=52) || j==72)) continue;
        for (int k=0; k<4; ++k) {
            float* v = palette + j*16 + 4*k;
            const float w=v[3], a=v[0]-p[0]*w, b=v[1]-p[1]*w, d=v[2]-p[2]*w;
            const float h = (1.f-c)*(x*a+y*b+z*d);
            v[0] = p[0]*w+c*a+s*(y*d-z*b)+x*h;
            v[1] = p[1]*w+c*b+s*(z*a-x*d)+y*h;
            v[2] = p[2]*w+c*d+s*(x*b-y*a)+z*h;
        }
    }
}

// R19's hatch is rigidly skinned to chest 3. Give its original complete
// triangles one palette entry, retaining all source vertices, UVs and paint.
namespace hatch07 {
constexpr int chest=3, hinge=73;
inline bool bind(titan::Mesh& mesh,const titan::Actor& actor){
    if(mesh.jointCount!=hinge || actor.matrixCount()!=hinge)return false;
    const float* m=actor.matrices()+chest*16;
    std::vector<uint8_t> leaf(mesh.vertices.size());
    for(size_t i=0;i<leaf.size();++i){
        auto& v=mesh.vertices[i];
        if(v.joints[0]!=chest)continue;
        auto coord=[&](int j){
            return m[j]*v.position[0]+m[j+4]*v.position[1]+m[j+8]*v.position[2]+m[j+12];
        };
        float x=coord(0)-3.06f,y=coord(1),z=coord(2)-7.05f;
        float u=x*boarding::cs-z*boarding::sn,w=x*boarding::sn+z*boarding::cs;
        leaf[i]=u>-.71f && u<.65f && y>44.155f && y<46.35f && w>-.215f && w<.033f;
    }
    size_t whole=0;
    for(size_t i=0;i+2<mesh.indices.size();i+=3){
        int n=leaf[mesh.indices[i]]+leaf[mesh.indices[i+1]]+leaf[mesh.indices[i+2]];
        if(n==3)++whole;
        else if(n!=0)return false;
    }
    if(whole!=616)return false;
    for(size_t i=0;i<leaf.size();++i)
        if(leaf[i])mesh.vertices[i].joints[0]=hinge;
    mesh.jointCount=hinge+1;
    return true;
}
inline void pose(float* palette,float fraction){
    const float* m=palette+16*chest;
    float* out=palette+16*hinge;
    if(fraction<=0){std::copy_n(m,16,out);return;}
    constexpr float px=3.06f-.644469f*boarding::cs-.085973f*boarding::sn;
    constexpr float pz=7.05f+.644469f*boarding::sn-.085973f*boarding::cs;
    float angle=-1.553343f*fraction,c=std::cos(angle),s=std::sin(angle);
    for(int i=0;i<16;i+=4){
        float w=m[i+3],x=m[i]-px*w,z=m[i+2]-pz*w;
        out[i]=c*x+s*z+px*w;
        out[i+1]=m[i+1];
        out[i+2]=c*z-s*x+pz*w;
        out[i+3]=w;
    }
}
}
