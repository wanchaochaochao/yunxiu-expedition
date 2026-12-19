#include "titans.hpp"
#include "gpu.hpp"
#include "boarding_pose.hpp"
#include "piloting.hpp"
#include "battle.hpp"
#include <android/asset_manager.h>

namespace {
struct Asset {
    std::unique_ptr<AAsset,decltype(&AAsset_close)> file{nullptr,AAsset_close};
    titan::GlbView glb{};
    Asset(AAssetManager* manager,const char* path) {
        file.reset(AAssetManager_open(manager,path,AASSET_MODE_BUFFER));
        if(!file) throw std::runtime_error(std::string("Missing Titan asset ")+path);
        const auto size=AAsset_getLength64(file.get());
        const auto* bytes=AAsset_getBuffer(file.get());
        if(!bytes || size<=0) throw std::runtime_error(std::string("Invalid Titan asset ")+path);
        glb={bytes,size_t(size)};
    }
};

void jets(Frame& f,const titan::Actor& mech,const GameFrame& game,const duel_fx::Affine& pose) {
    const bool demo=game.briefing==Briefing::Demo;
    const bool duelBurn=game.duelTime>=0;
    bool burn=demo || duelBurn || (game.chapter>=Chapter::Launch && game.chapter<=Chapter::Impact);
    if(!burn || game.titleScene) return;
    const float time=demo?game.briefTime:duelBurn?game.duelTime:game.time;
    float power=demo?float(mech.boost()):1.f;
    if(game.chapter==Chapter::Launch) power=std::clamp((time-.5f)*1.4f,0.f,1.f);
    if(game.chapter==Chapter::Impact)power=game.ignition;
    if(duelBurn)power=game.duelTime<10?
        std::max(duel::window(game.duelTime,6.04f,6.88f,7.95f),game.ignition*(1-duel::smooth(game.duelTime,6,7.6f))):
        float(mech.boost());
    // Sustain the hover between authored boost pulses, through the salute.
    if(duelBurn)power=std::max(power,.39f+.026f*std::sin(time*8));
    if(power<=0)return;
    auto* out=static_cast<titan::Projectile*>(f.effects.map);
    for(auto name:{"nozzle_L","nozzle_R"}) {
        const float* nozzle=mech.joint(name);
        if(!nozzle) continue;
        const auto start=pose.point(duel_fx::xyz(nozzle+12));
        const auto axis=pose.direction(duel_fx::xyz(nozzle+4));
        for(int j=0;j<4;++j) {
            auto& spark=out[f.count++];
            duel_fx::put(spark.position,start+axis*((1.1+j*2.5)*power));
            duel_fx::put(spark.velocity,axis*(-94));
            spark.radius=(3.2f-.55f*j)*power*(1+.08f*std::sin(time*48+j));
            spark.progress=-1.f-std::fmod(time,5.f);
        }
    }
}
}

struct Titans::State {
    Gpu gpu;
    pilot_r19::Footwork gait;
    duel_fx::Effects duelFx;
    std::unique_ptr<titan::Actor> mech,demon;
    Id machine{},boss{};
    bool hasHatch=false;
    Chapter last=Chapter::Roam;
    Briefing lastBriefing=Briefing::None;
    float demoTime=0;
    int runId=-1,attackId=-1;
    float hp=1,bossHp=1,hit=0,hurt=0;
    bool tracking=false;
    VkExtent2D extent{};
    State(const XrGpu& g,VkRenderPass pass,unsigned subpass)
        :gpu({g.physical,g.device,g.queue,g.family,pass,g.format,g.count,VK_SAMPLE_COUNT_1_BIT,subpass}),
         extent{g.width,g.height} {
        gpu.init();
        auto* am=g.activity->assetManager;
        {
            Asset body(am,"titans/r19.glb"),rift(am,"titans/rift.glb");
            mech=std::make_unique<titan::Actor>(body.glb,rift.glb);
            auto mesh=titan::loadMesh(body.glb,rift.glb);
            hasHatch=hatch07::bind(mesh,*mech);
            gait.bind(body.glb);
            auto arms=pilot_r19::armRanges(mesh);
            machine=gpu.upload(mesh,std::move(arms));
        }
        {
            Asset body(am,"titans/jinque.glb");
            demon=std::make_unique<titan::Actor>(body.glb);
            boss=gpu.upload(titan::loadMesh(body.glb));
            duelFx.init(*mech,*demon);
        }
    }

    void update(unsigned slot,GameFrame& f) {
        const float dt=std::clamp(f.dt,0.f,.1f);
        const bool replay=f.runId!=runId && f.chapter==last;
        const bool entry=f.chapter!=last || replay;
        const bool demo=f.briefing==Briefing::Demo;
        const bool training=demo || f.briefing==Briefing::Practice;
        const bool wasTraining=lastBriefing==Briefing::Demo || lastBriefing==Briefing::Practice;
        const bool change=(training || wasTraining) && f.briefing!=lastBriefing;
        // Tower remains active while entering and leaving the runway.
        // Reset the SDK's accumulated route and live grip on those cuts too.
        // An out-of-order save / free-roam entry can bypass the usual
        // hatch reset. Never leave the Tempest root offset on a parked rig.
        const bool skipHatch=last<Chapter::Egress && f.chapter>=Chapter::Flight;
        if(change || (demo && f.briefTime<demoTime) || replay || skipHatch ||
           (entry && (f.chapter==Chapter::Tower || f.chapter==Chapter::Launch || (f.chapter==Chapter::Impact && last!=Chapter::Descent) ||
                               (f.chapter==Chapter::Battle && last!=Chapter::Impact) || f.chapter==Chapter::Egress || f.chapter==Chapter::Glide))) {
            mech->reset();demon->reset();
            demoTime=0;
            if(demo && !mech->play("Tempest"))throw std::runtime_error("R19 Tempest requires RIFT");
            attackId=-1;tracking=false;
            hp=f.hp;bossHp=f.bossHp;hurt=hit=0;
        }
        lastBriefing=f.briefing;
        runId=f.runId;
        hit=f.bossHp<bossHp?1.f:std::max(0.f,hit-5.f*dt);
        hurt=f.hp<hp?.65f:std::max(0.f,hurt-4.f*dt);
        hp=f.hp; bossHp=f.bossHp;
        const bool scripted=f.duelTime>=0;
        if(!scripted || replay || (entry && (f.chapter==Chapter::Battle && last!=Chapter::Impact)))duelFx.last=-1;
        if(f.showMech || f.ride) {
            if(scripted){
                duelFx.sample(*mech,f.duelTime);
            }else if(demo) {
                // Play at the original 19 s rate, even across menu pauses.
                const float t=std::clamp(f.briefTime,0.f,19.f);
                if(t>demoTime)mech->step(double(t)-demoTime);
                demoTime=t;
            }else if(dt>0) {
                if(f.tracking && !tracking) mech->recenter();
                if(f.tracking || tracking)
                    mech->track(f.tracking?f.poseMask:0,f.tracking?f.poses:nullptr);
                tracking=f.tracking;
            }
            if(!scripted && !training && dt>0 && f.attack>=1 && f.attack<=3 && f.attackId!=attackId) {
                constexpr const char* actions[]={"Idle","Sweep","Combo","Cleave"};
                mech->play(actions[f.attack]);
                attackId=f.attackId;
            }
            // No idle breathing while the boarding platform is attached.
            bool docked=!training && !f.titleScene && (f.chapter==Chapter::Tower || f.chapter==Chapter::Egress);
            float grip=docked?1.f:0.f;
            if(docked && f.chapter==Chapter::Tower){
                // Present the actual two-handed grip, then ease back to the
                // SDK's neutral stance before walking. No separate prop.
                const float link=f.time>=boarding::ready?1.f:f.sensorBlend;
                grip=1.f-link;
                if(f.trainingPending){
                    const float u=std::clamp((f.time-boarding::ready-3.f)/2.4f,0.f,1.f);
                    grip-=1.35f*(1-u*u*(3-2*u))*link;
                }
            }
            if(f.chapter==Chapter::Launch || f.chapter==Chapter::Glide){
                float a=std::clamp((f.time-2.f)/2.4f,0.f,1.f);
                if(f.chapter==Chapter::Glide)grip=1-a*a*(3-2*a);
                docked=f.time<=2.f;
            }
            if(!scripted && !demo && dt>0 && !docked) mech->step(dt*(std::strcmp(mech->action(),"Idle")?2.:1.));
            auto origin=pilot_r19::modelOrigin(f);
            auto yaw=f.mechYaw;
            const bool cabin=boarding::physicalCabin(f);
            // The stabilised flight feed faces the runway. Keep its own
            // body in sensor coordinates while the outside view rises.
            // Combat and training already move the rig in world space.
            if(f.cockpit && !cabin && !training && f.chapter<=Chapter::Descent){
                origin={f.station.x,f.station.y-boarding::sensorHeight,f.station.z+boarding::sensorForward};
                yaw=runway::yaw;
            }
            gait.footprints(f);
            const float hatch=training?0.f:f.hatch;
            auto& frame=gpu.prepare(machine,slot,*mech,f,origin,yaw,
                                    {hasHatch && (hatch>0 || cabin)?2.f:1.f,hurt,0,f.guard?1.f:0.f});
            auto* palette=reinterpret_cast<float*>(static_cast<char*>(frame.bones.map)+sizeof(Stereo));
            lowerBoardingGrip(palette,*mech,grip);
            auto shift=gait.apply(palette,*mech,f);
            duel_fx::Affine pose;
            if(scripted)pose=duel_fx::stance(*mech,f.duelTime,palette,f.cockpit);
            if(hasHatch)hatch07::pose(palette,hatch);
            if(frame.vertices)
                pilot_r19::alignTrail(static_cast<titan::TrailVertex*>(frame.strip.map),frame.vertices,shift);
            pilot_r19::reportEdge(f,palette);
            jets(frame,*mech,f,pose);
        }
        if(scripted && f.duelTime<32.8f) {
            const float t=f.duelTime;
            if(f.showDemon)duel_fx::pose(*demon,t);
            const float rupture=duel::smooth(t,26.52f,26.68f)*
                (1+.45f*std::sin(t*28)+3*duel::smooth(t,27.04f,27.51f));
            // Negative fx.x means absolute projectile coordinates. The
            // remains continue burning after the opaque actor disappears.
            auto& frame=gpu.prepare(boss,slot,*demon,f,f.demon,f.demonYaw,{-1,hit,-rupture,0});
            auto* palette=reinterpret_cast<float*>(static_cast<char*>(frame.bones.map)+sizeof(Stereo));
            if(f.showDemon)duel_fx::Reaction(*demon,t).apply(t,palette);
            static_assert(duel_fx::Effects::capacity<=Gpu::maxShots);
            frame.count=duelFx.emit(static_cast<titan::Projectile*>(frame.effects.map),t,*demon);
        }
        last=f.chapter;
    }

    void record(VkCommandBuffer cmd,unsigned slot,const GameFrame& f) {
        const bool hull=f.showMech && pilot_r19::parkedVisible(f);
        if(!hull && !f.ride && !f.showDemon) return;
        const VkViewport vp{0,0,float(extent.width),float(extent.height),0,1};
        const VkRect2D rect{{0,0},extent};
        vkCmdSetViewport(cmd,0,1,&vp);
        vkCmdSetScissor(cmd,0,1,&rect);
        const bool visible=f.showDemon && f.duelTime>=0;
        if(hull || f.ride) gpu.draw(cmd,f,machine,slot,!hull);
        if(visible) gpu.draw(cmd,f,boss,slot);
        if(hull) {
            gpu.drawTrail(cmd,f,machine,slot);
            gpu.drawFire(cmd,f,machine,slot);
        }
        if(f.duelTime>=0 && f.duelTime<32.8f)gpu.drawFire(cmd,f,boss,slot);
    }
};

Titans::Titans(const XrGpu& g,VkRenderPass pass,unsigned subpass)
    :state(std::make_unique<State>(g,pass,subpass)) {}
Titans::~Titans()=default;
void Titans::prepare(unsigned slot,GameFrame& f) { state->update(slot,f); }
void Titans::draw(VkCommandBuffer cmd,unsigned slot,const GameFrame& f) { state->record(cmd,slot,f); }
