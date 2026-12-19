#pragma once

#include "skeleton/math.hpp"
#include <iterator>

namespace r18 {
namespace tempest_detail {
// The tangent is a velocity in rig units/s. Each ground section meets the
// following boost with the same position and velocity, including on re-entry.
struct Knot { double t, x, z, vx, vz; };
inline constexpr Knot path[]{
    { 0.00,    0,    0,    0,    0},
    {  .45,    0,   .5,    0,  3.1},
    { 1.00,    0,    6,    0, 15.0},
    { 1.50,    0,   15,    0, 20.0},
    { 2.00,    0,   26,    0, 23.0},
    { 2.50,    0,   38,    0, 25.0},
    { 3.00,    0,   51,    0, 25.5},
    { 3.48,    0,   61,    0, 12.0},
    { 3.92,    0,   64,    0,  2.8},
    { 4.45,    0,   65,    0,  3.0},
    { 5.20,    0, 72.1,    0,  7.7},
    { 5.85,    0,   76,    0,  6.5},
    { 6.72,    0,   82,    0,  6.1},
    { 7.75,    0,   89,  2.0,  8.3},
    { 9.61,   14,  104,  4.2, 11.0},
    {11.15,   16,  126, -5.2, 10.0},
    {13.00,  -10,  137, -5.3, 10.0},
    {14.30,-11.7,  154,  2.8, 12.8},
    {16.68,   .3,  178,  2.7, 12.1},
    {17.71,  2.7,  190,  1.1,  8.1},
    {18.65,  3.1,  194,    0,    0}
};
} // namespace tempest_detail

inline constexpr character::math::Vec tempestTravel(double seconds) {
    using namespace tempest_detail;
    const Knot* a = path;
    if (seconds <= 0) return {};
    for (const auto& b : path) {
        if (seconds <= b.t) {
            const double dt = b.t - a->t;
            const double u = (seconds-a->t)/dt, v = 1-u;
            const double k = u*u*(3-2*u), lead = dt*u*v*v, tail = -dt*u*u*v;
            return {a->x+(b.x-a->x)*k + a->vx*lead + b.vx*tail, 0,
                    a->z+(b.z-a->z)*k + a->vz*lead + b.vz*tail};
        }
        a = &b;
    }
    return {a->x, 0, a->z};
}

// Absolute footprints along the route. Overlapping opposite swing windows
// give a running flight phase. A shared start and end denote a boosted jump.
// Both markers stay fixed during double support, including the deep brake.
struct TempestStep {
    double start, end;
    int side;
    character::math::Vec station;
    double turnDegrees, lift, power;
    int flight;
    constexpr TempestStep(double a, double b, int s, double z, double turn,
                          double height, double force, int air=0, double clearance=0) :
        start(a), end(b), side(s), station{tempestTravel(b).x+s*clearance,0,z},
        turnDegrees(turn), lift(height), power(force), flight(air) {
        // The last two shoes return to the same lateral station even
        // though the carrier is still easing sideways at the first plant.
        constexpr auto finish = tempestTravel(tempest_detail::path[std::size(tempest_detail::path)-1].t);
        if (z == finish.z) station = finish;
    }
};
inline constexpr TempestStep tempestSteps[]{
    // lift   land   L/R     Z    yaw   arc   force   flight  clearance
    {  .18,   .72,   1,    5.8,    0, 2.80,   .99 },
    {  .56,  1.23,  -1,   14.0,    0, 3.74,  1.15 },
    { 1.05,  1.75,   1,   24.6,    0, 4.25,  1.21 },
    { 1.57,  2.21,  -1,   35.0,    0, 4.38,  1.25 },
    { 2.04,  2.65,   1,   46.0,    0, 4.48,  1.29 },
    { 2.49,  3.05,  -1,   56.8,   -7, 4.38,  1.33 },
    { 2.88,  3.45,   1,   67.3,    9, 3.91,  1.54 },
    // Sink into a wide stagger and exchange the leading shoe twice.
    { 4.08,  5.13,  -1,   77.6,   -9, 3.74,  1.45 },
    { 5.58,  6.51,   1,   87.0,   12, 3.92,  1.44 },
    { 7.00,  7.59,  -1,   92.9,    5, 3.23,  1.32 },
    { 7.75,  9.61,  -1,  108.0,   15,    0,  1.50,  1 },
    { 7.75,  9.61,   1,  100.8,   24,    0,  1.43,  1 },
    { 9.72, 10.17,   1,  114.7,   23, 2.96,  1.09 },
    {10.06, 10.63,  -1,  121.5,   10, 3.52,  1.13 },
    {10.51, 11.03,   1,  129.6,  -16, 3.42,  1.30,  0,      .56 },
    {11.15, 13.00,  -1,  140.6,  -25,    0,  1.53,  2,      .45 },
    {11.15, 13.00,   1,  133.6,  -16,    0,  1.41,  2,      .51 },
    {13.11, 13.51,   1,  148.3,   -7, 3.33,  1.22,  0,      .70 },
    {13.55, 14.14,  -1,  157.6,   10, 3.58,  1.39 },
    {14.30, 16.68,  -1,  181.5,   13,    0,  1.54,  3 },
    {14.30, 16.68,   1,  174.5,    8,    0,  1.54,  3 },
    {16.81, 17.20,   1,  188.5,   15, 2.78,  1.37 },
    {17.14, 17.69,  -1,  191.5,    6, 2.22,  1.22 },
    {17.74, 18.13,   1,  194.0,    0, 1.31,  1.01 },
    {18.17, 18.65,  -1,  194.0,    0,  .93,   .74 }
};
} // namespace r18
