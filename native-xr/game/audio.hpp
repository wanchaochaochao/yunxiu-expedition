#pragma once
#include "../game_frame.hpp"
#include "../boarding.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include "guidance.hpp"
#include "duel.hpp"
#include "score.hpp"
#include <vector>
#ifndef __ANDROID__
struct AAssetManager;
#endif

namespace expedition_audio {
// XR publishes level targets and edge-triggered cues. The callback owns all
// oscillator phases, filters and delay lines. No shared GameFrame pointers.
static_assert(std::atomic<float>::is_always_lock_free &&
              std::atomic<unsigned>::is_always_lock_free);
enum Cue : unsigned {
    Gong=1, Select=2, Strike=4, Shock=8, Ignite=32,
    SeatLock=64, Relay=128, Check=256, Ready=512, Caution=1024, ResetPanel=2048,
    Footstep=4096, HeavyStep=8192, Phone=16384, Slash=32768, TempleBell=65536
};
constexpr unsigned panelCues=SeatLock|Relay|Check|Ready|Caution;

struct Controls {
    std::atomic<float> music{0}, turbine{0}, air{0}, blade{0}, pan{0};
    std::atomic<float> hover{0},door{0},aircraftPan{0};
    std::atomic<float> gateCharge{0},transit{0},buffet{0},reverseThrust{0};
    std::atomic<float> duelTime{-1};
    std::atomic<unsigned> cues{0}, live{0}, serial{0}, theme{Summit};
    SpeechCue speech;
    int run=-1, selected=0, objective=0, lesson=0,foot=0;
    unsigned panelStage=0;
    float time=0,sceneTime=0,yaw=0,lastExit=-1,lastLock=-1;
    Point3 lastBlade{};
    bool saluted=false, linked=false,slashing=false;
    Briefing scene=Briefing::None;
    static float unit(float v) { return std::clamp(v,0.f,1.f); }
    void update(const GameFrame& f,bool focused) {
        const bool title=f.titleScene || f.menu==Menu::Title;
        bool play=focused && (title || !f.loading) && f.menu!=Menu::Pause && f.menu!=Menu::Help;
        const auto b=title?Briefing::None:f.briefing;
        const bool enter=run!=f.runId || scene!=b;
        const auto c=f.chapter;
        float t=f.time,u=f.briefTime;
        auto cross=[&](float at){return !enter && sceneTime<at && u>=at;};
        auto ramp=[&](float a,float z){return unit((u-a)/(z-a));};
        auto servo=[&](float a,float z){return unit((u-a)*9)*unit((z-u)*6);};
        float motor=0,wind=.20f,swing=0,fan=0,gate=0,flyby=0;
        float charge=0,passage=0,turbulence=0,brake=0;
        float tune=.92f;
        Theme style=Summit;
        unsigned events=0;
        int step=0;
        // Cross each threshold once per scene. Skips never replay a backlog.
        unsigned stage=0;
        if(f.cockpit && !title && b==Briefing::None) {
            if(c==Chapter::Tower) {
                stage=t>=boarding::ready ? Ready : f.systems>=.58f ? Check :
                      t>=boarding::sealed ? Relay : t>=boarding::seated ? SeatLock : 0u;
            }else if(f.warning>=.28f)stage=Caution;
        }
        if(enter || !play)cues.store(0);
        if(enter) {
            events|=ResetPanel;
            panelStage=stage;
        }else if(stage>panelStage) {
            if(f.menu==Menu::None)events|=stage;
            panelStage=stage;
        }
        if(enter && (title || c==Chapter::Victory || c==Chapter::Arrival))
            events|=Gong;
        if(scene==Briefing::Practice && b==Briefing::None && !title)events|=Ready;
        if((enter && c==Chapter::Shrine) || (!enter && f.confirmed && !saluted))events|=TempleBell;
        if(!enter && c==Chapter::Climb && f.objective>objective)events|=TempleBell;
        if((f.menu!=Menu::None && selected!=f.selected) ||
           (!enter && c==Chapter::Climb && f.objective>objective)) events|=Select;
        if(!title) {
            bool heavy=false;
            // The player can stand still indefinitely in either transfer
            // area. Trigger steps from actual travel, including backtracking.
            const bool onFoot=b==Briefing::Street || b==Briefing::Arrival;
            if(onFoot)step=int(f.transferWalk/.69f+.5f);
            if(b==Briefing::Street) {
                style=City;
                if(cross(2))events|=Phone;
                if(cross(3.59f))events|=Relay;
                fan=ramp(5.4f,10.7f)*(1-.68f*ramp(10.8f,12));
                flyby=-.77f+.77f*ramp(5.4f,12.2f);
                wind=.31f+.42f*fan;
                gate=servo(10.8f,11.85f)+servo(12,13);
                if(cross(11.07f) || cross(12.91f))events|=SeatLock;
            }else if(b==Briefing::Shuttle) {
                style=Voyage;
                fan=.4f+.55f*ramp(.2f,4.7f)-.67f*ramp(5,8)+.48f*ramp(26,30)-.4f*ramp(30,31.85f);
                motor=fan*.54f;
                wind=.29f+.7f*servo(5,8);
                if(cross(.34f) || cross(6.4f))events|=Ignite;
                if(cross(10.8f))events|=TempleBell;
                if(cross(31.65f))events|=SeatLock|HeavyStep;
                gate=servo(31.5f,32.36f);
            }else if(b==Briefing::Arrival) {
                style=Voyage;
                // The ship waits for the player to clear the door. Its
                // departure clock starts at that instant, even after a pause.
                float away=f.exitTime;
                gate=servo(-.5f,.36f)+unit(away*9)*unit((.86f-away)*6);
                if(!enter && lastExit<.8f && away>=.8f)events|=SeatLock;
                fan=(.32f+.61f*unit(away/1.57f))*unit((5.4f-away)/3.55f);
                flyby=.74f*unit(away/3.74f);
            }else if(b==Briefing::Demo) {
                // Foot planting, cuts and takeoff windows from the Tempest rig.
                style=Duel;
                heavy=true;
                for(float at:{.72f,1.23f,1.75f,2.21f,2.65f,3.05f,3.45f,5.13f,6.51f,
                              7.59f,9.61f,10.17f,10.63f,11.03f,13.f,13.51f,14.14f,
                              16.68f,17.20f,17.69f,18.13f,18.65f})
                    if(u>=at)++step;
                for(float at:{3.88f,5.49f,6.91f,8.64f,9.61f,10.55f,12.04f,15.10f,16.68f}){
                    float d=u-at;
                    bool spin=at==8.64f || at==12.04f || at==15.10f;
                    swing=std::max(swing,unit(1-std::abs(d)*(spin?1.97f:3.1f)));
                    if(cross(at))events|=Strike;
                }
                if(cross(9.61f) || cross(13) || cross(16.68f))events|=Shock;
                motor=.23f*ramp(.16f,.81f)*ramp(17.2f,16.6f)+.24f*servo(.4f,3.68f)+
                      .34f*(servo(7.75f,9.61f)+servo(11.15f,13)+servo(14.30f,16.68f));
            }else if(b==Briefing::Practice) {
                heavy=true;
                style=City;
                // pilot_r19::Footwork and Rig::touchdown share a 32-frame
                // stride. The moving foot plants on frame 30, also on the apron.
                constexpr double stride=2.3*2.5415456648437487;
                step=int(f.stride/stride+(1.-30./32.));
                if(!enter && f.dt>0)
                    gate=.48f*unit(std::abs(std::remainder(f.battleYaw-yaw,6.2831853f))/f.dt);
                if(!enter && f.lesson!=lesson)events|=Ready;
                if(f.tracking && !linked)events|=Relay;
                if(f.manualStrike){
                    swing=.96f;
                    if(!slashing)events|=Slash;
                }
                motor=.19f;
            }else switch(c) {
            case Chapter::Tower:
                style=City;
                motor=.4f*unit((t-.55f)*2)*unit((8.4f-t)*2);
                gate=unit(t*12)*unit((.5f-t)*8);
                if(!enter && ((time<.46f && t>=.46f) || (time<8.25f && t>=8.25f)))events|=SeatLock;
                step=int((boarding::start-boarding::distance(t)+f.aisleDistance)/.67f);
                if(f.cockpit || t>=boarding::ready)motor=.15f*unit(f.systems)
                    +.74f*f.sensorBlend*(1-f.sensorBlend);
                if(!f.trainingPending){
                    motor+=.31f*unit((t-boarding::clearance)/7.5f);
                    for(int i=0;i<3;++i){
                        float beat=boarding::countdown+i;
                        if(!enter && time<beat && t>=beat)events|=Check;
                    }
                }
                break;
            case Chapter::Launch:
                style=Voyage;
                motor=.46f+.54f*unit(t*.58f)-.67f*unit((t-18)/17);
                wind=.20f+.64f*unit((t-1.4f)/8)*(1-unit((t-15)/9));
                if(enter)events|=Ignite;
                if(!enter && time<1.35f && t>=1.35f)events|=Shock;
                break;
            case Chapter::Orbit:style=Voyage;motor=.33f;break;
            case Chapter::Rift:{
                // Steering is untimed. Braking and reversing still work the
                // engines, but the gate only starts its sequence after lock.
                style=Voyage;
                const float at=f.gate.lockTime;
                auto rise=[at](float start,float end){
                    const float x=unit((at-start)/(end-start));
                    return x*x*(3-2*x);
                };
                const float speed=std::hypot(f.gate.speed,f.gate.lateral,f.gate.vertical);
                const float drive=unit(speed/GateFlight::maxSpeed)*(1-rise(0,1.25f));
                const float proximity=unit((GateFlight::start-f.gate.range)/(GateFlight::start-GateFlight::hold));
                const float full=rise(.15f,GateFlight::jump),boost=rise(GateFlight::jump,GateFlight::entry);
                const float coast=rise(GateFlight::entry,GateFlight::entry+1.6f);
                const float exit=rise(GateFlight::exit-.4f,GateFlight::end);
                passage=rise(GateFlight::entry-.54f,GateFlight::entry+.67f)*(1-exit);
                charge=(.18f*proximity+.52f*full+.30f*boost)*(1-coast);
                motor=.33f+.38f*drive+.24f*full+.26f*boost-.65f*coast;
                wind=.20f+.23f*drive+.37f*(boost-coast)+.09f*passage;
                // Make space for the bell between the two navigator lines.
                const float listen=rise(15.9f,17.42f)*(1-rise(20.35f,22.5f));
                tune-=.21f*full*(1-exit)+.28f*passage+.22f*listen;
                // Trigger only the current beat, even if a slow frame or
                // a seek crossed multiple thresholds. Never replay on resume.
                auto crossed=[&](float mark){
                    return !enter && lastLock<mark && at>=mark && at-mark<.18f;
                };
                if(crossed(0))events|=Relay;
                for(int i=0;i<3;++i)if(crossed(GateFlight::countdown+i))events|=Check;
                if(crossed(GateFlight::entry))events|=Shock;
                if(crossed(17.6f))events|=TempleBell;
                break;
            }
            case Chapter::Arrival:
            case Chapter::Descent:
            case Chapter::Impact:{
                // Seconds from the start of atmospheric entry. Keep the
                // engines spinning across both chapter changes, from gate
                // coast through retro thrust to the battle idle.
                const float s=c==Chapter::Arrival?t-Landing::approach:
                              c==Chapter::Impact?t+Landing::descent:t;
                constexpr float touch=Landing::descent+Landing::contact;
                auto rise=[s](float a,float z){
                    const float x=unit((s-a)/(z-a));
                    return x*x*(3-2*x);
                };
                const float pressure=rise(.5f,12)*(1-rise(Landing::mapStart,touch));
                turbulence=rise(7,13)*(1-rise(Landing::mapStart,Landing::clear));
                brake=rise(Landing::clear+1,touch-.72f)*(1-rise(touch,touch+.38f));
                motor=.18f+.24f*rise(-Landing::approach,3)-.23f*rise(5,Landing::mapStart)+.63f*brake;
                wind=.20f+.74f*pressure;
                // The cabin filters external wind. Buffeting is also
                // transmitted through the hull and seat.
                if(f.cockpit)turbulence*=.78f;
                style=s<Landing::mapStart+2?Voyage:Duel;
                tune-=.19f*turbulence+.21f*brake;
                break;
            }
            case Chapter::Battle:{
                // Continue the brake tail over touchdown. Both the landing
                // boom and the complete Tempest foley are in the original mix.
                style=Duel;
                brake=1-duel::smooth(t,0,.38f);
                motor=.19f+.63f*brake-.15f*duel::smooth(t,0,2);
                tune-=.21f*brake;
                break;
            }
            case Chapter::Glide:wind=.84f;break;
            case Chapter::Flight:wind=.57f;break;
            case Chapter::Climb:case Chapter::Roam:case Chapter::Explore:
                style=Home;
                // Wind follows the small blade, independently of head movement.
                // A stationary rider hears only the ambient air and temple bells.
                if(f.ride && !enter && f.dt>0) {
                    const float travel=std::hypot(f.blade.x-lastBlade.x,f.blade.y-lastBlade.y,f.blade.z-lastBlade.z);
                    wind+=.37f*unit(travel/(18.f*f.dt));
                }
                lastBlade=f.blade;
                break;
            case Chapter::Shrine:style=Home;break;
            default:break;
            }
            if(!enter && ((onFoot || heavy)?step>foot:step!=foot))events|=heavy?HeavyStep:Footstep;
            if(f.hatch>.01f && f.hatch<.99f){wind+=.5f;gate=.81f;}
            if(f.cockpit)wind*=.27f;
            if(f.ride && c<=Chapter::Flight)motor=.13f;
        }
        const auto& m=f.vp;
        auto a=f.mech;
        a.y+=46;
        float x=m[0]*a.x+m[4]*a.y+m[8]*a.z+m[12];
        float w=m[3]*a.x+m[7]*a.y+m[11]*a.z+m[15];
        pan.store(!f.cockpit && f.showMech && w>1 ? std::clamp(x/w,-.65f,.65f) : 0.f);
        if(f.menu==Menu::Failed){motor=swing=0;style=Lament;tune=.74f;}
        turbine.store(motor);air.store(wind);music.store(tune);blade.store(swing);
        hover.store(fan);door.store(gate);aircraftPan.store(flyby);theme.store(style);
        gateCharge.store(charge);transit.store(passage);
        buffet.store(turbulence);reverseThrust.store(brake);
        if(play) {
            speech.publish(f.voice,f.voiceTime,enter && c!=Chapter::Victory);
            if(events)cues.fetch_or(events);
        }
        duelTime.store(title ? -1.f : f.duelTime);
        live.store(play);
        serial.fetch_add(1);
        time=t;run=f.runId;
        selected=f.selected;objective=f.objective;saluted=f.confirmed;
        foot=step;sceneTime=u;scene=b;yaw=f.battleYaw;lastExit=f.exitTime;
        lastLock=c==Chapter::Rift && !title ? f.gate.lockTime : -1.f;
        lesson=f.lesson;linked=f.tracking;slashing=f.manualStrike;
    }
};

// This is battle/audio.js rendered once, including its original Tempest
// footfalls, steel, volleys, collapse and cadence. Advance on the device
// sample clock between XR frames, even if the frame rate varies.
struct DuelTrack {
    static constexpr unsigned rate=48000;
    std::vector<int16_t> pcm;
    double pos=-1, speed=1;
    float blend=0;
    bool playing=false;
    bool load(const void* data,size_t bytes){
        if(!data || bytes!=size_t(duel::duration*rate)*sizeof(int16_t))return false;
        pcm.resize(bytes/sizeof(int16_t));
        std::memcpy(pcm.data(),data,bytes);
        return true;
    }
    void sync(float seconds,bool resumed){
        const bool active=!pcm.empty() && seconds>=0 && seconds<duel::duration;
        if(active){
            const double target=seconds*rate;
            const double error=(target-pos)/rate;
            if(!playing || resumed || std::abs(error)>.105){
                pos=target;
                speed=1;
            }else{
                // Correct small drift gradually. Never restart on a
                // chapter or camera switch in the middle of the piece.
                speed=1+std::clamp(error*.35,-.01,.01);
            }
        }
        playing=active;
    }
    float sample(float step){
        if(!playing && blend==0)return 0;
        blend=std::clamp(blend+step*(playing?4.f:-6.f),0.f,1.f);
        if(pos<0 || pos>=pcm.size())return 0;
        const size_t i=size_t(pos);
        const float a=pcm[i],b=pcm[std::min(i+1,pcm.size()-1)];
        const float v=a+float(pos-i)*(b-a);
        pos+=speed*rate*step;
        return v*(1.f/32768.f)*blend;
    }
};

struct Mixer : Synth {
    Controls control;
    DuelTrack duel;
    Score score;
    Guidance guidance;
    struct Pair { float l,r; };
    std::vector<Pair> echo;
    unsigned pos=0,tick=0,stale=0,rng=0x94dc0531u;
    float gain=0,music=0,motor=0,air=0,swing=0,pan=0;
    float bass=0,breeze=0,hiss=0,side=0,rumble=0,whine=0,rotor=0;
    float ring=0,bell=0,partial=0;
    float bronze=0,fundamental=0,beat=0,upper=0,shimmer=0;
    float hit=0,impact=0,boom=0,steel=0,hum=0;
    float phone=2,handset=0,trill=0,boot=2,tread=0,ankle=0,footPan=.24f;
    float fan=0,duct=0,jet=0,hover=0,door=0,valve=0;
    float charge=0,passage=0,coil=0,coilHarmonic=0,drone=0,haloL=0,haloR=0,orbit=0;
    float buffet=0,brake=0,gust=0,flap=0,nozzle=0;
    bool wasLive=false,heavy=false,distantBell=false;
    unsigned panelVoice=0;
    float panelAge=0,panelFundamental=0,panelPartial=0;

    // Called with no running stream, once per opened route.
    void setup(unsigned sampleRate) {
        tune(sampleRate);
        echo.assign((rate*19)/100,{0,0});
        pos=0;stale=0;gain=0;
        panelVoice=0;wasLive=false;
    }
    float random() {
        rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;
        return float(rng>>8)*(2.f/16777216.f)-1.f;
    }
    // Unity gain through the normal range. Round off only transient peaks.
    static float limit(float x) {
        float a=std::abs(x);
        if(a<.65f)return x;
        return std::copysign(.65f+(a-.65f)/(1+3.2f*(a-.65f)),x);
    }

    // Short, dry, near-field sounds. All envelopes run on the sample clock,
    // independently of fluctuating XR frame times.
    float panelSound() noexcept {
        const float t=panelAge;
        panelAge+=step;
        auto burst=[t](float start,float length,float attack) {
            float u=t-start;
            if(u<=0 || u>=length)return 0.f;
            float decay=1-u/length;
            return std::min(1.f,u/attack)*decay*decay;
        };
        if(panelVoice==SeatLock || panelVoice==Relay) {
            // A spring pawl, then the heavier bolt seating against the frame.
            bool seat=panelVoice==SeatLock;
            float pawl=burst(0,.055f,.0015f),bolt=burst(seat?.103f:.047f,.18f,.003f);
            float low=tone(panelFundamental,(seat?83.f:233.f)+69*bolt);
            float high=tone(panelPartial,seat?1274.f:1820.f);
            if(t>.29f)panelVoice=0;
            return (seat?1.f:.52f)*(.135f*burst(.01f,.14f,.026f)*(breeze-bass)+
                (.21f*pawl+.12f*bolt)*(hiss-breeze)+.026f*pawl*high+.071f*bolt*low);
        }
        bool alarm=panelVoice==Caution,ready=panelVoice==Ready;
        float hz=alarm?830.f:ready?880.f:659.25f;
        float env=burst(0,.18f,.007f);
        if(alarm)env+=burst(.175f,.18f,.007f);
        if(ready)env+=.6f*burst(.095f,.27f,.009f);
        float body=tone(panelFundamental,hz);
        float upper=tone(panelPartial,hz*(alarm?2.04f:1.5f));
        if(t>.37f)panelVoice=0;
        return (alarm?.053f:.031f)*env*(body+.21f*upper);
    }

    float phoneRing() {
        if(phone>=1.57f)return 0;
        // Two short trills of a four-note incoming call, played dry and close.
        constexpr float notes[]={880,1174.66f,1318.51f,1174.66f};
        float t=phone;
        phone+=step;
        if(t>=.81f)t-=.81f;
        int n=int(t/.148f);
        if(n>3)return 0;
        float u=t-.148f*n;
        float env=std::min(1.f,u*220)*std::max(0.f,1-u*6.75f);
        return env*(.32f*tone(handset,notes[n])+.117f*tone(trill,2.01f*notes[n]));
    }
    float footSound() {
        float t=boot;
        if(t>=.37f)return 0;
        boot+=step;
        float heel=std::min(1.f,t*240.f)*std::max(0.f,1-t*7);
        float sole=std::max(0.f,1-std::abs(t-.082f)*11);
        float thud=std::min(1.f,t*120)*std::max(0.f,1-t*2.74f);
        float low=tone(tread,(heavy?61:128)+heel*(heavy?91:52)+footPan*13);
        float ground=.31f*heel*(hiss-breeze)+.46f*sole*sole*(breeze-bass);
        if(heavy)return ground+thud*thud*(.32f*low+.52f*breeze)+.13f*heel*tone(ankle,472);
        return ground+.127f*heel*heel*low;
    }
    // Keep energy below 100 Hz centred. Pairs of detuned overtones
    // and filtered air move around the listener, including in the cabin.
    void gateSound(float toCharge,float toPassage,float& mid,float& width) noexcept {
        charge+=(toCharge-charge)*step*21;
        passage+=(toPassage-passage)*step*18;
        if(charge>.0001f){
            const float hz=73.42f+146.58f*charge*charge;
            mid+=charge*(.081f*tone(coil,hz)+.032f*tone(coilHarmonic,2.001f*hz));
        }
        if(passage>.0001f){
            const float sweep=tone(orbit,.21f+.15f*passage);
            const float low=tone(drone,54.9f+.48f*sweep);
            const float left=tone(haloL,109.8f+.6f*sweep);
            const float right=tone(haloR,110.4f-.6f*sweep);
            mid+=passage*(.105f*low+.024f*(left+right)+.19f*bass);
            width+=passage*(.032f*(left-right)+.16f*side+.11f*sweep*breeze);
        }
    }
    void render(float* out,int frames) noexcept {
        unsigned update=control.serial.load();
        const bool fresh=update!=tick;
        if(fresh){tick=update;stale=0;}
        bool live=control.live.load() && stale<rate*3/4;
        if(stale<rate)stale+=unsigned(frames);
        unsigned cue=control.cues.exchange(0);
        const float toCharge=control.gateCharge.load(),toPassage=control.transit.load();
        const float toBuffet=control.buffet.load(),toBrake=control.reverseThrust.load();
        if(cue&ResetPanel){panelVoice=0;phone=boot=2;}
        if(live) {
            guidance.sync(control.speech,!wasLive);
            if(fresh || !wasLive)duel.sync(control.duelTime.load(),!wasLive);
            if(cue&panelCues) {
                panelVoice=cue&Caution?Caution:cue&Ready?Ready:cue&Check?Check:cue&Relay?Relay:SeatLock;
                panelAge=panelFundamental=panelPartial=0;
            }
            if(cue&Gong)ring=1;
            if(cue&TempleBell){bronze=1;distantBell=toPassage>.5f;}
            if(cue&Select)ring=std::max(.44f,ring);
            if(cue&Strike){hit=1;impact=.73f;}
            if(cue&Shock)impact=1;
            if(cue&Ignite)impact=std::max(.42f,impact);
            if(cue&Slash)hit=std::max(.42f,hit);
            if(cue&Phone){phone=handset=trill=0;}
            if(cue&(Footstep|HeavyStep)){
                boot=0;
                footPan=-footPan;
                heavy=cue&HeavyStep;
            }
        }
        wasLive=live;
        const float toMusic=control.music.load(),toMotor=control.turbine.load();
        const float toWind=control.air.load(),toSwing=control.blade.load();
        const float toPan=control.pan.load(),toHover=control.hover.load(),toDoor=control.door.load();
        const float flyby=control.aircraftPan.load();
        const unsigned style=control.theme.load();
        for(int i=0;i<frames;++i) {
            gain=std::clamp(gain+(live?48.f:-110.f)*step,0.f,1.f);
            if(gain<=0) {
                panelVoice=0;
                std::fill(out+2*i,out+2*frames,0.f);
                break;
            }
            music+=(toMusic-music)*step*7;
            motor+=(toMotor-motor)*step*9;
            air+=(toWind-air)*step*8;
            swing+=(toSwing-swing)*step*38;
            pan+=(toPan-pan)*step*10;
            hover+=(toHover-hover)*step*11;
            door+=(toDoor-door)*step*28;
            float n=random();
            bass+=(n-bass)*step*455;
            breeze+=(n-breeze)*step*2850;
            hiss+=(n-hiss)*std::min(.9f,step*13200);
            side+=(random()-side)*step*1800;
            float voice=guidance.sample(step);
            float duck=guidance.duck;
            float song,width;
            score.play(*this,style,n,hiss,song,width);
            float callLevel=std::clamp((1.57f-phone)*7,0.f,1.f);
            const float battle=duel.sample(step);
            float soundtrack=music*(1-duel.blend)*(1-.77f*duck)*(1-.47f*callLevel);
            float chime=.197f*ring*(tone(bell,587.33f)+.49f*ring*tone(partial,1542.6f));
            ring-=ring*step*1.84f;
            // A second tone near the fundamental creates the slow beating of
            // cast bronze. The higher partials die out first.
            if(bronze>.0001f) {
                const float pitch=distantBell?2.f/3.f:1.f;
                const float treble=distantBell?.43f:1.f;
                chime+=bronze*(.14f*tone(fundamental,219.2f*pitch)+.085f*tone(beat,220.3f*pitch)+
                    treble*bronze*(.142f*tone(upper,544.5f*pitch)+.106f*bronze*tone(shimmer,939.6f*pitch)));
                bronze-=bronze*step*.94f;
            }
            float rev=tone(rotor,6+motor*9);
            float turbine=motor*(.125f*tone(rumble,52+51*motor)+
                .049f*tone(whine,181+366*motor+rev*2)+(.93f+.13f*rev)*(1.41f*bass+.36f*breeze));
            float wind=.36f*air*(breeze+.28f*bass);
            float cut=swing*(.154f*tone(hum,115+412*swing)+.62f*(hiss-breeze)+.33f*side);
            float metal=hit*(.17f*tone(steel,1290+134*hit)+.21f*(n-hiss));
            float blast=impact*(.31f*tone(boom,52+116*impact)+.76f*breeze+.24f*hiss*impact);
            hit-=hit*step*7.7f;
            impact-=impact*step*5.8f;
            float mech=turbine+cut;
            float aircraft=0;
            if(hover>.001f){
                float blades=tone(fan,13+hover*20);
                aircraft=hover*((.65f+.33f*blades)*(.94f*breeze+.7f*bass)
                    +.14f*tone(duct,82+80*hover+6*blades)+.055f*tone(jet,288+541*hover+7*blades));
            }
            float hydraulic=door*(.27f*(hiss-breeze)+.058f*tone(valve,296+121*door));
            float steps=footSound();
            float flightMid=0,flightWidth=0;
            if(toCharge>0 || toPassage>0 || charge>.0001f || passage>.0001f)
                gateSound(toCharge,toPassage,flightMid,flightWidth);
            // Slow pressure waves through the cloud deck, then a centred
            // exhaust roar as the vehicle brakes. No oscillators run in cruise.
            if(toBuffet>0 || buffet>.0001f){
                buffet+=(toBuffet-buffet)*step*13;
                const float swell=tone(gust,.57f)+.47f*tone(flap,1.43f);
                wind+=buffet*(.82f+.28f*swell)*(.86f*bass+.34f*breeze);
                flightWidth+=buffet*(.23f*side+.13f*swell*breeze);
            }
            if(toBrake>0 || brake>.0001f){
                brake+=(toBrake-brake)*step*22;
                flightMid+=brake*(.078f*tone(nozzle,89-38*brake)+.64f*bass+.13f*(hiss-breeze));
            }
            float effects=1-.57f*duck;
            float center=battle*(1-.67f*duck)+soundtrack*song+effects*(chime+wind+mech+metal+blast+aircraft+hydraulic+steps+flightMid);
            float spread=soundtrack*width+effects*(flightWidth+.17f*air*side-.18f*chime+footPan*steps+flyby*aircraft+
                pan*(mech-.63f*metal));
            float l=center-spread,r=center+spread;
            auto tail=echo[pos];
            echo[pos]={.23f*r+.38f*tail.r,.21f*l+.36f*tail.l};
            if(++pos==echo.size())pos=0;
            float nearField=voice+phoneRing()+effects*(panelVoice?2.5f*panelSound():0.f);
            out[2*i]=gain*limit(l+tail.l+nearField);
            out[2*i+1]=gain*limit(r+tail.r+nearField);
        }
    }
};
} // namespace expedition_audio

#include "audio_output.hpp"
