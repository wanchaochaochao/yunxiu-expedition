#pragma once

#include "skeleton/math.hpp"
#include <array>
#include <cstdint>

namespace character::tracking {
// One frame is shared by both eyes. The reference space is right-handed,
// metres, +Y up, -Z forward. No scene scale or locomotion transform here.
struct Anchor {
    math::Vec p, velocity;
    math::Quat q;
    double weight = 0;
    double age = 0;
};

class UpperBody {
    struct Sample { math::Vec p; math::Quat q; };
    std::array<Sample,3> input_{};
    std::array<Anchor,3> anchors_{};
    std::array<math::Vec,3> last_{};
    uint32_t mask_ = 0;
    bool centered_ = false;
    math::Vec origin_;
    math::Quat basis_;
public:
    // Copy only complete valid rows. Bit 0 = viewer, 1 and 2 = L/R grips.
    bool submit(uint32_t mask, const double* data, uint32_t count) {
        if (!mask) { mask_ = 0; return true; }
        if (!(mask & 1) || mask > 7 || !data || count != 21) return false;
        std::array<Sample,3> next{};
        for (int i=0; i<3; ++i) if (mask & (1u<<i)) {
            const auto* row = data+7*i;
            const auto p = math::Vec::load(row);
            const auto q = math::Quat::load(row+3);
            const double norm = q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
            if (!(p.length2()<1e12) || !(norm>.01 && norm<100)) return false;
            next[i] = {p,q.unit()};
        }
        input_ = next;
        mask_ = mask;
        return true;
    }
    void recenter() {
        centered_ = false;
        mask_ = 0;
        for (auto& a:anchors_) a.velocity={};
    }
    const Anchor& head() const { return anchors_[0]; }
    const Anchor& left() const { return anchors_[1]; }
    const Anchor& right() const { return anchors_[2]; }
    // Unfiltered, calibrated segment. The pair solver smooths its direction
    // independently from the slower positional filter on the midpoint.
    math::Vec measuredSpan() const { return last_[2]-last_[1]; }

    // Consume the sample once. A dropped packet holds the last filtered pose
    // briefly, then decays independently per anchor even if submit stops.
    void update(double dt) {
        using namespace math;
        const auto& h = input_[0];
        constexpr Quat halfTurn{0,1,0,0};
        const bool recalibrating=!centered_;
        if (recalibrating && mask_) {
            const auto f = h.q.rotate({0,0,-1});
            if (f.x*f.x+f.z*f.z < .001) mask_ = 0;
            else {
                origin_ = h.p;
                basis_ = halfTurn*Quat::axis({0,1,0},-std::atan2(-f.x,-f.z));
                centered_ = true;
            }
        }
        const double gain = 1-std::exp(-30*dt);
        for (int i=0; i<3; ++i) {
            auto& a = anchors_[i];
            if (mask_ & (1u<<i)) {
                // The output frame is +Z forward, +X anatomical left. Hands
                // stay relative to the head, including for a seated player.
                const auto p = basis_.rotate(input_[i].p-(i?h.p:origin_)).limited(i?1.45:.56);
                const auto q = basis_*input_[i].q*halfTurn.inverse();
                const double t = a.weight == 0 ? 1 : gain;
                // Differentiate consecutive measured positions. The smoothed
                // position also moves after reacquisition or recentering and
                // must not create a false gesture when the hands are still.
                if (recalibrating || a.age>0 || a.weight==0 || dt<=0 || dt>.12)
                    a.velocity={};
                else a.velocity=a.velocity.lerp(((p-last_[i])*(1/dt)).limited(3.),1-std::exp(-19*dt));
                last_[i]=p;
                a.p = a.p.lerp(p,t);
                a.q = a.q.slerp(q,t);
                a.weight += (1-a.weight)*(1-std::exp(-14*dt));
                if (a.weight>.9999) a.weight=1;
                a.age=0;
            } else if (a.weight>0) {
                a.velocity={};
                const double held = std::max(0.,.065-a.age);
                a.age += dt;
                a.weight *= std::exp(-11*std::max(0.,dt-held));
                if (a.weight<.0001) a.weight=0;
            }
        }
        mask_=0;
    }
};
} // namespace character::tracking
