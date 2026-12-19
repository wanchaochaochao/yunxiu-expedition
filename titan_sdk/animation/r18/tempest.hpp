#pragma once
#include "rig.hpp"

namespace r18 {
struct PairBinding;
constexpr double tempestDuration=19.0;
double tempestLanding(double seconds);
double tempestThrust(double seconds);
double animateTempest(const Rig&, Pose&, const PairBinding&, double seconds, double weight);
} // namespace r18
