#pragma once
#include "bridge.hpp"
#include <algorithm>
#include <cmath>
#ifdef YX_OFFSCREEN
#include <cstdlib>
#include <cstdio>
#endif

struct V3 { float x,y,z; };

struct Camera {
    V3 eye{};
    // Like webxr.js, select lighting at the authored destination on arrival.
    // Turning or moving the tracked head alone must not change the sun.
    V3 lightFocus{};
    float vp[32]{}; // left, right; each a column-major GLSL mat4
    bool full=false;
    int pose=0;

    void step(const XrView *views, XrTime predicted, const FlightInput &input) {
        if (input.quality) full=!full;
        constexpr int count=sizeof(stops)/sizeof(stops[0]);
        if (pose<0 || pose>=count) pose=0;
        if (input.next) pose=(pose+1)%count;
        const V3 p[2]={position(views[0]),position(views[1])};
        const V3 head=mul(add(p[0],p[1]),.5f);
        // A canted display can have different orientations for the two eyes.
        // Only use the mean heading to steer. Each render view stays independent.
        const V3 back=add(rotate(views[0].pose.orientation,{0,0,1}),
                          rotate(views[1].pose.orientation,{0,0,1}));
        float heading=std::atan2(back.x,back.z);
        if (back.x*back.x+back.z*back.z<.001f) {
            const V3 right=add(rotate(views[0].pose.orientation,{1,0,0}),
                               rotate(views[1].pose.orientation,{1,0,0}));
            heading=std::atan2(-right.z,right.x);
        }
        if (current!=pose) {
            current=pose;
            auto stop=stops[pose];
#ifdef YX_OFFSCREEN
            // A test-only camera for inspecting animated details away from the tour stops.
            if(const char* value=std::getenv("YX_STOP")){
                Stop test{};
                if(std::sscanf(value,"%f,%f,%f,%f,%f",&test.eye.x,&test.eye.y,&test.eye.z,&test.tx,&test.tz)==5)
                    stop=test;
            }
#endif
            startEye=eye=stop.eye;
            lightFocus=target={stop.tx,eye.y,stop.tz};
            yaw=std::atan2(eye.x-stop.tx,eye.z-stop.tz)-heading;
            origin=eye;
            anchor=head;
        } else {
            // A tracking-space anchor avoids accumulating roundoff while standing.
            // Yaw changes pivot at the current binocular center, never the room origin.
            eye=add(origin,turn(sub(head,anchor),yaw));
            // Keep physical tracking uncapped. After a missed compositor slot,
            // avoid applying a large, stale stick-driven rotation all at once.
            float dt=std::clamp(float(predicted-last)*1.e-9f,0.f,1.f/30.f);
            float rx=minor(input.rx,input.ry), ry=minor(input.ry,input.rx);
            float lx=axis(input.lx), ly=axis(input.ly);
            if (rx || ry || lx || ly) {
                yaw=std::remainder(yaw-rx*1.25663706f*dt,6.28318531f);
                float travel=14.f*dt/std::max(1.f,std::hypot(lx,ly));
                eye=add(eye,turn({lx*travel,ry*9.f*dt,-ly*travel},yaw+heading));
                origin=eye;
                anchor=head;
                V3 delta=sub(eye,startEye);
                float t=std::min(std::sqrt(dot(delta,delta))/60.f,1.f);
                V3 candidate=add(target,mul(sub(eye,target),t*t*(3.f-2.f*t)));
                V3 change=sub(candidate,lightFocus);
                if(dot(change,change)>1.f)lightFocus=candidate;
            }
        }
        last=predicted;
        for (int i=0;i<2;++i)
            project(i,views[i],add(eye,turn(sub(p[i],head),yaw)));
    }

    // Each normalized plane is inward-facing. A sphere intersecting either eye
    // must survive, even if the center lies outside both projections.
    void direct(const XrView* views,V3 center,float worldYaw,V3 light,XrVector3f (&pupils)[2]){
        const auto head=mul(add(position(views[0]),position(views[1])),.5f);
        yaw=worldYaw;
        eye=center;
        // Do not chase the pilot with a new shadow atlas every frame.
        V3 delta=sub(light,lightFocus);
        if(dot(delta,delta)>144.f)lightFocus=light;
        for(int i=0;i<2;i++){
            V3 p=add(eye,turn(sub(position(views[i]),head),yaw));
            pupils[i]={p.x,p.y,p.z};
            project(i,views[i],p);
        }
    }
    bool visibleBox(V3 c,V3 e) const {
        for(const auto& eye:planes){
            bool outside=false;
            for(const auto& p:eye){
                const auto n=p.normal;
                float support=std::abs(n.x)*e.x+std::abs(n.y)*e.y+std::abs(n.z)*e.z;
                if(dot(n,c)+p.w < -support-.025f){outside=true; break;}
            }
            if(!outside)return true;
        }
        return false;
    }
    bool visible(V3 center,float radius) const {
        // A directed cockpit camera has no tour stop (current == -1),
        // but project() has already populated both frusta. Before the
        // first projection all zero planes conservatively pass every sphere.
        const float limit=-radius-.01f; // numerical guard at distant map coordinates
        for (const auto &frustum:planes) {
            bool outside=false;
            for (const auto &p:frustum)
                if (dot(p.normal,center)+p.w<limit) { outside=true; break; }
            if (!outside) return true;
        }
        return false;
    }

private:
    struct Stop { V3 eye; float tx,tz; };
    // 0 is the wide Taiwei view. 1..18 follow tools/test/angles.csv in order.
    // No photographic pitch offset: the physical horizon must remain level.
    inline static constexpr Stop stops[]={
        {{-175,252,-470},-215,-570},
        {{-84,208,-380},-125,-409}, {{-397,249,-521},-420,-554},
        {{-215,218.85f,-523},-215,-403}, {{-276,212,-684},-302,-830},
        {{-215,219.25f,-522.6f},-215,-558}, {{-215,223.95f,-542.9f},-215,-570.5f},
        {{-215,224,-615},-215,-552}, {{0,146,-37},0,-208},
        {{-309,224,-450},-286,-470}, {{158,240,-416},72,-634},
        {{360,255,-578},342,-687}, {{13.7f,3.65f,79.5f},-4.35f,57.4f},
        {{-32.6f,42,-12},-2,-45}, {{-366.8f,198,-422.18f},-559.43f,-505.01f},
        {{-508.8f,239,-554.56f},-552.67f,-529.6f}, {{-472,217,-513},-513,-490},
        {{-63,133,-91},3,-220}, {{-13,216,-462},-25,-531}
    };
    struct Plane { V3 normal; float w; };
    Plane planes[2][5]{};
    int current=-1;
    XrTime last=0;
    float yaw=0;
    V3 origin{},anchor{},startEye{},target{};

    static V3 position(const XrView &v) {
        auto p=v.pose.position;
        return {p.x,p.y,p.z};
    }
    static V3 mul(V3 a,float s) { return {a.x*s,a.y*s,a.z*s}; }
    static V3 add(V3 a,V3 b) { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
    static V3 sub(V3 a,V3 b) { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
    static V3 cross(V3 a,V3 b) {
        return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
    }
    static float dot(V3 a,V3 b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
    static V3 rotate(XrQuaternionf q,V3 v) {
        V3 xyz{q.x,q.y,q.z};
        V3 t=mul(cross(xyz,v),2);
        return add(v,add(mul(t,q.w),cross(xyz,t)));
    }
    static V3 turn(V3 v,float angle) {
        float c=std::cos(angle),s=std::sin(angle);
        return {c*v.x+s*v.z,v.y,-s*v.x+c*v.z};
    }
    static float axis(float v) {
        if (!std::isfinite(v)) return 0;
        float t=std::clamp((std::abs(v)-.15f)/.85f,0.f,1.f);
        return std::copysign(t*t,v);
    }
    static float minor(float v,float other) {
        float a=axis(v);
        if (a==0 || !std::isfinite(other) || std::abs(other)<=std::abs(v)) return a;
        float t=std::clamp((std::abs(v)/std::min(std::abs(other),1.f)-.23f)/.11f,0.f,1.f);
        return a*t*t*(3-2*t);
    }

    void project(int i,const XrView &view,V3 pos) {
        const auto &q=view.pose.orientation;
        V3 side=turn(rotate(q,{1,0,0}),yaw);
        V3 up=turn(rotate(q,{0,1,0}),yaw);
        V3 back=turn(rotate(q,{0,0,1}),yaw);
        const auto &f=view.fov;
        float l=std::tan(f.angleLeft), r=std::tan(f.angleRight);
        float b=std::tan(f.angleDown), t=std::tan(f.angleUp);
        // Reverse-Z at infinite far, VkViewport with positive height. Clip W
        // is positive forward distance. Near maps to 1, infinity approaches 0.
        constexpr float nearZ=.08f;
        V3 x=mul(add(mul(side,2),mul(back,r+l)),1.f/(r-l));
        V3 y=mul(add(mul(up,2),mul(back,t+b)),-1.f/(t-b));
        V3 w=mul(back,-1);
        float *m=vp+16*i;
        m[0]=x.x; m[1]=y.x; m[2]=0; m[3]=w.x;
        m[4]=x.y; m[5]=y.y; m[6]=0; m[7]=w.y;
        m[8]=x.z; m[9]=y.z; m[10]=0; m[11]=w.z;
        m[12]=-dot(x,pos); m[13]=-dot(y,pos); m[14]=nearZ; m[15]=-dot(w,pos);

        // Same planes as the render matrix, with no artificial far plane.
        auto plane=[&](V3 normal,float offset=0.f) {
            float inv=1.f/std::sqrt(dot(normal,normal));
            return Plane{mul(normal,inv),(offset-dot(normal,pos))*inv};
        };
        planes[i][0]=plane(add(w,x)); planes[i][1]=plane(sub(w,x));
        planes[i][2]=plane(add(w,y)); planes[i][3]=plane(sub(w,y));
        planes[i][4]=plane(w,-nearZ);
    }
};
