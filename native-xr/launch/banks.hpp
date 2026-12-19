#pragma once
#include "valley.hpp"
#include <array>
#include <stdexcept>

// Fixed locations in the approach frame. Each bank uses one of eight
// pre-integrated 3D cloud volumes. The eye pair shares one sort and basis.
namespace banks {
using namespace launch_yard;
struct Field {
    static constexpr unsigned capacity=384;
    std::vector<Vertex> cells;
    Field(){
        unsigned seed=72;
        auto r=[&](){return valley::sample(++seed,42);};
        auto add=[&](float x,float y,float z,float width,float height,int variant,float density){
            cells.push_back({{x,y,z},{width,height,density},uint32_t(variant)});
        };
        // The distant cumulus sit above a continuous layer of lower clouds.
        for(int j=0;j<42;j++){
            float a=j*2.399963f, radius=830+1430*r(),w=550+r()*1070;
            float x=radius*std::cos(a),z=radius*std::sin(a)-250;
            if(z>570 && std::abs(x)<880)continue;
            add(x,-165+r()*275,z,w,w*(.48f+r()*.39f),4+j%4,.88f);
        }
        // Staggered banks along the flight corridor. Keep the pilot sight
        // line clear at every approach altitude and throughout the chase.
        for(int j=0;j<55;j++){
            float z=-1290+2210*r(),x=(j&1?1:-1)*(290+630*r());
            float w=310+620*r();
            add(x,-115+114*r(),z,w,w*(.30f+.29f*r()),j%8,.88f);
        }
        // Smaller cloud tops create fast parallax below the blade.
        for(int j=0;j<145;j++){
            float x=r()*840-420,z=-890+1460*r();
            float w=94+224*r(),h=w*(.38f+.32f*r());
            add(x,-.27f*h-22-36*r(),z,w,h,j%8,.92f);
        }
        if(cells.size()>capacity)throw std::runtime_error("Cloud bank capacity exceeded");
    }
    unsigned prepare(const GameFrame& f,const valley::Patch& patch,float clock,Vertex* out) const{
        struct Key {float dist;Vertex cell;};
        std::array<Key,capacity> keys;
        unsigned n=0;
        for(auto v:cells){
            auto& p=v.point;
            float w=v.normal.x,h=v.normal.y;
            // Advect in world metres along a gentle crosswind. No camera-
            // locked scrolling, even in the overhead third-person view.
            p.x+=clock*(1.02f+.58f*v.normal.y/400);
            p.y+=std::sin(.19f*clock+p.z*.052f)*2.3f;
            V center=patch.point(p);
            V half{w*.51f,h*.51f,w*.51f};
            if(patch.bend>0){
                float r=.51f*std::sqrt(w*w+h*h);
                half={r,r,r};
            }
            if(!valley::visible(f,center,half*(-1),half))continue;
            V d=center-f.eye;
            float r2=d.x*d.x+d.y*d.y+d.z*d.z;
            float distance=std::sqrt(r2);
            v.normal.z*=valley::smooth(.20f*w,.53f*w,distance)*
                          (1-valley::smooth(5700,10200,distance));
            if(v.normal.z>.002f)keys[n++]={r2,v};
        }
        std::sort(keys.begin(),keys.begin()+n,[](auto& a,auto& b){return a.dist>b.dist;});
        for(unsigned j=0;j<n;j++)out[j]=keys[j].cell;
        return n;
    }
};
}
