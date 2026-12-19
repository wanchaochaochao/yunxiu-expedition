#pragma once
#include "boarding_pose.hpp"
#include "../game/duel.hpp"
#include <titan/actor.hpp>
#include <titan/mesh.hpp>
#include "src/glb.hpp"
#include "animation/r18/rig.hpp"
#include "animation/r18/tempest_steps.hpp"
#include "skeleton/math.hpp"
#include <algorithm>
#include <cmath>

namespace pilot_r19 {

// The SDK stores the moving blade in world coordinates relative to the
// take-off apron, including its historical samples. Translate only the
// auxiliary locomotion solver's upper-body shift during manual walking.
inline Point3 modelOrigin(const GameFrame& f) {
    // Tempest already contains the advance to duel::finish. Apply only
    // the post-duel transfer to the final salute, jets and held weapon.
    if(f.chapter==Chapter::Victory && f.duelTime>=10)
        return {duel::origin.x+(f.mech.x-duel::finish.x),
                duel::origin.y+(f.mech.y-duel::finish.y),
                duel::origin.z+(f.mech.z-duel::finish.z)};
    if(f.duelTime>=10)return duel::origin;
    return f.briefing==Briefing::Demo?runway::start:f.mech;
}
inline void alignTrail(titan::TrailVertex* trail,unsigned count,Point3 shift) {
    if(shift.x==0 && shift.y==0 && shift.z==0)return;
    for(unsigned i=0;i<count;++i){
        auto& v=trail[i];
        v.position[0]+=shift.x;
        v.position[1]+=shift.y;
        v.position[2]+=shift.z;
    }
}

// Reorder independent triangles WITHIN the same material range, once before
// upload. The pilot's optical feed includes the chest (and its separately
// hinged hatch), clavicles, arms, shoulder mantles 31/53 and RIFT. Keep the
// neck, helmet and backpack out of the sensor's near field. The exterior
// still uses every triangle in the same vertex and index buffers.
inline std::vector<titan::Primitive> armRanges(titan::Mesh& mesh) {
    std::vector<titan::Primitive> ranges;
    for (auto p : mesh.primitives) {
        auto end=p.firstIndex+p.indexCount;
        if (p.indexCount%3 || end>mesh.indices.size()) throw std::runtime_error("Invalid R19 triangle list");
        if (!p.weapon) {
            unsigned next=p.firstIndex;
            for (unsigned i=p.firstIndex;i<end;i+=3) {
                bool visible=true;
                for (unsigned j=0;j<3;++j) {
                    auto k=mesh.vertices.at(mesh.indices[i+j]).joints[0];
                    visible &= k==hatch07::chest || k==hatch07::hinge || (k>=10 && k<=53);
                }
                if (!visible) continue;
                if (next!=i) for (unsigned j=0;j<3;++j) std::swap(mesh.indices[next+j],mesh.indices[i+j]);
                next+=3;
            }
            p.indexCount=next-p.firstIndex;
        }
        if(p.indexCount)ranges.push_back(p);
    }
    return ranges;
}

// The SDK's moveTo steers the entire chassis toward the destination, including
// during side steps. Use its lower-level foot solver with zero turn in the
// vehicle frame instead. This keeps the sword, head and gaze independent from
// locomotion, including while backpedalling or using a two-handed gesture.
class Footwork {
    using Vec=character::math::Vec;
    using Quat=character::math::Quat;
    using Affine=character::math::Affine;
    std::unique_ptr<r18::Rig> rig;
    std::array<int32_t,72> parent{};
    std::array<Affine,72> inverse{};
    static Vec xyz(const float* p){return {p[0],p[1],p[2]};}
    static Affine load(const float* p) {return {xyz(p),xyz(p+4),xyz(p+8),xyz(p+12)};}
    static void store(float* p,Vec v) {p[0]=float(v.x);p[1]=float(v.y);p[2]=float(v.z);}
public:
    void bind(titan::GlbView body) {
        const titan::detail::Glb file(body);
        if (file.data->skins_count!=1 || file.data->skins[0].joints_count!=72)
            throw std::runtime_error("Expected 72-joint R19 locomotion rig");
        auto& skin=file.data->skins[0];
        r18::Pose rest{};
        for (int i=0;i<72;++i){
            const auto& joint=*skin.joints[i];
            parent[i]=i?int32_t(std::find(skin.joints,skin.joints+i,joint.parent)-skin.joints):-1;
            float m[16];
            if(parent[i]>=i || !cgltf_accessor_read_float(skin.inverse_bind_matrices,i,m,16))
                throw std::runtime_error("Invalid R19 ankle hierarchy or inverse binds");
            inverse[i]=load(m);
            auto dst=rest.data()+i*10;
            std::copy_n(joint.translation,3,dst);
            std::copy_n(joint.rotation,4,dst+3);
            std::copy_n(joint.scale,3,dst+7);
        }
        rig=std::make_unique<r18::Rig>(parent.data(),rest);
    }

    // Reconstruct the recent sole impacts from absolute clip time. Pausing,
    // switching eyes or skipping a displayed frame cannot drag dust along.
    void footprints(GameFrame& f) const {
        f.footDust={};
        const bool running=f.duelTime>=10;
        if(!rig || (!running && f.briefing!=Briefing::Demo))return;
        const auto ground=running?duel::origin:runway::start;
        const float time=running?f.duelTime-10:f.briefTime;
        const r18::Station base{ground.x,ground.z,runway::yaw,0};
        size_t n=0;
        for(const auto& step:r18::tempestSteps){
            const double age=time-step.end;
            if(age<0)break;
            if(step.flight || age>=.96)continue;
            auto hit=rig->tempestContact(step,base,r18::studyScale);
            f.footDust[n++]={float(hit.x),float(hit.z),float(age),float(hit.power)};
            if(n==f.footDust.size())break;
        }
    }

    // Return the translation applied to the rigid upper assembly so the
    // simulator's trail follows the cutting edge. Never feed it to the HMD.
    Point3 apply(float* palette,const titan::Actor& actor,const GameFrame& f) const {
        if (!rig || (f.chapter!=Chapter::Battle && f.chapter!=Chapter::Victory &&
                     f.briefing!=Briefing::Practice))return {};
        double speed=std::hypot(f.moveX,f.moveZ);
        if(speed<.005)return {};
        double weight=std::min(1.,speed*2.6);
        weight=weight*weight*(3-2*weight);
        constexpr double scale=r18::studyScale, stride=2.3*scale;
        double phase=f.stride/stride,u=phase-std::floor(phase);
        double dx=-f.moveX*stride/speed,dz=f.moveZ*stride/speed;
        r18::Step step{{-dx,-dz,0,0},{0,0,0,0},{dx,dz,0,0},1,1,
                       std::fmod(phase,2.)<1?1:-1,false,false,true};
        r18::Pose pose;
        double x,z,yaw;
        rig->walk(step,u,scale,x,z,yaw,pose);
        std::array<Affine,72> world;
        const Affine origin=Affine::local({},{},{scale,scale,scale});
        Vec shift{};
        for(int i=0;i<72;++i){
            // Vents 68/71 are children of the spine, not knees.
            if((i>=2 && i<56) || i==68 || i==71)continue;
            auto row=pose.data()+i*10;
            world[i]=(i?world[parent[i]]:origin)*Affine::local(
                Vec::load(row),Quat::load(row+3),Vec::load(row+7));
            if(!i)continue;
            if(i==1)shift=(world[i].p-xyz(actor.joint("pelvis")+12))*weight;
            auto p=palette+16*i;
            auto next=world[i]*inverse[i];
            // Blend rigid orientations, not individual entries of the
            // matrix. Interpolating a knee rotation entry-wise shrinks it.
            if(weight<1) {
                auto before=load(p);
                auto rot=before.rotation().slerp(next.rotation(),weight);
                next=Affine::local(before.p.lerp(next.p,weight),rot,{scale,scale,scale});
            }
            store(p,next.x);store(p+4,next.y);store(p+8,next.z);store(p+12,next.p);
        }
        for(int i=2;i<=72;++i)if(i<56 || i==68 || i==71 || i==72){
            auto p=palette+16*i+12;
            store(p,xyz(p)+shift);
        }
        return {float(shift.x),float(shift.y),float(shift.z)};
    }
};

// The simulation reads the sharp edge on its next tick, without any GPU readback.
// Matches Titan SDK's on-screen ribbon endpoints. Include the exact movement
// transform from render preparation to keep walking and held strikes coherent.
inline void reportEdge(GameFrame& f,const float* palette){
    f.edgeValid=f.tracking && (f.chapter==Chapter::Battle || f.briefing==Briefing::Practice)
                && f.dt>0 && f.menu==Menu::None;
    if(!f.edgeValid)return;
    auto* blade=palette+16*72;
    float c=std::cos(f.mechYaw),s=std::sin(f.mechYaw);
    auto tip=[&](float y,float z){
        float x0=blade[12]+y*blade[4]+z*blade[8];
        float y0=blade[13]+y*blade[5]+z*blade[9];
        float z0=blade[14]+y*blade[6]+z*blade[10];
        return Point3{f.mech.x+c*x0+s*z0,f.mech.y+y0,f.mech.z-s*x0+c*z0};
    };
    f.edgeRoot=tip(-12.4f,0.f);f.edgeTip=tip(-31.95f,.12f);
}
}
