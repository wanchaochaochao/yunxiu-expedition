#pragma once

#include "animation/r18/rig.hpp"
#include "skeleton/math.hpp"

namespace r18 {
// Target is the head-to-grip displacement in metres, in the pilot's body
// frame (+X left, +Y up, +Z ahead). Orientation is neutral-relative in the
// same frame. Call once per tracked side (+1 left, -1 right) on a fresh pose.
void liveArm(Pose& pose, int side, character::math::Vec target,
             character::math::Quat orientation, double amount);
} // namespace r18
