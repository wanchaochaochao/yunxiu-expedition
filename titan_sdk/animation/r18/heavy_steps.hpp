#pragma once

#include <algorithm>

namespace r18 {
// Both event delivery and ankle IK read this score. z is the offset from
// the initial footprint, in unscaled model space, not the next stride length.
struct HeavyStep {
    double start, end;
    int side;
    double z, power, lift, turnDegrees;
};
inline constexpr HeavyStep heavySteps[]{
    //   in   land  foot    z  impulse height    pivot
    {  .43, 1.06,   1, 1.66,   .86,    .59,    0 },
    { 1.11, 1.76,  -1, 3.42,  1.14,    .81,    3 },
    { 1.84, 2.37,   1, 4.52,  1.26,    .69,    6 },
    { 3.46, 4.14,  -1, 5.66,  1.36,    .68,  -11 },
    { 4.96, 5.66,   1, 6.74,  1.02,    .73,    0 },
    { 5.99, 6.35,  -1, 7.64,  1.53,    .48,    0 },
    { 6.98, 7.78,   1, 7.64,   .72,    .36,    0 }
};

// Independent of frame rate and of which foot is aloft. The chassis carries
// through the opening three contacts without starting and stopping each time.
inline double heavyTravel(double seconds) {
    const auto gain = [seconds](double a, double b) {
        const double u = std::clamp((seconds-a)/(b-a), 0., 1.);
        return u*u*u*(10 + u*(6*u-15));
    };
    return 4.05*gain(.34,2.73) + 1.04*gain(3.31,4.58)
         + 1.12*gain(4.70,5.94) + .92*gain(5.74,6.70) + .51*gain(6.92,8.03);
}
} // namespace r18
