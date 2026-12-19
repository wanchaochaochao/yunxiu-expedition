#pragma once
#include "yard.hpp"

// A forest clearing in a continuous cloud deck. All distances are metres
// relative to the aerial encounter, with the approach along positive Z.
namespace valley {
using namespace launch_yard;
inline float smooth(float lo,float hi,float a){
    const float u=std::clamp((a-lo)/(hi-lo),0.f,1.f);
    return u*u*(3-2*u);
}
inline float sample(int i,int j){
    uint32_t n=uint32_t(i)*0xab31f129u+uint32_t(j)*0x9137a34bu;
    n=(n^(n>>16))*0x7feb352du;
    n=(n^(n>>15))*0x846ca68bu;
    return float((n^(n>>16))>>8)*(1.f/16777216.f);
}
inline float noise(float x,float z){
    int i=int(std::floor(x)),j=int(std::floor(z));
    float a=smooth(0,1,x-i),b=smooth(0,1,z-j);
    return (sample(i,j)*(1-a)+sample(i+1,j)*a)*(1-b)
          +(sample(i,j+1)*(1-a)+sample(i+1,j+1)*a)*b;
}
inline float forestHeight(float x,float z){
    // Continue the surrounding ground and its small variations across the clearing.
    return -172.f+6.f*noise(.009f*x,.009f*z);
}
inline float cloudLayer(float x,float z,float& y){
    float a=noise(.0042f*x,.0042f*z);
    float b=noise(.012f*x,.012f*z);
    float c=noise(.027f*x,.027f*z);
    float deck=-214+50*a+32*b+18*c;
    float fringe=150*(a-.5f)+48*(b-.5f);
    float opening=smooth(465,1260,z+fringe)*(1-smooth(8700,12100,z+fringe))*
                  (1-smooth(680,1720,std::abs(x)+fringe*3));
    float cover=1-opening;
    y=opening>0 ? forestHeight(x,z)*opening+deck*cover : deck;
    return cover;
}

// Test the two asymmetric projections independently. The infinite reverse-Z
// projection has four side planes and w >= z at the near plane.
inline bool visible(const GameFrame& f,V origin,V lo,V hi){
    lo=lo+origin;hi=hi+origin;
    for(int eye=0;eye<2;++eye){
        const float* m=f.vp+16*eye;
        bool outside=false;
        for(int p=0;p<5;++p){
            const float sign=(p&1 || p==4)?-1.f:1.f;
            auto coeff=[&](int col){return m[4*col+3]+sign*m[4*col+p/2];};
            float x=coeff(0),y=coeff(1),z=coeff(2);
            float support=x*(x<0?lo.x:hi.x)+y*(y<0?lo.y:hi.y)+z*(z<0?lo.z:hi.z);
            if(support+coeff(3)<-.1f){outside=true;break;}
        }
        if(!outside)return true;
    }
    return false;
}
// Same projection as surfacePosition in approach.glsl. Test tile centres
// only, keeping a conservative radius independent of the local slope.
struct Patch {
    V origin,up;
    float radius,downrange,height,bend;
    V point(V p)const{
        if(bend<=0)return origin+p;
        float a=p.x/radius,b=(p.z-downrange)/radius;
        float r=radius+185+p.y,l=r*std::cos(a);
        V back{0,-up.z,up.y};
        V q=V{r*std::sin(a),0,0}+up*(l*std::cos(b)-(radius+185+height))+back*(l*std::sin(b));
        return origin+p+(q+V{0,height,downrange}-p)*bend;
    }
    bool inView(const GameFrame& f,V lo,V hi)const{
        if(bend<=0)return visible(f,origin,lo,hi);
        V c=point((lo+hi)*.5f),h=(hi-lo)*.5f,d=c-f.eye;
        // These geographic arc lengths bound the chord lengths. Allow
        // another 1% for relief above sea level and shader precision.
        float r=1.01f*std::sqrt(h.x*h.x+h.y*h.y+h.z*h.z)+1;
        if(d.x*d.x+d.y*d.y+d.z*d.z>(26500+r)*(26500+r))return false;
        return visible(f,c,{-r,-r,-r},{r,r,r});
    }
};
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    struct Tile {V lo,hi;uint32_t first,count;};
    std::vector<Tile> tiles;
    Mesh(){
        std::vector<float> xs,zs;
        // Concentrate detail along the approach and around the landing zone.
        for(float x=0;x<31000;x+=std::max(14.f,.025f*x)) xs.push_back(x);
        std::vector<float> left;
        for(auto it=xs.rbegin();*it>0;++it)left.push_back(-*it);
        xs.insert(xs.begin(),left.begin(),left.end());
        // Continue the cloud deck past the encounter in a separate tile
        // range, so it can be removed on departure for the original map.
        for(int i=96;i>0;--i)zs.push_back(-694-18*i-1.2f*i*i);
        for(float z=-694;z<36000;z+=std::max(15.f,.0065f*z))zs.push_back(z);
        const unsigned w=unsigned(xs.size()),h=unsigned(zs.size());
        vertices.reserve(w*h);indices.reserve(w*h*6);
        for(float z:zs)for(float x:xs){
            float a;
            float vapor=cloudLayer(x,z,a);
            vertices.push_back({{x,a,z},{},uint32_t(vapor*255+.5f)});
        }
        // Estimate the geometric gradient once for the visible surface.
        for(unsigned j=0;j<h;j++)for(unsigned i=0;i<w;i++){
            const unsigned p=j*w+i;
            auto dx=vertices[p+(i+1<w)].point-vertices[p-(i>0)].point;
            auto dz=vertices[p+(j+1<h?w:0)].point-vertices[p-(j>0?w:0)].point;
            vertices[p].normal=unit(cross(dz,dx));
        }
        for(unsigned row=0;row+1<h;row+=24)for(unsigned col=0;col+1<w;col+=32){
            unsigned lastRow=std::min(h-1,row+24),lastCol=std::min(w-1,col+32);
            float y0=vertices[row*w+col].point.y;
            Tile tile{{xs[col],y0,zs[row]},{xs[lastCol],y0,zs[lastRow]},uint32_t(indices.size()),0};
            for(unsigned j=row;j<=lastRow;++j)for(unsigned i=col;i<=lastCol;++i){
                unsigned a=j*w+i;
                float y=vertices[a].point.y;
                tile.lo.y=std::min(tile.lo.y,y);
                tile.hi.y=std::max(tile.hi.y,y);
                if(j==lastRow || i==lastCol)continue;
                for(unsigned k:{a,a+w,a+1,a+1,a+w,a+w+1})indices.push_back(k);
            }
            tile.count=uint32_t(indices.size())-tile.first;
            tiles.push_back(tile);
        }
    }
};
}
