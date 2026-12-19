#pragma once
#include "tracking.hpp"
#include <cmath>

namespace character::tracking {

// Orientation of a virtual rigid prop. Its local +Z is the directed segment
// in the calibrated body frame. Separation controls confidence, never scale.
class PairFrame {
    using Vec = math::Vec;
    using Quat = math::Quat;
    static constexpr Vec Z{0,0,1};
    Quat pose_{}, zeroL_{}, zeroR_{};
    bool calibrated_=false;
    bool valid_=false, separated_=false, continuous_=false;
    double angularSpeed_=0;
    static double twist(Quat now, Quat before, Vec axis) {
        const Quat delta=now*before.inverse();
        const auto v=Vec{delta.x,delta.y,delta.z};
        const double s=v.dot(axis);
        return 2*std::atan2(delta.w<0 ? -s:s,std::abs(delta.w));
    }
public:
    void interrupt() { continuous_=false; angularSpeed_=0; }
    void recenter() { interrupt(); calibrated_=false; }
    bool valid() const { return valid_; }
    Quat rotation() const { return pose_; }
    Vec direction() const { return pose_.rotate(Z); }
    double speed() const { return angularSpeed_; }

    void update(const UpperBody& body, bool rightLead, double dt) {
        const auto& l=body.left();
        const auto& r=body.right();
        if (!l.weight || !r.weight) { *this={}; return; }
        if (l.age>0 || r.age>0 || dt<=0) { interrupt(); return; }
        const auto span=body.measuredSpan()*(rightLead?1.:-1.);
        const double d=span.length();
        // Hysteresis avoids changing sign due to noise when the two points
        // coalesce. Keep the last frame and continue tracking the midpoint.
        separated_=d > (separated_ ? .045 : .075);
        if (!separated_) { interrupt(); return; }

        const Vec target=span*(1/d);
        const Vec old=direction();
        const double angle=std::acos(std::clamp(old.dot(target),-1.,1.));
        const double speed=(r.velocity-l.velocity).cross(target).length()/d;
        // Damp tiny shakes, but reduce delay during deliberate rotation.
        const double rate=30+95*std::clamp(std::max((speed-.25)/2.75,angle/.13),0.,1.);
        const double step=valid_ ? std::min(angle*(1-std::exp(-dt*rate)),dt*13.) : angle;
        // Parallel transport the full frame, including through the poles.
        // An exact reversal (also possible on a user-initiated swap) has no
        // unique shortest arc. Use the previous up axis in that case.
        Vec pivot=old.cross(target);
        if (pivot.length2()<1e-22) pivot=pose_.rotate({0,1,0});
        const Quat swing=Quat::axis(pivot.unit(),step);
        const auto next=swing.rotate(old);
        const bool measure=continuous_ && dt<=.12;
        // A line leaves one rotation unspecified. Project the absolute
        // controller deltas onto the set of rotations with the measured
        // forward direction. Returning to the same pose after a closed loop
        // then restores the original roll instead of accumulating drift.
        if (!calibrated_) {
            zeroL_=l.q.inverse(); zeroR_=r.q.inverse();
            calibrated_=true;
        }
        const Quat hint=(l.q*zeroL_).slerp(r.q*zeroR_,.5);
        const auto forward=hint.rotate(Z);
        const auto transported=swing*pose_;
        double roll=0;
        const double agreement=1+forward.dot(next);
        if (agreement>.015) {
            const Quat aligned=Quat::fromUnitVectors(forward,next)*hint;
            const double limit=8*dt*std::min(1.,(agreement-.015)*10.);
            roll=std::clamp(twist(aligned,transported,next),-limit,limit);
        }
        pose_=(Quat::axis(next,roll)*transported).unit();
        // Differentiate measured input, not the eased 180-degree remapping
        // on user request. A stationary swap should not emit a flash.

        if (measure) angularSpeed_+=(std::min(13.,speed)-angularSpeed_)*(1-std::exp(-21*dt));
        else angularSpeed_=0;
        valid_=continuous_=true;
    }
};
} // namespace character::tracking
