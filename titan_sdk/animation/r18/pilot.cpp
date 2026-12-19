#include "pilot.hpp"
#include "live_arms.hpp"
#include "flourish.hpp"
#include <algorithm>
#include <cmath>

namespace r18 {
namespace {
using namespace character::math;
constexpr Vec X{1,0,0}, Y{0,1,0}, Z{0,0,1};
double bound(double x,double limit=1.) { return std::clamp(x,-limit,limit); }
Quat angles(Vec a) {
    return Quat::axis(Y,a.x)*Quat::axis(X,a.y)*Quat::axis(Z,a.z);
}
void turn(Pose& pose, int i, Quat rotation) {
    auto* row=pose.data()+10*i+3;
    (rotation*Quat::load(row)).unit().store(row);
}
} // namespace

void pilotPose(const Rig& rig, Pose& pose, const character::tracking::UpperBody& body,
               const character::tracking::PairFrame& frame, const PairBinding& binding,
               const Pose& rest, int kit, double reveal, double weight, double standing) {
    const auto& h=body.head();
    const auto& l=body.left();
    const auto& r=body.right();
    const auto gaze=h.q.rotate(Z), up=h.q.rotate(Y);
    const auto headWeight=h.weight*weight;
    const Vec look{bound(std::atan2(gaze.x,gaze.z),1.36),
                   bound(-std::asin(bound(gaze.y)),.65),
                   bound(std::atan2(-up.x,up.y),.48)};
    const double shift=bound(h.p.x/.31), forward=bound(h.p.z/.35);
    const double crouch=std::clamp((-h.p.y-.025)/.37,0.,1.);
    const double pair=kit==2 && frame.valid() ? reveal*std::min(l.weight,r.weight) : 0;
    const Vec mid=(l.p+r.p)*.5;
    const double swing=bound(mid.x/.48), lift=bound((mid.y+.38)/.47);
    const double reach=bound((mid.z-.38)/.34);
    const auto line=frame.direction();
    // Only a coordinated two-hand gesture steers the shared frame. Releasing
    // one controller restores the prepared pose without splitting the palms.
    const double yaw=(look.x*.27+pair*(swing*.72+line.x*.19))*headWeight;
    const double hipYaw=yaw*.21*standing;
    const Vec chest{yaw-hipYaw, (forward*.21+crouch*.11+look.y*.15-pair*lift*.12)*headWeight,
                     (-shift*.20+look.z*.23+pair*line.x*line.y*.15)*headWeight};
    turn(pose,2,angles(chest*.43));
    turn(pose,3,angles(chest*.57));
    const Vec neck=look*headWeight-(chest+Vec{hipYaw,0,0})*.82;
    turn(pose,54,angles(neck*.39));
    turn(pose,55,angles(neck*.61));
    if (standing>0) {
        const double support=standing*headWeight;
        const double side=(.61*shift+.32*pair*swing)*support;
        const double push=(.37*forward+.16*pair*reach)*support;
        const double sink=(1.29*crouch+.14*std::abs(shift)+.11*std::abs(forward)
                           +.12*pair*std::abs(swing))*support+.25*std::abs(hipYaw);
        rig.brace(pose,side,sink,push,hipYaw);
    }
    if (pair>0) {
        sharedGrip(pose,rest,binding,frame.rotation(),mid,weight*pair);
    }
    // A carried object follows its parent palm. During a swap, fade the
    // independent IK on the two-hand rig before the common constraint takes over.
    const double free=weight*(kit==2 ? 1-reveal : 1);
    if (free>0) {
        const auto invChest=angles(chest+Vec{hipYaw,0,0}).inverse();
        if (l.weight>0) liveArm(pose,1,invChest.rotate(l.p),invChest*l.q,l.weight*free);
        if (r.weight>0) {
            const double carry=kit==1 ? reveal : 0;
            // Keep the accessory clip's elbow, wrist orientation and finger
            // pose together. A free palm's full range would fold it into the body.
            if (carry>0) {
                const Vec relative=invChest.rotate(r.p);
                const Vec arc{bound((relative.x+.24)*.72,.29),
                              bound(-.57*(relative.y+.39)-.12*r.q.rotate(Z).y,.31),0};
                turn(pose,32,angles(arc*(r.weight*free*carry)));
            }
            liveArm(pose,-1,invChest.rotate(r.p),invChest*r.q,r.weight*free*(1-carry));
        }
    }
}
} // namespace r18
