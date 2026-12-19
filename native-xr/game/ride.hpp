// Inside expedition, in world metres. Preserve the duel's authored world
// coordinates. The return to the gate starts only once the duel is over.
// The western berth looks up the imperial stairs. Raise the hull above
// the incense rails while keeping RIFT clear of the ridge to the west.
constexpr Point3 parking{-148,140,-114};
constexpr Point3 sill=parking+Point3{-boarding::x,boarding::level+1.60f,-boarding::z};
// The rider stands 14 of 32 model units from the pommel. Keep the same
// 17 cm gap between the pommel and platform when the blade rises to board.
constexpr Point3 ledge=sill-Point3{0,0,boarding::lip+.17f+4.f*14/32};
constexpr float gateLift=1.5f,cruise=8.2f,glideTime=19,gateTime=7.5f,dockTime=8.25f;
constexpr Point3 landing{trail[0].x,trail[0].y+1.66f+gateLift,trail[0].z};
constexpr Point3 airborne{-30,137,-154}, approachSpeed{8.776f,-6.852f,-2.349f};

// Tangents are velocities, so both sides of each join have the same speed.
inline Point3 arc(Point3 start,Point3 end,Point3 v0,Point3 v1,float t,float seconds){
    const float u=clamp(t/seconds),v=1-u;
    return mix(start,end,ease(u))+(v0*v-v1*u)*(u*v*seconds);
}
inline Point3 arcVelocity(Point3 start,Point3 end,Point3 v0,Point3 v1,float t,float seconds){
    const float u=clamp(t/seconds),v=1-u;
    return (end-start)*(6*u*v/seconds)+v0*(v*(1-3*u))+v1*(u*(3*u-2));
}
inline float flightYaw(){return yawTo({},approachSpeed);}

// A clamped spline leads straight out of 07, rounds the western gatehouse,
// then aligns with the stairs. Shared tangents in metres/sec keep both the
// rider's heading and the blade on the path, including the Flight handoff.
struct Departure {
    Point3 p,v;
};
inline Departure departure(float t){
    constexpr Departure knots[]={
        {ledge,{0,0,-3}},
        {{-136,186,-143},{4.196f,-.122f,-2.060f}},
        {{-94,176,-148},{10.007f,-4.381f,-.273f}},
        {airborne,approachSpeed}
    };
    // Accelerate from rest over two seconds. At zero speed use the limiting
    // tangent so there is never a one-frame change of heading on departure.
    const float clock=t<2?t*t*.25f:t-1;
    const int i=std::clamp(int(clock/6),0,2);
    const auto &a=knots[i],&b=knots[i+1];
    return {arc(a.p,b.p,a.v,b.v,clock-6*i,6),
            arcVelocity(a.p,b.p,a.v,b.v,clock-6*i,6)};
}
inline Point3 leaving(float t){return departure(t).p;}
inline float leavingYaw(float t){return yawTo({},departure(t).v);}
struct GateApproach {
    Point3 start=airborne,velocity=approachSpeed;
    float seconds=gateTime,elapsed=0,yaw=flightYaw();
    void resume(Point3 at,float facing){
        start=at;velocity={};elapsed=0;yaw=facing;
        seconds=std::max({1.f,norm(at-landing)/13.f,std::abs(facing)/1.05f});
    }
    Point3 position()const{
        // Limit the final tangent when taking over very near the gate.
        const float speed=std::min(cruise,2*std::max(0.f,start.z-landing.z)/seconds);
        return arc(start,landing,velocity,{0,0,-speed},elapsed,seconds);
    }
    float facing()const{
        // A manual takeover can leave the pilot facing anywhere. Rejoin
        // smoothly from their heading instead of snapping to a new tangent.
        if(velocity.x==0)return yaw*(1-ease(elapsed/seconds));
        return yawTo({},arcVelocity(start,landing,velocity,{0,0,-cruise},elapsed,seconds));
    }
};

// Stay above the existing centreline, including the bends under the covered
// gallery. Smooth across multiple treads and raise just the blade on slopes.
inline Point3 ridePath(float d,float side=0){
    auto p=path(d,side,3.5f);
    const float open=ease((d-250)/25)*(1-ease((d-677)/22));
    const float temple=ease((d-697)/25);
    p.y+=gateLift+.68f*open-.84f*temple;
    return p;
}
inline float routeSpeed(float d){
    // Slow before each tight turn and then ease into a hover at the altar.
    auto a=path(d)-path(d-9),b=path(d+9)-path(d);
    const float product=std::hypot(a.x,a.z)*std::hypot(b.x,b.z);
    const float bend=product<.001f?0.f:1-clamp((a.x*b.x+a.z*b.z)/product);
    const float speed=cruise-3*ease((d-654)/10)-1.8f*ease((d-696)/8);
    const float brake=std::sqrt(std::max(0.f,length-d)*2.7f);
    return std::min(speed*(1-.46f*bend),std::max(.18f,brake));
}
