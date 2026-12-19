#pragma once

#include "core/character_module.h"
#include "rig.hpp"
#include "pilot.hpp"
#include "profile.h"

namespace r18 {

// The caller owns the sampling instance and its three immutable clips. All
// transient poses, commands and output views stay inside this controller.
class Controller {
public:
    Controller(const int32_t* parents, const Pose& rest, cm_instance* actor,
               const cm_clip* idle, const cm_clip* coordination, const cm_clip* orbital,
               double x, double y, double z, double yaw, double scale,
               const cm_clip* route = nullptr);
    Controller(const Controller&) = delete;
    Controller& operator=(const Controller&) = delete;

    bool valid() const { return valid_; }
    bool moveTo(double x, double z);
    bool play(int id);
    void stop();
    void reset();
    bool showcase();
    bool overlay(const cm_clip* idle, const cm_clip* coordination,
                 const cm_clip* orbital, const cm_clip* route);
    void setKit(int id, const Pose* pose);
    void update(double dt);
    bool track(uint32_t mask, const double* rows, uint32_t count) {
        return study() && body_.submit(mask, rows, count);
    }
    double boost() const;
    double trail() const { return liveTrail_; }
    void recenter() { body_.recenter(); pair_.recenter(); }
    bool bindPair(const double* frame, uint32_t count);
    bool setLead(int hand) {
        if (!study() || (hand!=CM_R19_LEFT && hand!=CM_R19_RIGHT)) return false;
        if (rightLead_!=(hand==CM_R19_RIGHT)) pair_.interrupt();
        rightLead_=hand==CM_R19_RIGHT;
        return true;
    }
    const Pose& local() const { return live_ ? tracked_ : local_; }
    // x, y, z, yaw, state, hasTarget, targetX, targetZ, current, reveal,
    // glow, showing (including a pending showcase), desired.
    const double* status() const { return status_.data(); }

private:
    enum State { None = -1, Idle = 0, Walk, Turn, Coordination, Orbital, Showcase, WalkTurn, Sweep, Cleave, Rise, Combo, Vortex, Heavy, Tempest };
    struct Command {
        State kind = None;
        double x = 0, z = 0;
    };
    bool command(Command input);
    bool issue(Command input);
    void stopBase();
    void nextCommand();
    bool planNext(const Station& from, Station& to) const;
    void beginStep(Station a, Station b, int swing, bool opening = false);
    bool sample();
    void animatedDisplay(Pose& pose, double amount);
    void blend(double dt);
    void advance(double dt);
    void endShow();
    void publish();

    Rig rig_;
    cm_instance* actor_;
    using Clips = std::array<const cm_clip*, 7>;
    Clips clips_, overlay_{};
    const Station start_;
    const double y_, scale_, stride_, stepSeconds_;
    bool study() const { return clips_[WalkTurn] != nullptr; }
    bool performing() const { return state_ >= Sweep; }
    double release_ = -1, idleStart_ = 0, ribbon_ = 0;
    bool moving() const { return state_ == Walk || state_ == Turn; }
    std::array<Contact, 2> hits_{};
    Contact landing_{};
    uint64_t serial_ = 0;
    double x_ = 0, z_ = 0, yaw_ = 0;
    bool valid_ = false;
    State state_ = Idle;
    Command next_, delayed_;
    Step step_{};
    double time_ = 0, transition_ = 1;

    // Kit 0 is the unadorned body. While an old kit fades out, its pose is
    // still needed even after a new one has been supplied by the renderer.
    int current_ = 0, desired_ = 0;
    double phase_ = 0, show_ = -1, travel_ = 0;
    bool requested_ = false;
    // Keep live output separate from transition history and the authored pose.
    character::tracking::UpperBody body_{};
    character::tracking::PairFrame pair_{};
    PairBinding binding_{};
    bool live_ = false, rightLead_ = true;
    double control_ = 0, liveTrail_ = 0;
    Pose local_{}, from_{}, tracked_{};
    std::array<Pose, 2> display_{};
    std::array<double, 32> status_{};
};

} // namespace r18
