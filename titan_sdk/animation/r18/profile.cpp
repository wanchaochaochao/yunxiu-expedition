#include "profile.h"
#include "controller.hpp"
#include "layout.hpp"
#include "core/instance.hpp"
#include <algorithm>
#include <cmath>
#include <iterator>
#include <new>

static_assert(std::size(r18::parents) == CM_R18_JOINTS);
static_assert(r18::Pose{}.size() == CM_R18_JOINTS * CM_TRS);

struct cm_r18 {
    cm_instance* instance;
    double scale;
    r18::Controller motion;

    // Publish to the same buffers used by the generic clip player. Native
    // renderers can request the palette lazily when needed.
    void commit() const {
        using namespace character::math;
        auto& actor = instance->actor;
        const auto* state = motion.status();
        auto* world = actor.editRoot();
        std::copy_n(state, 3, world);
        Quat::axis({0,1,0}, state[3]).store(world + 3);
        std::fill_n(world + 7, 3, scale);
        std::copy_n(motion.local().data(), motion.local().size(), actor.editLocal());
    }
};

uint32_t cm_r18_abi() { return CM_R18_ABI; }

static cm_r18* create(cm_instance* actor, const cm_clip* idle, const cm_clip* coordination,
                      const cm_clip* orbital, const cm_clip* route,
                      double x, double y, double z, double yaw, double scale) {
    if (!actor || !idle || !coordination || !orbital ||
        !actor->actor.asset()->matchesDirectRig(r18::parents, CM_R18_JOINTS)) return nullptr;
    r18::Pose rest;
    std::copy_n(actor->actor.asset()->rest(), rest.size(), rest.begin());
    for (int i = 0; i < CM_R18_JOINTS; ++i)
        for (int j = 7; j < CM_TRS; ++j)
            if (std::abs(rest[i * CM_TRS + j] - 1) > 1e-6) return nullptr;
    // A zero-length shin or thigh cannot define a two-link IK chain.
    for (int i : {57,58,60,61})
        if (character::math::Vec::load(rest.data() + i * CM_TRS).length2() < 1e-12) return nullptr;
    auto* p = new (std::nothrow) cm_r18{actor, scale,
        {r18::parents, rest, actor, idle, coordination, orbital, x, y, z, yaw, scale, route}};
    if (!p || !p->motion.valid()) { delete p; return nullptr; }
    p->commit();
    return p;
}

cm_r18* cm_r18_create(cm_instance* actor, const cm_clip* idle, const cm_clip* coordination,
                      const cm_clip* orbital, double x, double y, double z, double yaw, double scale) {
    return create(actor, idle, coordination, orbital, nullptr, x, y, z, yaw, scale);
}

cm_r18* cm_r19_create(cm_instance* actor, const cm_clip* idle, const cm_clip* coordination,
                      const cm_clip* orbital, const cm_clip* route,
                      double x, double y, double z, double yaw, double scale) {
    return route ? create(actor, idle, coordination, orbital, route, x, y, z, yaw, scale) : nullptr;
}

int cm_r19_overlay(cm_r18* p, const cm_clip* idle, const cm_clip* coordination,
                   const cm_clip* orbital, const cm_clip* route) {
    if (!p) return 0;
    const bool valid = p->motion.overlay(idle, coordination, orbital, route);
    p->commit(); // Restore the live actor after validating the borrowed clips.
    return valid;
}

int cm_r19_track(cm_r18* p, uint32_t mask, const double* data, uint32_t count) {
    return p && p->motion.track(mask,data,count);
}
void cm_r19_recenter(cm_r18* p) { if (p) p->motion.recenter(); }

int cm_r19_pair_bind(cm_r18* p, const double* frame, uint32_t count) {
    return p && p->motion.bindPair(frame,count);
}
int cm_r19_set_lead(cm_r18* p, int hand) { return p && p->motion.setLead(hand); }

double cm_r19_trail(const cm_r18* p) { return p ? p->motion.trail() : 0; }
double cm_r19_boost(const cm_r18* p) { return p ? p->motion.boost() : 0; }
void cm_r18_destroy(cm_r18* p) { delete p; }
int cm_r18_move_to(cm_r18* p, double x, double z) { return p && p->motion.moveTo(x, z); }
int cm_r18_play(cm_r18* p, int id) { return p && p->motion.play(id); }
void cm_r18_stop(cm_r18* p) { if (p) p->motion.stop(); }
void cm_r18_reset(cm_r18* p) { if (p) { p->motion.reset(); p->commit(); } }
int cm_r18_showcase(cm_r18* p) { return p && p->motion.showcase(); }
const double* cm_r18_status(const cm_r18* p) { return p ? p->motion.status() : nullptr; }

int cm_r18_set_kit(cm_r18* p, int id, const double* data, uint32_t size) {
    if (!p || id < 0 || id > 2) return 0;
    if (!id) {
        if (size) return 0;
        p->motion.setKit(0, nullptr);
        return 1;
    }
    if (!data || size != CM_R18_POSE_JOINTS * CM_TRS) return 0;
    for (uint32_t i = 0; i < size; i += CM_TRS) {
        const auto* r = data + i;
        for (int j = 0; j < CM_TRS; ++j) if (!std::isfinite(r[j])) return 0;
        const auto q = character::math::Quat::load(r + 3);
        if (std::abs(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w - 1) > 1e-4) return 0;
    }
    r18::Pose pose{};
    std::copy_n(data, size, pose.begin());
    p->motion.setKit(id, &pose);
    return 1;
}

int cm_r18_step(cm_r18* p, double dt) {
    if (!p || !(dt >= 0 && dt <= 60)) return 0;
    p->motion.update(dt);
    if (!p->motion.valid()) return 0;
    p->commit();
    return 1;
}
