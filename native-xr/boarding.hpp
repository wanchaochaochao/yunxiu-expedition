#pragma once
#include "game_frame.hpp"
#include <algorithm>
#include <cmath>

// R19 reset pose: the 07 threshold, outward normal and first pair of stanchions.
// Rotate the docked machine once so the normal coincides with world +Z.
namespace boarding {
constexpr float sn=.4472135955f, cs=.894427191f, yaw=.463647609f;
constexpr float x=3.056f*cs-7.052f*sn, z=3.056f*sn+7.052f*cs;
constexpr float level=44.14f, lip=1.38f, halfGap=.556f, hand=1.075f;
constexpr int steps=32;
constexpr float rise=.16f, run=.36f, top=3.f, bottom=top+steps*run;
constexpr float liftLevel=level-steps*rise, start=17.2f, liftZ=z+start;
constexpr float seatX=x, seatY=level+1.19f, seatZ=z-5.36f;
// Midpoint of R19's left and right signal lenses in the rest pose. The
// optical feed follows the chassis, never the roll of an animated head.
constexpr float sensorHeight=57.2f, sensorForward=3.55f;
inline Point3 sensor(Point3 base,float heading){
    return {base.x-std::sin(heading)*sensorForward,base.y+sensorHeight,
            base.z-std::cos(heading)*sensorForward};
}
// The first solid backing plate sits 176 mm behind the 07 sill. Place the
// aperture just ahead of it. During egress the docked chassis faces -Z.
constexpr float openingZ=z-.16f, openingY=level+1.08f;
constexpr float halfWidth=.554f,halfHeight=1.04f;
using Portal=std::array<float,16>;
inline Portal portal(const GameFrame& f){
    if(f.hatch<=0)return {};
    const float sign=f.chapter==Chapter::Tower?1.f:-1.f;
    const Point3 center{f.mech.x+x*sign,f.mech.y+openingY,f.mech.z+openingZ*sign};
    Portal data{0,0,0,0, 0,0,0,0, center.x,center.y,center.z,sign, halfWidth,halfHeight,0,0};
    for(int i=0;i<2;++i){
        const auto& p=f.pupils[i];
        data[4*i]=p.x-center.x;
        data[4*i+1]=p.y-center.y;
        data[4*i+2]=(p.z-center.z)*sign;
    }
    return data;
}
// Metres along the centreline, starting just inside the open hatch.
struct AislePoint { float metres,x,z,dx,dz; };
constexpr float aisleLength=6.55f;
constexpr AislePoint aisle[]={
    {0,0,4.82f,0,-1},{3.12f,0,1.70f,0,-1},
    {4.35f,.78f,.80f,.31f,-.95f},{5.51f,.83f,-.35f,-.28f,-.96f},
    {6.07f,.48f,-.78f,-.96f,-.24f},{aisleLength,0,-.74f,-1,0}
};
// Keep the walkway level while rounding the right armrest. The tangent
// controls the feet only. Head orientation stays entirely with the wearer.
inline AislePoint alongAisle(float s){
    s=std::clamp(s,0.f,aisleLength);
    const auto* a=aisle;
    while((a+1)->metres<s)++a;
    const auto& b=a[1];
    float h=b.metres-a->metres,u=(s-a->metres)/h,v=1-u;
    float k=u*u*(3-2*u),d=h*u*v;
    return {s,a->x+(b.x-a->x)*k+d*(v*a->dx-u*b.dx),
              a->z+(b.z-a->z)*k+d*(v*a->dz-u*b.dz),0,0};
}
constexpr float fieldZ=-144.f; // 07 exercise apron, shared with the launch path
constexpr float duration=20.8f;
constexpr float seated=duration+1.65f, sealed=duration+2.90f;
constexpr float linkStart=duration+3.60f, ready=duration+7.65f;
// The end-of-training clearance, voice, HUD and automatic launch use one
// pausable mission clock. The three numbers are exactly one second apart.
constexpr float clearance=ready+.45f, countdown=clearance+4.5f, fire=countdown+3.f;
constexpr float ascent=36.f, orbit=10.f;
inline bool physicalCabin(const GameFrame& f){
    return f.cockpit && f.chapter==Chapter::Tower && f.time<linkStart;
}
inline float integral(float t){return t*t*t*(1-.5f*t);}
inline float travel(float t,float span,float ramp){
    t=std::clamp(t,0.f,span);
    float remaining=span-t;
    if(t<ramp)return ramp*integral(t/ramp)/(span-ramp);
    if(remaining<ramp)return 1-ramp*integral(remaining/ramp)/(span-ramp);
    return (t-.5f*ramp)/(span-ramp);
}
inline float lift(float t){return liftLevel*travel(t-.55f,7.85f,1.75f);}
inline float distance(float t){return start-(start+.54f)*travel(t-8.15f,12.4f,1.1f);}
inline float ramp(float d){
    constexpr float radius=.72f;
    if(d>=radius)return d;
    if(d<=-radius)return 0;
    return 2*radius*integral((d+radius)/(2*radius));
}
inline float floorAt(float t){
    float w=distance(t);
    return lift(t)+(rise/run)*(ramp(bottom-w)-ramp(top-w));
}
}
