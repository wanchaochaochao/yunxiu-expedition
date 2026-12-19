#pragma once
#include "../game_frame.hpp"
#include "../boarding.hpp"
#include "animation/r18/tempest.hpp"
#include "animation/r18/tempest_steps.hpp"
#include <cmath>

// Tempest advances the skeleton itself in +Z. Its draw transform is a fixed
// half-turn at the apron, while the observer, light and instruments sample
// the very same path in world space. No per-frame root displacement is added.
namespace runway {
constexpr Point3 start{0,0,boarding::fieldZ};
constexpr float yaw=3.14159265358979323846f;
constexpr Point3 ground(double t) {
    const auto p=r18::tempestTravel(t);
    return {-float(p.x*r18::studyScale),0,start.z-float(p.z*r18::studyScale)};
}
constexpr Point3 finish=ground(r18::tempestDuration);

// Companion to the SDK's airborne() curve. Only the avatar rolls or spins.
// The two views share flight timing but never inherit those rotations.
struct Jump { double takeoff,landing,height; };
constexpr Jump jumps[]={{7.75,9.61,8.6},{11.15,13.,2.15},{14.3,16.68,31.5}};
inline Point3 position(double t) {
    auto p=ground(t);
    for(auto j:jumps)if(t>j.takeoff && t<j.landing){
        const double u=(t-j.takeoff)/(j.landing-j.takeoff);
        p.y=float(j.height*r18::studyScale*(1-std::pow(std::abs(2*u-1),2.45)));
    }
    return p;
}
inline float groundSpeed(double t) {
    constexpr double h=.0125;
    auto a=ground(t-h),b=ground(t+h);
    return float(std::hypot(b.x-a.x,b.z-a.z)/(2*h));
}
// A parallel camera dolly. Smooth the acceleration over the known path,
// not the rendered frames, so pausing or changing views cannot cause lag.
inline Point3 dolly(double t) {
    Point3 eye{-125,68,-104};
    for(int i=-4;i<=4;++i){
        const auto p=ground(t+.32*i);
        const float w=(5-std::abs(i))/25.f;
        eye.x+=.65f*w*p.x;
        eye.z+=w*p.z;
    }
    return eye;
}
}
