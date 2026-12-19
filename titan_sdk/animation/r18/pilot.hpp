#pragma once
#include "rig.hpp"
#include "animation/paired.hpp"

namespace r18 {
// The GLB adapter supplies the authored prop frame, relative to hand_R.
// Its origin is the midpoint of the two contact marks projected on local -Y.
struct PairBinding {
    character::math::Vec centre;
    character::math::Quat rotation;
    bool bound=false, left=false;
    double span=0;
};

void pilotPose(const Rig& rig, Pose& pose, const character::tracking::UpperBody& body,
               const character::tracking::PairFrame& frame, const PairBinding& binding,
               const Pose& rest, int kit, double reveal, double weight, double standing);
}
