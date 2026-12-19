#include "flourish.hpp"
#include "tempest.hpp"
#include "pilot.hpp"
#include "pair_ik.hpp"
#include "profile.h"
#include "skeleton/math.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>

namespace r18 {
namespace {
using namespace character::math;
using namespace ik;
constexpr double rad = 3.14159265358979323846 / 180.;
constexpr Vec X{1,0,0}, Y{0,1,0}, Z{0,0,1};
struct Shape {
    // Chest yaw/pitch/bank, weight shift, hand frame yaw/pitch/roll and translation.
    Vec torso, hips, arc, offset;
    Shape operator*(double k) const { return {torso*k,hips*k,arc*k,offset*k}; }
    Shape operator+(const Shape& b) const {
        return {torso+b.torso,hips+b.hips,arc+b.arc,offset+b.offset};
    }
};
struct Key { double t; Shape pose; };
struct Timeline { const Key* keys; int count; };
constexpr Shape wind{{-41,-3,-4},{-.52,.44,-.22},{-9,-12,8},{-.26,.70,-.27}};
constexpr Shape across{{78,3,6},{.69,.66,.37},{18,-13,27},{.75,1.36,-.20}};
constexpr Shape high{{27,-7,-5},{-.29,.24,-.12},{12,34,0},{.78,2.55,-.34}};
constexpr Shape low{{51,10,12},{.38,.86,.52},{14,-31,44},{.83,.38,-.24}};
constexpr Shape coil{{-24,6,-1},{-.56,.78,.25},{4,-37,45},{.30,.23,-.28}};
constexpr Shape crest{{67,-6,1},{.56,.30,.14},{14,27,0},{.85,2.24,-.26}};
constexpr Shape rest{{8,1,.5},{.07,.20,.05},{6,-6,7},{.23,.37,-.11}};
// Uneven timing gives the heavy chassis a longer load and recovery than
// the fast arc. The chained timeline never re-enters idle between accents.
constexpr Shape catchSide{{69,2,4},{.55,.52,.29},{17,-12,23},{.68,1.24,-.21}};
constexpr Shape rebound{{45,7,8},{.27,.56,.43},{13,-24,37},{.79,.57,-.21}};
constexpr Shape hang{{59,-5,0},{.46,.26,.08},{13,24,1},{.81,2.13,-.25}};
constexpr Key sweep[] = {{0,{}},{.97,wind},{1.60,across},{1.99,catchSide},{2.88,rest},{3.32,{}}};
constexpr Key cleave[] = {{0,{}},{1.28,high},{1.87,low},{2.33,rebound},{3.16,rest},{3.65,{}}};
constexpr Key rise[] = {{0,{}},{.97,coil},{1.62,crest},{2.06,hang},{2.91,rest},{3.32,{}}};
constexpr Key combo[] = {{0,{}},{.97,wind},{1.60,across},{2.37,coil},{3.03,crest},
                         {3.47,hang},{4.04,high},{4.60,low},{5.10,rebound},{5.77,rest},{6.40,{}}};
// The airborne pass has a separate silhouette at each quarter turn. The
// chassis opens out on ascent, folds at the apex, then unwinds on landing.
constexpr Shape launchPose{{-32,-5,-5},{-.22,.12,-.1},{-7,-10,7},{-.15,.8,-.24}};
constexpr Shape glide{{21,-4,-7},{.04,.16,.12},{7,-7,20},{.62,1.26,-.18}};
constexpr Key vortex[] = {{0,{}},{.78,wind},{1.18,launchPose},{2.05,glide},
                          {2.81,across},{3.38,high},{3.97,low},{4.52,rebound},
                          {5.38,rest},{5.96,{}}};
template<std::size_t N> Timeline list(const Key (&keys)[N]) { return {keys,int(N)}; }
Timeline timeline(int id) {
    switch (id) {
        case CM_R19_SWEEP: return list(sweep);
        case CM_R19_CLEAVE: return list(cleave);
        case CM_R19_RISE: return list(rise);
        case CM_R19_VORTEX: return list(vortex);
        default: return list(combo);
    }
}
double ease(double t) {
    t = std::clamp(t,0.,1.);
    return t*t*t*(10 + t*(6*t-15));
}
// Overlap adjacent curves so that a reversal doesn't freeze every joint.
Shape evaluate(Timeline line, double t) {
    Shape p{};
    for (int i=1; i<line.count; ++i) {
        const auto& a = line.keys[i-1];
        const auto& b = line.keys[i];
        const double lo = i>1 ? a.t-.125 : .12;
        const double hi = i<line.count-1 ? b.t+.12 : b.t-.17;
        if (t<=lo) break;
        if (t>=hi) { p=b.pose; continue; }
        const double u=ease((t-lo)/(hi-lo));
        p=p+b.pose*u+a.pose*(-u);
    }
    return p;
}
double flash(double t, double a, double b) {
    return ease((t-a)/.27)*ease((b-t)/.23);
}
void hands(Pose& pose, Shape key, bool left) {
    // Work in chest space. Both wrist targets inherit a single rigid frame,
    // preserving the artist's relative hand transforms and finger poses.
    const Arm arms[] = {Arm(pose,10),Arm(pose,32)};
    const auto pivot=(arms[0].palm.p+arms[1].palm.p)*.5;
    auto spin=Quat::axis(Y,key.arc.x*rad) *
                    Quat::axis(Vec{-.286,0,-.958}.unit(),key.arc.y*rad) *
                    Quat::axis(Vec{-.853,.456,.254}.unit(),-key.arc.z*rad);
    if (left) { spin=mirror(spin); key.offset=mirror(key.offset); }
    const auto half=spin.rotate(arms[0].palm.p-pivot);
    Vec centre=pivot+key.offset;
    // Project the shared midpoint into both reach spheres. Clamping each
    // wrist in isolation would split the grip at the extreme poses.
    for (int n=0;n<6;++n) {
        bool adjusted=false;
        for (const Arm& arm : arms) {
            const auto origin=arm.upper.p+(arm.joint==10?half*(-1):half);
            const double limit=(arm.upper.p-arm.fore.p).length()+(arm.fore.p-arm.palm.p).length()-.08;
            if (limit<=0) return;
            if ((centre-origin).length2()>limit*limit) {
                centre=origin+(centre-origin).limited(limit);
                adjusted=true;
            }
        }
        if (!adjusted) break;
    }
    const double spread=1.75*key.hips.y+.35*key.offset.y;
    arms[0].solve(pose,centre+half,spin,spread,left?0:rad*1.4*key.arc.z);
    arms[1].solve(pose,centre-half,spin,spread,left?-rad*1.4*key.arc.z:0);
}

} // namespace

// Reflect the world-space wrist targets in the chest frame. The arm bones
// have unequal lengths and different bind axes; each arm keeps its own chain.
void leftFront(Pose& pose) {
    const Arm arms[]={Arm(pose,10),Arm(pose,32)};
    const Vec l=mirror(arms[1].palm.p), r=mirror(arms[0].palm.p);
    const Vec half=(l-r)*.5, centre=reachable((l+r)*.5,arms,half);
    for(int i=0;i<2;++i) {
        const auto& src=arms[1-i];
        const Vec elbow=mirror(src.fore.p);
        const auto spin=mirror(src.palm.rotation())*arms[i].palm.rotation().inverse();
        arms[i].solve(pose,centre+half*(i?-1:1),spin,0,0,&elbow);
    }
}

void sharedGrip(Pose& pose, const Pose& rest, const PairBinding& binding,
                Quat frame, Vec midpoint, double amount) {
    if (!binding.bound || amount<=0) return;
    const Arm arms[]={Arm(pose,10),Arm(pose,32)};
    const auto chest=torso(pose);
    const auto right=arms[1].palm;
    const auto mount=Affine::local(binding.centre,binding.rotation);
    const auto prop=arms[binding.left?0:1].palm*mount;
    // Map the authored visual axis to canonical +Z once in the rest frame.
    // Never assume that the segment between two wrist bones is that axis.
    const auto authored=Arm(rest,32).palm.rotation();
    const auto ref=(torso(rest).rotation()*(binding.left?mirror(authored):authored)*binding.rotation).unit();
    const auto forward=Quat::fromUnitVectors(ref.rotate({0,-1,0}),Z)*ref;
    const auto desired=(chest.rotation().inverse()*frame*forward).unit();
    const auto spin=Quat{}.slerp((desired*prop.rotation().inverse()).unit(),amount);

    // Convert only the physical midpoint from metres to the avatar's shoulder
    // frame. The authored offsets from the prop to each palm retain their length.
    const Vec head=(local(pose,54)*local(pose,55)).p;
    Vec target=head+chest.inverseDirection(midpoint*10.8);
    target.z=std::max(4.45,target.z);
    const auto pivot=(arms[0].palm.p+right.p)*.5;
    const Vec half=spin.rotate(arms[0].palm.p-pivot);
    const Vec centre=reachable(prop.p.lerp(target,amount)+spin.rotate(pivot-prop.p),arms,half);
    const double spread=amount*(.9+std::max(0.,centre.y-pivot.y)*.43);
    arms[0].solve(pose,centre+half,spin,spread);
    arms[1].solve(pose,centre-half,spin,spread);
}

double thrust(double t) {
    return ease((t-.65)/.45)*ease((2.19-t)/.72)
        + .41*ease((t-3.01)/.43)*ease((3.93-t)/.38);
}

double flourishDuration(int id) {
    if (id==CM_R19_HEAVY) return heavyDuration;
    if (id==CM_R19_TEMPEST) return tempestDuration;
    const auto line=timeline(id);
    return line.keys[line.count-1].t;
}

double animateFlourish(const Rig& rig, Pose& pose, int id, double t, double weight, bool left) {
    const auto keys=timeline(id);
    const auto sample=[&](double time) {
        auto key=evaluate(keys,time)*weight;
        if (left) { key.torso.x*=-1; key.torso.z*=-1; key.hips.x*=-1; }
        return key;
    };
    const auto lead=sample(t+.11);
    const auto body=sample(t+.048);
    const auto gesture=evaluate(keys,t)*weight;
    const auto trail=sample(t-.14);
    const auto& lean=body.torso;
    Vec hip=lead.hips;
    const auto pulse = [t](double a,double b,double c) {
        return ease((t-a)/(b-a))*ease((c-t)/(c-b));
    };
    // Transfer to the stationary leg before unlocking the moving foot.
    // Use linear stride phase, since the foot already eases both end points.
    const bool chain=id==CM_R19_COMBO, flight=id==CM_R19_VORTEX;
    double stride=0, tuck=0, drop=0, compression=0;
    if (chain) {
        stride=std::clamp(std::min((t-.38)/(plant-.38),(recover-t)/.88),0.,1.)*weight;
        const double forward=ease((t-.52)/.94)*ease((6.08-t)/.88);
        hip=hip+Vec{-.68*pulse(.07,.72,1.28)-.88*pulse(4.87,5.66,6.29),
                    .23*forward+.25*pulse(5.,5.66,6.32),.56*forward}*weight;
    }
    if (flight) {
        const double air=ease((t-launch)/.74)*ease((touchdown-t)/.68);
        drop=air*ease((t-2.16)/.97);
        tuck=air-drop;
        compression=.96*pulse(.08,.79,1.27)+.86*pulse(3.68,4.01,4.58)
                     +.10*pulse(4.46,4.71,5.06);
    } else if (chain) {
        compression=.27*pulse(1.17,1.45,1.95)+.22*pulse(2.03,2.33,2.96)
                    +.39*pulse(4.28,4.65,5.13);
    } else if (id==CM_R19_CLEAVE) {
        compression=.44*pulse(1.55,1.92,2.43);
    } else if (id==CM_R19_RISE) {
        compression=.39*pulse(.22,.93,1.56);
    } else compression=.28*pulse(1.18,1.52,2.09);
    hip.y+=compression*weight;
    const double hipYaw=lead.torso.x*.19*rad;
    const auto rotation=[](Vec a) {
        return Quat::axis(Y,a.x*rad)*Quat::axis(X,a.y*rad)*Quat::axis(Z,a.z*rad);
    };
    turn(pose,2,rotation(lean*.37));
    turn(pose,3,rotation(lean*.44));
    turn(pose,54,rotation(lead.torso*.24+lean*(-.55)));
    turn(pose,55,rotation(Vec{-lean.x*.23,-lean.y*.3,-lean.z*.52}));
    turn(pose,4,rotation((trail.torso-lean)*.28));
    rig.brace(pose,hip.x,hip.y,hip.z,hipYaw,tuck,drop,stride);
    if (flight && t>launch && t<touchdown) {
        // Apply the flight to the skeleton, never to the observer or the
        // navigation origin. The root is in Y-up parent space.
        const double u=(t-launch)/(touchdown-launch);
        const double arc=4*u*(1-u);
        const double spin=u*u*(3-2*u);
        pose[1]+=4.65*arc;
        turn(pose,0,Quat::axis(Y,360*rad*spin));
    }
    // Keep the elbow clear of the rising skirt as the knees compress.
    Shape reach=gesture;
    const double clearance=weight*(flight ? 1.38*pulse(1.73,2.45,3.06)+pulse(3.50,4.,4.64)
                        : chain ? .64*pulse(1.78,2.31,2.96)+1.59*pulse(4.03,4.62,5.35)
                        : id==CM_R19_CLEAVE ? pulse(1.43,1.92,2.45)
                        : id==CM_R19_RISE ? .7*pulse(.25,.85,1.58) : 0);
    reach.offset=reach.offset+Vec{0,.70,.18}*clearance;
    hands(pose,reach,left);
    // Let the floating shoulder plate travel on its rail with the elbow.
    const double rail=ease((reach.arc.z-19.)/20.);
    const Vec shift=local(pose,left?32:10).inverseDirection({0,.265*rail,-.105*rail});
    auto* panel=pose.data()+(left?53:31)*10;
    (Vec::load(panel)+shift).store(panel);
    const double light=flight ? flash(t,1.24,2.99)+flash(t,3.34,4.10) :
                       id==CM_R19_CLEAVE ? flash(t,1.20,2.01) :
                       chain ? flash(t,.90,1.72)+flash(t,2.33,3.19)+flash(t,3.99,4.74) :
                       flash(t,.85,1.77);
    return light*weight;
}
} // namespace r18
