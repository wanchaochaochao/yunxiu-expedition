#pragma once
#include "../boarding.hpp"
#include "layout.hpp"
#include "atlas.hpp"
#include <algorithm>
#include <initializer_list>
#include <cmath>

namespace yxui {
struct Stamp {
    Rect rect;
    float u,v,du,dv;
    uint32_t top,bottom;
};
static_assert(sizeof(Stamp)==40);

// Rectangles are in design units, with the origin in the upper left. One
// instance per phrase/mark, one draw for the whole stereo panel.
struct Canvas {
    using Mark=art::Mark;
    using Color=uint32_t;
    static constexpr unsigned capacity=256;
    static constexpr Color ivory=0xfff9e6, gold=0xf4cf87, teal=0x86f5ec, white=0xe7f9ff;
    static constexpr Color ink=0x061324, jade=0x104052, mist=0xaccede, coral=0xff816b;
    Stamp* marks;
    unsigned size=0;

    static Color rgba(Color c,float a) {
        return ((c>>16)&255u)|(c&0xff00u)|((c&255u)<<16)|(uint32_t(std::clamp(a,0.f,1.f)*255+.5f)<<24);
    }
    void put(Mark m,Rect b,Color c,float a=1,Color c2=0) {
        if(a<=0 || size>=capacity || !b.w || !b.h) return;
        // On tiny progress bars sample the center of the solid mask.
        if(m.x==art::Flat.x && m.y==art::Flat.y) m={m.x+31,m.y+31,1,1};
        constexpr float u=1.f/art::width, v=1.f/art::height;
        marks[size++]={b,u*m.x,v*m.y,u*m.w,v*m.h,rgba(c,a),rgba(c2?c2:c,a)};
    }
    void fill(float x,float y,float w,float h,Color c,float a=1) {
        put(art::Flat,{x,y,w,h},c,a);
    }
    void mark(Mark m,float x,float y,float w,float h,Color c,float a=1,Color c2=0) {
        put(m,{x-w*.5f,y-h*.5f,w,h},c,a,c2);
    }
    static float span(Mark m,float h) { return h*m.w/m.h; }
    void label(Mark m,float x,float y,float h,Color c=ivory,float a=1,Color c2=0) {
        mark(m,x,y,span(m,h),h,c,a,c2);
    }
    void left(Mark m,float x,float y,float h,Color c=ivory,float a=1) {
        put(m,{x,y-h*.5f,span(m,h),h},c,a);
    }
    void flourish(float x,float y,float w,Color c) {
        fill(x-w*.5f,y-1,w*.5f-23,2,c,.66f);
        fill(x+23,y-1,w*.5f-23,2,c,.66f);
        mark(art::Star,x,y,38,26,c);
        for(float dx:{-1.f,1.f}) mark(art::Diamond,x+dx*(w*.5f+4),y,10,10,c);
    }
    static Mark chapter(Chapter c) {
        using namespace art;
        constexpr Mark names[]={cTower,cLaunch,cOrbit,cRift,cArrival,cDescent,cImpact,cBattle,
            cVictory,cEgress,cGlide,cFlight,cClimb,cShrine,cRoam,cExplore};
        return names[unsigned(c)];
    }
    void plate(float x,float y,float w,float h) {
        mark(art::Cut,x,y,w,h,0x163344,.975f,ink);
        mark(art::Cut,x,y,w-6,h-6,0x0d2033,.97f,0x071121);
        fill(x-w*.38f,y-h*.5f,w*.76f,2,gold,.68f);
        fill(x-w*.38f,y+h*.5f-2,w*.76f,2,gold,.54f);
    }
    void crest(float x,float y,float radius,float t) {
        using namespace art;
        mark(Glow,x,y,radius*3,radius*3,teal,.14f);
        mark(Orbit,x,y,radius*2,radius*2,gold,.92f);
        mark(Sword,x,y,radius*1.27f,radius*2.54f,ivory,1,gold);
        float a=t*.35f;
        x+=std::sin(a)*radius*.78f;
        y-=std::cos(a)*radius*.78f;
        mark(Glow,x,y,65,65,teal,.8f);
        mark(Star,x,y,28,28,white);
    }
    void title(const GameFrame& f) {
        using namespace art;
        const bool opening=f.menu==Menu::Title;
        float x=520;
        // A local ink wash preserves the scene through the center and edges.
        mark(Vignette,x,602,1390,1080,ink,.88f);
        mark(Vignette,x,602,1320,1000,ink,.88f);
        crest(x,opening?315:385,opening?112:90,f.clock);
        float h=opening?176:141;
        Mark m=opening?Logo:f.menu==Menu::Pause?Paused:f.menu==Menu::End?Clear:Defeat;
        label(m,x+2,594,h,ink,.9f);
        label(m,x,585,h,0xfffcf0,1,0xeed6a4);
        if(opening) {
            mark(Cut,938,623,57,101,0xc74235);
            label(TitleSeal,938,601,37,ivory);
            label(NameSeal,938,645,37,ivory);
            float y=756;
            fill(190,y-1,113,2,gold,.8f);
            fill(737,y-1,113,2,gold,.8f);
            mark(Diamond,310,y,14,14,gold);
            mark(Diamond,730,y,14,14,gold);
            label(Expedition,x,y,67,gold);
            label(TitleEn,x,848,20,mist);
        } else {
            Mark en=f.menu==Menu::Pause?PauseEn:f.menu==Menu::End?EndEn:DefeatEn;
            label(en,x,707,22,gold);
            label(f.menu==Menu::Pause?chapter(f.chapter):f.menu==Menu::End?ThankYou:TryAgain,
                  x,800,f.menu==Menu::Pause?49:39,white);
        }
    }
    static Mark action(Menu m,int i) {
        using namespace art;
        constexpr Mark title[]={Start,Load,Roam,Explore,Help,Quit};
        constexpr Mark pause[]={Resume,Skip,Restart,Help,Main,Quit};
        constexpr Mark end[]={Roam,Main,Quit};
        constexpr Mark failed[]={Retry,Main};
        return m==Menu::Title?title[i]:m==Menu::Pause?pause[i]:m==Menu::End?end[i]:
               m==Menu::Failed?failed[i]:Back;
    }
    void options(const GameFrame& f) {
        using namespace art;
        const int n=count(f.menu);
        if(f.menu!=Menu::Help) {
            const auto first=option(f.menu,0);
            float x=first.x+first.w*.5f, y=600, h=n*124+186.f;
            plate(x,y,674,h);
            mark(Mountains,x,y+h*.5f-66,590,116,teal,.23f);
            flourish(x,first.y-54,342,gold);
            flourish(x,1200-first.y+54,238,gold);
        }
        constexpr Mark digits[]={Index1,Index2,Index3,Index4,Index5,Index6};
        for(int i=0;i<n;i++) {
            auto r=option(f.menu,i);
            float x=r.x+r.w*.5f, y=r.y+r.h*.5f;
            bool off=f.menu==Menu::Title && i==1 && !f.hasSave;
            bool sel=f.selected==i && !off;
            if(sel) {
                mark(Glow,x,y,845,208,gold,.26f);
                put(Ribbon,r,0xfff2c4,1,0xe1ae63);
                fill(x-r.w*.43f,y-50,r.w*.86f,2,white,.9f);
                float a=8*std::sin(3*f.clock);
                mark(Arrow,x+r.w*.39f+a,y,32,32,ink);
                mark(Star,x-r.w*.5f-14,y,38,38,ivory);
            } else {
                put(Ribbon,r,0x143647,off?.33f:.75f,0x112637);
            }
            if(f.menu!=Menu::Help) {
                label(digits[i],r.x+65,y,24,sel?ink:mist,off?.56f:.86f);
                fill(r.x+104,y-17,2,34,sel?ink:gold,.48f);
            }
            const auto name=action(f.menu,i);
            label(name,x+(off?-27:10),y,name.w>390?45:49,sel?ink:ivory,off?.53f:1.f);
            if(off) label(Inactive,r.x+r.w-91,y,29,mist,.79f);
        }
        mark(Ribbon,900,1115,1030,83,ink,.967f);
        label(Hint,900,1115,42,white);
    }
    void help() {
        using namespace art;
        plate(900,555,1630,992);
        label(Controls,900,127,75);
        label(HelpEn,900,196,22,gold);
        fill(899,245,2,623,gold,.32f);
        auto group=[&](float x,float y,Mark heading,std::initializer_list<Mark> lines) {
            mark(Lozenge,x+18,y,34,34,gold);
            mark(Diamond,x+18,y,13,13,gold);
            left(heading,x+58,y,44,gold);
            const float lead=span(heading,44)+83;
            fill(x+lead,y-1,640-lead,2,gold,.4f);
            for(auto line:lines){
                y+=53;
                left(line,x,y,37,white);
            }
        };
        group(173,254,General,{Nav,Confirm,PauseHelp});
        group(173,518,Pilot,{Ignition,AutoLaunch,SitHelp,CameraHelp,GateHelp});
        group(967,250,Combat,{StrideHelp,PairLine,GripHelp,FieldHelp,FightHelp,FightView});
        group(967,673,Travel,{AutoHelp,FlightHelp,ClimbHelp,SaluteHelp});
    }

    // One thin pane at the upper edge of the stereo anchor. It is level
    // with the horizon and leaves the centre and the low telemetry rail free.
    static constexpr Color frost=0x97eaff,blue=0x41caff,glass=0x041933;
    void pane(float y,float width,float h,Color accent=blue,float opacity=1) {
        float x=900-width*.5f,top=y-h*.5f;
        mark(art::Cut,900,y,width,h,glass,.72f*opacity,0x062b44);
        fill(x+30,top,width-60,2,accent,.55f*opacity);
        fill(x+30,top+h-2,width-60,2,accent,.35f*opacity);
        for(float s:{-1.f,1.f}){
            float edge=900+s*(width*.5f-15);
            fill(edge-2,y-12,4,24,accent,opacity);
            fill(edge-s*9-2,y-6,4,12,accent,.58f*opacity);
        }
    }
    void iceLabel(Mark text,float x,float y,float h,Color c=white,float opacity=1){
        label(text,x+1,y+3,h,0x04132b,.84f*opacity);
        label(text,x,y,h,c,opacity);
    }
    void prompt(Mark text,float y,float h,Color accent=blue,float opacity=1){
        pane(y,span(text,h)+122,h+38,accent,opacity);
        iceLabel(text,900,y,h,white,opacity);
    }
    void battle(const GameFrame& f) {
        using namespace art;
        // All cuts are driven by the authored R19 motion. Keep the view
        // clear once the first parry and the introduction have passed.
        const float a=std::clamp(std::min(f.time-.9f,4.8f-f.time)/.32f,0.f,1.f);
        if(a>0)prompt(DuelTip,124,37,teal,a);
    }
    void flightDeck(const GameFrame& f){
        using namespace art;
        if(f.chapter==Chapter::Tower){
            const bool ready=f.time>=boarding::ready && !f.trainingPending;
            Mark line=ready?Clearance:f.systems>=1.f?Rehearsal:f.systems>.02f?Boot:SeatLock;
            Mark sub=f.systems>=1.f?FlightViewTip:SitTip;
            if(f.time>=boarding::duration && f.time<boarding::seated){prompt(Seating,143,41);return;}
            if(f.time>=boarding::seated && f.time<boarding::sealed){prompt(SealDoor,143,41);return;}
            if(f.time>=boarding::sealed && f.time<boarding::ready){
                if(f.sensorBlend>.98f){prompt(CheckBlade,143,39);return;}
                const float w=span(Neural,41)+126;
                pane(140,w,108);
                iceLabel(Neural,900,129,41);
                fill(942-w*.5f,172,w-84,5,blue,.32f);
                fill(942-w*.5f,172,(w-84)*f.sensorBlend,5,teal);
                return;
            }
            if(f.trainingPending && f.time<boarding::ready+2.f && f.cockpit && f.systems>=1.f){
                prompt(CheckBlade,143,39);return;
            }
            if(ready){
                comms(f,true);
                if(f.time>=boarding::countdown){
                    constexpr Mark count[]={Digit3,Digit2,Digit1};
                    const float s=f.time-boarding::countdown;
                    const int k=std::clamp(int(s),0,2);
                    pane(235,470,310,gold);
                    iceLabel(CountLabel,900,136,37,gold);
                    iceLabel(count[k],900,244,121+20*std::exp(-7.f*(s-k)),ivory);
                    for(int i=0;i<3;++i)fill(753+i*100,341,94,6,i<k?teal:i==k?gold:blue,i<=k?1.f:.27f);
                    return;
                }
            }
            float w=std::max(span(line,43),span(sub,36))+126;
            pane(148,w,148);
            iceLabel(line,900,116,43);
            iceLabel(sub,900,177,36,frost);
            float ratio=ready?(f.time-boarding::ready)/(boarding::countdown-boarding::ready):f.systems;
            fill(942-w*.5f,210,w-84,5,blue,.32f);
            fill(942-w*.5f,210,(w-84)*std::clamp(ratio,0.f,1.f),5,teal);
            return;
        }
        if(f.warning>.6f)prompt(Alarm,124,41,coral,std::min(1.f,(f.warning-.6f)*5));
        else if(f.chapter==Chapter::Launch && f.time<5.f)prompt(f.time<1.45f?Startup:LookDown,124,41);
        else if(f.time<8.f)prompt(FlightViewTip,124,41);
    }
    void meter(float x,float y,float w,float p,Color c) {
        fill(x,y,w,14,0x416074,.73f);
        fill(x,y,w*std::clamp(p,0.f,1.f),14,c);
        for(int i=1;i<5;i++) fill(x+w*i*.2f,y,3,14,ink,.76f);
    }
    void distanceLabel(float x,float y,float meters,float opacity=1,bool allowKm=false) {
        using namespace art;
        constexpr Mark numbers[]={Digit0,Digit1,Digit2,Digit3,Digit4,Digit5,Digit6,Digit7,Digit8,Digit9};
        const bool km=allowKm && meters>=999.5f;
        int n=int(std::clamp((km?meters*.01f:meters)+.5f,0.f,99999.f));
        label(km?Kilometers:Digit10,x,y+6,26,white,opacity);
        if(km){
            label(numbers[n%10],x-42,y,37,white,opacity);
            fill(x-64,y+12,6,6,white,opacity);
            x-=52;
            n/=10;
        }
        do {
            x-=29;
            label(numbers[n%10],x,y,37,white,opacity);
            n/=10;
        } while(n>0);
    }
    void landing(const GameFrame& f) {
        using namespace art;
        // One continuous readout in both views. Leave the planet's limb,
        // instruments and subtitle strip unobstructed.
        const float a=f.chapter==Chapter::Arrival?std::clamp(f.time/.65f,0.f,1.f):
            f.chapter==Chapter::Impact?std::clamp((Landing::contact-f.time)/.46f,0.f,1.f):1.f;
        mark(Cut,270,124,434,106,glass,.78f*a,0x062b44);
        iceLabel(AboveGround,169,111,33,teal,a);
        distanceLabel(419,111,f.distance,a,true);
        const float length=344*std::clamp(f.progress,0.f,1.f);
        fill(98,151,344,4,blue,.39f*a);
        fill(98,151,length,4,teal,a);
        mark(Lozenge,442,153,21,21,gold,a);
        mark(Diamond,98+length,153,15,15,teal,a);
        // The pressure warning in the earlier cloud deck is unrelated
        // to target lock. Only announce Jinque when the rig is present.
        const float lock=std::clamp(std::min(f.duelTime-.42f,4.1f-f.duelTime)/.34f,0.f,1.f);
        if(lock>0)prompt(Alarm,124,41,coral,a*lock);
    }
    void navigation(const GameFrame& f) {
        using namespace art;
        bool climb=f.chapter==Chapter::Climb;
        constexpr Mark stops[]={Steps1,Steps2,Steps3,Steps4};
        Mark dest=climb?stops[std::clamp(f.objective,0,3)]:Destination;
        mark(Ribbon,900,993,1300,185,ink,.97f);
        left(dest,302,960,climb?34:43,gold);
        distanceLabel(714,960,f.distance);
        left(f.autopilot?Auto:Manual,760,960,42,white);
        if(!f.autopilot) left(climb?FlyRoute:Move,760,1032,36,mist);
        else meter(760,1024,501,f.progress,teal);
        float a=std::clamp(f.objectiveDir/1.22f,-1.f,1.f);
        fill(337,1033,300,2,mist,.78f);
        fill(486,1015,3,38,white,.65f);
        float x=487+150*a;
        if(std::abs(a)>.98f) mark(Arrow,x,1034,a*31,37,gold);
        else mark(Diamond,x,1034,25,27,teal);
        if(!climb){
            if(f.objectiveDy<-2){
                left(Lower,1294,960,32,teal);
                distanceLabel(1464,960,-f.objectiveDy);
            }else left(Aligned,1294,960,32,teal);
        }
        if(climb) for(int i=0;i<4;i++)
            mark(i<f.objective?Diamond:Lozenge,1350+i*33.f,960,22,22,gold);
    }
    void tourCard(const GameFrame& f){
        using namespace art;
        if(!f.autopilot || f.time<7){
            mark(Ribbon,900,1010,1240,160,ink,.94f);
            label(cExplore,488,994,43,gold);
            distanceLabel(753,995,f.distance,1,true);
            label(f.autopilot?Auto:Manual,1117,994,38,white);
            if(f.autopilot)meter(412,1040,954,f.progress,teal);
            else label(FlyRoute,1108,1048,30,mist);
            return;
        }
        // Leave the panorama completely clear between named overlooks.
        const float a=f.caption;
        if(a<=0 || unsigned(f.objective)>=sizeof(sights)/sizeof(*sights))return;
        const auto name=sights[f.objective];
        mark(Ribbon,510,172,730,118,ink,.86f*a);
        mark(Diamond,228,168,16,16,gold,a);
        left(name,262,165,43,gold,a);
        distanceLabel(767,165,f.distance,a,true);
        fill(242,205,539,4,mist,.46f*a);
        fill(242,205,539*f.progress,4,teal,a);
    }
    void hint(Mark m) {
        float h=41;
        mark(art::Ribbon,900,1019,span(m,h)+174,92,ink,.975f);
        label(m,900,1019,h,ivory);
    }
    void dialogue(const GameFrame& f) {
        using namespace art;
        if(f.voice<=0 || unsigned(f.voice)>=sizeof(spoken)/sizeof(*spoken))return;
        const bool radio=command[f.voice];
        const auto line=spoken[f.voice];
        // Float above the route console during travel. Keep the entire blade
        // silhouette clear during the 19 second demonstration.
        const bool travel=f.chapter==Chapter::Climb || f.chapter==Chapter::Flight ||
            f.chapter==Chapter::Roam || f.chapter==Chapter::Shrine || f.chapter==Chapter::Explore;
        const bool lowBlade=f.briefing==Briefing::Demo && f.briefTime<12.f;
        const float y=travel?804:lowBlade?233:f.briefing==Briefing::Shuttle?1100:1053;
        const float h=std::min(39.f,1260.f*line.h/line.w);
        const float width=std::max(610.f,span(line,h)+140);
        const Color id=radio?gold:frost;
        mark(Cut,900,y,width,127,0x031321,.91f,ink);
        const float left=900-width*.5f+51;
        fill(left,y-39,3,79,id);
        iceLabel(radio?Callsign:Copilot,900,y-29,29,id);
        iceLabel(line,900,y+22,h);
        for(int j=0;j<6;j++){
            const float a=7+17*std::abs(std::sin(f.voiceTime*12.f+j*.71f)*std::cos(f.voiceTime*5.f-j*.86f));
            fill(710+8*j,y-29-a*.5f,4,a,id);
            fill(1086-8*j,y-29-a*.5f,4,a,id);
        }
    }
    void comms(const GameFrame& f,bool clearance=false){
        using namespace art;
        const bool gate=f.chapter==Chapter::Rift;
        const float t=gate?(f.gate.lockTime<0?f.time:f.gate.lockTime):clearance?f.time-boarding::ready:f.walkTime;
        const auto smooth=[](float x){
            x=std::clamp(x,0.f,1.f);return x*x*(3-2*x);
        };
        const float alpha=gate?smooth(t/.38f)*smooth(((f.gate.lockTime<0?8.6f:GateFlight::jump)-t)/.54f):
            clearance?smooth(t/.4f)*smooth((boarding::fire-f.time)/.32f):
            smooth((t-1.85f)/.28f)*smooth((15.22f-t)/.34f);
        if(alpha<=0)return;
        // Open as a full radio window, dock to the left before the aircraft
        // arrives. The path and door remain readable during the final lines.
        const float dock=clearance?1:smooth((t-7.1f)/.85f);
        const float x=900-596*dock, y=521-30*dock;
        const float side=(gate?272:564-228*dock)*(.90f+.10f*alpha);
        const float w=side+82, h=side+170;
        float base=y-h*.5f;
        mark(Cut,x,y,w,h,0x061321,.94f*alpha,0x092943);
        fill(x-w*.5f+28,base,w-56,3,teal,.92f*alpha);
        fill(x-w*.5f+28,base+h-3,w-56,3,blue,.72f*alpha);
        left(!clearance && t<3.68f?PriorityCall:CommandLink,x-side*.5f,base+41,31,teal,alpha);
        for(int i=0;i<5;i++)fill(x+side*.5f-58+12*i,base+53-(i+1)*6,7,(i+1)*6,teal,alpha);
        unsigned start=size;
        mark(Portrait,x,base+76+side*.5f,side,side,0xffffff,alpha);
        if(size>start)marks[size-1].dv*=-1;
        for(float sign:{-1.f,1.f}){
            const float l=x+sign*side*.5f;
            fill(l,base+74,-sign*42,3,frost,alpha);
            fill(l-2,base+74,3,45,frost,alpha);
            fill(l,base+73+side,-sign*42,3,frost,alpha);
            fill(l-2,base+33+side,3,42,frost,alpha);
        }
        const float scale=1-.28f*dock;
        left(CommandName,x-side*.5f,base+h-49,55*scale,ivory,alpha);
        left(CommandOffice,x-side*.5f+151*scale,base+h-46,32*scale,frost,alpha);
    }
    void onFoot(const GameFrame& f){
        using namespace art;
        const bool street=f.briefing==Briefing::Street;
        if(street && f.walkLesson<2){
            const bool first=f.walkLesson==0;
            pane(172,1110,160);
            iceLabel(first?Index1:Index2,460,158,54,teal);
            iceLabel(first?MoverTip:YawTip,943,152,46);
            fill(487,215,826,7,jade);
            fill(487,215,826*f.walkProgress,7,teal);
            return;
        }
        if(street && f.walkLesson==2){
            if(f.walkTime<1.9f)prompt(Earth,148,38);
            comms(f);
            return;
        }
        if(f.onLift || (street && f.walkLesson==4)){
            prompt(street?OnBoard:OnDeck,165,40);
            return;
        }
        const float d=f.objectiveDir;
        const bool aligned=std::abs(d)<.13f;
        pane(158,1170,169);
        left(street?BoardNow:LiftNow,388,121,44,ivory);
        distanceLabel(948,121,f.distance);
        iceLabel(aligned?Ahead:d<0?AlignLeft:AlignRight,1254,120,34,teal);
        mark(aligned?Diamond:Arrow,1120,119,aligned?21.f:(d<0?-33.f:33.f),aligned?21.f:32.f,teal);
        iceLabel(ControlLine,900,196,32,mist);
    }
    void seatRoute(const GameFrame& f){
        using namespace art;
        const bool guided=f.autoSeat;
        const auto text=guided?AisleAuto:AisleGo;
        const float w=guided?850:1240;
        pane(154,w,129);
        if(guided)iceLabel(text,900,143,43);
        else {
            iceLabel(text,743,143,41);
            fill(1126,124,2,38,frost,.5f);
            iceLabel(AisleAlt,1295,143,35,teal);
        }
        fill(948-w*.5f,192,w-96,6,blue,.24f);
        fill(948-w*.5f,192,(w-96)*f.aisleDistance/boarding::aisleLength,6,teal);
    }
    void gripGuide(const GameFrame& f){
        using namespace art;
        // The middle-finger switches use the same two squeeze channels as
        // the blade solver. Trigger input and pose validity are separate.
        const unsigned held=f.squeezeMask;
        const bool ready=f.tracking;
        const Color accent=ready?teal:gold;
        mark(Cut,900,316,1248,276,ink,.90f);
        pane(316,1248,276,accent,.80f);
        const float pulse=.5f+.5f*std::sin(5.f*f.lessonTime);
        for(int i=0;i<2;i++){
            const bool down=held&(1u<<i);
            const Color c=down?teal:gold;
            const float inward=i?-1.f:1.f;
            const float x=900-inward*460;
            const float key=x+inward*8;
            mark(Handset,x,302,inward*158,221,white,1,frost);
            mark(Glow,key,306,103,114,c,down?.5f:.19f+.16f*pulse);
            mark(Squeeze,x,302,inward*158,221,c,down?1:.8f+.2f*pulse);
            const float leader=down?39:42+7*pulse;
            mark(Arrow,key+inward*leader,306,-inward*25,27,c);
            fill(key+inward*(leader+13),304,inward*(124-leader),4,c,.82f);
            mark(Diamond,key+inward*137,306,13,13,c);
            iceLabel(i?GripR:GripL,x,416,27,c);
            if(down)iceLabel(GripHeld,x+inward*114,361,25,teal);
        }
        const Mark state=ready?Linked:held==1?GripRight:held==2?GripLeft:
            held==3?(f.poseMask==7?GripSpread:GripVisible):Offline;
        iceLabel(GripOrder,900,232,35,frost);
        iceLabel(GripAction,900,304,52);
        iceLabel(state,900,378,35,accent);
        fill(647,421,506,6,blue,.28f);
        fill(647,421,506*std::clamp(f.lessonProgress,0.f,1.f),6,teal);
    }
    void intro(const GameFrame& f) {
        using namespace art;
        const auto b=f.briefing;
        const float t=f.briefTime;
        if(b==Briefing::Street || b==Briefing::Arrival){onFoot(f);return;}
        const bool practice=b==Briefing::Practice;
        const bool demo=b==Briefing::Demo;
        const bool walk=practice && f.lesson==2;
        const Mark phase=walk?(f.fieldLaunch?AtField:SimLink):practice?Practice:demo?Simulation:t<7?ToPort:FlyBy;
        const float spanTime=demo?19:32;
        const int step=walk?0:f.lesson==3?3:f.lesson+1;
        const float ratio=practice?(step+f.lessonProgress)/4:std::clamp(t/spanTime,0.f,1.f);
        // Leave the high vault clear of the status strip.
        if(demo && t>12.f)return;
        pane(118,1250,98);
        left(phase,341,117,38,ivory);
        left(walk || demo?FieldSkip:practice?SkipLab:SkipShot,1077,117,31,mist);
        fill(334,159,1132,5,teal,.22f);
        fill(334,159,1132*ratio,5,teal);
        if(b==Briefing::Shuttle && t>16.3f && t<20.2f)prompt(Orient,238,35);
        if(demo){
            int v=std::clamp(int(std::ceil(19-t)),0,19);
            if(v>=10)iceLabel(Digit1,891,117,35,teal);
            constexpr Mark digits[]={Digit0,Digit1,Digit2,Digit3,Digit4,Digit5,Digit6,Digit7,Digit8,Digit9};
            iceLabel(digits[v%10],915,117,35,teal);
            iceLabel(Second,960,116,30,mist);
        }
        if(practice){
            constexpr Mark prompts[]={TrainPair,TrainAim,TrainWalk,TrainTurn};
            constexpr Mark index[]={Index1,Index2,Index3,Index4};
            const int j=std::clamp(f.lesson,0,3);
            if(walk)distanceLabel(935,117,-boarding::fieldZ*(1-f.lessonProgress));
            else for(int i=0;i<4;++i)iceLabel(index[i],776+78*i,117,34,step==i?ivory:i<step?teal:mist,.55f+.45f*(i<=step));
            if(j==0 || (j==1 && !f.tracking)){gripGuide(f);return;}
            const Color signal=teal;
            const Mark text=f.voice>0 && unsigned(f.voice)<sizeof(spoken)/sizeof(*spoken)?
                spoken[f.voice]:(walk && f.fieldLaunch?AtField:prompts[j]);
            const float font=std::min(39.f,1250.f*text.h/text.w);
            pane(244,std::max(940.f,span(text,font)+100),135,signal);
            iceLabel(f.lessonProgress>=1?Check:f.tracking?Linked:Copilot,900,211,27,signal);
            iceLabel(text,900,263,font);
            fill(490,302,820,5,blue,.24f);
            fill(490,302,820*std::clamp(f.lessonProgress,0.f,1.f),5,signal);
        }
    }
    void gatePilot(const GameFrame& f){
        using namespace art;
        const auto& g=f.gate;
        if(g.lockTime>=GateFlight::jump)return;
        comms(f,true);
        if(g.lockTime>=GateFlight::countdown){
            const float beat=g.lockTime-GateFlight::countdown;
            const int k=std::min(2,int(beat));
            constexpr Mark digits[]={Digit3,Digit2,Digit1};
            pane(137,525,168,gold);
            iceLabel(JumpCount,820,116,41,gold);
            iceLabel(digits[k],1030,134,100+16*std::exp(-6*(beat-k)),ivory);
            for(int i=0;i<3;++i)fill(711+76*i,171,68,6,i<k?teal:i==k?gold:blue,i<=k?1.f:.28f);
        }else if(g.lockTime>=0){
            pane(135,660,130,teal);
            iceLabel(GateLock,900,116,43);
            meter(640,165,520,g.lockTime/GateFlight::countdown,teal);
        }else{
            const bool aligned=std::hypot(g.x,g.y)<=GateFlight::tolerance;
            const auto accent=aligned?teal:gold;
            const Mark adjust=std::abs(g.x)>std::abs(g.y)?(g.x>0?GateLeft:GateRight):(g.y>0?GateDown:GateUp);
            pane(142,1270,167,accent);
            left(GateGoal,330,117,43,accent);
            distanceLabel(590,117,g.range);
            iceLabel(g.range>GateFlight::hold?GatePilot:GateTrim,893,117,40);
            iceLabel(aligned?GateGuide:adjust,1370,117,38,accent);
            meter(345,176,1110,(GateFlight::start-g.range)/(GateFlight::start-GateFlight::hold),accent);
        }
    }
    void play(const GameFrame& f) {
        using namespace art;
        if(f.briefing!=Briefing::Practice)dialogue(f);
        if(f.walkToSeat){seatRoute(f);return;}
        if(f.briefing!=Briefing::None){intro(f);return;}
        if(f.chapter==Chapter::Battle) {battle(f);return;}
        if(f.chapter==Chapter::Rift){gatePilot(f);return;}
        if(f.chapter>=Chapter::Arrival && f.chapter<=Chapter::Impact){landing(f);return;}
        if(f.cockpit || (f.chapter==Chapter::Tower && f.systems>=1.f) || f.chapter==Chapter::Launch) {flightDeck(f);return;}
        if(f.chapter==Chapter::Explore){tourCard(f);return;}
        bool travel=f.chapter==Chapter::Flight || f.chapter==Chapter::Climb;
        if(travel) navigation(f);
        if(f.chapter==Chapter::Shrine && f.confirmed) {
            mark(Vignette,900,660,1060,800,ink,.925f);
            crest(900,491,100,f.clock);
            label(Saluted,900,714,105,gold);
            label(Complete,900,856,45,ivory);
            return;
        }
        if(f.chapter==Chapter::Shrine) hint(Salute);
        if(f.chapter==Chapter::Roam && f.time<8) hint(Visit);
        if((f.time<5 || f.duration>0) && !(f.chapter==Chapter::Tower && f.time>6)) {
            mark(Ribbon,451,176,616,108,ink,.964f);
            left(chapter(f.chapter),201,169,47,gold);
            left(PauseTip,570,169,31,mist);
            if(f.duration>0) {
                float p=std::clamp(f.time/f.duration,0.f,1.f);
                fill(201,209,470,5,jade);
                fill(201,209,470*p,5,teal);
            }
        }
        if(f.chapter==Chapter::Climb){
            constexpr Mark lines[]={Trail0,Trail1,Trail2,Trail3};
            constexpr float at[]={0,129.51f,374.94f,661.59f};
            int k=std::clamp(f.objective,0,3);
            float into=f.progress*727.63462f-at[k];
            if(into<32 && (k || f.time<6)){
                Mark line=lines[k];
                mark(Ribbon,900,277,span(line,37)+148,80,ink,.96f);
                label(line,900,277,37,ivory);
            }
        }
        if(f.voice)return;
        if(f.chapter==Chapter::Tower && f.time>=7.7f && f.time<11.2f)hint(BoardTip);
        if(travel || f.chapter==Chapter::Shrine || f.chapter==Chapter::Roam || f.time>5) return;
        switch(f.chapter) {
            case Chapter::Tower:hint(TowerTip);break;
            case Chapter::Launch:hint(LaunchTip);break;
            case Chapter::Orbit:hint(OrbitTip);break;
            case Chapter::Rift:hint(RiftTip);break;
            case Chapter::Egress:if(f.time>1.8f)hint(EgressTip);break;
            case Chapter::Victory:hint(VictoryTip);break;
            case Chapter::Glide:hint(GlideTip);break;
            default:break;
        }
    }
    void compose(const GameFrame& f) {
        using namespace art;
        if(f.loading) {
            crest(900,468,152,f.clock);
            label(Logo,900,774,110,ivory);
            label(Loading,900,925,42,gold);
        } else if(f.menu!=Menu::None) {
            if(f.menu==Menu::Help) help();
            else title(f);
            options(f);
            if(f.pointing && f.u>=0 && f.u<=1 && f.v>=0 && f.v<=1) {
                float x=W*f.u,y=H*f.v;
                mark(Ring,x,y,51,51,ink);
                mark(Ring,x,y,43,43,white);
                mark(Diamond,x,y,20,20,ink);
                mark(Diamond,x,y,13,13,teal);
            }
        } else play(f);
        if(f.fade>0 && !f.loading && f.menu==Menu::None && size<capacity) {
            fill(0,0,W,H,0,f.fade);
            marks[size-1].du*=-1;
        }
    }
};
} // namespace yxui
