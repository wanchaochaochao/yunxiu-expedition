#pragma once
#include "../game_frame.hpp"
#include <array>
#include <cmath>

namespace pilot_r19 {
// RIFT is rigid and 32 model units long. Its blade runs along -Y and
// its broad face is normal to +X. Keep the original mirrored winding.
// Stand on the broad section at (0.797, -14, 0.7) in the original mesh.
inline std::array<float,16> rideMatrix(const GameFrame& f) {
    constexpr float k=4.f/32;
    constexpr float x=.797f,y=-14,z=.7f;
    const float s=k*std::sin(f.bladeYaw),c=k*std::cos(f.bladeYaw);
    const float u=std::sin(f.bladePitch),v=std::cos(f.bladePitch);
    const float back=x*u+y*v;
    return {-s*u,k*v,-c*u,0, -s*v,-k*u,-c*v,0, c,0,-s,0,
            f.blade.x+back*s-z*c, f.blade.y-k*(x*v-y*u), f.blade.z+back*c+z*s,1};
}

// The held RIFT reaches 87 m from the parked hull centre. Allow extra
// room for idle movement. Never use a far cut or the hull to cull the ride.
inline bool parkedVisible(const GameFrame& f) {
    if(f.chapter<Chapter::Glide)return true;
    constexpr float radius=100;
    for(int eye=0;eye<2;++eye){
        const auto* m=f.vp+16*eye;
        bool outside=false;
        // Clip W +/- X, W +/- Y and W - Z (infinite reverse-Z).
        for(int i=0;i<5;++i){
            const float sign=i==0 || i==2?1.f:-1.f;
            auto plane=[&](int col){return m[4*col+3]+sign*m[4*col+i/2];};
            const float x=plane(0),y=plane(1),z=plane(2);
            const float d=x*f.mech.x+y*(f.mech.y+30)+z*f.mech.z+plane(3);
            if(d<0 && d*d>radius*radius*(x*x+y*y+z*z)){
                outside=true;
                break;
            }
        }
        if(!outside)return true;
    }
    return false;
}
}
