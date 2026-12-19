#pragma once

#include <array>
#include <cstdint>

namespace r18 {
struct HeavyStep;
struct TempestStep;
// The validated R18 skin uses 72 parent-local rows of xyz, xyzw, xyz.
using Pose = std::array<double, 720>;

struct Station {
    double x, z, yaw, narrow;
};

struct Step {
    Station a, b, c;
    double before, after;
    int swing;
    bool opening, closing;
    bool weighted = false;
};

// The exported full-scale R19 is 60 metres from the soles to the helmet.
constexpr double studyScale = 2.5415456648437487;
struct Contact {
    double x = 0, z = 0, age = -1, power = 0, forwardX = 0, forwardZ = 0;
    int side = 0;
    double phase = 0;
    bool terminal = false;
};

class Rig {
public:
    Rig(const int32_t* parents, const Pose& rest);
    // The scene root and footprints are in metres. The GLB stays unscaled.
    void walk(const Step& step, double u, double scale, double& x, double& z,
              double& yaw, Pose& local);
    void stance(Pose& local, const Pose& display, int kit, double weight,
                double amount, double travel, double scale, bool weighted = false);
    // Transfer weight over planted feet, or blend the airborne ankle targets
    // from take-off (tuck) to descent (drop). Root flight belongs to the clip.
    // Grounded stride is a separate reversible left step, 0 = home, 1 = planted.
    void brace(Pose& pose, double side, double sink, double push, double yaw,
               double tuck = 0, double drop = 0, double stride = 0) const;
    // Heavy advances the scene root separately. Keep each shoe in its
    // landing frame while the pelvis, turn and suspension move above it.
    void heavyBase(Pose& pose, double seconds, double weight, double yaw,
                   double side, double sink) const;
    Contact heavyContact(const HeavyStep& beat, const Station& start, double scale) const;
    void tempestBase(Pose& pose, double seconds, double weight, double yaw,
                     double side, double sink) const;
    Contact tempestContact(const TempestStep& beat, const Station& start, double scale) const;
    Contact touchdown(const Step& step, double scale, double seconds) const;
    void suspend(Pose& local, const std::array<Contact, 2>& hits, double seconds,
                 double remainingFrames) const;

private:
    Pose rest_;
    std::array<int32_t, 72> parents_;
    // Rest ankle position and orientation in model coordinates.
    std::array<std::array<double, 7>, 2> ankles_;
};
} // namespace r18
