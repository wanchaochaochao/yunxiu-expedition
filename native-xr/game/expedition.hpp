#pragma once
#include "../game_frame.hpp"
#include "lines.hpp"
#include "duel.hpp"
#include "../launch/flight.hpp"
#include "../ui/layout.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <iterator>

namespace expedition {
constexpr float pi=3.14159265f;
inline float clamp(float x){return std::clamp(x,0.f,1.f);}
inline float ease(float v){float t=clamp(v);return t*t*(3-2*t);}
inline float axis(float x){return std::copysign(clamp((std::abs(x)-.16f)/.84f),x);}
inline Point3 xyz(XrVector3f a){return {a.x,a.y,a.z};}
constexpr Point3 operator+(Point3 a,Point3 b){return {a.x+b.x,a.y+b.y,a.z+b.z};}
constexpr Point3 operator-(Point3 a,Point3 b){return {a.x-b.x,a.y-b.y,a.z-b.z};}
inline Point3 operator*(Point3 a,float b){return {a.x*b,a.y*b,a.z*b};}
inline Point3 mix(Point3 a,Point3 b,float k){return a+(b-a)*k;}
inline float norm(Point3 a){return std::hypot(a.x,a.y,a.z);}
inline float yawTo(Point3 a,Point3 b){return std::atan2(a.x-b.x,a.z-b.z);}
inline Point3 turn(Point3 p,float t){
    float c=std::cos(t),s=std::sin(t);
    return {p.x*c+p.z*s,p.y,p.z*c-p.x*s};
}
inline Point3 forward(XrQuaternionf q){
    return {-2*(q.x*q.z+q.w*q.y),-2*(q.y*q.z-q.w*q.x),2*(q.x*q.x+q.y*q.y)-1};
}
#include "walk.hpp"
constexpr Point3 anchor=duel::finish;
#include "ride.hpp"
#include "explore.hpp"
constexpr float duration[]={boarding::fire,boarding::ascent,boarding::orbit,0,Landing::approach,Landing::descent,Landing::contact,duel::duration-duel::contact,dockTime,6,glideTime,0,0,0,0,0};
static_assert(std::size(duration)==int(Chapter::Explore)+1);

struct Game {
    GameFrame f;
    bool quit=false,initialized=false;
    float worldYaw=0,simTime=0,heading=0,body=0;
    Point3 light=anchor,origin{},head{},gaze{};
    Menu helpFrom=Menu::Title;
    bool anchorMenu=true,navHeld=false,stickMode=false;
    int lastHit=-1;
    float viewTransition=0, swivelRate=0, aisleSpeed=0;
    bool homeChair=false;
    float confirmTime=0,blockInput=0;
    Point3 handStart{};
    float handTime=0;

    float move=0,strafe=0,offsetYaw=0;
    GateApproach approach{};
    Point3 pilot{};
    Chapter checkpoint=Chapter::Tower;
    float resumeDistance=0;
    bool quickTour=false; // Direct tours leave the campaign checkpoint alone.
    float tourSpeed=0,lookHold=0;
    std::string save;
    XrTime previous=0;
    explicit Game(const std::string& dir){
        if(dir.empty())return;
        save=dir+"expedition-v1.sav";
        if(FILE* fp=std::fopen(save.c_str(),"r")){
            int version,code;float pos;
            if(std::fscanf(fp,"YX%d %d %f",&version,&code,&pos)==3 && code>=0 && std::isfinite(pos) && pos>=0){
                if(code==int(Chapter::Explore)){
                    const auto& route=tour::course();
                    if(version==1)pos=route.legacyTime(pos);
                    else if(version==2 && pos<=1)pos=route.timeAt(pos*route.total);
                    else pos=-1;
                    if(pos>=0){checkpoint=Chapter::Explore;resumeDistance=pos;f.hasSave=true;}
                }else if(version==1 && code<=int(Chapter::Shrine) && pos<=length){
                    checkpoint=Chapter(code);resumeDistance=pos;f.hasSave=true;
                }
            }
            std::fclose(fp);
        }
    }
    void remember(){
        if(f.chapter==Chapter::Roam || f.titleScene || quickTour)return;
        checkpoint=f.chapter;
        resumeDistance=f.chapter==Chapter::Climb?move:0;
        // Runtime tour time starts over on completion. Persist the fraction
        // of the route travelled so future speed changes keep the same place.
        if(f.chapter==Chapter::Explore && move<tour::course().seconds)resumeDistance=move;
        f.hasSave=true;
        if(save.empty())return;
        auto tmp=save+".tmp";
        if(FILE* fp=std::fopen(tmp.c_str(),"w")){
            const bool exploring=checkpoint==Chapter::Explore;
            const float pos=exploring?tour::course().distanceAt(resumeDistance)/tour::course().total:resumeDistance;
            int ok=std::fprintf(fp,"YX%d %d %.9g\n",exploring?2:1,int(checkpoint),pos);
            if(std::fclose(fp)==0 && ok>0)std::rename(tmp.c_str(),save.c_str());
        }
    }
    void menu(Menu m){
        menuSince=f.clock;handTime=0;f.menu=m; f.selected=0; anchorMenu=true;
        f.titleScene=m==Menu::Title || (m==Menu::Help && helpFrom==Menu::Title);
        navHeld=true;lastHit=-1;stickMode=false;blockInput=.2f;
        f.pointing=false;
        if(m==Menu::Title){
            quickTour=false;
            f.briefing=Briefing::None;f.trainingPending=f.returning=f.fieldLaunch=false;
            f.walkToSeat=f.autoSeat=false;
            f.chapter=Chapter::Tower;f.time=0;f.confirmed=false;f.runId++;
            f.barrage=f.tracking=f.guard=false;f.attack=0;
            origin=head;heading=body;
        }
    }
    void enter(Chapter c,float position=0){
        const bool leavingHall=f.chapter==Chapter::Shrine && c==Chapter::Explore;
        const float hallLook=offsetYaw;
        const bool gateCrossing=f.chapter==Chapter::Flight && c==Chapter::Climb;
        menu(Menu::None);
        f.briefing=Briefing::None;
        f.trainingPending=f.returning=false;
        f.walkToSeat=f.autoSeat=false;
        f.aisleDistance=f.seatTime=aisleSpeed=0;
        if(c<Chapter::Launch || c>Chapter::Descent)f.fieldLaunch=false;
        f.briefTime=f.lessonTime=returnFade=0;
        f.lesson=0;spokenStop=-1;
        f.exitTime=-1;f.onLift=false;f.walkLesson=0;f.transferWalk=f.transferYaw=f.walkTime=0;
        // A view change begun in the last few frames of the countdown must
        // finish across the chapter boundary. Preserve the pilot's choice.
        const bool continuous=c>=Chapter::Launch && c<=Chapter::Battle &&
            int(c)==int(f.chapter)+1 && (c!=Chapter::Launch || f.time>=boarding::fire);
        if(!continuous || c<=Chapter::Rift)f.gate={};
        if(!continuous)viewTransition=0;
        if(!continuous && (c<Chapter::Launch || c>Chapter::Descent || f.chapter<Chapter::Launch || f.chapter>Chapter::Descent))
            f.flightView=FlightView::Cinematic;
        if(c<=Chapter::Tower || c>Chapter::Battle || !continuous){
            f.swivel=swivelRate=0;
            homeChair=false;
        }
        f.ignition=0;
        resetCombat(c);
        f.chapter=c;f.time=0;f.duration=duration[int(c)];f.runId++;
        f.autopilot=c==Chapter::Glide || c==Chapter::Flight || c==Chapter::Climb || c==Chapter::Explore;
        f.confirmed=false;f.tracking=f.guard=f.barrage=false;
        f.attack=0;
        confirmTime=strafe=offsetYaw=handTime=0;
        f.hp=1;f.bossHp=c>=Chapter::Victory?0:1;
        f.cooldown=0;f.progress=0;f.objective=0;
        move=position;
        if(c==Chapter::Explore){
            tourSpeed=1;lookHold=0;
            if(leavingHall)offsetYaw=hallLook;
            else {origin=head;heading=body;}
        }
        if(c==Chapter::Flight){approach={};pilot=airborne;offsetYaw=approach.yaw;}
        if(c==Chapter::Roam){pilot={-175,252,-470};offsetYaw=yawTo(pilot,{-215,240,-570});}
        if(c==Chapter::Tower || c==Chapter::Roam ||
           (!continuous && (c==Chapter::Battle || c==Chapter::Impact)) ||
           (c==Chapter::Climb && !gateCrossing) || c==Chapter::Egress){
            origin=head;heading=body;
        }
        remember();
    }
    void choose(){
        int i=f.selected;
        switch(f.menu){
        case Menu::Title:
            if(i==0)startMission();
            if(i==1 && f.hasSave)enter(checkpoint,resumeDistance);
            if(i==2)enter(Chapter::Roam);
            if(i==3){quickTour=true;enter(Chapter::Explore);}
            if(i==4){helpFrom=f.menu;menu(Menu::Help);}
            if(i==5)quit=true;
            break;
        case Menu::Pause:
            if(i==0)menu(Menu::None);
            if(i==1){
                if(f.chapter==Chapter::Roam)menu(Menu::Title);
                else if(f.chapter==Chapter::Shrine)enter(Chapter::Explore);
                else if(f.chapter==Chapter::Explore)menu(Menu::End);
                else enter(Chapter(int(f.chapter)+1));
            }
            if(i==2){
                if(f.chapter==Chapter::Tower && f.trainingPending){
                    if(launch_path::training(f.briefing)){
                        menu(Menu::None);++f.runId;
                        if(f.briefing==Briefing::Practice && f.lesson==2)beginWalk();
                        else briefing(Briefing::Demo);
                    }
                    else if(launch_path::transfer(f.briefing))startMission();
                    else {enter(Chapter::Tower);f.trainingPending=true;}
                }else enter(f.chapter);
            }
            if(i==3){helpFrom=f.menu;menu(Menu::Help);}
            if(i==4)menu(Menu::Title);
            if(i==5)quit=true;
            break;
        case Menu::End:
            if(i==0)enter(Chapter::Roam);
            if(i==1)menu(Menu::Title);
            if(i==2)quit=true;
            break;
        case Menu::Failed:
            if(i==0)enter(Chapter::Battle);else menu(Menu::Title);
            break;
        case Menu::Help:menu(helpFrom);break;
        case Menu::None:break;
        }
    }
    void point(const FlightInput& in){
        auto ray=gaze;
        Point3 start=f.eye;
        if(in.hasAim && !in.pinch){
            ray=forward(in.aim.orientation);
            start=start+turn(xyz(in.aim.position)-head,worldYaw);
        }
        auto local=turn(start-f.panel,-f.panelYaw);
        ray=turn(ray,worldYaw-f.panelYaw);
        float t=ray.z<-.001f?-local.z/ray.z:-1;
        Point3 q=local+ray*t;
        f.u=.5f+q.x/yxui::width;f.v=.5f-q.y/yxui::height;
        f.pointing=t>0 && f.u>=0 && f.u<=1 && f.v>=0 && f.v<=1;
        int hit=f.pointing?yxui::hit(f.menu,f.u,f.v):-1;
        auto enabled=[&](int i){return i>=0 && (f.menu!=Menu::Title || i!=1 || f.hasSave);};
        if(hit!=lastHit && enabled(hit) && !stickMode)f.selected=hit;
        lastHit=hit;
        if(std::abs(in.ly)<.34f)navHeld=false;
        if(std::abs(in.ly)>.67f && !navHeld){
            stickMode=navHeld=true;
            int n=yxui::count(f.menu);
            do { f.selected=(f.selected+n+(in.ly<0?1:-1))%n; }while(!enabled(f.selected));
        }
        if(blockInput>0 || !in.focused)return;
        if(in.quality || in.pause){
            if(f.menu==Menu::Pause)menu(Menu::None);
            else if(f.menu==Menu::Help)menu(helpFrom);
            else if(f.menu!=Menu::Title)menu(Menu::Title);
            else anchorMenu=true;
        }else if(in.next)choose();
        else if((in.click || in.pinch) && enabled(hit)){f.selected=hit;choose();}
    }
    #include "combat.inl"
    #include "transfer.inl"
    #include "induction.inl"
    #include "guide.inl"
    void steerGate(const FlightInput& in,float dt){
        auto& g=f.gate;
        g.elapsed=f.time;
        if(g.lockTime>=0){
            g.lockTime+=dt;
            if(g.lockTime>=GateFlight::end)enter(Chapter::Arrival);
            return;
        }
        if(f.time<2 || blockInput>0)return;
        const float thrust=axis(in.ly), side=axis(in.lx), lift=axis(in.ry);
        // Thruster spool and active braking. The final 180 m are a capture
        // corridor, so even at full thrust we can stop outside the hardware.
        const float cap=std::min(GateFlight::maxSpeed,24.f+std::max(0.f,g.range-GateFlight::hold));
        const float requested=thrust>=0?cap*thrust:125.f*thrust;
        g.speed+=(requested-g.speed)*(1-std::exp(-dt*(thrust==0?7.f:3.6f)));
        if(std::abs(g.speed)<.01f && !thrust)g.speed=0;
        g.range=std::clamp(g.range-g.speed*dt,GateFlight::hold,GateFlight::start);
        if((g.range<=GateFlight::hold && g.speed>0) || (g.range>=GateFlight::start && g.speed<0))g.speed=0;
        auto trim=[&](float& pos,float& velocity,float input,float limit){
            // Let a deliberate correction override the flight director. No
            // heading change from looking around or turning the pilot seat.
            const float gain=.20f+.62f*(1-ease((g.range-GateFlight::hold)/840.f));
            const float assist=-std::clamp(pos*gain,-114.f,114.f)*std::max(0.f,thrust);
            float target=input!=0?input*130.f:assist;
            velocity+=(target-velocity)*(1-std::exp(-dt*6.f));
            pos=std::clamp(pos+velocity*dt,-limit,limit);
        };
        trim(g.x,g.lateral,side,g.range*.60f);
        trim(g.y,g.vertical,lift,g.range*.41f);
        if(g.range<=GateFlight::hold && std::hypot(g.x,g.y)<=GateFlight::tolerance)
            g.lockTime=0;
    }
    void explore(const FlightInput& in,float dt){
        if(blockInput<=0 && (in.next || in.click || in.pinch))f.autopilot=!f.autopilot;
        const float turnInput=axis(in.rx);
        if(turnInput!=0){
            offsetYaw=std::remainder(offsetYaw-turnInput*dt*1.34f,2*pi);
            lookHold=2;
        }else if(f.autopilot && (lookHold-=dt)<=0){
            // Ease out of a manual pan with no sudden snap back. Physical
            // head motion stays one-to-one and never steers the blade.
            offsetYaw-=std::clamp(offsetYaw*.65f,-.09f,.09f)*ease(-lookHold/1.5f)*dt;
        }
        auto& route=tour::course();
        float before=move;
        float desired=f.autopilot?1.f:axis(in.ly);
        tourSpeed+=std::clamp(desired-tourSpeed,-dt*1.3f,dt*1.3f);
        move=std::clamp(move+dt*tourSpeed,0.f,route.seconds);
        if(int(move/20)!=int(before/20))remember();
        if(move>=route.seconds){
            if((confirmTime+=dt)>=4.f){remember();menu(Menu::End);}
        }else confirmTime=0;
    }
    void travel(const FlightInput& in,float dt){
        bool onRoute=f.chapter==Chapter::Climb;
        bool free=f.chapter==Chapter::Roam;
        if(!free && blockInput<=0 && (in.next || in.click || in.pinch)){
            f.autopilot=!f.autopilot;
            if(!onRoute && f.autopilot)approach.resume(pilot,offsetYaw);
        }
        float forward=axis(in.ly),side=axis(in.lx);
        float x=axis(in.rx),y=axis(in.ry);
        if(std::abs(x)<.25f*std::abs(y))x=0;
        if(std::abs(y)<.25f*std::abs(x))y=0;
        offsetYaw=std::remainder(offsetYaw-x*dt*1.34f,2*pi);
        if(onRoute){
            float speed=routeSpeed(move);
            float old=move;
            move=std::clamp(move+dt*speed*(f.autopilot?1.f:forward),0.f,length);
            if(f.autopilot)strafe*=std::exp(-dt*2);
            else strafe=std::clamp(strafe+side*dt*1.4f,-.74f,.74f);
            if(int(move/40)!=int(old/40))remember();
            if(move>=length-.01f){
                const float look=offsetYaw;
                enter(Chapter::Shrine);
                offsetYaw=look;
            }
        }else if(!free && f.autopilot){
            approach.elapsed+=dt;
            pilot=approach.position();
            offsetYaw=approach.facing();
            if(approach.elapsed>=approach.seconds)
                enter(Chapter::Climb,(approach.elapsed-approach.seconds)*cruise);
        }else{
            const float speed=(free?18.f:21.f)/std::max(1.f,std::hypot(side,forward));
            pilot=pilot+turn({side*speed*dt,y*dt*14,-forward*speed*dt},offsetYaw+body-heading);
            if(!free){
                pilot.x=std::clamp(pilot.x,-130.f,34.f);
                pilot.z=std::clamp(pilot.z,landing.z,-48.f);
                pilot.y=std::clamp(pilot.y,landing.y,226.f);
                if(norm(landing-pilot)<3.f){
                    approach.resume(pilot,offsetYaw);
                    f.autopilot=true;
                }
            }
        }
    }
    bool map()const{
        return !f.titleScene && (f.chapter>=Chapter::Impact ||
            (f.chapter==Chapter::Descent && f.time>=Landing::mapStart));
    }
    void stage(){
        const Chapter c=f.chapter;
        const float t=f.time;
        f.hatch=0;f.fade=0;f.caption=0;f.ride=false;f.bladePitch=0;
        f.duelTime=-1;
        if(!f.titleScene){
            if(c==Chapter::Descent || c==Chapter::Impact){
                const float age=t+duel::contact-Landing::contact-(c==Chapter::Descent?Landing::descent:0.f);
                if(age>=0)f.duelTime=age;
            }else if(c==Chapter::Battle) f.duelTime=std::min(duel::duration,t+duel::contact);
            else if(c==Chapter::Victory) f.duelTime=duel::duration;
            if(f.duelTime>=0){
                const float at=f.duelTime;
                f.demon=duel::boss(at);f.demonYaw=duel::yaw(at);
                f.barrage=(at>=2.5f && at<14.5f) || (at>=19.85f && at<25.85f);
                f.bossHp=1;
                for(auto cut:duel::cuts)if(at>=cut.time)f.bossHp-=.10f;
                f.bossHp=std::max(0.f,f.bossHp);
            }
        }
        f.cockpit=false;f.systems=f.warning=f.sensorBlend=0;
        f.showDemon=f.duelTime>=0 && f.duelTime<duel::cutoff;f.showMech=false;
        f.mechYaw=pi;
        Point3 target{};
        float yaw=0;
        if(f.titleScene || c<=Chapter::Impact){
            directLaunch(f,target);
            if(!f.titleScene){
                if(launch_path::training(f.briefing))trainingStage(target);
                else if(c==Chapter::Tower && f.briefing==Briefing::None){
                    f.fade=1-ease(t/.5f);
                    if(f.trainingPending){
                        if(t>=boarding::ready && f.flightView==FlightView::Chase){
                            f.cockpit=false;f.showMech=true;f.sensorBlend=0;
                            f.eye={78,67,9};target={0,42,0};
                        }
                        f.fade=std::max(f.fade,ease((t-linkTime+.32f)/.32f));
                    }
                    if(f.returning)f.fade=1-ease((t-boarding::ready)/.32f);
                }
                if(viewTransition>0)f.fade=std::max(f.fade,ease(1-std::abs(viewTransition-.2f)/.2f));

            }
        }else{
            f.mech=parking;
            f.showMech=true;
            if(c==Chapter::Battle || c==Chapter::Victory){
                // Use the first parry as the cut to the pursuit camera.
                // A manually selected pilot or chase view always wins.
                f.cockpit=c==Chapter::Battle && (f.flightView==FlightView::Pilot ||
                    (f.flightView==FlightView::Cinematic && f.duelTime<duel::guards[0]));
                battleStage(target);
            }else if(c==Chapter::Egress || c==Chapter::Glide){
                const bool out=c==Chapter::Egress;
                f.fade=out?1-ease(t/.48f):0;
                f.hatch=out?ease(t/1.9f):1-ease(t/2);
                f.mechYaw=pi-boarding::yaw*(out?1:1-ease((t-2)/3));
                f.eye=out?mix(sill+Point3{0,0,.70f},ledge,boarding::travel(t-1.5f,4.5f,.8f)):leaving(t);
                const float facing=out?0:leavingYaw(t);
                target=f.eye+turn({0,0,-1},facing);
                f.ride=true;
                f.blade=f.eye-Point3{0,1.65f,0};
                if(out){
                    f.blade.z=ledge.z;
                    f.blade.y-=1.2f*(1-ease((t-.55f)/1.85f));
                }
                f.bladeYaw=facing+pi;
            }else if(c==Chapter::Explore){
                auto view=tour::course().sample(move,f);
                f.eye=view.eye;
                yaw=view.yaw+offsetYaw;
                f.ride=true;
                f.blade=f.eye-Point3{0,1.65f,0};
                f.bladeYaw=view.yaw+pi;
                f.bladePitch=view.pitch;
            }else if(c==Chapter::Flight || c==Chapter::Roam){
                f.eye=pilot;
                target=f.eye+turn({0,0,-1},offsetYaw);
                f.ride=true;
                f.bladeYaw=offsetYaw+pi;
                f.blade=f.eye-Point3{0,1.65f,0};
                f.distance=norm(landing-pilot);f.objectiveDy=landing.y-pilot.y;
                f.progress=1-clamp(f.distance/norm(landing-airborne));
            }else{
                bool shrine=c==Chapter::Shrine;
                if(shrine)move=length;
                f.eye=ridePath(move,strafe*(1-ease((move-length+5)/5)));
                f.objective=move<129.51f?0:move<374.94f?1:move<661.59f?2:3;
                f.distance=std::max(0.f,length-move);
                f.progress=move/length;
                Point3 ahead=path(move+7)-path(move-7);
                Point3 aim={-215,229.15f,-569.8f};
                float facing=yawTo({},ahead);
                float endYaw=yawTo(f.eye,aim);
                facing+=std::remainder(endYaw-facing,2*pi)*ease((move-length+10)/10);
                target=f.eye+turn({0,0,-1},facing+offsetYaw);
                f.ride=true;
                f.blade=f.eye-Point3{0,1.65f,0};
                f.bladeYaw=facing+pi;
                const auto slope=ridePath(move+3)-ridePath(move-3);
                f.bladePitch=.72f*std::atan2(slope.y,std::hypot(slope.x,slope.z));
                if(shrine && f.confirmed)f.eye.y-=.16f*ease(confirmTime/.65f)*(1-ease((confirmTime-.7f)/.65f));
            }
        }
        // The tour already has its analytic yaw, no need to recover it by
        // subtracting two world coordinates at a one-metre separation.
        if(c!=Chapter::Explore || f.titleScene)yaw=yawTo(f.eye,target);
        worldYaw=yaw-heading+(f.cockpit ? f.swivel:0.f);
        f.eye=f.eye+turn(head-origin,worldYaw);
        if(c!=Chapter::Battle)f.objectiveDir=std::remainder(worldYaw+body-(c==Chapter::Flight?yawTo(f.eye,landing):yaw-offsetYaw),2*pi);
        transferHud();
        if(f.briefing==Briefing::Shuttle)f.fade=std::max(f.fade,1-ease(f.briefTime/.35f));
        light=c<Chapter::Victory?anchor:c<=Chapter::Egress?f.mech:f.eye;
        if(f.menu==Menu::None || anchorMenu){
            f.panelYaw=worldYaw+body;
            f.panel=f.eye+turn({0,0,-2.25f},f.panelYaw);
            anchorMenu=false;
        }
        if(f.menu!=Menu::None)f.fade=0;
        guide();
    }
    void step(const XrView* views,XrTime now,const FlightInput& in,bool loaded){
        float dt=previous?std::clamp(float(now-previous)*1e-9f,0.f,.10f):0;
        auto gap=now-previous;
        previous=now;
        auto left=views[0].pose,right=views[1].pose;
        head=(xyz(left.position)+xyz(right.position))*.5f;
        gaze=(forward(left.orientation)+forward(right.orientation))*.5f;
        if(std::hypot(gaze.x,gaze.z)>.03f)body=std::atan2(-gaze.x,-gaze.z);
        f.poseMask=1|in.gripMask;
        f.squeezeMask=in.coupled?3u:in.squeezeMask;
        auto row=[&](int i,XrPosef pose,Point3 p){
            auto* a=f.poses+7*i;auto q=pose.orientation;
            a[0]=p.x;a[1]=p.y;a[2]=p.z;a[3]=q.x;a[4]=q.y;a[5]=q.z;a[6]=q.w;
        };
        row(0,left,head);
        for(int i=0;i<2;i++)row(i+1,in.grips[i],xyz(in.grips[i].position));
        if(!initialized || f.loading){
            initialized=true;origin=head;heading=body;anchorMenu=true;
            blockInput=.25f;
        }
        f.loading=!loaded;
        f.clock+=dt;
        f.dt=0;
        blockInput=std::max(0.f,blockInput-dt);
        if(!loaded){stage();return;}
        if(f.menu==Menu::None && (!in.focused || gap>750000000LL || in.quality || in.pause)){
            remember();
            menu(Menu::Pause);
        }
        if(f.menu!=Menu::None){
            stage();
            point(in);
            if(f.titleScene && in.focused)f.dt=dt;
        }else{
            const float lastTime=f.time;
            f.dt=dt;simTime+=dt;f.time+=dt;
            const bool battle=f.chapter==Chapter::Battle;
            const bool field=f.chapter==Chapter::Tower && (launch_path::training(f.briefing) ||
                (f.briefing==Briefing::None && f.time>=boarding::ready));
            if(field || battle || (f.chapter>=Chapter::Launch && f.chapter<=Chapter::Impact)){
                bool change=in.next;
                const bool continuous=f.chapter>=Chapter::Launch && f.chapter<=Chapter::Descent;
                if(change && blockInput<=0 && viewTransition<=0 && f.time>=.25f && (field || battle || continuous || f.time<f.duration-.5f) && f.fade<.05f)
                    viewTransition=.4f;
                if(viewTransition>0){
                    float before=viewTransition;
                    viewTransition=std::max(0.f,before-dt);
                    if(before>.2f && viewTransition<=.2f){
                        f.flightView=f.cockpit?FlightView::Chase:FlightView::Pilot;
                        viewTransition=.2f;
                    }
                }
            }
            if(!launch_path::training(f.briefing) && f.cockpit && f.chapter<=Chapter::Battle &&
               (f.chapter!=Chapter::Tower || f.time>=boarding::seated) && blockInput<=0){
                // Rotate just the central chair and its tracked occupant. The
                // screens keep their position in the vehicle as the pilot turns.
                const float x=axis(in.rx);
                if(in.stickClick)homeChair=true;
                if(x!=0)homeChair=false;
                if(homeChair){
                    swivelRate=0;
                    f.swivel-=std::clamp(f.swivel,-1.9f*dt,1.9f*dt);
                    if(std::abs(f.swivel)<.0001f){homeChair=false;f.swivel=0;}
                }else{
                    swivelRate+=(-1.37f*x-swivelRate)*(1-std::exp(-15.f*dt));
                    f.swivel=std::remainder(f.swivel+swivelRate*dt,2*pi);
                }
            }else swivelRate=0;
            switch(f.chapter){
            case Chapter::Tower:{
                if(f.briefing!=Briefing::None){induction(in,dt);break;}
                if(lastTime<boarding::duration && f.time>=boarding::duration){
                    f.walkToSeat=true;
                    blockInput=.22f;
                }
                if(f.walkToSeat){
                    walkAisle(in,dt);
                    break;
                }
                if(f.trainingPending){
                    if(f.time>=linkTime)beginWalk();
                    break;
                }
                if(f.time>=boarding::fire)enter(Chapter::Launch);
                break;
            }
            case Chapter::Rift:steerGate(in,dt);break;

            case Chapter::Flight:case Chapter::Climb:case Chapter::Roam:travel(in,dt);break;
            case Chapter::Shrine:
                if(f.time>=7.f || (blockInput<=0 && (in.next||in.click||in.pinch)))f.confirmed=true;
                if(f.confirmed && (confirmTime+=dt)>2.1f)enter(Chapter::Explore);
                break;
            case Chapter::Explore:
                explore(in,dt);
                break;
            default:
                if(f.time>=f.duration){
                    const float carry=f.time-f.duration;
                    const bool joined=f.chapter>=Chapter::Arrival && f.chapter<=Chapter::Glide;
                    enter(Chapter(int(f.chapter)+1));
                    if(joined)f.time=carry;
                    if(f.chapter==Chapter::Flight)travel({},carry);
                }
                break;
            }
        }
        stage();
    }
};
}
