#pragma once
#include <titan/glb.hpp>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace titan {

struct TrailVertex {
    float position[3];       // world metres
    float across, age, power;
};
static_assert(sizeof(TrailVertex) == 6 * sizeof(float));

struct Projectile {
    float position[3], velocity[3];  // metres, metres per second
    float radius, progress;          // metres, fraction of flight
};

// One simulation per actor. Update once before rendering both views.
// World space is right handed, +Y up, +Z forward, angles in radians.
// Construction throws std::runtime_error on an incompatible GLB.
class Actor final {
public:
    explicit Actor(const std::string& bodyGlb, const std::string& riftGlb = {});
    explicit Actor(GlbView bodyGlb, GlbView riftGlb = {}); // borrowed during construction only
    ~Actor();
    Actor(Actor&&) noexcept;
    Actor& operator=(Actor&&) noexcept;

    // Sets the world anchor of the full trajectory. Reset keeps this anchor.
    void place(double x, double y, double z, double yaw = 0);
    void reset();
    bool play(const std::string& action);
    bool moveTo(double x, double z);   // R19, world target
    void stop();
    void step(double seconds);        // 0..60, finite
    bool seek(double seconds);        // Jinque, current clip, no crossfade
    const char* action() const;
    double seconds() const;
    double trail() const;
    double boost() const;
    // Up to 32 world-space pairs in triangle strip order, oldest first.
    // across=0 at the heel, 1 at the tip. age=0 on emission and 1 at
    // expiry (160 ms). Use power in [0,1] before applying age falloff.
    const std::vector<TrailVertex>& bladeTrail() const;

    // OpenXR poses [head, left grip, right grip], each xyz + xyzw in one
    // reference space. Validity bits 1, 2, 4. Pass (0, nullptr) on loss.
    bool track(uint32_t mask, const double* poses);
    void recenter();

    // Column-major world palettes in skin.joints order. RIFT adds one
    // reflected rigid transform at the end. Views expire on the next update.
    const float* matrices() const;
    uint32_t matrixCount() const;
    const float* joint(const std::string& name) const; // world, before inverse bind
    const float* weapon() const; // nullptr for unarmed actors
    // palm_L, palm_R, bladeTip or Palm_L0..2 / Palm_R0..2.
    bool socket(const std::string& name, float out[3]) const;
    const std::vector<Projectile>& projectiles() const;

private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};
} // namespace titan
