#pragma once
// Included inside namespace expedition. The authored trail, stair meshes and
// distance milestones stay intact. Only the virtual camera base is smoothed.
struct Trail {float x,y,z,d,left,right;};
inline constexpr Trail trail[]={
#include "trail.inc"
};
constexpr float length=trail[std::size(trail)-1].d;

inline Point3 path(float d,float side=0,float radius=1.5f){
    d=std::clamp(d,0.f,length);
    const auto* first=std::begin(trail);
    const auto* last=std::end(trail)-1;
    const auto* b=std::upper_bound(first+1,last,d,
        [](float m,const Trail& t){return m<t.d;});
    auto value=[side](const Trail& t){
        float crossfall=(side<0?t.left:t.right)-t.y;
        return Point3{t.x,t.y+std::abs(side)/.84f*crossfall,t.z};
    };
    auto slope=[&](const Trail* q){
        return (value(q[1])-value(*q))*(1.f/(q[1].d-q->d));
    };

    // Integrate the polyline against a compact biweight kernel in route
    // metres. Each bend is a change in slope times a positive-part ramp.
    // The polynomial below gives the exact correction to that ramp and the
    // derivative gives a continuous lateral direction, even on tight turns.
    Point3 tangent=slope(b-1);
    Point3 offset=tangent*(d-b[-1].d);
    auto roundBend=[&](float delta,Point3 bend){
        float x=std::abs(delta)/radius;
        if(x>=1.f)return;
        float w=1-x,w3=w*w*w;
        offset=offset+bend*(radius*w3*w*(x*x+4*x+5)/32);
        if(side!=0)tangent=tangent+bend*((delta<0?1.f:-1.f)*w3*(3*x*x+9*x+8)/16);
    };
    const auto* q=b;
    while(q>first+1 && d-q[-1].d<radius)--q;
    for(;q<last && q->d-d<radius;++q){
        Point3 bend=slope(q)-slope(q-1);
        roundBend(d-q->d,bend);
        // Reflect around the end points so the landing and altar remain exact.
        if(d<radius)roundBend(d+q->d,bend*(-1.f));
        if(length-d<radius)roundBend((d-length)+(q->d-length),bend*(-1.f));
    }
    if(side!=0){
        float scale=side/std::max(.001f,std::hypot(tangent.x,tangent.z));
        offset=offset+Point3{-tangent.z*scale,0,tangent.x*scale};
    }
    offset.y+=1.66f;
    return value(b[-1])+offset;
}
