#pragma once
#include "../game_frame.hpp"
#include "../boarding.hpp"
#include <algorithm>
#include <cmath>
#include <vector>
namespace launch_yard {
using V=Point3;
inline V operator+(V a,V b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
inline V operator-(V a,V b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline V operator*(V a,float k){return {a.x*k,a.y*k,a.z*k};}
inline V cross(V a,V b){return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};}
inline V unit(V a){return a*(1.f/std::sqrt(a.x*a.x+a.y*a.y+a.z*a.z));}
inline V radial(float a,float r,float y){return {std::sin(a)*r,y,std::cos(a)*r};}
struct Vertex {V point,normal;uint32_t color;};
struct Section {uint32_t start=0,count=0;};
constexpr float tau=6.28318530718f;
constexpr uint32_t steel=0x415266, edge=0x89969d, dark=0x1c2734, white=0xe9e6d6,
    red=0xb63422, amber=0xfc992b, cyan=0x9af5ff, brass=0xce9754, jade=0x165260;
struct Structure {
    std::vector<Vertex> vertices;
    Section station,lift,gate,bridge,interior,left,right;
    Section city,train,hull,tailL,tailR,noseL,noseR,towers;
    Section gateHull,gateRotor;
    void quad(V a,V b,V c,V d,uint32_t rgb,int kind=0){
        auto n=unit(cross(b-a,c-a));
        if(atPort && !kind)kind=finish(rgb);
        if(kind==0 && (rgb==cyan || rgb==amber))kind=1;
        if(rgb==0x455364 || rgb==0x344151)kind=4;
        if(rgb==0x103e57)kind=5;
        uint32_t k=(rgb&0xff00)+(rgb>>16)+((rgb&255)<<16)+(uint32_t(kind)<<24);
        for(V p : {a,b,c,a,c,d})vertices.push_back({p,n,k});
    }
    void panel(V o,V x,V y,uint32_t c){
        quad(o-x-y,o+x-y,o+x+y,o-x+y,c);
    }
    void block(V o,V x,V y,V z,uint32_t c){
        for(float sign:{1.f,-1.f}){
            panel(o+x*sign,y*sign,z,c);
            panel(o+y*sign,z*sign,x,c);
            panel(o+z*sign,x*sign,y,c);
        }
    }
    void box(V o,V d,uint32_t c){
        block(o,{d.x*.5f,0,0},{0,d.y*.5f,0},{0,0,d.z*.5f},c);
    }
    void rail(V a,V b,float width,uint32_t c){
        auto d=unit(b-a);
        V x=unit(cross(d,std::abs(d.y)>.94?V{0,0,1}:V{0,1,0}));
        block((a+b)*.5f,x*(width*.5f),cross(d,x)*(width*.5f),(b-a)*.5f,c);
    }
    void band(V o,float low,float high,float r,float s,uint32_t c,int n=48,int kind=0){
        for(int i=0;i<n;++i){
            float a=i*tau/n,b=(i+1)*tau/n;
            quad(o+radial(a,r,low),o+radial(b,r,low),o+radial(b,s,high),o+radial(a,s,high),c,kind);
        }
    }
    void deck(V o,float y,float r,uint32_t c,int kind=0){
        for(int i=0;i<96;i++){
            float a=i*tau/96,b=(i+1)*tau/96;
            quad(o+radial(a,r,y),o+radial(b,r,y),o+V{0,y,0},o+V{0,y,0},c,kind);
        }
    }
    #include "spaceport.inl"
    void tube(V a,V b,float r,uint32_t c){
        V axis=unit(b-a),u=unit(cross(axis,std::abs(axis.y)>.95f?V{1,0,0}:V{0,1,0})),v=cross(axis,u);
        auto radialPoint=[&](int i){float k=tau*i/12;return (u*std::cos(k)+v*std::sin(k))*r;};
        for(int i=0;i<12;i++){
            V p=radialPoint(i),q=radialPoint(i+1);
            quad(a+p,a+q,b+q,b+p,c);
        }
    }
    void stanchion(V a,bool beacon){
        tube(a,a+V{0,boarding::hand,0},.027f,dark);
        tube(a+V{0,.72f,0},a+V{0,.92f,0},.028f,red);
        box(a+V{0,.052f,0},{.095f,.105f,.095f},steel);
        if(beacon)box(a+V{0,.145f,0},{.066f,.055f,.068f},amber);
    }
    void liftCar(){
        box({0,-.23f,0},{4.4f,.38f,4.4f},dark);
        for(int i=0;i<11;++i)
            box({0,-.022f,i*.40f-2.f},{4.32f,.044f,.394f},0x344151);
        for(float s:{-1.f,1.f}){
            box({s*1.92f,.002f,0},{.064f,.006f,4.37f},brass);
            box({s*2.15f,-.31f,0},{.18f,.57f,1.18f},steel);
            for(float j:{-2.16f,-.84f,.64f,2.12f})stanchion({2.06f*s,0,j},false);
            stanchion({.78f*s,0,-2.16f},true);
            for(float y:{.52f,boarding::hand}){
                float r=y<1?.017f:.033f;
                tube({2.06f*s,y,-2.16f},{2.06f*s,y,2.12f},r,edge);
                tube({.78f*s,y,-2.16f},{2.06f*s,y,-2.16f},r,edge);
            }
        }
    }
    void liftGate(){
        for(float y:{.52f,boarding::hand})
            tube({-2.06f,y,2.12f},{2.06f,y,2.12f},y<1?.017f:.033f,edge);
        stanchion({0,0,2.12f},false);
    }
    void staircase(){
        using namespace boarding;
        auto p=[](float u,float y,float w){return V{x+u,level+y,z+w};};
        // Gap between the original end posts is narrower than the flight.
        box(p(0,-.094f,(lip+top)*.5f),{1.66f,.131f,top-lip+.012f},dark);
        for(int j=0;j<6;++j)
            box(p(0,-.014f,lip+(j+.5f)*(top-lip)/6),{1.61f,.028f,(top-lip)/6-.006f},0x455364);
        float gap=start-2.2f-bottom;
        box(p(0,-steps*rise-.06f,bottom+gap*.5f),{1.68f,.12f,gap},steel);
        for(int i=0;i<steps;++i){
            float w=top+(i+1)*run,h=-i*rise;
            box(p(0,h-.113f,w-.048f),{1.59f,.132f,.071f},0x1a2634);
            box(p(0,h-.028f,w-run*.5f),{1.68f,.056f,run-.004f},0x455364);
            box(p(0,h-.028f,w-.002f),{1.64f,.039f,.009f},0x647685);
            quad(p(-.82f,h-.009f,w+.003f),p(.82f,h-.009f,w+.003f),
                 p(.82f,h+.0005f,w-.009f),p(-.82f,h+.0005f,w-.009f),edge);
            box(p(0,h+.001f,w-.045f),{1.44f,.003f,.032f},0xc99654);
            for(float s:{-1.f,1.f}){
                box(p(s*.707f,h-.022f,w+.004f),{.091f,.015f,.005f},i%4?white:amber);
                box(p(s*.772f,h+.003f,w-.092f),{.026f,.007f,.026f},dark);
            }
        }
        for(float s:{-1.f,1.f}){
            auto step=[&](float i,float y){return p(.78f*s,y-i*rise,top+i*run);};
            rail(step(0,-.225f),step(steps,-.225f),.19f,dark);
            rail(step(0,-.167f),step(steps,-.167f),.164f,steel);
            for(int i=0;i<=steps;i+=4){
                stanchion(step(i,0),i%8==0);
                rail(step(i,-.21f),step(i,-.65f),.083f,edge);
                if(i<steps)rail(step(i,-.65f),step(i+4,-.2f),.074f,steel);
            }
            rail(step(0,-.65f),step(steps,-.65f),.14f,steel);
            for(float y:{.52f,hand}){
                float r=y<1?.016f:.032f;
                tube(p(s*halfGap,y,lip-.035f),step(0,y),r,edge);
                tube(step(0,y),step(steps,y),r,edge);
                tube(step(steps,y),p(s*.78f,y-steps*rise,start-2.16f),r,edge);
            }
        }
    }
    // A short sill opens directly onto the 10 m bridge. Join the walk to
    // the floating pilot dais at its actual tread height, above the lightwell.
    static constexpr V bridgeCenter{boarding::seatX,boarding::seatY,boarding::seatZ};
    static constexpr float bridgeRadius=5.f;
    // The two projections share one power-up curve. The setback exceeds
    // half an IPD plus the sagitta of the segmented screen at the doorway.
    static float displayPower(V eye,V center){
        V p=eye-center;
        float depth=std::min({bridgeRadius-std::hypot(p.x,p.z),3.64f-p.y,p.y+2.91f});
        float u=std::clamp((depth-.065f)/.83f,0.f,1.f);
        return u*u*(3-2*u);
    }
    void entrance(){
        const V o=bridgeCenter;
        for(int i=0;i<128;++i){
            float a=i*tau/128,b=(i+1)*tau/128;
            auto pt=[&](float angle,float y){return o+radial(angle,bridgeRadius,y);};
            // Inner face only. The six missing panels follow the original
            // 07 sill and header, keeping both eyes clear of the screen.
            if(i>=3 && i<125)
                quad(pt(b,-2.92f),pt(a,-2.92f),pt(a,3.65f),pt(b,3.65f),0x15314c,22);
            else{
                // Only light this rear section after the real leaf has shut.
                quad(pt(b,-1.19f),pt(a,-1.19f),pt(a,.97f),pt(b,.97f),0x15314c,25);
                quad(pt(b,-2.92f),pt(a,-2.92f),pt(a,-1.19f),pt(b,-1.19f),0x15314c,22);
                quad(pt(b,.97f),pt(a,.97f),pt(a,3.65f),pt(b,3.65f),0x15314c,22);
            }
        }
        // Close the short return between the rectangular 07 jamb and the
        // six absent curved panels. A sideways glance at the sill must not
        // reveal the gap between the back of the armour and the lining.
        for(float s:{-1.f,1.f}){
            const auto jamb=[&](float y){
                return V{boarding::x+s*boarding::halfGap,boarding::level+y,boarding::z-.32f};
            };
            auto rim=[&](float y){return o+radial(s*3*tau/128,bridgeRadius,y);};
            quad(jamb(.04f),jamb(2.12f),rim(.97f),rim(-1.19f),steel);
        }
        for(int i=-3;i<3;++i){
            auto top=[&](int j){return o+radial(j*tau/128,bridgeRadius,.97f);};
            auto lintel=[&](int j){
                return V{boarding::x+boarding::halfGap*(j/3.f),boarding::level+2.12f,boarding::z-.32f};
            };
            quad(lintel(i),lintel(i+1),top(i+1),top(i),dark);
        }
        const auto cap=o+V{0,4.11f,0};
        for(int i=0;i<96;++i)
            quad(cap+radial((i+1)*tau/96,4.34f,0),cap+radial(i*tau/96,4.34f,0),cap,cap,dark,23);
        // Extend the tread under the sill and socket so the curved seam has
        // a dark steel backing, even at the outer corners of the walkway.
        box(o+V{0,-1.271f,3.49f},{1.38f,.079f,3.74f},dark);
        box(o+V{0,-1.21f,5.30f},{1.10f,.038f,.12f},edge);
        for(int j=0;j<10;++j){
            float z=1.78f+(j+.5f)*.346f;
            box(o+V{0,-1.227f,z},{1.38f,.074f,.339f},0x455364);
            for(float s:{-1.f,1.f}){
                box(o+V{s*.624f,-1.187f,z},{.036f,.009f,.317f},cyan);
                box(o+V{s*.522f,-1.187f,z},{.012f,.008f,.339f},brass);
            }
        }
        // Flush arrow inlays lead around the right armrest to the foot
        // of the chair. Pack their distance into the tint for the light chase.
        constexpr int count=20;
        for(int i=0;i<count;++i){
            float t=(i+.5f)*boarding::aisleLength/count;
            auto a=boarding::alongAisle(t-.05f),b=boarding::alongAisle(t+.05f);
            auto m=boarding::alongAisle(t);
            V d=unit({b.x-a.x,0,b.z-a.z}),u{d.z,0,-d.x};
            V p=o+V{m.x,m.z>1.8f?-1.185f:-1.177f,m.z};
            auto tint=uint32_t(t*32.f)<<16;
            for(float s:{-1.f,1.f}){
                V toe=p+d*.045f,heel=p-d*.054f+u*(s*.125f);
                V w=d*.019f;
                quad(toe+w,toe-w,heel-w,heel+w,tint,24);
            }
        }
        for(float s:{-1.f,1.f}){
            box(o+V{s*.69f,-1.27f,3.5f},{.08f,.19f,3.49f},steel);
            for(float z:{1.93f,2.84f,3.75f,4.66f})
                tube(o+V{s*.67f,-1.22f,z},o+V{s*.67f,-.39f,z},.022f,edge);
            for(float y:{-.39f,-.81f})
                tube(o+V{s*.67f,y,1.93f},o+V{s*.67f,y,4.66f},.024f,y<-.6f?steel:brass);
            for(int j=1;j<=6;++j){
                float a=s*j*tau/14;
                auto pt=[&](float r,float h){return o+radial(a,r,h);};
                rail(pt(4.94f,3.58f),pt(4.21f,4.06f),.124f,edge);
                rail(pt(4.87f,3.56f),pt(4.16f,4.02f),.046f,cyan);
                rail(pt(4.92f,-2.85f),pt(3.06f,-3.47f),.114f,edge);
            }
        }
    }
    #include "transfer.inl"
    #include "stargate.inl"
    Structure(){
        vertices.reserve(332000);
        uint32_t first=0;
        auto end=[&](Section& s){s={first,uint32_t(vertices.size())-first};first=uint32_t(vertices.size());};
        staticYard();end(station);
        liftCar();end(lift);
        liftGate();end(gate);
        staircase();end(bridge);
        entrance();end(interior);
        atPort=true;
        for(float s:{-1.f,1.f}){
            for(float y:{16.f,36.f,51.f})restraint(s,y);
            end(s<0?left:right);
        }
        avenue();end(city);
        express();end(train);
        dropship();end(hull);
        for(float s:{-1.f,1.f}){
            door(s,false);end(s<0?tailL:tailR);
            door(s,true);end(s<0?noseL:noseR);
        }
        serviceTowers();end(towers);
        atPort=false;
        stargate(false);end(gateHull);
        stargate(true);end(gateRotor);
    }
};
}
