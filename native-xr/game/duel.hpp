#pragma once
#include "runway.hpp"
#include <algorithm>
#include <array>
#include <cmath>

// Native time/space contract for gundam-webxr/battle/combat.js.
// The cloud banks, the sampled skeletons and the effects all use the same metre
// coordinates. The expedition faces -Z, a half turn from the original scene.
namespace duel {
inline constexpr float duration=35,contact=7.6f,cutoff=27.78f;
inline constexpr Point3 origin{-155,108,700};
inline constexpr Point3 world(Point3 js){
    return {origin.x-js.x,origin.y+js.y,origin.z-js.z};
}
inline constexpr Point3 finish{origin.x+runway::finish.x,origin.y,
                                origin.z+(runway::finish.z-runway::start.z)};
inline constexpr float impact(unsigned i){return 5.35f+2.45f*i/19;}
inline constexpr auto targets=[]{
    std::array<Point3,20> bursts{};
    uint32_t seed=731;
    auto random=[&](){seed=seed*1664525u+1013904223u;return seed/4294967296.;};
    for(size_t i=0;i<bursts.size();++i)
        bursts[i]={float((i%2?1:-1)*(66+random()*102)),
                      float(-12+random()*93),float(153-i*16.5+random()*22)};
    return bursts;
}();

struct Cut {float time,distance,strength,side;};
inline constexpr Cut cuts[]={
    {13.92f,16,1,-1},{15.48f,15,1,1},{16.90f,15,1.14f,-1},
    {18.82f,17,.88f,1},{19.46f,16,1.24f,-1},{20.52f,16,1,1},
    {21.64f,15,.72f,-1},{22.24f,18,1.18f,1},{24.89f,23,1.06f,-1},
    {26.54f,17,1.5f,1}
};
inline constexpr float guards[]={8.38f,8.72f,9.11f};

inline float smooth(float t,float a,float b) {
    const float u=std::clamp((t-a)/(b-a),0.f,1.f);
    return u*u*(3-2*u);
}
inline float window(float t,float a,float b,float c){
    return smooth(t,a,b)*(1-smooth(t,b,c));
}
inline float pulse(float t,float a,float length){return window(t,a,a+.11f,a+length);}
inline float airborne(float t){return std::pow(std::clamp((contact-t)/1.4f,0.f,1.f),1.24f);}
inline Point3 hero(float t){
    if(t<contact){const float air=airborne(t);return world({0,215*air,-56*air});}
    if(t<10)return origin;
    auto p=runway::position(t-10);
    return {origin.x+p.x,origin.y+p.y,origin.z+(p.z-runway::start.z)};
}

struct Response {float recoil=0,twist=0,echo=0,fall=0,collapse=0;};
inline Response response(float t){
    Response r;
    for(auto c:cuts){
        if(t<c.time || t>c.time+1)continue;
        const float push=c.strength*pulse(t,c.time,.76f);
        r.recoil+=push;
        r.twist+=push*c.side;
        r.echo+=c.strength*pulse(t,c.time+.045f,.82f);
    }
    r.fall=smooth(t,26.63f,27.44f);
    r.collapse=smooth(t,27.4f,cutoff);
    return r;
}
inline float yaw(float t){
    return .29f*window(t,17.4f,18.43f,19.6f)-.33f*window(t,20.5f,21.94f,22.93f)
          +.48f*window(t,23.25f,24.83f,26.53f)-.12f*response(t).twist;
}
inline Point3 boss(float t){
    struct Key {float t,x,y,z;};
    static constexpr Key retreats[]={
        {0,0,98,220},{2.66f,0,0,220},{13.92f,0,0,220},
        {14.43f,-9,4,238},{15.48f,-3,0,239},{15.98f,8,2,261},{16.9f,4,0,265},
        {17.79f,-6,6,303},{18.84f,8,8,305},{19.46f,38,0,319},
        {19.98f,43,2,348},{20.52f,42,0,351},{21.21f,36,4,377},
        {21.63f,22,1,382},{22.22f,15,0,396},{22.99f,-16,1,437},
        {24.18f,-9,6,460},{24.91f,8,18,468},{25.64f,6,8,506},
        {26.54f,6,1,508},{27.22f,10,0,551},{27.9f,10,-9,561}
    };
    size_t i=1;
    while(i+1<std::size(retreats) && t>retreats[i].t)++i;
    const auto a=retreats[i-1],b=retreats[i];
    const float u=smooth(t,a.t,b.t);
    auto r=response(t);
    return world({a.x+u*(b.x-a.x),a.y+u*(b.y-a.y)+1.65f*r.recoil+47*r.collapse,
                  a.z+u*(b.z-a.z)+3.2f*r.recoil});
}
} // namespace duel
