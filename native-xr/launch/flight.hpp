#pragma once
#include "../game_frame.hpp"
#include "../boarding.hpp"
#include "../game/duel.hpp"
#include <algorithm>
#include <cmath>

namespace launch_path {
inline float curve(float start,float end,float t) {
    float x=std::clamp((t-start)/(end-start),0.f,1.f);
    return x*x*(3-2*x);
}
// One continuous flight clock for the pad, atmosphere and departing Earth.
// Interpolate log altitude so the first few metres and the last thousands of
// kilometres both get screen time. Slopes are per second in log(1 + h/100).
constexpr float outbound=boarding::ascent+boarding::orbit;
constexpr float liftOff=1.35f, yardEnd=18.f, localLimit=4096.f;
struct Ascent {
    float altitude,localHeight,longitude,radius;
    Point3 center;
    explicit Ascent(float elapsed){
        const float t=std::clamp(elapsed,0.f,outbound);
        struct Key{float time,h,slope;};
        constexpr Key keys[]={{liftOff,0,0},{5,34,.154f},{10,285,.238f},
            {14,930,.276f},{18,3150,.36f},{21,12400,.55f},{25,117000,.54f},
            {29,844000,.44f},{33,3800000,.30f},{36,7450000,.16f},
            {40,11600000,.079f},{outbound,15500000,0}};
        const auto* a=keys;
        while(a[1].time<t)++a;
        const auto& b=a[1];
        const float span=b.time-a->time,u=std::max(0.f,(t-a->time)/span),v=1-u;
        const float y0=std::log1p(.01f*a->h), y1=std::log1p(.01f*b.h);
        altitude=100*std::expm1(y0+(y1-y0)*u*u*(3-2*u)+span*u*v*(v*a->slope-u*b.slope));
        // Keep the skinned rig, seat and 64 mm stereo baseline in a local
        // metre frame once the port disappears. Only the sky needs orbital scale.
        const float extra=std::max(0.f,altitude-1600.f);
        localHeight=std::min(altitude,1600.f)+(localLimit-1600.f)*(-std::expm1(-extra/(localLimit-1600.f)));
        constexpr float earth=6371000;
        radius=earth/(earth+altitude+boarding::sensorHeight);
        // Rotate the exterior feed as the horizon falls away, never the
        // headset basis. The limb stays in view while the globe contracts.
        float upper=.32f*curve(17,34,t)+.036f*curve(34,outbound,t);
        float elevation=upper-std::asin(radius);
        float azimuth=-.31f*curve(22,outbound,t);
        center={std::cos(elevation)*std::sin(azimuth),std::sin(elevation),-std::cos(elevation)*std::cos(azimuth)};
        // Start off the south China coast, over the same blue water as the port.
        longitude=.818f+.025f*curve(21,outbound,t);
    }
};
constexpr Point3 touchdown=duel::origin;
constexpr float exitZ=16400;
constexpr Point3 chaseOffset{36,55,96};
constexpr float chaseYaw=.15f;
// The exit, atmospheric flight and braking use one clock. Above the cloud
// deck the sky has orbital scale but the cabin stays in a metre-size frame.
// Below the deck the feet and the scenery share real world coordinates.
struct Approach {
    static constexpr float touchdownTime=Landing::approach+Landing::descent+Landing::contact;
    // The radius fixes the apparent size at the far end of the wormhole.
    // The planetary reference surface is 185 m below the level at which the two titans meet.
    static constexpr float startHeight=419954.f, seaDepth=185.f, arcLength=81500.f;
    static constexpr float planetRadius=(startHeight+seaDepth)*.128f/(1.f-.128f);
    float age,height,localHeight,radius,speed,range,azimuth,elevation,arc;
    Point3 center;
    explicit Approach(const GameFrame& f) {
        age=f.time+(f.chapter==Chapter::Arrival?0.f:Landing::approach);
        if(f.chapter==Chapter::Impact)age+=Landing::descent;
        const float t=std::min(age,touchdownTime);
        // C1 Hermite spline in log(1+h/100), with zero vertical speed at
        // both ends. The last 14 seconds also drive the live arena fly-in.
        struct Key{float time,h,slope;};
        constexpr Key keys[]={{0,startHeight,0},{6,185000,-.188f},{12,51500,-.24f},
            {17,14300,-.264f},{22,3800,-.25f},{27,1120,-.286f},{30,575,-.172f},
            {33,310,-.16f},{36,151,-.175f},{39,48,-.186f},{touchdownTime,0,0}};
        auto* a=keys;
        while(a[1].time<t)++a;
        const auto& b=a[1];
        float span=b.time-a->time,u=(t-a->time)/span,v=1-u;
        float y0=std::log1p(.01f*a->h),y1=std::log1p(.01f*b.h);
        height=std::max(0.f,100*std::expm1(y0+(y1-y0)*u*u*(3-2*u)+span*u*v*(v*a->slope-u*b.slope)));
        float extra=std::max(0.f,height-1400.f),limit=localLimit-touchdown.y-1400;
        localHeight=std::min(height,1400.f)-limit*std::expm1(-extra/limit);
        // Along-track distance on the sphere, in metres. Its derivative
        // is also the speed shown on the pilot's display.
        constexpr Key track[]={{0,arcLength,-7810},{6,55600,-3130},{12,37400,-3100},
            {17,21900,-3100},{22,9580,-1460},{27,4620,-635},{30,2910,-485},
            {33,1670,-350},{36,810,-250},{39,204,-145},{touchdownTime,0,0}};
        auto* p=track;
        while(p[1].time<t)++p;
        const auto& q=p[1];
        float dt=q.time-p->time,x=(t-p->time)/dt,y=1-x;
        range=std::max(0.f,p->h*y*y*(1+2*x)+q.h*x*x*(1+2*y)+dt*x*y*(y*p->slope-x*q.slope));
        speed=(p->h-q.h)*6*x*y/dt-y*(1-3*x)*p->slope-x*(3*x-2)*q.slope;
        arc=(arcLength-range)/planetRadius;
        radius=planetRadius/(planetRadius+height+seaDepth);
        // The feed tracks the limb as the nose levels. Do not pitch the
        // user's head, roll the room or rotate the cockpit instruments.
        const float limb=std::asin(.128f)+gateElevation()+.15f*curve(0,8,t)
                        -.36f*curve(8,22,t);
        const float down=1.570796327f;
        elevation=(limb-std::asin(radius)+down)*(1-curve(21,28,t))-down;
        azimuth=gateAzimuth()*(1-curve(0,14,t));
        center={std::cos(elevation)*std::sin(azimuth),std::sin(elevation),-std::cos(elevation)*std::cos(azimuth)};
    }
    static float gateElevation(){return std::atan2(.06f,std::hypot(1.f,.26f));}
    static float gateAzimuth(){return std::atan(.26f);}
    // Map any vector from the upright cabin to the planet's fixed axes at
    // the gate. The subpoint moves by arcLength - range, even in orbit.
    Point3 toPlanet(Point3 d) const {
        float sx=std::sin(azimuth),cx=std::cos(azimuth);
        float right=cx*d.x+sx*d.z, along=sx*d.x-cx*d.z;
        float a=gateElevation()-elevation-arc;
        float y=d.y*std::cos(a)+along*std::sin(a);
        float z=along*std::cos(a)-d.y*std::sin(a);
        float s=std::sin(gateAzimuth()),c=std::cos(gateAzimuth());
        return {right*c+z*s,y,right*s-z*c};
    }
    Point3 position(bool field)const{
        const float k=curve(0,22,age);
        const float x0=-11+(field?runway::finish.x:0);
        // Rebase the rig (not the planet) to preserve sub-centimetre
        // precision. The last 5.4 km already use the combat coordinate frame.
        constexpr float limit=5400, span=exitZ-touchdown.z-limit;
        constexpr float scale=span/(1-span/(arcLength-limit));
        const float excess=std::max(0.f,range-limit);
        float localZ=std::min(range,limit)+excess/(1+excess/scale);
        return {x0+(touchdown.x-x0)*k,touchdown.y+localHeight,touchdown.z+localZ};
    }
};
inline Point3 exterior(Point3 mech,float t){
    float pull=curve(0,boarding::ascent,t);
    return {mech.x-16-13*pull,mech.y+54-24*pull,mech.z+82+36*pull};
}
inline Point3 car(const GameFrame &f) {
    float y=f.chapter==Chapter::Tower?boarding::lift(f.time):
            boarding::liftLevel*(1-boarding::travel(f.time,5.f,1.f));
    return {boarding::x,y,boarding::liftZ};
}
// One trajectory drives the passenger, hull, moving shadow and door actuators.
// Keep the cabin level. On foot, the player's position and facing are
// independent of both the arriving aircraft and the door animation.
constexpr float transferCut=6.5f;
inline bool training(Briefing b){return b==Briefing::Demo || b==Briefing::Practice;}
inline bool transfer(Briefing b){return b==Briefing::Street || b==Briefing::Shuttle || b==Briefing::Arrival;}
inline bool departing(const GameFrame& f) {
    return f.chapter==Chapter::Tower && f.trainingPending && f.briefing==Briefing::None && f.time<boarding::duration;
}
struct Transfer {
    Point3 ship{},eye{};
    float yaw=0,viewYaw=0,tail=0,nose=0,gate=0,fade=0,clock=0;
    bool city=false;
    Transfer(const GameFrame& f){
        using boarding::travel;
        constexpr float step=.32f, pad=boarding::liftZ+10.2f;
        const float t=f.briefTime;
        city=f.briefing==Briefing::Street || (f.briefing==Briefing::Shuttle && t<transferCut);
        if(f.briefing==Briefing::Street){
            // Traffic continues while the player learns the sticks or waits
            // at the open door. A stationary mission timer must remain visible.
            clock=std::fmod(f.clock,20.f);
            eye=f.transferEye;
            viewYaw=f.transferYaw;
            float arrive=1-travel(t-5.4f,5.7f,1.6f);
            ship={-3.8f*arrive,11.8f*curve(10.95f,5.55f,t)+46*curve(6,1.35f,t),-27*arrive-16*curve(6,1.35f,t)};
            yaw=.69f*arrive;
            tail=curve(10.8f,11.85f,t)*(1-curve(12,13,t));
        }else if(f.briefing==Briefing::Shuttle){
            fade=1-curve(.12f,1.42f,std::abs(t-transferCut));
            if(city){
                clock=std::fmod(f.clock,20.f);
                ship={0,36*travel(t-.2f,7.7f,3.1f),-44*travel(t-1.15f,7.2f,2.4f)};
            }else{
                clock=t-40;
                // Approach from the harbour, pass the west hangar and flare
                // into the lane between the two service towers. The horizontal
                // tangent gives a single shallow heading change, ending at -Z.
                float p=1-travel(t-3.5f,28.1f,3.f);
                ship={boarding::x-56*p*p,80*p*(1+.48f*(1-p)),pad+210*p*(.75f+.25f*p)};
                yaw=-std::atan2(112*p,210*(.75f+.5f*p));
                nose=curve(31.5f,32.36f,t);
            }
            eye={ship.x,ship.y+step+1.6f,ship.z};
            viewYaw=yaw+f.transferYaw;
        }else if(f.briefing==Briefing::Arrival || departing(f)){
            const bool walking=f.briefing==Briefing::Arrival;
            const float elapsed=walking?0.f:f.time;
            // exitTime starts only once the player is past the nose. Preserve
            // the same departure trajectory when the lift takes over.
            float u=std::max(0.f,f.exitTime)+elapsed;
            gate=1-curve(0,.50f,elapsed);
            if(walking){
                clock=t-8;
                eye=f.transferEye;
                viewYaw=f.transferYaw;
                nose=curve(-.5f,.36f,t)*(1-curve(0,.86f,u));
            }
            ship={boarding::x,24*travel(u,5.6f,2.1f)+165*curve(4.5f,23.5f,u),
                  pad+54*curve(.90f,5.9f,u)+790*curve(4.18f,25.5f,u)};
        }
    }
};
}
// Head orientation stays independent of the tread slope.
inline void directLaunch(GameFrame &f,Point3 &target) {
    using launch_path::curve;
    float t=f.time,aim=0;
    f.sensorBlend=0;
    if(!f.titleScene && f.menu!=Menu::Title && launch_path::transfer(f.briefing)){
        launch_path::Transfer path(f);
        f.fade=path.fade;
        f.cockpit=false;
        f.hatch=0;
        f.mech={};
        f.mechYaw=-boarding::yaw;
        f.showMech=!path.city;
        f.eye=path.eye;
        float yaw=path.viewYaw;
        target={f.eye.x-100*std::sin(yaw),f.eye.y,f.eye.z-100*std::cos(yaw)};
        return;
    }
    f.showMech=true;
    f.mech={0,0,0};
    f.hatch=0;
    f.mechYaw=0;
    f.eye={0,830,88};
    if(f.titleScene || f.menu==Menu::Title) {
        f.mech={67,800,0};
        f.mechYaw=-.77f;
    } else switch(f.chapter) {
        case Chapter::Tower:{
            // The sealed cockpit masks the change from the docking direction
            // to the runway. Both views then share the same ready stance.
            f.mechYaw=t<boarding::linkStart?-boarding::yaw:runway::yaw;
            float w=boarding::distance(t);
            f.eye={boarding::x,boarding::floorAt(t)+1.6f,boarding::z+w};
            f.hatch=curve(3.05f,1.38f,w);
            break;
        }
        case Chapter::Launch:case Chapter::Orbit:{
            const float age=t+(f.chapter==Chapter::Orbit?boarding::ascent:0.f);
            const launch_path::Ascent path(age);
            // Rise vertically first, then clear the end of the runway so the
            // launch pad recedes in front of the seated pilot, below eye level.
            // Rebase the horizontal offset only once the port is out of sight.
            const float track=780*curve(3.8f,16,age)*(1-curve(launch_path::yardEnd,32,age));
            f.mech={29*curve(8,launch_path::outbound,age),path.localHeight,track};
            f.eye=launch_path::exterior(f.mech,age);
            f.mechYaw=runway::yaw+(runway::yaw-.53f)*curve(8,launch_path::outbound,age);
            break;
        }
        case Chapter::Rift:{
            // Floating origin. The aperture and the beacons travel by the
            // measured thrust distance. Leave the tracked stereo rig level.
            float s=f.gate.lockTime, bank=1-curve(0,1.6f,s);
            float turn=curve(0,5.4f,t), emerge=curve(20,GateFlight::end,s);
            float cruise=curve(GateFlight::jump,13,s)*(1-emerge);
            // Shift the local origin while the whole tube is eye-relative,
            // so even the first frame through the exit is on the glide path.
            float rebase=(launch_path::exitZ-(f.fieldLaunch?runway::finish.z:0))*
                         curve(0,GateFlight::end,s);
            f.mech={29-40*turn,launch_path::localLimit,rebase-16*cruise};
            f.mechYaw=runway::yaw+(runway::yaw-.53f)*(1-turn)-.0017f*f.gate.lateral*bank;
            f.eye={-36*turn*(1-emerge),launch_path::localLimit+30+10*turn*(1-emerge),
                   rebase+118+24*cruise-29*emerge};
            break;
        }
        case Chapter::Arrival: case Chapter::Descent: case Chapter::Impact:{
            const launch_path::Approach route(f);
            f.mech=route.position(f.fieldLaunch); f.mechYaw=runway::yaw;
            const float mix=curve(0,27,route.age);
            constexpr auto chase=launch_path::chaseOffset;
            f.eye={f.mech.x+11+(chase.x-11)*mix,f.mech.y+30+(chase.y-30)*mix,
                   f.mech.z+89+(chase.z-89)*mix};
            aim=launch_path::chaseYaw*mix;
            f.distance=route.height;
            f.progress=std::min(1.f,route.age/route.touchdownTime);
            break;
        }
        default: break;
    }
    if(f.walkToSeat && !f.titleScene && f.chapter==Chapter::Tower){
        const auto path=boarding::alongAisle(f.aisleDistance);
        f.station={boarding::seatX,boarding::seatY,boarding::seatZ};
        f.eye={f.station.x+path.x,f.station.y+.41f,f.station.z+path.z};
        f.cockpit=false;f.hatch=1;f.systems=0;
        target={f.eye.x,f.eye.y,f.eye.z-100};
        return;
    }
    // The physical cabin and seated display share the same reference point.
    if(!f.titleScene && f.menu!=Menu::Title){
        const Chapter c=f.chapter;
        bool board=c==Chapter::Tower;
        f.cockpit=(board && t>=boarding::duration) || (c>=Chapter::Launch && c<=Chapter::Impact);
        if(board && !f.trainingPending && t>=boarding::ready && f.flightView==FlightView::Chase){
            f.cockpit=false;
            f.hatch=0;
            f.systems=1;
            f.eye=launch_path::exterior(f.mech,0);
        }
        if(!board && c<=Chapter::Descent)f.ignition=1;
        if(c==Chapter::Impact)f.ignition=1-curve(Landing::contact-.45f,Landing::contact,t);
        if(c>=Chapter::Launch && c<=Chapter::Impact && f.flightView!=FlightView::Cinematic)
            f.cockpit=f.flightView==FlightView::Pilot;
        if(f.cockpit){
            // Finish the physical boarding sequence before the displays take
            // over. The seated pilot looks down the runway, away from the door.
            f.hatch=board?1-curve(boarding::seated,boarding::sealed,t):0;
            f.systems=board?curve(boarding::seated,boarding::ready,t):1;
            f.sensorBlend=board?boarding::travel(t-boarding::linkStart,
                boarding::ready-boarding::linkStart,1.38f):1;
            aim=0;
            if(c==Chapter::Descent)f.warning=curve(0,13,t)*(1-curve(13,26,t));
            // The remote view rises in the outside world. The chair and shell
            // are drawn relative to it, keeping the pilot's local room fixed.
            const Point3 sensor=boarding::sensor(f.mech,0);
            const float chest=1-f.sensorBlend;
            f.station={sensor.x+(boarding::seatX-sensor.x)*chest,
                       sensor.y+(boarding::seatY-sensor.y)*chest,
                       sensor.z+(boarding::seatZ-sensor.z)*chest};
            float settle=board?1-curve(boarding::duration,boarding::seated,t):0;
            f.eye={f.station.x,f.station.y+.41f*settle,f.station.z-.74f*settle};
        }
    }
    // After the live exercise the whole ascent starts at the new pad.
    if(f.fieldLaunch && f.chapter<=Chapter::Rift && !f.titleScene && !launch_path::training(f.briefing)){
        auto relocate=[](Point3& p){p.x+=runway::finish.x;p.z+=runway::finish.z;};
        relocate(f.mech);
        relocate(f.eye);
        if(f.cockpit)relocate(f.station);
    }
    target={f.eye.x-100*std::sin(aim),f.eye.y,f.eye.z-100*std::cos(aim)};
}
