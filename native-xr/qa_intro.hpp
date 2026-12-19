#pragma once
#include "game/expedition.hpp"
#include <fstream>
#include <vector>

// Opt-in Android intent test. Follow the real new-game, practice and launch
// paths. Only the title selection and controller samples are synthetic.
struct IntroQa {
    bool started=false;
    int stereoIndex=0;
    bool stereoPending=false;
    int gateBeat=-2,gateVoice=-1;
    Briefing last=Briefing::None;
    Chapter chapter=Chapter::Roam;
    int lesson=-1;
    unsigned captured=0;
    const char* pending=nullptr;

    // Drive the same controller channels on the headset QA run and the
    // desktop preview. Feedback keeps the aisle centred at any display rate.
    static FlightInput walkInput(const GameFrame& f){
        FlightInput in{};
        const bool street=f.briefing==Briefing::Street;
        if(street && f.walkLesson==0){
            if(f.walkTime>.45f)in.ly=.90f;
            return in;
        }
        if(street && f.walkLesson==4)return in;
        if(!street && (f.briefing!=Briefing::Arrival || f.onLift || f.briefTime<.55f))return in;
        const bool turn=street && f.walkLesson==1;
        const float error=f.transferYaw+(turn?.32f:0.f);
        if(std::abs(error)>.004f)
            in.rx=std::copysign(.16f+std::min(.74f,5.f*std::abs(error)),error);
        if(turn || std::abs(error)>.018f)return in;
        if(street && f.walkLesson==2 && f.transferEye.z<=6.4f)return in;
        const float dx=(street?0.f:boarding::x)-f.transferEye.x;
        if(std::abs(dx)>.025f)in.lx=std::copysign(.16f+std::min(.68f,2.f*std::abs(dx)),dx);
        if(std::abs(dx)<.20f)in.ly=.90f;
        return in;
    }

    // Let the open hatch register, then follow the aisle lights on foot.
    static FlightInput seatInput(const GameFrame& f){
        FlightInput in{};
        if(f.walkToSeat && f.seatTime>.65f)in.ly=1;
        return in;
    }

    // Walk out of the service towers before any swing or turn input.
    // Once the automatic exterior shot is established, check the seat view
    // briefly and return outside. Each crossing produces one A edge.
    static FlightInput fieldInput(const GameFrame& f){
        FlightInput in{};
        if(f.briefTime>.85f)in.ly=1;
        auto crossed=[&](float at){return f.briefTime>=at && f.briefTime-f.dt<at;};
        in.next=crossed(4.f) || crossed(6.5f);
        return in;
    }

    void step(expedition::Game& game,const XrView* views,XrTime predicted,FlightInput input,unsigned mode){
        auto& f=game.f;
        if(input.focused && !started && f.menu==Menu::Title){
            if(mode==8){
                game.quickTour=true;
                const float lake=expedition::tour::course().visit[expedition::tour::North];
                game.enter(Chapter::Explore,std::max(0.f,lake-15.f));
            }else if(mode==7)game.enter(Chapter::Shrine);
            else if(mode==6){
                // Real controls, no snapshots and no writes to the campaign save.
                game.enter(Chapter::Victory);
            }else if(mode==5){
                game.enter(Chapter::Arrival);
                f.gate.elapsed=45;
                f.fieldLaunch=true;
            }else if(mode==3 || mode==4)game.enter(Chapter::Rift);
            else {f.selected=0;game.choose();}
            started=true;
            LOG("qaIntro start mode=%u",mode);
        }
        if(mode==2 && started && input.focused && f.chapter==Chapter::Tower){
            if(f.menu==Menu::Pause){
                // OS permission dialogs can temporarily take session focus.
                f.selected=0;
                game.choose();
            }
            if(launch_path::transfer(f.briefing)){
                input=walkInput(f);
                // The real headset can turn while the automated run is active.
                // Compensate in the stick sample and keep head tracking live.
                auto move=expedition::turn({expedition::axis(input.lx),0,-expedition::axis(input.ly)},
                                           game.heading-game.body-f.transferYaw);
                auto stick=[](float v){
                    return v==0?0.f:std::copysign(.16f+.84f*std::min(1.f,std::abs(v)),v);
                };
                input.lx=stick(move.x);input.ly=stick(-move.z);
            }else if(f.walkToSeat){
                input=seatInput(f);
            }else if(f.briefing==Briefing::Practice && f.lesson==2){
                input=fieldInput(f);
            }else if(f.briefing==Briefing::Demo){
                input={};
            }else if(f.briefing==Briefing::Practice){
                input={};
                input.gripMask=6;
                input.coupled=true;
                const float swing=f.lesson==1?.16f*std::sin(6.f*f.lessonTime):0.f;
                const auto head=expedition::mix(expedition::xyz(views[0].pose.position),
                                                expedition::xyz(views[1].pose.position),.5f);
                for(int i=0;i<2;++i){
                    const Point3 grip=i?Point3{.08f-swing,-.28f,-.24f}:Point3{-.08f+swing,-.24f,-.62f};
                    const auto d=expedition::turn(grip,game.heading);
                    input.grips[i]={{0,std::sin(game.heading*.5f),0,std::cos(game.heading*.5f)},
                                    {head.x+d.x,head.y+d.y,head.z+d.z}};
                }
                if(f.lesson==3 && f.lessonProgress<1.f)input.rx=.8f;
            }else if(!f.trainingPending && f.briefing==Briefing::None && f.time>=boarding::ready){
                input={}; // Clearance and launch require no pilot input.
            }
        }
        if((mode==2 || mode==3 || mode==4) && started && input.focused && f.menu==Menu::None && f.chapter==Chapter::Rift){
            input.lx=input.ly=input.rx=input.ry=0;
            if(f.time>=5 && f.gate.lockTime<0)input.ly=1;
            if(mode==3){
                if(f.time>6 && f.time<6.85f){input.lx=.55f;input.ry=.50f;}
                auto crossed=[&](float at){return f.time>=at && f.time-f.dt<at;};
                input.next=crossed(4.f) || crossed(9.f);
            }
        }
        game.step(views,predicted,input,true);
        if((mode==6 || mode==7 || mode==8) && started && (chapter!=f.chapter || gateBeat!=int(f.time/5))){
            gateBeat=int(f.time/5);
            LOG("qaRide chapter=%d time=%.2f mounted=%d auto=%d left=%.2f eye=%.2f/%.2f/%.2f mech=%.1f/%.1f/%.1f",
                int(f.chapter),f.time,f.ride,f.autopilot,f.distance,f.eye.x,f.eye.y,f.eye.z,f.mech.x,f.mech.y,f.mech.z);
        }
        if(mode==5 && started && f.chapter>=Chapter::Arrival && f.chapter<=Chapter::Glide){
            int beat=int(f.time/2);
            if(beat!=gateBeat || f.chapter!=chapter || f.voice!=gateVoice){
                gateBeat=beat;gateVoice=f.voice;
                LOG("qaLand chapter=%d t=%.2f eye=%.1f/%.1f/%.1f altitude=%.1f map=%d cockpit=%d fade=%.2f voice=%d menu=%d duel=%.2f z=%.1f/%.1f hp=%.2f",
                    int(f.chapter),f.time,f.eye.x,f.eye.y,f.eye.z,f.mech.y-expedition::anchor.y,
                    game.map(),f.cockpit,f.fade,f.voice,int(f.menu),f.duelTime,f.mech.z,f.demon.z,f.bossHp);
            }
        }
        if((mode==3 || mode==4) && started && f.chapter==Chapter::Rift){
            int beat=f.gate.lockTime<0?-1-int(f.time/3):int(f.gate.lockTime);
            if(beat!=gateBeat || f.voice!=gateVoice){
                gateBeat=beat;gateVoice=f.voice;
                LOG("qaGate t=%.2f range=%.1f offset=%.1f/%.1f lock=%.2f cockpit=%d voice=%d",
                    f.time,f.gate.range,f.gate.x,f.gate.y,f.gate.lockTime,f.cockpit,f.voice);
            }
        }
        if(started && (last!=f.briefing || chapter!=f.chapter || lesson!=f.lesson)){
            last=f.briefing;chapter=f.chapter;lesson=f.lesson;
            constexpr const char* names[]={"None","Street","Shuttle","Arrival","Demo","Practice"};
            LOG("qaIntro stage=%s chapter=%d lesson=%d t=%.2f grip=%d stride=%.2f yaw=%.2f",
                last==Briefing::None && chapter==Chapter::Tower?"Tower":
                chapter==Chapter::Launch?"Launch":names[int(last)],int(chapter),lesson,
                last==Briefing::None?f.time:f.briefTime,f.tracking,f.stride,f.battleYaw);
        }
    }

    // Opt-in check of the actual swapchain before compositor distortion.
    // Share one transfer buffer between slots and never persist image data.
    bool sampleStereo(const GameFrame& f){
        if(stereoPending || !started || f.chapter!=Chapter::Rift || f.menu!=Menu::None)return false;
        constexpr float at[]={3.7f,5.4f,7.3f,10.f,12.f,14.f,16.f,18.f,20.f,22.f,24.f};
        if(stereoIndex>=int(std::size(at)))return false;
        const float clock=stereoIndex<6?f.time:f.gate.lockTime;
        stereoPending=clock>=at[stereoIndex];
        return stereoPending;
    }
    void stereoStats(const XrGpu& g,const void* pixels){
        const bool bgra=g.format==VK_FORMAT_B8G8R8A8_UNORM || g.format==VK_FORMAT_B8G8R8A8_SRGB;
        for(int layer=0;layer<2;++layer){
            auto src=static_cast<const uint8_t*>(pixels)+size_t(layer)*g.width*g.height*4;
            unsigned white=0,black=0,blue=0,bright=0,total=0;
            // Single stars and small speculars are not saturated 32px blocks.
            for(unsigned y=0;y+32<=g.height;y+=32)for(unsigned x=0;x+32<=g.width;x+=32){
                unsigned w=0,k=0;
                for(unsigned row=y+2;row<y+32;row+=4)for(unsigned col=x+2;col<x+32;col+=4){
                    auto p=src+4*(row*g.width+col);
                    int r=p[bgra?2:0],b=p[bgra?0:2];
                    w+=r>=248 && p[1]>=248 && b>=248;
                    k+=r<=1 && p[1]<=1 && b<=1;
                    blue+=b>125 && b>r+30;
                    bright+=b>125;
                    ++total;
                }
                white+=w>=60;black+=k>=60;
            }
            LOG("qaStereo sample=%d eye=%d white=%u black=%u blue=%.2f bright=%.2f",
                stereoIndex,layer,white,black,100.*blue/total,100.*bright/total);
        }
        ++stereoIndex;
        stereoPending=false;
    }

    // One shared readback buffer. The next sample must wait until the
    // swapchain slot owning the previous copy passes its normal frame fence.
    bool sample(const GameFrame& f){
        if(!started || pending || f.menu!=Menu::None)return false;
        if(f.briefing==Briefing::None && !f.walkToSeat)return false;
        struct Shot {Briefing stage;float seconds;const char* file;bool walking=false;};
        constexpr Shot shots[]={
            {Briefing::Street,10,"qa-intro-street-10.ppm"},
            {Briefing::Shuttle,14,"qa-intro-shuttle-14.ppm"},
            {Briefing::Arrival,3,"qa-intro-arrival-03.ppm"},
            {Briefing::None,.4f,"qa-intro-hatch.ppm"},
            {Briefing::None,3.f,"qa-intro-aisle.ppm"},
            {Briefing::Practice,3,"qa-intro-field-03.ppm",true},
            {Briefing::Practice,5,"qa-intro-field-05.ppm",true},
            {Briefing::Demo,7,"qa-intro-demo-07.ppm"},
            {Briefing::Demo,16,"qa-intro-demo-16.ppm"},
            {Briefing::Practice,2,"qa-intro-practice-02.ppm"},
            {Briefing::Practice,6.1f,"qa-intro-practice-06.ppm"}
        };
        for(unsigned j=0;j<std::size(shots);++j){
            const auto& shot=shots[j];
            if(shot.stage==Briefing::Practice && shot.walking!=(f.lesson==2))continue;
            const float elapsed=f.walkToSeat?f.seatTime:f.briefTime;
            if((captured&(1u<<j)) || f.briefing!=shot.stage || elapsed<shot.seconds)continue;
            captured|=1u<<j;
            pending=shot.file;
            return true;
        }
        return false;
    }

    void save(const std::string& dir,const XrGpu& g,const void* pixels){
        const unsigned step=(std::max(g.width,g.height)+959)/960;
        const unsigned w=g.width/step,h=g.height/step;
        const bool bgra=g.format==VK_FORMAT_B8G8R8A8_UNORM || g.format==VK_FORMAT_B8G8R8A8_SRGB;
        std::ofstream file(dir+pending,std::ios::binary);
        file<<"P6\n"<<w<<" "<<h<<"\n255\n";
        std::vector<char> row(w*3);
        for(unsigned y=0;y<h;++y){
            auto src=static_cast<const uint8_t*>(pixels)+4*((y*step+step/2)*g.width+step/2);
            for(unsigned x=0;x<w;++x){
                auto p=src+4*x*step;
                row[x*3]=p[bgra?2:0];
                row[x*3+1]=p[1];
                row[x*3+2]=p[bgra?0:2];
            }
            file.write(row.data(),row.size());
        }
        file.close();
        LOG("qaIntro %s %ux%u success=%d",pending,w,h,bool(file));
        pending=nullptr;
    }
};
