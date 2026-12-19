#pragma once
#include "rig.hpp"
#include "skeleton/math.hpp"

namespace r18 {
// Procedural R19 display layer, evaluated once in the animation core.
// Local rig units, independent of observer, frame rate, mesh and scene scale.
constexpr double launch = 1.12, touchdown = 3.80;
constexpr double plant = 1.22, recover = 6.15;
struct PairBinding;
void sharedGrip(Pose& pose, const Pose& rest, const PairBinding& binding,
                character::math::Quat frame, character::math::Vec midpoint, double amount);
void leftFront(Pose& pose);
double animateHeavy(const Rig& rig, Pose& pose, const PairBinding& binding, double t, double weight);
constexpr double heavyDuration=8.40;
double thrust(double seconds);
double flourishDuration(int id);
double animateFlourish(const Rig& rig, Pose& pose, int id, double seconds, double weight, bool left);
} // namespace r18
